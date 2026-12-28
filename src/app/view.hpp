// SPDX-License-Identifier: MPL-2.0
/* What a page shows, as text and numbers: filled by app/screen.cpp, drawn by
 * app/paint.cpp. Plain data, zeroed before it is filled: a digest of it tells
 * whether a page must be drawn again. */
#ifndef CREW_APP_VIEW_HPP
#define CREW_APP_VIEW_HPP

#include <stddef.h>
#include <stdint.h>

#include "core/journal.hpp"

namespace crew {

enum Layout { kHomeLayout, kDriveLayout, kTestLayout, kJournalLayout, kWelcomeLayout };
enum Face { kReadyFace, kTalkingFace, kQuietFace, kOffFace };  // the co-driver's
enum Tone { kPlain, kMuted, kAccent, kGood, kCold, kWarn, kHot };

enum {
  kButtons = 4,
  kWaveBars = 60,
  kGauges = 4,
  kCells = 12,
  kTiles = 6,
  kJournalInSight = 8,
  kTrend = 12
};

struct Button {
  char label[24];
  bool off;  // there, but of no use now
  bool on;   // it ends something that is on: lit
};
struct Gauge {
  char name[16], value[24];
  uint16_t level;  // of 1000
  uint8_t tone;
};
struct Cell {
  char name[16], raw[40], value[24];
  uint8_t tone;
};
struct Tile {
  char name[20], value[24], unit[12];
  int16_t level;  // of 1000; -1: no bar
};

struct View {
  uint8_t layout;
  size_t focus;
  char title[24];
  char status[40];
  uint8_t status_tone;
  char footer[160];
  uint8_t footer_tone;
  char keys[32];
  Button buttons[kButtons];
  size_t button_count;
  struct Home {
    char label[24], when[24], words[160], hint[64],
        under[32];  // the last two: under his words, and under himself
    uint8_t under_tone;
    uint8_t face;
    bool talking;             // `words` are being said
    uint8_t wave[kWaveBars];  // his voice, loudest 255
    Gauge gauges[kGauges];
    uint8_t played;  // the last, as it changes often: bars of the wave; all, once it is said
  } home;
  char steps[2][96];  // what the owner should do, on the welcome
  Tile tiles[kTiles];
  uint8_t trend[kTrend];  // the last drives' smoothness, the newest last; 0: none
  Cell cells[kCells];
  struct {
    JournalRow rows[kJournalInSight];
    size_t first, count, total;
    char full[160], when[24];  // the one in focus
  } journal;
};

}  // namespace crew

#endif
