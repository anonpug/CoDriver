// SPDX-License-Identifier: MPL-2.0
#ifndef CREW_APP_CAR_HPP
#define CREW_APP_CAR_HPP

#include <string.h>
#include <time.h>

#include "core/journal.hpp"
#include "core/memory.hpp"
#include "core/readings.hpp"
#include "nbt/app/car_data.hpp"

namespace crew {

/* The readings, looked at every `period` ms; those that change slowly once a
 * second. */
class Car {
 public:
  Car()
      : granted_(false), period_(1000), at_(0), slow_at_(0), news_at_(0), time_(), hour_(-1), time_sequence_(0),
        old_time_(0), ahead_(kOwnClock), slept_(false), time_is_old_(false) {
    memset(sequence_, 0, sizeof(sequence_));
    memset(readings_, 0, sizeof(readings_));
    memset(text_, 0, sizeof(text_));
  }
  bool start() { return granted_ = data_.init(); }
  void set_period(unsigned ms) { period_ = ms; }
  bool granted() const { return granted_; }
  /* True when it looked. */
  bool look(uint64_t now) {
    if (!granted_ || (at_ && now - at_ < period_)) return false;
    at_ = now;
    // The clock's last word from before a sleep is not the time: not until it says more.
    if (news_at_ && !awake(now) && !slept_) {
      slept_ = time_is_old_ = true;
      old_time_ = time_sequence_;
    }
    // Asleep, all is looked at every time: what wakes the car is read with the rest.
    const bool all = !slow_at_ || now - slow_at_ >= 1000 || slept_;
    if (all) {
      slow_at_ = now;
      char text[201];
      bool told = data_.read("vehicle.time", text, sizeof(text), &time_sequence_);
      if (time_is_old_ && time_sequence_ != old_time_) time_is_old_ = false;
      told = told && !time_is_old_;
      time_ = take_time(told ? text : NULL);
      if (time_.known) {  // its word can be a moment old: that makes it less, never more
        const long long ahead = minutes_of(time_) - ::time(NULL) / 60;
        if (ahead_ == kOwnClock || ahead > ahead_ || ahead < ahead_ - 1) ahead_ = ahead;
      }
      double hour;  // some cars may give the hour without a date
      hour_ = told && json_number(text, "hour", &hour) && hour >= 0 && hour < 24 ? static_cast<int>(hour) : -1;
    }
    for (int i = 0; i < kReadingCount; ++i) {
      if (!all && !changes_fast(i)) continue;
      uint64_t sequence = 0;
      const bool there = data_.read(kReadings[i].property, text_[i], sizeof(text_[i]), &sequence);
      if (sequence != sequence_[i]) news_at_ = now;
      sequence_[i] = sequence;
      if (!there) text_[i][0] = 0;
      readings_[i] = take_reading(static_cast<ReadingId>(i), there ? text_[i] : NULL);
    }
    if (awake(now)) slept_ = false;
    return true;
  }
  /* Whether any value is new. A running engine always has news; without any
   * for this long the car sleeps, and its last values are only old. */
  bool awake(uint64_t now) const { return news_at_ && now - news_at_ <= 30000; }
  /* The hour on the car's clock, -1 when it gives none. The head unit's own
   * clock may be in another time zone. */
  int hour() const { return hour_; }
  const CarTime& time() const { return time_; }
  /* The minutes that it is ahead of the head unit's, for read_journal(). */
  long long ahead() const { return ahead_; }
  const Reading& reading(int id) const { return readings_[id]; }
  const Reading* readings() const { return readings_; }
  /* The car's own words, "" for none. */
  const char* text(int id) const { return text_[id]; }

 private:
  static bool changes_fast(int id) { return id >= kSpeed && id <= kWheel; }
  nbt::app::CarData data_;
  bool granted_;
  unsigned period_;
  uint64_t at_, slow_at_, news_at_;
  uint64_t sequence_[kReadingCount];
  CarTime time_;
  int hour_;
  uint64_t time_sequence_, old_time_;
  long long ahead_;
  bool slept_, time_is_old_;
  Reading readings_[kReadingCount];
  char text_[kReadingCount][201];
};

}  // namespace crew

#endif
