// SPDX-License-Identifier: MPL-2.0
/* The drives before this one: what he says about them when setting off and
 * when parked. Times are the car's own clock. */
#ifndef CREW_CORE_MEMORY_HPP
#define CREW_CORE_MEMORY_HPP

#include <stddef.h>

#include "core/cue.hpp"

namespace crew {

/* The car's clock. */
struct CarTime {
  bool known;
  int year, month, day, hour, minute;
};
/* iDrive's "vehicle.time". */
CarTime take_time(const char* json);
/* Minutes since 1970 on that clock; 0: not known. */
long long minutes_of(const CarTime& time);

/* A drive in numbers. -1: the car did not say. */
struct DriveRecord {
  int minutes, corners, stops;
  int side;        // the hardest corner, 1/100 of what the car gave (m/s2)
  int revs;
  int score;       // how smooth, 2 to 10; -1: too short to say
  long long when;  // its end, minutes_of(); 0: not known
};

struct Memory {
  enum { kKept = 30 };
  DriveRecord drives[kKept];  // the newest last; the first can be the longest of all
  size_t count;
  unsigned total;  // with those no longer kept
};
void remember(const DriveRecord& drive, Memory* memory);

/* The first words of a drive that begins now, if the day or the drives before
 * give any; else kCueCount. `greeted`: when he last said a drive's first words,
 * minutes_of(), 0 for not yet: a drive too short to be kept had them too. */
Cue greeting(const Memory& memory, const CarTime& now, long long greeted = 0);
/* What there is to say about `drive` against those before it: `memory` does
 * not have it yet. Else kCueCount. */
Cue look_back(const Memory& memory, const DriveRecord& drive);

/* As text for a file, and back: false when it is not one. */
size_t write_memory(const Memory& memory, char* out, size_t size);
bool read_memory(const char* text, Memory* memory);

}  // namespace crew

#endif
