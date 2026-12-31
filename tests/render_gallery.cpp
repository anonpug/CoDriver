// SPDX-License-Identifier: MPL-2.0
/* The pages as pictures: render_gallery <folder> [<width> <height>]. Fails when
 * a text does not fit, a finger on a button does not find it, or a page drawn
 * over the one before is not what it is when drawn anew. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/paint.hpp"
#include "app/screen.hpp"
#include "nbt/ui/motion.hpp"
#include "nbt/ui/renderer.hpp"
#include "nbt/ui/surface.hpp"

static bool save(const char* dir, const char* name, const nbt::ui::Frame& f) {
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
  FILE* out = fopen(path, "wb");
  if (!out) return false;
  fprintf(out, "P6\n%d %d\n255\n", static_cast<int>(f.width), static_cast<int>(f.height));
  for (size_t y = 0; y < f.height; ++y)
    for (size_t x = 0; x < f.width; ++x) {
      const unsigned char* p =
          reinterpret_cast<const unsigned char*>(f.pixels) + y * f.stride + x * 4;
      const unsigned char rgb[3] = {p[2], p[1], p[0]};
      fwrite(rgb, 1, 3, out);
    }
  return !fclose(out);
}

static int cuts = 0;
static void report_cut(const char* text) {
  ++cuts;
  fprintf(stderr, "too long: %s\n", text);
}

/* Every slot of the page is found somewhere, in one piece as large as a finger. */
static bool touch(const nbt::ui::PageRenderer& renderer, const crew::View& view, int width,
                  int height) {
  const size_t slots = view.layout == crew::kJournalLayout ? view.journal.count : view.button_count;
  for (size_t i = 0; i < slots; ++i) {
    int x1 = width, x2 = -1, y1 = height, y2 = -1, found = 0;
    for (int y = 0; y < height; y += 4)
      for (int x = 0; x < width; x += 4) {
        const nbt::ui::Hit hit = renderer.hit(x, y);
        if (hit.kind != nbt::ui::Hit::kSlot || hit.index != view.journal.first + i) continue;
        ++found;
        if (x < x1) x1 = x;
        if (x > x2) x2 = x;
        if (y < y1) y1 = y;
        if (y > y2) y2 = y;
      }
    const int across = (x2 - x1) / 4 + 1, down = (y2 - y1) / 4 + 1;
    if (found && found == across * down && across * 4 >= width / 7 && down * 4 >= height / 14)
      continue;
    fprintf(stderr, "slot %u: %d places, %d x %d\n", static_cast<unsigned>(i), found, across, down);
    return false;
  }
  return true;
}

static bool as_anew(const nbt::ui::Page& page, const nbt::ui::Frame& shown) {
  static unsigned char pixels[1920 * 1080 * 4];
  nbt::ui::Frame frame = shown;
  frame.pixels = reinterpret_cast<decltype(frame.pixels)>(pixels);
  nbt::ui::PageRenderer renderer;
  nbt::ui::Area changed;
  const bool same = renderer.render(page, frame, &changed) &&
                    !memcmp(pixels, shown.pixels, frame.stride * frame.height);
  renderer.release();
  if (!same) fprintf(stderr, "the page is not drawn as it is anew\n");
  return same;
}

