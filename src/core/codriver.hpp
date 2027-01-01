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
enum Talk { kTalkOff, kTalkWarnings, kTalkRarely, kTalkNormal, kTalkOften };
Talk talk_from(const char* setting);

class Codriver {
 public:
  Codriver();
  void set_talk(Talk talk) { talk_ = talk; }
  /* Whether he says something when nothing has been worth a word for minutes. */
  void set_chatter(bool on) { chatter_ = on; }
  /* The hour of the day for the first words of a drive, -1: not known; and
   * the words that the day or earlier drives give, kCueCount: none. */
  void set_start(int hour, Cue greeting) {
    hour_ = hour;
    greeting_ = greeting;
  }
  /* `readings`: kReadingCount of them. `busy`: something is being said. A cue
   * counts as said once it is returned; kCueCount: nothing to say. */
  Cue sample(const Reading* readings, uint64_t now, bool busy);
  /* Until the drive's end only a hot engine and hot oil are worth a word. */
  void set_quiet(bool quiet) { quiet_ = quiet; }
  bool quiet() const { return quiet_; }
  /* Whether the owner wants to hear `cue` at all. */
  bool wanted(Cue cue) const;
  /* For what others say: whether there is room for it, and that it was said. */
  bool has_room(uint64_t now) const { return now >= mute_until_ && (!said_ || now - said_at_ >= kShortGapMs); }
  void spoke(uint64_t now) {
    said_ = true;
    said_at_ = now;
  }

  /* `cue` did not reach the speakers: it does not count as said, and nothing
   * is tried for a minute; for ten seconds when it was `cut_short`. */
  void failed(Cue cue, uint64_t now, bool cut_short = false);

  /* One drive: from setting off until Park (after a short drive: a minute in
   * Park). The extremes are as the car gave them: they tell the units and
   * signs after the first drive. */
  struct Trip {
    bool side_known, wheel_known, revs_known;
    double side_min, side_max, wheel_min, wheel_max, revs_max;
    unsigned corners, stops;  // the firm ones
    unsigned launches, pushes, big_corners;
    int score;  // how smooth, 2 to 10; -1: too short a drive to say
    uint64_t driving_ms, moving_ms;
  };
  /* True once after each drive. */
  bool take_trip(Trip* trip);
  /* After take_trip(): said after the stage report instead of the usual last
   * words. */
  void set_closing(Cue cue) {
    if (cue == kCueCount) return;
    if (closing_ != kCueCount) closing_ = cue;
    if (held_ == kFinish || held_ == kLongFinish) held_ = cue;  // the report is being said
  }
  /* The drive is over, also when the program ends. */
  void end_drive();

 private:
  static const uint64_t kShortGapMs = 5000;
  /* What has just happened, and, when nothing has, what has been so for a
   * while. */
  Cue moment(const Reading* readings, uint64_t now);
  Cue condition(const Reading* readings, uint64_t now);
  bool idle(const Reading* readings, uint64_t now) const;
  void start_anew(bool new_drive);
  void start_drive();
  void note_extremes(const Reading* readings);
  void hold(Cue cue, uint64_t now, uint64_t ms);
  int score() const;
  unsigned hours() const;
  void said(Cue cue);
  bool too_soon(Cue cue, uint64_t now) const;
  Cue start_cue() const;
  bool changed_mode(const Reading& mode, uint64_t now);
  Cue speed_cue(double speed, uint64_t now);
  Cue corner_cue(const Reading& side, double speed, uint64_t now);

  struct Sample {
    uint64_t at;
    double speed;
  };
  static const size_t kSamples = 24;
  /* True once something has been so for `ms`. */
  class Lasting {
   public:
    Lasting() : since_(0), on_(false) {}
    void clear() { on_ = false; }
    bool look(bool so, uint64_t now, uint64_t ms) {
      if (so && !on_) since_ = now;
      on_ = so;
      return on_ && now - since_ >= ms;
    }

   private:
    uint64_t since_;
    bool on_;
  };
  /* The times of the last few of something. */
  class Recent {
   public:
    static const unsigned kMost = 5;
    Recent() : count_(0) {
      for (unsigned i = 0; i < kMost; ++i) at_[i] = 0;
    }
    void add(uint64_t now) {
      for (unsigned i = kMost - 1; i; --i) at_[i] = at_[i - 1];
      at_[0] = now;
      if (count_ < kMost) ++count_;
    }
    bool within(unsigned n, uint64_t now, uint64_t ms) const { return count_ >= n && now - at_[n - 1] <= ms; }
    void clear() { count_ = 0; }

   private:
    uint64_t at_[kMost];
    unsigned count_;
  };

  Talk talk_;
  bool chatter_;
  int hour_;
  Cue greeting_;
  uint64_t said_last_[kCueCount];  // 0: not yet
  Sample past_[kSamples];
  size_t past_count_;
  uint64_t last_at_, said_at_;
  bool parked_, said_, quiet_;
  uint64_t mute_until_;
  Cue held_;  // a drive's first or last words, waiting for quiet
  Cue closing_;  // to be held once the stage report is said
  uint64_t held_until_;
  // A launch: standing since, then rolling since.
  uint64_t still_since_, rolling_since_;
  bool still_, rolling_;
  bool braking_, brake_seen_;
  bool turning_;
  double turn_peak_;
  uint64_t turn_since_;
  bool pushing_, push_seen_;
  Lasting lock_, crawl_, hop_, fuel_step_;
  Lasting cold_revs_, high_revs_, engine_hot_, oil_hot_, low_fuel_, reverse_, standing_, resting_;
  Recent corners_, stops_, hard_stops_, backs_;
  bool reversing_, stopped_, waited_;
  bool rested_;
  bool has_park_;  // Park was seen: not every gearbox has it
  double mode_, new_mode_;
  bool mode_known_, mode_changing_;
  uint64_t mode_since_, mode_first_;
  double cruise_speed_;
  uint64_t cruise_ms_;
  uint64_t moving_ms_, smooth_ms_;
  // This drive.
  uint64_t driving_ms_;  // out of Park, moving or not
  unsigned hours_said_;
  bool fuel_said_, weather_said_, hop_said_;
  double fuel_before_;  // on the move; -1: not known
  bool refuelled_;
  int hour_before_;
  bool midnight_;  // passed on this drive, and not said yet
  Trip trip_, done_;  // under way, and the last one finished
  bool trip_over_;
};

}  // namespace crew

#endif
