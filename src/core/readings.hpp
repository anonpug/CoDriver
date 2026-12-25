// SPDX-License-Identifier: MPL-2.0
/* The values the test looks at, from iDrive's car data. NBT Manager lists them
 * without units; degrees Celsius, litres, km/h and m/s2 are what other projects
 * take them for. The test shows the car's own number too, so it can be compared. */
#ifndef CREW_CORE_READINGS_HPP
#define CREW_CORE_READINGS_HPP

#include <stddef.h>

namespace crew {

enum ReadingId { kOil, kEngine, kOutside, kFuel, kSpeed, kRevs, kGear, kSide, kWheel, kDriveMode, kStability, kReadingCount };
struct ReadingInfo {
  const char* name;      // on the screen
  const char* property;  // iDrive's
  const char* key;
};
extern const ReadingInfo kReadings[kReadingCount];

struct Reading {
  bool known;    // the car gave a number that can be true
  bool refused;  // it gave something else
  double raw;
};

/* `"key":<number>` anywhere in `json`. */
bool json_number(const char* json, const char* key, double* out);
/* `json`: the car's text, NULL for none. */
Reading take_reading(ReadingId id, const char* json);
/* The setting "units". */
enum Units { kImperial, kMetric };
Units units_from(const char* setting);

/* "184 F", "3.1 gal", or "84 C", "12 L"; "Waiting" or "Not usable" without a
 * number. */
void reading_text(ReadingId id, const Reading& reading, Units units, char* out, size_t size);

/* The oil was cold for a while in this run, and has now reached 82 C (180 F).
 * Said once, and again only after it was cold. Not after a time without
 * values: nobody saw it warm up then. */
class OilWarm {
 public:
  static const unsigned kColdMs = 10000, kUnseenMs = 10000, kWarm = 82;
  OilWarm() : seen_at_(0), cold_since_(0), cold_(false), armed_(false) {}
  bool sample(const Reading& oil, unsigned long long now);
  static bool warm(const Reading& oil) { return oil.known && oil.raw >= kWarm; }

 private:
  unsigned long long seen_at_, cold_since_;
  bool cold_, armed_;
};

}  // namespace crew

#endif
