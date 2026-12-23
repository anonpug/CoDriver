// SPDX-License-Identifier: MPL-2.0
#include "app/screen.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace crew {

namespace {
/* The radio check has a row of its own; the other lines share one. */
bool is_row(const Shown& s, bool check) { return (s.cue == kRadioCheck) == check; }
const char* line_state(const Shown& s, bool check) {
  if (!is_row(s, check)) return "";
  return s.talking ? "Talking" : s.spoken == kNotYet ? "" : spoken_text(s.spoken);
}
uint8_t line_flags(const Shown& s, bool check) {
  if (!is_row(s, check) || s.talking || s.spoken == kNotYet) return 0;
  return s.spoken == kAsNavigation ? nbt::ui::kItemOk : nbt::ui::kItemWarn;
}
}  // namespace

void fill_main(const Shown& s, nbt::ui::ItemList<kRowCount>& rows, nbt::ui::Page& page) {
  using namespace nbt::ui;
  char value[64];
  rows.clear();
  rows.add("Talk now", kItemAction, line_state(s, true), line_flags(s, true));
  rows.add("Hear its lines", kItemAction, line_state(s, false), line_flags(s, false));
  value[0] = 0;
  if (s.seconds_left >= 0) snprintf(value, sizeof(value), "In %d s: open maps or music", s.seconds_left);
  rows.add("Talk in 30 seconds", kItemAction, value);
  for (int i = 0; i < kReadingCount; ++i) {
    const Reading& r = s.car->reading(i);
    if (s.car->granted())
      reading_text(static_cast<ReadingId>(i), r, value, sizeof(value));
    else
      snprintf(value, sizeof(value), "Not allowed");
    rows.add(kReadings[i].name, kItemEntry, value,
             r.known ? kItemOk : r.refused || !s.car->granted() ? kItemWarn : 0);
    char said[64] = "";
    if (r.known) snprintf(said, sizeof(said), "Car says %.1f", r.raw);
    if (r.refused) snprintf(said, sizeof(said), "Car says %.40s", s.car->text(i));
    rows.set_detail(static_cast<size_t>(kRowReadings + i), said);
  }
  if (s.service)
    snprintf(value, sizeof(value), "Running, %u min", s.service_minutes);
  else
    snprintf(value, sizeof(value), "%s", s.asked_service ? "Not running" : "Checking");
  rows.add("Background", kItemEntry, value, s.service ? kItemOk : s.asked_service ? kItemWarn : 0);
  rows.add("What happened", kItemEntry, "", kItemNav);

  page.title = "Crew Chief: car test";
  page.items = &rows;
  page.detail_x = 210;
  page.hint = "Use this page while parked. Hold BACK to close.";
  page.depth = 0;
}

void fill_journal(const char* text, nbt::ui::ItemList<kJournalRows>& rows, nbt::ui::Page& page) {
  rows.clear();
  const char* end = text + strlen(text);
  while (end > text && rows.count() < kJournalRows) {
    const char* stop = end[-1] == '\n' ? end - 1 : end;
    const char* begin = stop;
    while (begin > text && begin[-1] != '\n') --begin;
    end = begin;
    char* words;
    const long long seconds = strtoll(begin, &words, 10);
    if (words == begin || *words != ' ' || words >= stop) continue;  // not a line of ours
    const time_t at = static_cast<time_t>(seconds);
    struct tm local;
    char when[32] = "--:--", line[nbt::ui::kTextMax + 1];
    if (localtime_r(&at, &local))
      snprintf(when, sizeof(when), "%02d:%02d:%02d", local.tm_hour, local.tm_min, local.tm_sec);
    snprintf(line, sizeof(line), "%.*s", static_cast<int>(stop - words - 1), words + 1);
    rows.add(line, nbt::ui::kItemEntry, when, nbt::ui::kItemSmall);
  }
  page.title = "What happened";
  page.items = &rows;
  page.hint = "Newest first. BACK returns.";
  page.depth = 1;
}

}  // namespace crew
