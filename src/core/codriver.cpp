// SPDX-License-Identifier: MPL-2.0
#include "core/codriver.hpp"

#include <math.h>
#include <string.h>

namespace crew {

namespace {
const double kStill = 3, kRolling = 10, kDriving = 20;  // km/h
const double kMovedUp = 6;  // km/h: more than inching up at a red light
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
const double kOilHotAt = 130;                    // C, above what hard driving takes it to
const double kLowFuelAt = 8, kRefuelled = 15;    // litres
const double kFreezingAt = 3, kHotAt = 35;       // C
const double kFilledUp = 12;                     // litres more than before: a tank half full sloshes less
const double kFullTank = 35;                     // litres, and no less: "a full tank!", he says
const double kSlosh = 6;                         // litres
const double kLockAt = 360, kLockFrom = 5, kLockTo = 30;  // degrees of the wheel; km/h
const double kCrawlTo = 15;                      // km/h
const double kCruiseAt = 85, kCruiseBand = 6;    // km/h
const uint64_t kMinute = 60000;
const uint64_t kStageMs = 3 * kMinute, kLongStageMs = 45 * kMinute;
const uint64_t kHopMs = 30000;  // on the move for less: only moved the car
const uint64_t kGapMs = 2000;  // no look at the car for this long: start anew
// At rest for this long the drive is over: in Park, and where Park is not known.
const uint64_t kParkedMs = kMinute, kRestMs = 10 * kMinute;
const uint64_t kFailedMs = kMinute;  // no way to the speakers
const uint64_t kCutShortMs = 10000;  // something else took the sound for a moment
const uint64_t kHoldMs = 10000, kClosingMs = 25000;  // the second after the first and its answer
const uint64_t kModeSettledMs = 10000;  // the car waking up sets its mode too

/* A drive's first or last words: worth saying a little late. */
bool frames_drive(Cue cue) {
  return (cue >= kStart && cue <= kAprilFools) || (cue >= kReportTwo && cue <= kLongFinish);
}

/* How long until the same thing is said again; 0: whenever it happens. */
uint64_t again_after(Cue cue) {
  switch (cue) {
    case kOilCold:
    case kHighRevs: return 2 * kMinute;
    case kReverse:
    case kMode: return 3 * kMinute;
    case kEngineHot:
    case kShuffle:
    case kOilHot: return 5 * kMinute;
    case kFullLock:
    case kSmooth:
    case kCruise: return 10 * kMinute;
    case kCrawl:
    case kTraffic: return 15 * kMinute;
    default: return 0;
  }
}

/* Said whatever was said just before. */
bool urgent(Cue cue) { return cue == kOilCold || cue == kEngineHot || cue == kOilHot; }
}  // namespace

Talk talk_from(const char* setting) {
  return !strcmp(setting, "off")        ? kTalkOff
         : !strcmp(setting, "warnings") ? kTalkWarnings
         : !strcmp(setting, "rarely")   ? kTalkRarely
         : !strcmp(setting, "often")    ? kTalkOften
                                        : kTalkNormal;
}

Codriver::Codriver()
    : talk_(kTalkNormal), chatter_(false), hour_(-1), greeting_(kCueCount), past_count_(0), last_at_(0), said_at_(0), parked_(true),
      said_(false), quiet_(false), mute_until_(0), held_(kCueCount), closing_(kCueCount), held_until_(0), still_since_(0), rolling_since_(0),
      still_(false), rolling_(false),
      braking_(false), brake_seen_(false), turning_(false), turn_peak_(0), turn_since_(0),
      pushing_(false), push_seen_(false), reversing_(false), stopped_(false), waited_(false), rested_(false), has_park_(false),
      mode_(0), new_mode_(0), mode_known_(false), mode_changing_(false), mode_since_(0),
      mode_first_(0),
      cruise_speed_(0), cruise_ms_(0), moving_ms_(0), smooth_ms_(0), driving_ms_(0),
      hours_said_(0), fuel_said_(false), weather_said_(false), hop_said_(false), fuel_before_(-1),
      refuelled_(false), hour_before_(-1), midnight_(false),
      trip_over_(false) {
  memset(past_, 0, sizeof(past_));
  memset(said_last_, 0, sizeof(said_last_));
  memset(&trip_, 0, sizeof(trip_));
  memset(&done_, 0, sizeof(done_));
}

bool Codriver::wanted(Cue cue) const {
  if (talk_ == kTalkOff) return false;
  if (quiet_) return cue == kEngineHot || cue == kOilHot;
  return talk_ != kTalkWarnings || urgent(cue) || cue == kLowFuel || cue == kFreezing;
}

void Codriver::hold(Cue cue, uint64_t now, uint64_t ms) {
  held_ = cue;
  held_until_ = now + ms;
}

Cue Codriver::sample(const Reading* readings, uint64_t now, bool busy) {
  // A moment that finds no room is not said later: it would be about a corner
  // long gone. A drive's first and last words wait a little, a condition longer.
  const Cue at_once = moment(readings, now);
  Cue lasting = condition(readings, now);
  if (idle(readings, now) && (lasting == kCueCount || too_soon(lasting, now))) lasting = kChatter;
  if (now > held_until_) held_ = closing_ = kCueCount;
  if (busy || !has_room(now)) return kCueCount;
  const uint64_t gap = talk_ == kTalkOften ? 8000 : talk_ == kTalkRarely ? 90000 : 25000;
  // "Off we go" comes before "good launch".
  const bool held_first = held_ != kCueCount && !urgent(at_once);
  const Cue cues[] = {held_first ? held_ : at_once, held_first ? at_once : held_, lasting};
  for (int i = 0; i < 3; ++i) {
    const Cue cue = cues[i];
    if (cue == kCueCount || !wanted(cue) || too_soon(cue, now)) continue;
    if (said_ && now - said_at_ < gap && !urgent(cue) && !frames_drive(cue)) continue;
    spoke(now);
    said_last_[cue] = now;
    said(cue);
    return cue;
  }
  return kCueCount;
}

void Codriver::failed(Cue cue, uint64_t now, bool cut_short) {
  mute_until_ = now + (cut_short ? kCutShortMs : kFailedMs);
  if (cue >= kCueCount) return;
  said_last_[cue] = 0;
  if (cue == kWaiting) waited_ = false;
  if (cue == kLowFuel) fuel_said_ = false;
  if (cue == kRefuel) refuelled_ = true;
  if (cue == kMidnight) midnight_ = true;
  if (cue == kFreezing || cue == kHotDay) weather_said_ = false;
  if (cue == kLongDrive && hours_said_) --hours_said_;
}

bool Codriver::too_soon(Cue cue, uint64_t now) const {
  return said_last_[cue] && now - said_last_[cue] < again_after(cue);
}

/* What is not to be said twice about the same thing. */
void Codriver::said(Cue cue) {
  if (cue == held_) {
    held_ = kCueCount;
    if (closing_ != kCueCount && cue >= kReportTwo && cue <= kReportTen) {
      hold(closing_, said_at_, kClosingMs);
      closing_ = kCueCount;
    }
  }
  if (cue == kTwisty) corners_.clear();
  if (cue == kTraffic) stops_.clear();
  if (cue == kWaiting) waited_ = true;
  if (cue == kLowFuel) fuel_said_ = true;
  if (cue == kRefuel) refuelled_ = false;
  if (cue == kMidnight) midnight_ = false;
  if (cue == kManyStops) hard_stops_.clear();
  if (cue == kShuffle) backs_.clear();
  if (cue == kFreezing || cue == kHotDay) weather_said_ = true;
  if (cue == kLongDrive) hours_said_ = hours();
  if (cue == kSmooth || cue == kCruise) smooth_ms_ = cruise_ms_ = 0;
}

/* Nobody looked for a while: what was seen before says nothing about now. */
void Codriver::start_anew(bool new_drive) {
  cold_revs_.clear();
  high_revs_.clear();
  engine_hot_.clear();
  oil_hot_.clear();
  low_fuel_.clear();
  reverse_.clear();
  standing_.clear();
  resting_.clear();
  fuel_step_.clear();
  lock_.clear();
  crawl_.clear();
  hop_.clear();
  hard_stops_.clear();
  backs_.clear();
  corners_.clear();
  stops_.clear();
  reversing_ = mode_known_ = mode_changing_ = false;
  smooth_ms_ = 0;
  if (!new_drive) return;
  end_drive();
  quiet_ = false;
}

void Codriver::start_drive() {
  parked_ = false;
  held_ = closing_ = kCueCount;
  memset(&trip_, 0, sizeof(trip_));
  moving_ms_ = driving_ms_ = smooth_ms_ = 0;
  hours_said_ = 0;
  fuel_said_ = weather_said_ = hop_said_ = midnight_ = false;
  hour_before_ = -1;
  hard_stops_.clear();
  corners_.clear();
  stops_.clear();
}

void Codriver::end_drive() {
  if (parked_) return;
  parked_ = true;
  quiet_ = false;
  trip_.driving_ms = driving_ms_;
  trip_.moving_ms = moving_ms_;
  trip_.score = score();
  done_ = trip_;  // a copy: the next drive can begin before this one is taken
  trip_over_ = true;
}

void Codriver::note_extremes(const Reading* r) {
  if (r[kSide].known) {
    trip_.side_min = trip_.side_known ? fmin(trip_.side_min, r[kSide].raw) : r[kSide].raw;
    trip_.side_max = trip_.side_known ? fmax(trip_.side_max, r[kSide].raw) : r[kSide].raw;
    trip_.side_known = true;
  }
  if (r[kWheel].known) {
    trip_.wheel_min = trip_.wheel_known ? fmin(trip_.wheel_min, r[kWheel].raw) : r[kWheel].raw;
    trip_.wheel_max = trip_.wheel_known ? fmax(trip_.wheel_max, r[kWheel].raw) : r[kWheel].raw;
    trip_.wheel_known = true;
  }
  if (r[kRevs].known) {
    trip_.revs_max = fmax(trip_.revs_max, r[kRevs].raw);
    trip_.revs_known = true;
  }
}

/* What shakes a passenger, against the time on the move. Speed has no part in
 * it, and firm corners a small one: some roads are made of them. */
int Codriver::score() const {
  // Without the sideways readings the corners were not counted: no score.
  if (moving_ms_ < kStageMs || !trip_.side_known) return -1;
  const double shaken = 1.5 * trip_.stops + trip_.launches + trip_.pushes + trip_.big_corners + 0.3 * trip_.corners;
  const double score = 10 - shaken * 10 / (static_cast<double>(moving_ms_) / kMinute + 5);
  return score < 2 ? 2 : static_cast<int>(score + 0.5);
}

Cue Codriver::start_cue() const {
  if (greeting_ != kCueCount) return greeting_;
  // "Pitch black", he says: at nine on a summer evening it is not.
  if (hour_ >= 22 || (hour_ >= 0 && hour_ < 4)) return kNightStart;
  return hour_ >= 4 && hour_ < 9 ? kMorningStart : kStart;
}

Cue Codriver::moment(const Reading* r, uint64_t now) {
  const uint64_t passed = last_at_ ? now - last_at_ : 0;
  last_at_ = now;
  if (passed > kGapMs) start_anew(passed >= (rested_ ? kParkedMs : kRestMs));
  // What needs no speed. Each of them looks every time.
  const bool revs = r[kRevs].known && r[kOil].known;
  const bool cold = cold_revs_.look(revs && r[kOil].raw < kColdOil && r[kRevs].raw >= kColdRevs, now, 1000);
  const bool sings = high_revs_.look(revs && r[kOil].raw >= kWarmOil && r[kRevs].raw >= kHighRevsAt, now, 400);
  const bool hot = engine_hot_.look(r[kEngine].known && r[kEngine].raw >= kEngineHotAt, now, 5000);
  const bool oil_hot = oil_hot_.look(r[kOil].known && r[kOil].raw >= kOilHotAt, now, 5000);
  const bool backwards = reverse_.look(r[kGear].known && r[kGear].raw == 2, now, 800);
  const bool reversed = backwards && !reversing_;
  reversing_ = backwards;
  if (reversed) backs_.add(now);
  const bool lock = lock_.look(r[kWheel].known && fabs(r[kWheel].raw) >= kLockAt && r[kSpeed].known && !backwards &&
                                   r[kSpeed].raw >= kLockFrom && r[kSpeed].raw <= kLockTo,
                               now, 2500);
  const bool mode = changed_mode(r[kDriveMode], now);
  const bool lever = r[kGear].known && r[kGear].raw == 3;  // in Park
  // These last: once said, they must not keep him from the rest.
  const Cue warning = hot && !too_soon(kEngineHot, now)    ? kEngineHot
                      : oil_hot && !too_soon(kOilHot, now) ? kOilHot
                      : cold && !too_soon(kOilCold, now)   ? kOilCold
                                                           : kCueCount;
  if (!r[kSpeed].known || passed > kGapMs) {
    past_count_ = 0;
    still_ = rolling_ = braking_ = brake_seen_ = pushing_ = push_seen_ = turning_ = false;
    cruise_ms_ = 0;
    if (!r[kSpeed].known && !lever) return warning;
  }
  // The speed can go with the engine: in Park the car stands all the same.
  const double speed = r[kSpeed].known ? r[kSpeed].raw : 0;
  const bool park = lever && speed <= kStill;
  if (park) has_park_ = true;
  rested_ = park;
  if (parked_ && speed >= kRolling && !backwards) {
    start_drive();
    hold(start_cue(), now, kHoldMs);
  }
  // Without a Park, standing still is all there is to tell a parked car by.
  const bool rests = park || ((!r[kGear].known || !has_park_) && speed <= kStill);
  if (!rests && passed <= kGapMs) driving_ms_ += passed;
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
  if (speed >= kRolling) waited_ = false;
  if (speed >= kMovedUp) {
    stopped_ = false;
  } else if (speed <= kStill && !stopped_ && !parked_) {
    stopped_ = true;
    stops_.add(now);
  }
  if (backwards) stops_.clear();  // parking, not traffic

  Cue pace = speed_cue(speed, now);
  Cue corner = corner_cue(r[kSide], speed, now);
  if (!parked_) {
    note_extremes(r);
    if (pace == kBrake) ++trip_.stops;
    if (pace == kLaunch) ++trip_.launches;
    if (pace == kPush) ++trip_.pushes;
    if (corner == kBigCorner) ++trip_.big_corners;
    if (corner != kCueCount) ++trip_.corners;
  }
  if (corner != kCueCount) {
    corners_.add(now);
    if (corners_.within(4, now, kTwistyMs)) corner = kTwisty;
  }
  if (pace == kBrake) {
    hard_stops_.add(now);
    // His words count to three: not for the fourth, when there was no room for him at the third.
    if (hard_stops_.within(3, now, 5 * kMinute) && !hard_stops_.within(4, now, 5 * kMinute)) pace = kManyStops;
  }
  if (cold || sings || pace != kCueCount || corner != kCueCount) smooth_ms_ = 0;
  if (corner != kCueCount) cruise_ms_ = 0;  // not a straight

  const bool rested_long = resting_.look(rests, now, park ? kParkedMs : kRestMs);
  if (park) {
    smooth_ms_ = 0;
    stops_.clear();
  }
  if (!parked_ && park && moving_ms_ >= kStageMs) {
    const bool quiet = quiet_;
    const Cue last_words = moving_ms_ >= kLongStageMs ? kLongFinish : kFinish;
    end_drive();
    if (!quiet && done_.score < 0) {
      hold(last_words, now, kHoldMs);  // there is no score to tell
    } else if (!quiet) {
      hold(static_cast<Cue>(kReportTwo + done_.score - 2), now, kHoldMs);
      closing_ = talk_ == kTalkRarely ? kCueCount : last_words;
    }
  } else {
    // A short one ends after a minute's rest; its last words can't wait so long.
    if (hop_.look(!parked_ && park && moving_ms_ >= kHopMs, now, 1500) && !hop_said_) {
      hop_said_ = true;
      if (!quiet_) hold(kShortHop, now, kHoldMs);
    }
    if (rested_long) end_drive();
  }
  // The first in this order is said.
  if (warning != kCueCount) return warning;
  if (pace != kCueCount) return pace;
  if (corner != kCueCount) return corner;
  if (sings) return kHighRevs;
  if (reversed) return backs_.within(3, now, 90000) && !too_soon(kShuffle, now) ? kShuffle : kReverse;
  if (lock && !too_soon(kFullLock, now)) return kFullLock;
  if (mode) return kMode;
  return kCueCount;
}

/* The full hours of this drive. */
unsigned Codriver::hours() const { return static_cast<unsigned>(driving_ms_ / (60 * kMinute)); }

/* On the move, out of the corners, and nothing said for minutes. */
bool Codriver::idle(const Reading* r, uint64_t now) const {
  if (!chatter_ || parked_ || turning_ || !r[kSpeed].known || r[kSpeed].raw < kDriving) return false;
  const uint64_t quiet = (talk_ == kTalkOften ? 2 : talk_ == kTalkRarely ? 7 : 4) * kMinute;
  return driving_ms_ >= quiet && (!said_ || now - said_at_ >= quiet);
}

Cue Codriver::condition(const Reading* r, uint64_t now) {
  const bool low = low_fuel_.look(r[kFuel].known && r[kFuel].raw <= kLowFuelAt, now, 10000);
  if (r[kFuel].known && r[kFuel].raw >= kRefuelled) fuel_said_ = false;
  // Looked at on the move. A step has to last: one odd value fills no tank.
  const bool gauge = r[kFuel].known && r[kSpeed].known && r[kSpeed].raw >= kRolling;
  const double step = gauge && fuel_before_ >= 0 ? r[kFuel].raw - fuel_before_ : 0;
  const bool stepped = fuel_step_.look(fabs(step) >= kSlosh, now, 10000);
  if (stepped && step >= kFilledUp && r[kFuel].raw >= kFullTank) refuelled_ = true;
  if (gauge && (stepped || fabs(step) < kSlosh)) fuel_before_ = r[kFuel].raw;
  if (!parked_ && hour_before_ == 23 && hour_ == 0) midnight_ = true;
  if (hour_ != 0) midnight_ = false;
  hour_before_ = hour_;
  const bool creeps = crawl_.look(r[kSpeed].known && r[kSpeed].raw > kStill && r[kSpeed].raw <= kCrawlTo && !reversing_, now, 75000);
  const bool park = r[kGear].known && r[kGear].raw == 3;
  // Without a gear, or a Park, nobody can tell a red light from a parked car.
  const bool stands = r[kSpeed].known && r[kSpeed].raw <= kStill && !parked_ && r[kGear].known && has_park_ && !park;
  const bool waits = standing_.look(stands, now, 75000);
  // What went by while he had to be silent is not news later, nor may it keep the ice warning back.
  if (!wanted(kRefuel)) refuelled_ = false;
  if (!wanted(kMidnight)) midnight_ = false;
  if (!wanted(kLongDrive)) hours_said_ = hours();
  if (!r[kSpeed].known || parked_ || park || driving_ms_ < kMinute) return kCueCount;
  if (low && !fuel_said_) return kLowFuel;
  if (refuelled_) return kRefuel;
  if (r[kOutside].known && !weather_said_) {
    if (r[kOutside].raw <= kFreezingAt) return kFreezing;
    if (r[kOutside].raw >= kHotAt) return kHotDay;
  }
  if (hours() > hours_said_) return kLongDrive;
  if (midnight_) return kMidnight;
  if (waits && !waited_) return kWaiting;
  // Only while it is slow: until he gets a word in, the road can be free again.
  if (r[kSpeed].raw < kDriving && stops_.within(5, now, 6 * kMinute) && !too_soon(kTraffic, now)) return kTraffic;
  if (creeps && !too_soon(kCrawl, now)) return kCrawl;
  if (cruise_ms_ >= 4 * kMinute && !too_soon(kCruise, now)) return kCruise;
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
  *trip = done_;
  return true;
}

}  // namespace crew
