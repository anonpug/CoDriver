// SPDX-License-Identifier: MPL-2.0
#include "core/readings.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace crew {

const ReadingInfo kReadings[kReadingCount] = {
    {"Oil", "engine.temperature", "oil"},
    {"Engine", "engine.temperature", "engine"},
    {"Outside", "sensors.temperatureExterior", "temperatureExterior"},
    {"Fuel", "sensors.fuel", "tanklevel"},
    {"Speed", "driving.speedActual", "speedActual"},
    {"Revs", "engine.RPMSpeed", "RPMSpeed"},
    {"Gear", "driving.gear", "gear"},
    {"Side pull", "driving.acceleration", "lateral"},
    {"Wheel", "driving.steeringWheel", "angle"},
    {"Drive mode", "driving.mode", "mode"},
    {"Stability", "driving.DSCActive", "DSCActive"},
};

bool json_number(const char* json, const char* key, double* out) {
  char quoted[48];
  const int n = snprintf(quoted, sizeof(quoted), "\"%s\":", key);
  if (n <= 0 || static_cast<size_t>(n) >= sizeof(quoted)) return false;
  // A group can have its key's name ({"temperature":{...}}): try each place.
  for (const char* at = strstr(json, quoted); at; at = strstr(at + 1, quoted)) {
    const char* p = at + n;
    while (*p == ' ') ++p;
    if (*p != '-' && (*p < '0' || *p > '9')) continue;
    char* end;
    const double v = strtod(p, &end);
    while (*end == ' ') ++end;
    if (end == p || (*end != ',' && *end != '}')) continue;
    *out = v;
    return true;
  }
  return false;
}

Reading take_reading(ReadingId id, const char* json) {
  Reading r = {false, false, 0};
  if (!json) return r;
  // 255, 65535 and the like are how a bus says "no value".
  static const double kLow[] = {-50, -50, -50, 0, 0, 0, 1, -20, -1000, 0, 0};
  static const double kHigh[] = {200, 200, 70, 200, 350, 9000, 14, 20, 1000, 50, 50};
  r.known = json_number(json, kReadings[id].key, &r.raw) && r.raw >= kLow[id] && r.raw <= kHigh[id];
  r.refused = !r.known;
  return r;
}

Units units_from(const char* setting) { return !strcmp(setting, "metric") ? kMetric : kImperial; }

void reading_text(ReadingId id, const Reading& r, Units units, char* out, size_t size) {
  const bool metric = units == kMetric;
  if (!r.known) {
    snprintf(out, size, "%s", r.refused ? "Not usable" : "Waiting");
  } else if (id == kFuel) {
    snprintf(out, size, metric ? "%.0f L" : "%.1f gal", metric ? r.raw : r.raw / 3.785411784);
  } else if (id == kSpeed) {
    snprintf(out, size, metric ? "%.0f km/h" : "%.0f mph", metric ? r.raw : r.raw / 1.609344);
  } else if (id == kRevs) {
    snprintf(out, size, "%.0f rpm", r.raw);
  } else if (id == kGear) {  // as other projects found: neutral, reverse, park, then drive
    snprintf(out, size, "%s", r.raw == 1 ? "N" : r.raw == 2 ? "R" : r.raw == 3 ? "P" : "D");
  } else if (id == kSide) {
    snprintf(out, size, "%.2f g", r.raw / 9.80665);
  } else if (id == kDriveMode || id == kStability) {  // what the numbers mean is not known
    snprintf(out, size, "%.0f", r.raw);
  } else if (id == kWheel) {
    snprintf(out, size, "%.0f\xC2\xB0", r.raw);
  } else {
    snprintf(out, size, "%.0f \xC2\xB0%c", metric ? r.raw : r.raw * 9 / 5 + 32, metric ? 'C' : 'F');
  }
}

bool OilWarm::sample(const Reading& oil, unsigned long long now) {
  if (!oil.known) {
    cold_ = false;  // a gap: count the cold time anew
    return false;
  }
  if (seen_at_ && now - seen_at_ > kUnseenMs) cold_ = armed_ = false;
  seen_at_ = now;
  if (oil.raw < 65) {
    if (!cold_) cold_since_ = now;
    cold_ = true;
    if (now - cold_since_ >= kColdMs) armed_ = true;
    return false;
  }
  cold_ = false;
  if (!armed_ || oil.raw < 82) return false;
  armed_ = false;
  return true;
}

}  // namespace crew
