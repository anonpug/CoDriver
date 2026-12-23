// SPDX-License-Identifier: MPL-2.0
#ifndef CREW_APP_CAR_HPP
#define CREW_APP_CAR_HPP

#include <string.h>

#include "core/readings.hpp"
#include "nbt/app/car_data.hpp"

namespace crew {

/* The four readings, looked at once a second. */
class Car {
 public:
  Car() : granted_(false), at_(0) {
    memset(readings_, 0, sizeof(readings_));
    memset(text_, 0, sizeof(text_));
  }
  bool start() { return granted_ = data_.init(); }
  bool granted() const { return granted_; }
  /* True when it looked. */
  bool look(uint64_t now) {
    if (!granted_ || (at_ && now - at_ < 1000)) return false;
    at_ = now;
    for (int i = 0; i < kReadingCount; ++i) {
      const bool there = data_.read(kReadings[i].property, text_[i], sizeof(text_[i]), NULL);
      if (!there) text_[i][0] = 0;
      readings_[i] = take_reading(static_cast<ReadingId>(i), there ? text_[i] : NULL);
    }
    return true;
  }
  const Reading& reading(int id) const { return readings_[id]; }
  /* The car's own words, "" for none. */
  const char* text(int id) const { return text_[id]; }

 private:
  nbt::app::CarData data_;
  bool granted_;
  uint64_t at_;
  Reading readings_[kReadingCount];
  char text_[kReadingCount][201];
};

}  // namespace crew

#endif