int main(int argc, char** argv) {
  if (argc != 2 && argc != 4) return 2;
  const int width = argc == 4 ? atoi(argv[2]) : 1280, height = argc == 4 ? atoi(argv[3]) : 480;
  if (width < 320 || width > 1920 || height < 240 || height > 1080) return 2;
  nbt::ui::set_motion(false);
  // The car's values, as NBT Manager writes them.
  crew::Car car;
  if (!car.start()) return 1;
  car.look(1);
  static unsigned char pixels[1920 * 1080 * 4];
  nbt::ui::Frame frame;
  frame.pixels = reinterpret_cast<decltype(frame.pixels)>(pixels);
  frame.width = static_cast<size_t>(width);
  frame.height = static_cast<size_t>(height);
  frame.stride = frame.width * 4;
  static crew::View view;
  crew::Painter painter;
  painter.cut = &report_cut;
  nbt::ui::PageRenderer renderer;
  nbt::ui::Page page;
  nbt::ui::Area changed;
#define PICTURE(name)                                                                     \
  do {                                                                                    \
    painter.show(view, page);                                                             \
    if (!renderer.render(page, frame, &changed) || !save(argv[1], name, frame)) return 1; \
    if (!as_anew(page, frame)) return 1;                                                  \
    if (!touch(renderer, view, width, height)) return 1;                                  \
  } while (0)

  static crew::Memory memory;
  const int scores[] = {6, 7, 5, 7, 8, 6, 9, 7, 8};
  for (int i = 0; i < 9; ++i) {
    const crew::DriveRecord d = {23, 6, 2, 451, 5240, scores[i], 0};
    crew::remember(d, &memory);
  }
  const crew::DriveRecord& drive = memory.drives[memory.count - 1];
  crew::Shown s;
  memset(&s, 0, sizeof(s));
  s.car = &car;
  s.now = 1000000;
  s.talk = crew::kTalkNormal;
  s.seconds_left = -1;
  s.service = s.awake = true;
  s.service_minutes = 23;
  s.waiting = crew::kCueCount;
  crew::view_home(s, crew::kHomeHear, &view);  // no drive, and nothing said
  PICTURE("ready");
  crew::view_welcome(s, crew::kWelcomeDone, &view);
  PICTURE("welcome-first");
  s.said.line = crew::voice(crew::kWelcomeStart).lines[0];
  s.said.at = s.now - 300 - s.said.line.count * 600ull / crew::kVoiceRate;
  s.said.now = true;
  crew::voice_wave(s.said.line, s.said.wave, crew::kWaveBars);
  crew::view_welcome(s, crew::kWelcomeDone, &view);
  PICTURE("welcome");
  memset(&s.said, 0, sizeof(s.said));
  s.service = false, s.asked_service = true;
  crew::view_home(s, crew::kHomeQuiet, &view);
  PICTURE("off");
  s.service = true;
  s.talk = crew::kTalkOff;
  crew::view_home(s, crew::kHomeQuiet, &view);
  PICTURE("talk-off");
  s.talk = crew::kTalkNormal;
  static const crew::Car without;  // car data
  s.car = &without;
  crew::view_home(s, crew::kHomeQuiet, &view);
  PICTURE("no-data");
  s.car = &car;
  s.drive = &drive;
  // In the middle of a sentence.
  s.said.line = crew::voice(crew::kCorner).lines[0];
  s.said.at = s.now - 300 - s.said.line.count * 600ull / crew::kVoiceRate;
  s.said.now = true;
  crew::voice_wave(s.said.line, s.said.wave, crew::kWaveBars);
  crew::view_home(s, crew::kHomeQuiet, &view);
  PICTURE("main");
  // He talks on: only the wave is drawn again.
  view.home.played = static_cast<uint8_t>(view.home.played + 3);
  painter.show(view, page);
  if (!renderer.render(page, frame, &changed) || !as_anew(page, frame)) return 1;
  // Every line fits, and the longest has its picture.
  s.said.now = false;
  s.quiet = true;
  s.said.at = s.now - 125000;
  for (int c = 0; c < crew::kCueCount; ++c)
    for (size_t i = 0; i < crew::voice(static_cast<crew::Cue>(c)).count; ++i) {
      const crew::VoiceLine& line = crew::voice(static_cast<crew::Cue>(c)).lines[i];
      if (strlen(line.words) <= strlen(s.said.line.words)) continue;
      s.said.line = line;
      crew::voice_wave(line, s.said.wave, crew::kWaveBars);
    }
  crew::view_home(s, crew::kHomeQuiet, &view);
  PICTURE("words");
  s.spoken = crew::kAsNavigation;
  s.seconds_left = 24;
  crew::view_test(s, crew::kTestLater, &view);
  PICTURE("test");
  s.units = crew::kMetric;
  crew::view_home(s, crew::kHomeQuiet, &view);
  PICTURE("metric");
  crew::view_drive(memory, &view);
  PICTURE("drive");
  static crew::Memory first;
  const crew::DriveRecord silent = {3, -1, 0, -1, -1, -1, 0};
  crew::remember(silent, &first);
  crew::view_drive(first, &view);
  PICTURE("drive-silent");
  static crew::Journal journal;
  crew::read_journal(
      "1798000000 Background started\n1798000004 Drive: 23 min, smooth 8/10\nnot ours\n"
      "1798000610 Dropped: \"Hello there\"\n"
      "1798000611 Navigation voice: \"Tidy corner. I'm writing that one down.\"\n",
      &journal);
  if (journal.count != 4) return 1;
  crew::view_journal(journal, 1, &view);
  PICTURE("journal");
  // The longest line in the list's note, in a full list.
  static char text[4096];
  size_t used = 0;
  for (int i = 0; i < 12; ++i)
    used += static_cast<size_t>(snprintf(text + used, sizeof(text) - used,
                                         "17980007%02d Screen, Navigation voice: \"%s\"\n", i,
                                         s.said.line.words));
  crew::read_journal(text, &journal);
  crew::view_journal(journal, 6, &view);
  PICTURE("journal-full");
  if (cuts) fprintf(stderr, "%d texts are too long for their place\n", cuts);
  return cuts != 0;
}
