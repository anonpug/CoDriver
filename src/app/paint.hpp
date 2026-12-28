// SPDX-License-Identifier: MPL-2.0
/* Draws a View: the co-driver in his helmet with a speech bubble, dark cards,
 * BMW orange, a blue ring for the cursor, on a layout of 1280 x 480 scaled to
 * the screen. */
#ifndef CREW_APP_PAINT_HPP
#define CREW_APP_PAINT_HPP

#include "app/view.hpp"
#include "nbt/ui/page.hpp"
#include "nbt/ui/renderer.hpp"

namespace crew {

class Painter {
 public:
  Painter();
  /* Makes `page` show `view`, which is kept by the caller until the next call. */
  void show(const View& view, nbt::ui::Page& page);
  /* The focus slot at pixel (x, y) of a `width` x `height` screen, or -1. */
  static int hit(const View& view, int width, int height, int x, int y);

  /* For the tests: told of each text wider than its place. */
  void (*cut)(const char* text);

 private:
  Painter(const Painter&);
  Painter& operator=(const Painter&);
  static int draw(void* self, const nbt::ui::DrawContext& where);
  static int touched(void* self, int x, int y);

  const View* view_;
  int width_, height_, level_;  // the last: the dial's, of 1000
  nbt::ui::Custom custom_;
};

}  // namespace crew

#endif
