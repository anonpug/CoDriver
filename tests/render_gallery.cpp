// SPDX-License-Identifier: MPL-2.0
/* The test's pages as pictures: render_gallery <folder>. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
      const unsigned char* p = reinterpret_cast<const unsigned char*>(f.pixels) + y * f.stride + x * 4;
      const unsigned char rgb[3] = {p[2], p[1], p[0]};
      fwrite(rgb, 1, 3, out);
    }
  return !fclose(out);
}

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  nbt::ui::set_motion(false);
  // The car's values, as NBT Manager writes them.
  crew::Car car;
  if (!car.start()) return 1;
  car.look(1);
  static unsigned char pixels[1280 * 480 * 4];
  nbt::ui::Frame frame;
  frame.pixels = reinterpret_cast<decltype(frame.pixels)>(pixels);
  frame.width = 1280;
  frame.height = 480;
  frame.stride = 1280 * 4;
  nbt::ui::PageRenderer renderer;
  nbt::ui::Area changed;
  nbt::ui::ItemList<crew::kRowCount> rows;
  nbt::ui::Page page;
  const crew::DriveRecord drive = {23, 6, 2, 451, 5240};
  crew::Shown s = {&car, false, crew::kRadioCheck, crew::kAsNavigation, 24, false, true, 3, false, false, true, "", &drive};
  crew::fill_main(s, rows, page);
  if (!renderer.render(page, frame, &changed) || !save(argv[1], "main", frame)) return 1;
  page.focus = crew::kRowJournal;
  if (!renderer.render(page, frame, &changed) || !save(argv[1], "readings", frame)) return 1;
  // The longest line he has, while driving with quiet on.
  s.quiet = s.moving = true;
  for (int c = 0; c < crew::kCueCount; ++c)
    for (size_t i = 0; i < crew::voice(static_cast<crew::Cue>(c)).count; ++i) {
      const char* words = crew::voice(static_cast<crew::Cue>(c)).lines[i].words;
      if (strlen(words) > strlen(s.words)) s.words = words;
    }
  page.focus = 0;
  crew::fill_main(s, rows, page);
  if (!renderer.render(page, frame, &changed) || !save(argv[1], "words", frame)) return 1;
  nbt::ui::ItemList<crew::kDriveRows> numbers;
  nbt::ui::Page last;
  crew::fill_drive(drive, numbers, last);
  if (!renderer.render(last, frame, &changed) || !save(argv[1], "drive", frame)) return 1;
  static nbt::ui::ItemList<crew::kJournalRows> lines;
  nbt::ui::Page journal;
  crew::fill_journal("1798000000 Background started\n1798000004 Oil 68 \xC2\xB0" "F (car says 20.0)\nnot ours\n"
                     "1798000610 Oil 183 \xC2\xB0" "F (car says 84.0)\n"
                     "1798000611 Navigation voice: \"Tidy corner. I'm writing that one down.\"\n", lines, journal);
  if (lines.count() != 4) return 1;
  if (!renderer.render(journal, frame, &changed) || !save(argv[1], "journal", frame)) return 1;
  return 0;
}
