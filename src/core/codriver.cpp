// SPDX-License-Identifier: MPL-2.0
#include "core/codriver.hpp"

#include <math.h>
#include <string.h>

namespace crew {

namespace {
const double kStill = 3, kRolling = 10, kDriving = 20;  // km/h
const double kLaunchTo = 50;
const uint64_t kLaunchMs = 4000, kStoodMs = 1000;
const double kBrakeDrop = 25;  // km/h within kBrakeMs: about 0.35 g
const uint64_t kBrakeMs = 2000;
const double kTurnIn = 3.5, kTurnOut = 2.5, kTurnBig = 6;  // m/s2
const double kTurnSpeed = 30;
const uint64_t kTurnMs = 1200;  // more than one value, should the car give one a second
const uint64_t kTwistyMs = 60000;
const double kPushGain = 30, kPushFrom = 40;  // km/h, within kPushMs
const uint64_t kPushMs = 4000;
const double kColdOil = 65, kColdRevs = 3500, kWarmOil = 80, kHighRevsAt = 5500;
const double kEngineHotAt = 118;                 // C, well above a warm engine
const double kLowFuelAt = 8, kRefuelled = 15;    // litres
const double kFreezingAt = 3, kHotAt = 35;       // C
const double kCruiseAt = 85, kCruiseBand = 6;    // km/h
const uint64_t kMinute = 60000;
const uint64_t kStageMs = 3 * kMinute, kLongStageMs = 45 * kMinute;
const uint64_t kGapMs = 2000;  // no look at the car for this long: start anew
const uint64_t kRestMs = 10 * kMinute;  // at rest for this long: the drive is over
const uint64_t kHoldMs = 10000;
const uint64_t kModeSettledMs = 10000;  // the car waking up sets its mode too

/* A drive's first or last words: worth saying a little late. */
bool frames_drive(Cue cue) {
  return cue == kStart || cue == kMorningStart || cue == kNightStart || cue == kFinish ||
         cue == kLongFinish;
}

/* How long until the same thing is said again; 0: whenever it happens. */
uint64_t again_after(Cue cue) {
  switch (cue) {
    case kOilCold:
    case kHighRevs: return 2 * kMinute;
    case kReverse:
    case kMode: return 3 * kMinute;
    case kEngineHot: return 5 * kMinute;
    case kSmooth:
    case kCruise: return 10 * kMinute;
    case kTraffic: return 15 * kMinute;
    default: return 0;
  }
}
}  // namespace

Talk talk_from(const char* setting) {
  return !strcmp(setting, "off")      ? kTalkOff
         : !strcmp(setting, "rarely") ? kTalkRarely
         : !strcmp(setting, "often")  ? kTalkOften
                                      : kTalkNormal;
}

Codriver::Codriver()
    : talk_(kTalkNormal), hour_(-1), past_count_(0), last_at_(0), said_at_(0), parked_(true),
      said_(false), held_(kCueCount), held_since_(0), still_since_(0), rolling_since_(0),
      still_(false), rolling_(false),
      braking_(false), brake_seen_(false), turning_(false), turn_peak_(0), turn_since_(0),
      pushing_(false), push_seen_(false), reversing_(false), stopped_(false), waited_(false), has_park_(false),
      mode_(0), new_mode_(0), mode_known_(false), mode_changing_(false), mode_since_(0),
      mode_first_(0),
      cruise_speed_(0), cruise_ms_(0), moving_ms_(0), smooth_ms_(0), driving_ms_(0),
      hours_said_(0), fuel_said_(false), weather_said_(false), trip_any_(false),
      trip_over_(false) {
  memset(past_, 0, sizeof(past_));
  memset(said_last_, 0, sizeof(said_last_));
  memset(&trip_, 0, sizeof(trip_));
}

Cue Codriver::sample(const Reading* readings, uint64_t now, bool busy) {
  Cue cue = moment(readings, now);
  const Cue lasting = condition(readings, now);
  if (frames_drive(cue)) {
    held_ = cue;
    held_since_ = now;
  }
  if (now - held_since_ > kHoldMs) held_ = kCueCount;
  if (cue == kCueCount) cue = held_ != kCueCount ? held_ : lasting;
  if (busy || cue == kCueCount || talk_ == kTalkOff || too_soon(cue, now)) return kCueCount;
  // One remark at a time. A moment that was held back is not said later: it
  // would be about a corner long gone.
  const uint64_t gap = talk_ == kTalkOften ? 8000 : talk_ == kTalkNormal ? 25000 : 90000;
  const bool always = cue == kOilCold || cue == kEngineHot || frames_drive(cue);
  if (said_ && now - said_at_ < (always ? kShortGapMs : gap)) return kCueCount;
  spoke(now);
  said_last_[cue] = now;
  said(cue);
  return cue;
}

bool Codriver::too_soon(Cue cue, uint64_t now) const {
  return said_last_[cue] && now - said_last_[cue] < again_after(cue);
}

/* What is not to be said twice about the same thing. */
void Codriver::said(Cue cue) {
  if (cue == held_) held_ = kCueCount;
  if (cue == kTwisty) corners_.clear();
  if (cue == kTraffic) stops_.clear();
  if (cue == kWaiting) waited_ = true;
  if (cue == kLowFuel) fuel_said_ = true;
  if (cue == kFreezing || cue == kHotDay) weather_said_ = true;
  if (cue == kLongDrive) ++hours_said_;
  if (cue == kSmooth || cue == kCruise) smooth_ms_ = cruise_ms_ = 0;
}

/* Nobody looked for a while: what was seen before says nothing about now. */
void Codriver::start_anew(bool new_drive) {
  cold_revs_.clear();
  high_revs_.clear();
  engine_hot_.clear();
  low_fuel_.clear();
  reverse_.clear();
  standing_.clear();
  resting_.clear();
  corners_.clear();
  stops_.clear();
  reversing_ = mode_known_ = mode_changing_ = false;
  smooth_ms_ = 0;
  if (!new_drive) return;
  end_trip();
  parked_ = true;
  moving_ms_ = 0;
}

Cue Codriver::start_cue() const {
  if (hour_ >= 21 || (hour_ >= 0 && hour_ < 5)) return kNightStart;
  return hour_ >= 5 && hour_ < 9 ? kMorningStart : kStart;
}

Cue Codriver::moment(const Reading* r, uint64_t now) {
  const uint64_t passed = last_at_ ? now - last_at_ : 0;
  last_at_ = now;
  if (passed > kGapMs) start_anew(passed >= kRestMs);
  // What needs no speed. Each of them looks every time.
  const bool revs = r[kRevs].known && r[kOil].known;
  const bool cold = cold_revs_.look(revs && r[kOil].raw < kColdOil && r[kRevs].raw >= kColdRevs, now, 1000);
  const bool sings = high_revs_.look(revs && r[kOil].raw >= kWarmOil && r[kRevs].raw >= kHighRevsAt, now, 400);
  const bool hot = engine_hot_.look(r[kEngine].known && r[kEngine].raw >= kEngineHotAt, now, 5000);
  const bool backwards = reverse_.look(r[kGear].known && r[kGear].raw == 2, now, 800);
  const bool reversed = backwards && !reversing_;
  reversing_ = backwards;
  const bool mode = changed_mode(r[kDriveMode], now);
  // These two last: once said, they must not keep him from the rest.
  const bool say_hot = hot && !too_soon(kEngineHot, now), say_cold = cold && !too_soon(kOilCold, now);
  if (!r[kSpeed].known || passed > kGapMs) {
    past_count_ = 0;
    still_ = rolling_ = braking_ = brake_seen_ = pushing_ = push_seen_ = turning_ = false;
    cruise_ms_ = 0;
    if (!r[kSpeed].known) return say_hot ? kEngineHot : say_cold ? kOilCold : kCueCount;
  }
  const double speed = r[kSpeed].raw;
  const bool park = r[kGear].known && r[kGear].raw == 3 && speed <= kStill;
  if (park) has_park_ = true;
  // Without a Park, standing still is all there is to tell a parked car by.
  const bool rests = park || ((!r[kGear].known || !has_park_) && speed <= kStill);
  if (!rests && passed <= kGapMs) driving_ms_ += passed;
  if (resting_.look(rests, now, kRestMs) && !parked_) {  // too short a drive for a finish
    parked_ = true;
    moving_ms_ = 0;
  }
  if (speed >= kDriving && passed <= kGapMs) {
    moving_ms_ += passed;
    smooth_ms_ += passed;
  }
  if (speed >= kCruiseAt && fabs(speed - cruise_speed_) <= kCruiseBand && passed <= kGapMs) {
    cruise_ms_ += passed;
  } else {
    cruise_speed_ = speed;
    cruise_ms_ = 0;
  }
  if (speed >= kRolling) {
    if (!trip_any_) memset(&trip_, 0, sizeof(trip_));
    trip_any_ = true;
    stopped_ = waited_ = false;
    if (r[kSide].known) {
      trip_.side_min = fmin(trip_.side_min, r[kSide].raw);
      trip_.side_max = fmax(trip_.side_max, r[kSide].raw);
    }
    if (r[kWheel].known) {
      trip_.wheel_min = fmin(trip_.wheel_min, r[kWheel].raw);
      trip_.wheel_max = fmax(trip_.wheel_max, r[kWheel].raw);
    }
    if (r[kRevs].known) trip_.revs_max = fmax(trip_.revs_max, r[kRevs].raw);
  } else if (speed <= kStill && !stopped_ && !parked_) {
    stopped_ = true;
    stops_.add(now);
  }

  // The first in this order is said.
  const Cue pace = speed_cue(speed, now);
  Cue corner = corner_cue(r[kSide], speed, now);
  if (corner != kCueCount) {
    corners_.add(now);
    if (corners_.within(4, now, kTwistyMs)) corner = kTwisty;
  }
  if (cold || pace != kCueCount || corner != kCueCount) smooth_ms_ = 0;

  if (park) {
    end_trip();
    smooth_ms_ = 0;
    stops_.clear();
    if (moving_ms_ >= kStageMs) {
      const Cue end = moving_ms_ >= kLongStageMs ? kLongFinish : kFinish;
      moving_ms_ = 0;
      parked_ = true;
      return end;
    }
  }
  if (say_hot) return kEngineHot;
  if (parked_ && speed >= kRolling && !backwards) {
    parked_ = false;
    driving_ms_ = 0;
    hours_said_ = 0;
    fuel_said_ = weather_said_ = false;
    return start_cue();
  }
  if (say_cold) return kOilCold;
  if (pace != kCueCount) return pace;
  if (corner != kCueCount) return corner;
  if (sings) return kHighRevs;
  if (reversed) return kReverse;
  if (mode) return kMode;
  return kCueCount;
}

Cue Codriver::condition(const Reading* r, uint64_t now) {
  const bool low = low_fuel_.look(r[kFuel].known && r[kFuel].raw <= kLowFuelAt, now, 10000);
  if (r[kFuel].known && r[kFuel].raw >= kRefuelled) fuel_said_ = false;
  const bool park = r[kGear].known && r[kGear].raw == 3;
  // Without a gear, or a Park, nobody can tell a red light from a parked car.
  const bool stands = r[kSpeed].known && !parked_ && stopped_ && r[kGear].known && has_park_ && !park;
  const bool waits = standing_.look(stands, now, 75000);
  if (!r[kSpeed].known || parked_ || park || driving_ms_ < kMinute) return kCueCount;
  if (low && !fuel_said_) return kLowFuel;
  if (r[kOutside].known && !weather_said_) {
    if (r[kOutside].raw <= kFreezingAt) return kFreezing;
    if (r[kOutside].raw >= kHotAt) return kHotDay;
  }
  if (driving_ms_ >= (hours_said_ + 1) * 60 * kMinute) return kLongDrive;
  if (waits && !waited_) return kWaiting;
  if (stops_.within(5, now, 6 * kMinute)) return kTraffic;
  if (cruise_ms_ >= 4 * kMinute) return kCruise;
  if (smooth_ms_ >= 5 * kMinute) return kSmooth;
  return kCueCount;
}

/* Another mode than before, for a second and a half: the switch may pass
 * others on the way. */
bool Codriver::changed_mode(const Reading& mode, uint64_t now) {
  if (!mode.known) return false;
  if (!mode_known_) mode_first_ = now;
  if (!mode_known_ || mode.raw == mode_) {
    mode_ = mode.raw;
    mode_known_ = true;
    mode_changing_ = false;
    return false;
  }
  if (!mode_changing_ || mode.raw != new_mode_) {
    mode_changing_ = true;
    new_mode_ = mode.raw;
    mode_since_ = now;
  }
  if (now - mode_since_ < 1500) return false;
  mode_ = mode.raw;
  mode_changing_ = false;
  return now - mode_first_ >= kModeSettledMs;
}

Cue Codriver::speed_cue(double speed, uint64_t now) {
  Cue cue = kCueCount;
  if (speed <= kStill) {
    if (!still_) still_since_ = now;
    still_ = true;
    rolling_ = false;
  } else {
    if (still_ && now - still_since_ >= kStoodMs) {
      rolling_ = true;
      rolling_since_ = now;
    }
    still_ = false;
    if (rolling_ && now - rolling_since_ > kLaunchMs) rolling_ = false;
    if (rolling_ && speed >= kLaunchTo) {
      rolling_ = false;
      cue = kLaunch;
    }
  }

  double top = speed;
  for (size_t i = 0; i < past_count_; ++i)
    if (now - past_[i].at <= kBrakeMs) top = fmax(top, past_[i].speed);
  // Seen twice in a row: a single odd value is no braking.
  const bool hard = top - speed >= kBrakeDrop;
  if (hard && brake_seen_ && !braking_) {
    braking_ = true;
    if (cue == kCueCount) cue = kBrake;
  }
  brake_seen_ = hard;
  if (top - speed < 8) braking_ = false;

  double low = speed;
  for (size_t i = 0; i < past_count_; ++i)
    if (now - past_[i].at <= kPushMs) low = fmin(low, past_[i].speed);
  const bool quick = low >= kPushFrom && speed - low >= kPushGain;
  if (quick && push_seen_ && !pushing_) {
    pushing_ = true;
    if (cue == kCueCount) cue = kPush;
  }
  push_seen_ = quick;
  if (speed - low < 10) pushing_ = false;

  if (past_count_ == kSamples) memmove(past_, past_ + 1, sizeof(past_) - sizeof(past_[0]));
  else ++past_count_;
  past_[past_count_ - 1].at = now;
  past_[past_count_ - 1].speed = speed;
  return cue;
}

/* Said on the way out: talking in the middle of a corner helps nobody. */
Cue Codriver::corner_cue(const Reading& side, double speed, uint64_t now) {
  if (!side.known) {
    turning_ = false;
    return kCueCount;
  }
  const double pull = fabs(side.raw);
  if (!turning_) {
    if (pull < kTurnIn || speed < kTurnSpeed) return kCueCount;
    turning_ = true;
    turn_since_ = now;
    turn_peak_ = pull;
    return kCueCount;
  }
  if (pull > turn_peak_) turn_peak_ = pull;
  if (pull >= kTurnOut) return kCueCount;
  turning_ = false;
  if (now - turn_since_ < kTurnMs) return kCueCount;
  return turn_peak_ >= kTurnBig ? kBigCorner : kCorner;
}

bool Codriver::take_trip(Trip* trip) {
  if (!trip_over_) return false;
  trip_over_ = false;
  *trip = trip_;
  return true;
}

}  // namespace crew
