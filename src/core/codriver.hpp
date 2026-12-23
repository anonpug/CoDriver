// SPDX-License-Identifier: MPL-2.0
/* What there is to say about the driving. Fed several times a second with the
 * car's values; it answers with a cue when something has just happened.
 *
 * Launches and braking come from the speed (whole km/h), which says the same
 * in every car. Corners come from the side acceleration, taken as m/s2 as
 * other projects do; which sign is left is not known yet, so nothing is said
 * about left and right. */
#ifndef CREW_CORE_CODRIVER_HPP
#define CREW_CORE_CODRIVER_HPP

#include <stddef.h>
#include <stdint.h>

#include "core/cue.hpp"
#include "core/readings.hpp"

namespace crew {

/* The setting "talk". */
enum Talk { kTalkOff, kTalkRarely, kTalkNormal, kTalkOften };
Talk talk_from(const char* setting);

class Codriver {
 public:
  Codriver();
  void set_talk(Talk talk) { talk_ = talk; }
  /* `readings`: kReadingCount of them. kCueCount: nothing to say. */
  Cue sample(const Reading* readings, uint64_t now);

  /* The most seen since the last stop in Park, as the car gave it: tells the
   * units and signs after the first drive. */
  struct Trip {
    double side_min, side_max, wheel_min, wheel_max, revs_max;
  };
  /* True once after each drive. */
  bool take_trip(Trip* trip);

 private:
  Cue happened(const Reading* readings, uint64_t now);
  Cue speed_cue(double speed, uint64_t now);
  Cue corner_cue(const Reading& side, double speed, uint64_t now);
  bool revs_on_cold_oil(const Reading& revs, const Reading& oil, uint64_t now);

  struct Sample {
    uint64_t at;
    double speed;
  };
  static const size_t kSamples = 16;
  Talk talk_;
  Sample past_[kSamples];
  size_t past_count_;
  uint64_t last_at_, said_at_;
  bool parked_, said_;
  // A launch: standing since, then rolling since.
  uint64_t still_since_, rolling_since_;
  bool still_, rolling_;
  bool braking_, brake_seen_;
  bool turning_;
  double turn_peak_;
  uint64_t turn_since_;
  bool revving_;
  uint64_t revs_since_, cold_said_at_;
  uint64_t moving_ms_, smooth_ms_;
  Trip trip_;
  bool trip_any_, trip_over_;
};

}  // namespace crew

#endif
