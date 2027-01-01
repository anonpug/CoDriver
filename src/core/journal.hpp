// SPDX-License-Identifier: MPL-2.0
/* The journals' lines (Link::tail()), the newest first. */
#ifndef CREW_CORE_JOURNAL_HPP
#define CREW_CORE_JOURNAL_HPP

#include <limits.h>
#include <stddef.h>

namespace crew {

enum { kJournalRows = 40 };
struct JournalRow {
  char when[16], text[160];
  long long at;  // seconds since 1970: the same time of day comes every day
};
struct Journal {
  JournalRow rows[kJournalRows];
  size_t count;
};
/* `ahead`: how many minutes the car's clock is ahead of the head unit's, which
 * wrote the times and can be in another time zone; kOwnClock: not known. */
const long long kOwnClock = LLONG_MIN;
void read_journal(const char* text, Journal* journal, long long ahead = kOwnClock);
/* Where the cursor goes when newer lines came in: with its line, but it stays
 * on the newest when it was there. */
size_t follow_row(const Journal& before, size_t focus, const Journal& after);

/* How a line went, as far as the program can tell; the journal has it. */
enum Spoken {
  kNotYet,
  kAsNavigation,  // on the car's navigation voice
  kInTheMix,      // with the other apps' sound: the navigation voice was refused
  kDropped,       // the mixer let it go
  kNoMixer,       // no way to the speakers
  kNoAnswer,      // sent, and nothing came back
};
const char* spoken_text(Spoken how);

}  // namespace crew

#endif
