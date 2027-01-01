// SPDX-License-Identifier: MPL-2.0
#include "core/memory.hpp"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/readings.hpp"

namespace crew {

namespace {
const long long kDay = 24 * 60;            // minutes
const long long kQuickStop = 20, kDaysAway = 5 * kDay;
const int kManyDrives = 3;                 // the third drive of a day
const size_t kCompared = 5, kEnough = 3;   // drives with a score
const int kRecordFrom = 30;                // minutes: shorter is no record

/* Days since 1970 in the Gregorian calendar. */
long long days_of(int y, int m, int d) {
  if (m <= 2) --y;
  const int era = y / 400, of_era = y - era * 400;
  const int of_year = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097LL + of_era * 365 + of_era / 4 - of_era / 100 + of_year - 719468;
}

Cue holiday(const CarTime& t) {
  if (t.month == 12 && (t.day == 24 || t.day == 25)) return kChristmas;
  if (t.month == 1 && t.day == 1) return kNewYear;
  if (t.month == 2 && t.day == 14) return kValentines;
  if (t.month == 4 && t.day == 1) return kAprilFools;
  if (t.month == 10 && t.day == 31) return kHalloween;
  if (t.month == 7 && t.day == 4) return kIndependence;
  // The fourth Thursday; 1970 began on one.
  if (t.month == 11 && t.day >= 22 && t.day <= 28 && days_of(t.year, t.month, t.day) % 7 == 0) return kThanksgiving;
  return kCueCount;
}

/* The first drive of a Monday morning, and of a Friday from three o'clock on. */
Cue weekday(const CarTime& t, long long last) {
  const long long today = minutes_of(t) / kDay, day = today % 7;  // 0: a Thursday
  if (day == 4 && t.hour >= 5 && t.hour < 12 && last < today * kDay) return kMonday;
  if (day == 1 && t.hour >= 15 && last < today * kDay + 15 * 60) return kFriday;
  return kCueCount;
}

int longest_of(const Memory& m) {
  int longest = 0;
  for (size_t i = 0; i < m.count; ++i)
    if (m.drives[i].minutes > longest) longest = m.drives[i].minutes;
  return longest;
}

double stops_an_hour(const DriveRecord& d) { return d.stops * 60.0 / (d.minutes > 0 ? d.minutes : 1); }
}  // namespace

CarTime take_time(const char* json) {
  CarTime t = {false, 0, 0, 0, 0, 0};
  double v[5];
  const char* const keys[] = {"year", "month", "date", "hour", "minute"};
  const int low[] = {2000, 1, 1, 0, 0}, high[] = {2099, 12, 31, 23, 59};
  for (int i = 0; i < 5; ++i)
    if (!json || !json_number(json, keys[i], &v[i]) || !(v[i] >= low[i] && v[i] <= high[i])) return t;
  t.known = true;
  t.year = static_cast<int>(v[0]);
  t.month = static_cast<int>(v[1]);
  t.day = static_cast<int>(v[2]);
  t.hour = static_cast<int>(v[3]);
  t.minute = static_cast<int>(v[4]);
  return t;
}

long long minutes_of(const CarTime& t) {
  return t.known ? days_of(t.year, t.month, t.day) * kDay + t.hour * 60 + t.minute : 0;
}

void remember(const DriveRecord& drive, Memory* m) {
  if (m->count == Memory::kKept) {  // the oldest goes, but the longest stays: a record is one against all drives
    const size_t gone = m->drives[0].minutes >= longest_of(*m) ? 1 : 0;
    memmove(m->drives + gone, m->drives + gone + 1, (--m->count - gone) * sizeof(m->drives[0]));
  }
  m->drives[m->count++] = drive;
  ++m->total;
}

Cue greeting(const Memory& m, const CarTime& now, long long greeted) {
  if (!now.known) return kCueCount;
  const long long at = minutes_of(now), today = at / kDay;
  int before = 0;  // drives today
  for (size_t i = 0; i < m.count; ++i) before += m.drives[i].when > 0 && m.drives[i].when / kDay == today;
  if (!before && greeted / kDay != today && holiday(now) != kCueCount) return holiday(now);
  long long last = m.count ? m.drives[m.count - 1].when : 0;
  if (greeted > last) last = greeted;
  if (last <= 0) return weekday(now, 0);
  if (at < last) return kCueCount;  // the clock was set back
  if (at - last <= kQuickStop) return kBackSoon;
  if (at - last >= kDaysAway) return kLongTime;
  return before + 1 >= kManyDrives ? kBusyDay : weekday(now, last);
}

Cue look_back(const Memory& m, const DriveRecord& d) {
  if (m.total + 1 == 10) return kTenthDrive;
  if (m.total + 1 == 50) return kFiftiethDrive;
  if (m.total + 1 == 100) return kHundredthDrive;
  if (m.count >= kCompared && d.minutes >= kRecordFrom && d.minutes > longest_of(m)) return kLongestYet;
  double score = 0, stops = 0;
  int last = -1;  // his words are "than last time" too
  size_t n = 0;
  for (size_t i = m.count; i-- && n < kCompared;) {
    if (m.drives[i].score < 0) continue;
    if (last < 0) last = m.drives[i].score;
    score += m.drives[i].score;
    stops += stops_an_hour(m.drives[i]);
    ++n;
  }
  if (d.score < 0 || n < kEnough) return kCueCount;
  score /= static_cast<double>(n);
  stops /= static_cast<double>(n);
  if (d.score >= score + 2 && d.score > last) return kSmoother;
  if (d.score <= score - 2) return kRougher;
  const double now = stops_an_hour(d);
  if (stops >= 5 && now <= stops / 2) return kSofterBrakes;
  if (d.stops >= 3 && now >= stops * 2) return kHarderBrakes;
  return kCueCount;
}

size_t write_memory(const Memory& m, char* out, size_t size) {
  size_t used = static_cast<size_t>(snprintf(out, size, "drives1 %u %u\n", m.total, static_cast<unsigned>(m.count)));
  for (size_t i = 0; i < m.count && used < size; ++i) {
    const DriveRecord& d = m.drives[i];
    used += static_cast<size_t>(snprintf(out + used, size - used, "%d %d %d %d %d %d %lld end\n", d.minutes, d.corners, d.stops, d.side,
                                         d.revs, d.score, d.when));
  }
  return used < size ? used : 0;
}

bool read_memory(const char* text, Memory* memory) {
  Memory m;
  memset(&m, 0, sizeof(m));
  unsigned count;
  if (sscanf(text, "drives1 %u %u", &m.total, &count) != 2 || count > Memory::kKept || m.total < count) return false;
  for (; m.count < count; ++m.count) {
    text = strchr(text, '\n');
    if (!text) return false;
    DriveRecord& d = m.drives[m.count];
    int used = 0;
    if (sscanf(++text, "%d %d %d %d %d %d %lld end%n", &d.minutes, &d.corners, &d.stops, &d.side, &d.revs, &d.score, &d.when, &used) != 7 ||
        !used || text[used] != '\n' || d.minutes < 0 || d.stops < 0 || d.score < -1 || d.score > 10)
      return false;
  }
  // Nothing may follow the last line.
  text = strchr(text, '\n');
  if (!text || text[1]) return false;
  *memory = m;
  return true;
}

}  // namespace crew
