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
const uint64_t kTurnMs = 800;
const double kColdOil = 65, kColdRevs = 3500;
const uint64_t kRevsMs = 1000, kColdAgainMs = 120000;
const uint64_t kSmoothMs = 5 * 60000, kStageMs = 3 * 60000;
const uint64_t kGapMs = 2000;  // no look at the car for this long: start anew
}  // namespace

Talk talk_from(const char* setting) {
  return !strcmp(setting, "off")      ? kTalkOff
         : !strcmp(setting, "rarely") ? kTalkRarely
         : !strcmp(setting, "often")  ? kTalkOften
                                      : kTalkNormal;
}

Codriver::Codriver()
    : talk_(kTalkNormal), past_count_(0), last_at_(0), said_at_(0), parked_(true), said_(false),
      still_since_(0), rolling_since_(0), still_(false), rolling_(false), braking_(false),
      brake_seen_(false), turning_(false), turn_peak_(0), turn_since_(0), revving_(false),
      revs_since_(0), cold_said_at_(0), moving_ms_(0), smooth_ms_(0), trip_any_(false),
      trip_over_(false) {
  memset(past_, 0, sizeof(past_));
  memset(&trip_, 0, sizeof(trip_));
}

Cue Codriver::sample(const Reading* readings, uint64_t now) {
  const Cue cue = happened(readings, now);
  if (cue == kCueCount || talk_ == kTalkOff) return kCueCount;
  // One remark at a time. What was held back is not said later: it would be
  // about a corner long gone.
  const uint64_t gap = talk_ == kTalkOften ? 8000 : talk_ == kTalkNormal ? 25000 : 90000;
  const bool always = cue == kOilCold || cue == kStart || cue == kFinish;
  if (said_ && now - said_at_ < (always ? 5000 : gap)) return kCueCount;
  said_ = true;
  said_at_ = now;
  return cue;
}

Cue Codriver::happened(const Reading* r, uint64_t now) {
  const uint64_t passed = last_at_ ? now - last_at_ : 0;
  last_at_ = now;
  if (!r[kSpeed].known || passed > kGapMs) {
    past_count_ = 0;
    still_ = rolling_ = braking_ = brake_seen_ = turning_ = revving_ = false;
    if (!r[kSpeed].known) return kCueCount;
  }
  const double speed = r[kSpeed].raw;
  if (speed >= kDriving && passed <= kGapMs) {
    moving_ms_ += passed;
    smooth_ms_ += passed;
  }
  if (speed >= kRolling) {
    if (!trip_any_) memset(&trip_, 0, sizeof(trip_));
    trip_any_ = true;
    if (r[kSide].known) {
      trip_.side_min = fmin(trip_.side_min, r[kSide].raw);
      trip_.side_max = fmax(trip_.side_max, r[kSide].raw);
    }
    if (r[kWheel].known) {
      trip_.wheel_min = fmin(trip_.wheel_min, r[kWheel].raw);
      trip_.wheel_max = fmax(trip_.wheel_max, r[kWheel].raw);
    }
    if (r[kRevs].known) trip_.revs_max = fmax(trip_.revs_max, r[kRevs].raw);
  }

  // Every one of them looks each time; the first in this order is said.
  const bool cold = revs_on_cold_oil(r[kRevs], r[kOil], now);
  const Cue pace = speed_cue(speed, now);
  const Cue corner = corner_cue(r[kSide], speed, now);
  if (cold || pace != kCueCount || corner != kCueCount) smooth_ms_ = 0;

  if (r[kGear].known && r[kGear].raw == 3 && speed < kStill) {  // Park
    if (trip_any_) trip_over_ = true;
    trip_any_ = false;
    smooth_ms_ = 0;
    if (moving_ms_ >= kStageMs) {
      moving_ms_ = 0;
      parked_ = true;
      return kFinish;
    }
  }
  if (parked_ && speed >= kRolling) {
    parked_ = false;
    return kStart;
  }
  if (cold) return kOilCold;
  if (pace != kCueCount) return pace;
  if (corner != kCueCount) return corner;
  if (smooth_ms_ >= kSmoothMs) {
    smooth_ms_ = 0;
    return kSmooth;
  }
  return kCueCount;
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

bool Codriver::revs_on_cold_oil(const Reading& revs, const Reading& oil, uint64_t now) {
  if (!revs.known || !oil.known || oil.raw >= kColdOil || revs.raw < kColdRevs) {
    revving_ = false;
    return false;
  }
  if (!revving_) revs_since_ = now;
  revving_ = true;
  if (now - revs_since_ < kRevsMs || (cold_said_at_ && now - cold_said_at_ < kColdAgainMs)) return false;
  cold_said_at_ = now;
  return true;
}

bool Codriver::take_trip(Trip* trip) {
  if (!trip_over_) return false;
  trip_over_ = false;
  *trip = trip_;
  return true;
}

}  // namespace crew
