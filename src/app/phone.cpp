// SPDX-License-Identifier: MPL-2.0
#include "app/phone.hpp"

#include <stdio.h>
#include <string.h>

namespace crew {

namespace {
const uint64_t kAgainMs = 5000;
const unsigned kLines = 10;   // of what he said
const size_t kTrend = 8;      // drives
}  // namespace

void Phone::update(const Memory& memory, const Link& link, const char* state, long long ahead, uint64_t now) {
  if (ahead != ahead_) {
    ahead_ = ahead;
    due_ = true;
  }
  if (!due_ || !page_.available() || (tried_at_ && now - tried_at_ < kAgainMs)) return;
  tried_at_ = now;
  page_.begin();
  page_.title("CoDriver");
  page_.text(state);
  last_drive(memory);
  said(link);
  due_ = !page_.publish();
}

void Phone::last_drive(const Memory& m) {
  page_.title("Last drive");
  if (!m.count) {
    page_.text("None yet");
    return;
  }
  const DriveRecord& d = m.drives[m.count - 1];
  char line[121];
  if (d.score >= 0) {
    snprintf(line, sizeof(line), "Smoothness: %d out of 10", d.score);
    page_.progress(line, static_cast<unsigned>(d.score) * 10);
  }
  snprintf(line, sizeof(line), "%d min, %d big %s", d.minutes, d.stops, d.stops == 1 ? "stop" : "stops");
  page_.text(line);
  if (d.corners >= 0 && d.side >= 0) {
    snprintf(line, sizeof(line), "%d firm %s, the hardest %.2f g", d.corners, d.corners == 1 ? "corner" : "corners", d.side / 980.665);
    page_.text(line);
  }
  if (d.revs >= 0) {
    snprintf(line, sizeof(line), "Top revs: %d rpm", d.revs);
    page_.text(line);
  }
  int used = snprintf(line, sizeof(line), "Smoothness before that:");
  size_t shown = 0;
  for (size_t i = m.count - 1; i-- && shown < kTrend;)
    if (m.drives[i].score >= 0) used += snprintf(line + used, sizeof(line) - used, "%s %d", shown++ ? "," : "", m.drives[i].score);
  if (shown) page_.text(line);
}

void Phone::said(const Link& link) {
  char text[8192];
  (void)link.tail(text, sizeof(text));
  read_journal(text, &journal_, ahead_);
  page_.title("What he said");
  unsigned shown = 0;
  for (size_t i = 0; i < journal_.count && shown < kLines; ++i) {
    const JournalRow& row = journal_.rows[i];
    const char* const words = strstr(row.text, ": \"");
    if (!words || (!strstr(row.text, spoken_text(kAsNavigation)) && !strstr(row.text, spoken_text(kInTheMix)))) continue;
    char line[121];
    snprintf(line, sizeof(line), "%s  %s", row.when, words + 2);
    if (page_.text(line)) ++shown;
  }
  if (!shown) page_.text("Nothing yet");
}

}  // namespace crew
