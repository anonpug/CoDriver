// SPDX-License-Identifier: MPL-2.0
/* The pages as pictures: render_gallery <folder> [<width> <height>]. Fails when
 * a text does not fit, a line breaks in the middle of a word or a number, a
 * finger on a button does not find it, or a page drawn over the one before is
 * not what it is when drawn anew. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "app/paint.hpp"
#include "app/screen.hpp"
#include "lvgl.h"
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

/* A new line begins only where the text has a space, a line break or a hyphen
 * between words. What has room for one line only is cut, not broken. */
static void check_breaks(lv_obj_t* obj) {
  if (lv_obj_check_type(obj, &lv_label_class) &&
      lv_obj_get_height(obj) > lv_font_get_line_height(lv_obj_get_style_text_font(obj, LV_PART_MAIN))) {
    const char* const text = lv_label_get_text(obj);
    uint32_t letter = 0;
    for (size_t i = 0; text[i]; ++letter) {
      const char here = text[i];
      const bool word = i && isalpha(static_cast<unsigned char>(text[i - 1]));
      do ++i;
      while ((text[i] & 0xc0) == 0x80);
      if (!text[i] || here == ' ' || here == '\n' || (here == '-' && word)) continue;
      lv_point_t at, next;
      lv_label_get_letter_pos(obj, letter, &at);
      lv_label_get_letter_pos(obj, letter + 1, &next);
      if (next.y <= at.y) continue;
      ++cuts;
      fprintf(stderr, "split before \"%s\": %s\n", text + i, text);
    }
  }
  for (uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i) check_breaks(lv_obj_get_child(obj, i));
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
#define LOOK()                                            \
  do {                                                    \
    painter.show(view, page);                             \
    if (!renderer.render(page, frame, &changed)) return 1; \
    check_breaks(lv_screen_active());                     \
  } while (0)
#define PICTURE(name)                                    \
  do {                                                   \
    LOOK();                                              \
    if (!save(argv[1], name, frame)) return 1;           \
    if (!as_anew(page, frame)) return 1;                 \
    if (!touch(renderer, view, width, height)) return 1; \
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
  // The long lines fit, and the longest has its picture.
  s.said.now = false;
  s.quiet = true;
  s.said.at = s.now - 125000;
  crew::VoiceLine longest = s.said.line;
  for (int c = 0; c < crew::kCueCount; ++c)
    for (size_t i = 0; i < crew::voice(static_cast<crew::Cue>(c)).count; ++i) {
      const crew::VoiceLine& line = crew::voice(static_cast<crew::Cue>(c)).lines[i];
      if (strlen(line.words) > strlen(longest.words)) longest = line;
      if (strlen(line.words) < 80) continue;
      s.said.line = line;
      crew::view_home(s, crew::kHomeQuiet, &view);
      LOOK();
    }
  s.said.line = longest;
  crew::voice_wave(longest, s.said.wave, crew::kWaveBars);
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
  const crew::DriveRecord long_one = {1439, 1234, 567, 1888, 8888, 10, 0};
  crew::remember(long_one, &first);
  first.total = 12345;
  crew::view_drive(first, &view);
  PICTURE("drive-long");
  // A car whose numbers stand for "no value", and a line that may not have been heard.
  {
    char folder[] = "/tmp/codriver-car-XXXXXX", path[256];
    if (!mkdtemp(folder)) return 1;
    for (int i = 0; i < crew::kReadingCount; ++i) {
      snprintf(path, sizeof(path), "%s/nbt-bridge1-cds-%s", folder, crew::kReadings[i].property);
      FILE* const f = fopen(path, "w");
      if (!f) return 1;
      fprintf(f, "1 {\"%s\":%s}\n", crew::kReadings[i].key, i % 3 ? "65535" : "\"a long text instead\"");
      fclose(f);
    }
    setenv("NBT_CDS_DIR", folder, 1);
    crew::Car odd;
    if (!odd.start()) return 1;
    odd.look(1);
    for (int i = 0; i < crew::kReadingCount; ++i) {
      snprintf(path, sizeof(path), "%s/nbt-bridge1-cds-%s", folder, crew::kReadings[i].property);
      unlink(path);
    }
    rmdir(folder);
    s.car = &odd;
    s.said.how = crew::kDropped;
    crew::view_home(s, crew::kHomeDrive, &view);
    PICTURE("odd");
    s.seconds_left = -1;
    crew::view_test(s, crew::kTestBack, &view);
    PICTURE("odd-test");
    s.car = &car;
  }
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
  // A drive's numbers in the note, each in one piece.
  for (int i = 0; i < 60; ++i) {
    snprintf(text, sizeof(text),
             "1798000000 Drive: %d min, smooth %d/10, side -%d.%02d to %d.%02d, wheel -%d to %d, %d rpm\n",
             7 * i + 1, i % 9 + 2, i % 19, i * 37 % 100, i * 5 % 19, i * 61 % 100, i * 97 % 700, i * 131 % 700,
             900 + i * 131);
    crew::read_journal(text, &journal);
    crew::view_journal(journal, 0, &view);
    LOOK();
  }
  PICTURE("journal-drive");
  if (cuts) fprintf(stderr, "%d texts are too long for their place, or split\n", cuts);
  return cuts != 0;
}
