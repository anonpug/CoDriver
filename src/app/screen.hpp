// SPDX-License-Identifier: MPL-2.0
/* What is on each page: from the state of things to a View (app/view.hpp). */
#ifndef CREW_APP_SCREEN_HPP
#define CREW_APP_SCREEN_HPP

#include <stdint.h>

#include "app/car.hpp"
#include "app/speaker.hpp"
#include "app/view.hpp"
#include "core/codriver.hpp"
#include "core/journal.hpp"
#include "core/memory.hpp"

namespace crew {

enum HomeButton { kHomeQuiet, kHomeHear, kHomeDrive, kHomeTest, kHomeButtons };
enum TestButton { kTestCheck, kTestLater, kTestJournal, kTestBack, kTestButtons };
enum WelcomeButton { kWelcomeDone, kWelcomeAgain, kWelcomeButtons };
enum { kDriveButtons = 1 };  // back

/* The last line heard from either process, while the screen was there. */
struct Said {
  VoiceLine line;  // no words: nothing yet
  uint64_t at;     // when it began
  bool now;        // it is still being said
  Spoken how;      // of this screen's own lines; kNotYet: the background's
  uint8_t wave[kWaveBars];
};

struct Shown {
  const Car* car;
  uint64_t now;
  Said said;
  Units units;                  // the owner's setting
  Talk talk;                    // the owner's setting
  Cue checked;                  // the last line this screen said
  Spoken spoken;                // and how it went
  bool talking;                 // it is saying it
  int seconds_left;             // until the background talks; -1: not asked
  bool asked_service, service;  // the background: asked, and there
  unsigned service_minutes;
  bool quiet;                // until Park
  Cue waiting;               // asked for here while the background talks; kCueCount: none
  bool awake;                // the car's values change
  const DriveRecord* drive;  // NULL: none yet
};

/* Each fills all of `view`; `focus` is the slot the cursor is on. */
void view_home(const Shown& shown, size_t focus, View* view);
/* The first time the app is opened. */
void view_welcome(const Shown& shown, size_t focus, View* view);
void view_test(const Shown& shown, size_t focus, View* view);
/* The last of `memory`'s, which has one. */
void view_drive(const Memory& memory, View* view);

void view_journal(const Journal& journal, size_t focus, View* view);

}  // namespace crew

#endif
