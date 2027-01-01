// SPDX-License-Identifier: MPL-2.0
#include "core/journal.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace crew {

void read_journal(const char* text, Journal* j, long long ahead) {
  j->count = 0;
  const char* end = text + strlen(text);
  while (end > text && j->count < kJournalRows) {
    const char* stop = end[-1] == '\n' ? end - 1 : end;
    const char* begin = stop;
    while (begin > text && begin[-1] != '\n') --begin;
    end = begin;
    char* words;
    const long long seconds = strtoll(begin, &words, 10);
    if (words == begin || *words != ' ' || words >= stop) continue;  // not a line of ours
    const bool own = ahead == kOwnClock;
    const time_t at = static_cast<time_t>(own ? seconds : seconds + ahead * 60);
    JournalRow& row = j->rows[j->count++];
    memset(&row, 0, sizeof(row));
    row.at = seconds;
    struct tm local;
    snprintf(row.when, sizeof(row.when), "--:--");
    static const char kMonths[12][4] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    if (own ? localtime_r(&at, &local) : gmtime_r(&at, &local))
      snprintf(row.when, sizeof(row.when), "%s %d %02d:%02d", kMonths[local.tm_mon % 12], local.tm_mday % 100, local.tm_hour % 100, local.tm_min % 100);
    snprintf(row.text, sizeof(row.text), "%.*s", static_cast<int>(stop - words - 1), words + 1);
  }
}

size_t follow_row(const Journal& before, size_t focus, const Journal& after) {
  if (!focus || focus >= before.count) return focus;
  const JournalRow& row = before.rows[focus];
  for (size_t i = 0; i < after.count; ++i)
    if (after.rows[i].at == row.at && !strcmp(after.rows[i].text, row.text)) return i;
  return focus;
}

const char* spoken_text(Spoken how) {
  switch (how) {
    case kNotYet: return "Not yet";
    case kAsNavigation: return "Navigation voice";
    case kInTheMix: return "Mixed with music";
    case kDropped: return "Dropped";
    case kNoMixer: return "No sound path";
    case kNoAnswer: return "No answer";
  }
  return "";
}

}  // namespace crew
