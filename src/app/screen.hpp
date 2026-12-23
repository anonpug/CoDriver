// SPDX-License-Identifier: MPL-2.0
/* The test's two pages in NBT Manager's look. */
#ifndef CREW_APP_SCREEN_HPP
#define CREW_APP_SCREEN_HPP

#include <stdint.h>

#include "app/car.hpp"
#include "app/speaker.hpp"
#include "nbt/ui/page.hpp"

namespace crew {

enum Row {
  kRowTalk,
  kRowOilLine,
  kRowLater,
  kRowReadings,
  kRowBackground = kRowReadings + kReadingCount,
  kRowJournal,
  kRowCount
};

struct Shown {
  const Car* car;
  bool talking;
  Clip clip;                   // the last line said here
  Spoken spoken;               // and how it went
  int seconds_left;            // until the background talks; -1: not asked
  bool asked_service, service; // the background: asked, and there
  unsigned service_minutes;
};

/* Fills `page` and its rows; the focus stays. */
void fill_main(const Shown& shown, nbt::ui::ItemList<kRowCount>& rows, nbt::ui::Page& page);

enum { kJournalRows = 40 };
/* The newest first. `text`: Link::tail()'s. */
void fill_journal(const char* text, nbt::ui::ItemList<kJournalRows>& rows, nbt::ui::Page& page);

}  // namespace crew

#endif
