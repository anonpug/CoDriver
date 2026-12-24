// SPDX-License-Identifier: MPL-2.0
#include "app/paint.hpp"

#include <algorithm>

#include "nbt/ui/draw.hpp"
#include "nbt/ui/fonts.hpp"

namespace crew {
namespace {

using nbt::ui::Fonts;
namespace draw = nbt::ui::draw;

const uint32_t kBg = 0x0d1013, kPanel = 0x1a1f23, kField = 0x23292e, kStroke = 0x3f484f, kWhite = 0xeff3f7,
               kGrey = 0xa6b0b9, kFaint = 0x59646d, kOrange = 0xff5500, kCursor = 0x74cdef, kGreen = 0x9ee0a3,
               kAmber = 0xffb454, kRed = 0xff5a5a;
const lv_text_align_t kLeft = LV_TEXT_ALIGN_LEFT, kRight = LV_TEXT_ALIGN_RIGHT, kCenter = LV_TEXT_ALIGN_CENTER;

struct Box {
  int x, y, w, h;
  bool has(double px, double py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
const Box kWords = {36, 60, 728, 300}, kWatching = {780, 60, 464, 300}, kWide = {36, 60, 1208, 300},
          kJournal = {36, 60, 1208, 364};
Box button(size_t i) {
  const Box b = {36 + 305 * static_cast<int>(i), 374, 293, 47};
  return b;
}
Box tile(size_t i) {
  const Box b = {36 + 407 * static_cast<int>(i % 3), i < 3 ? 60 : 216, 394, 144};
  return b;
}
Box journal_row(size_t i) {
  // The kit hands on no touch above its Custom, which begins at about 96.
  const Box b = {44, 98 + 40 * static_cast<int>(i), 1192, 38};
  return b;
}

/* One factor for both directions, centred; the full height on a panel that is
 * less wide than the layout. */
struct Fit {
  double x, y;
  int ox, oy;
  bool compact;
  Fit(int width, int height) {
    const double sx = width / 1280.0, sy = height / 480.0;
    x = std::min(sx, sy);
    compact = width * 10 < height * 24;
    y = compact ? sy : x;
    ox = (width - static_cast<int>(1280 * x)) / 2;
    oy = (height - static_cast<int>(480 * y)) / 2;
  }
  int px(double v) const { return static_cast<int>(v * x + 0.5); }
  int py(double v) const { return static_cast<int>(v * y + 0.5); }
};

Fonts fonts_for(const Fit& fit, const Fonts& given) {
  if (!fit.compact) return given;
  const Fonts small = nbt::ui::fonts(nbt::ui::language(), 1), large = nbt::ui::fonts(nbt::ui::language(), 2);
  Fonts out = small;
  out.line = small.item;
  out.item = small.title;
  out.title = large.item;
  return out;
}

uint32_t color(uint8_t tone) {
  switch (tone) {
    case kMuted: return kGrey;
    case kAccent: return kOrange;
    case kGood: return kGreen;
    case kCold: return kCursor;
    case kWarn: return kAmber;
    case kHot: return kRed;
  }
  return kWhite;
}

uint32_t digest(uint32_t key, const char* p, size_t size) {
  for (size_t i = 0; i < size; ++i) key = (key ^ static_cast<unsigned char>(p[i])) * 16777619u;
  return key;
}

/* The loudspeaker of release/icon.png on its orange tile. */
void paint_logo(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  lv_layer_t* layer = lv_event_get_layer(e);
  lv_area_t at;
  lv_obj_get_coords(obj, &at);
  const double n = at.x2 - at.x1 + 1;
  lv_draw_fill_dsc_t fill;
  lv_draw_fill_dsc_init(&fill);
  fill.base.obj = obj;
  fill.color = lv_color_hex(kOrange);
  fill.radius = static_cast<int32_t>(n * 0.2);
  lv_draw_fill(layer, &fill, &at);
  fill.color = lv_color_white();
  fill.radius = 1;
  const lv_area_t box = {at.x1 + static_cast<int>(n * 0.17), at.y1 + static_cast<int>(n * 0.38),
                         at.x1 + static_cast<int>(n * 0.34), at.y1 + static_cast<int>(n * 0.62)};
  lv_draw_fill(layer, &fill, &box);
  lv_draw_triangle_dsc_t cone;
  lv_draw_triangle_dsc_init(&cone);
  cone.base.obj = obj;
  cone.color = lv_color_white();
  cone.p[0].x = at.x1 + static_cast<int>(n * 0.2), cone.p[0].y = at.y1 + static_cast<int>(n * 0.5);
  cone.p[1].x = cone.p[2].x = at.x1 + static_cast<int>(n * 0.5);
  cone.p[1].y = at.y1 + static_cast<int>(n * 0.2), cone.p[2].y = at.y1 + static_cast<int>(n * 0.8);
  lv_draw_triangle(layer, &cone);
  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.base.obj = obj;
  arc.color = lv_color_white();
  arc.width = std::max(static_cast<int>(n * 0.07), 1);
  arc.center.x = at.x1 + static_cast<int>(n * 0.49), arc.center.y = at.y1 + static_cast<int>(n * 0.5);
  arc.start_angle = 312, arc.end_angle = 48;
  arc.radius = static_cast<uint16_t>(n * 0.24);
  lv_draw_arc(layer, &arc);
  arc.radius = static_cast<uint16_t>(n * 0.39);
  lv_draw_arc(layer, &arc);
}

/* The voice as a row of bars, in one object: sixty of their own are a lot for
 * a head unit. The user data is the View. */
void paint_wave(lv_event_t* e) {
  const View& v = *static_cast<const View*>(lv_event_get_user_data(e));
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  lv_area_t at;
  lv_obj_get_coords(obj, &at);
  const int w = at.x2 - at.x1 + 1, h = at.y2 - at.y1 + 1, thick = std::max(w / (kWaveBars * 2), 2);
  lv_draw_fill_dsc_t fill;
  lv_draw_fill_dsc_init(&fill);
  fill.base.obj = obj;
  fill.radius = LV_RADIUS_CIRCLE;
  for (int i = 0; i < kWaveBars; ++i) {
    const int tall = std::max(v.home.wave[i] * h / 255, thick);
    const int x = at.x1 + (w - thick) * i / (kWaveBars - 1), y = at.y1 + (h - tall) / 2;
    const lv_area_t bar = {x, y, x + thick - 1, y + tall - 1};
    fill.color = lv_color_hex(i < v.home.played ? kOrange : kFaint);
    lv_draw_fill(lv_event_get_layer(e), &fill, &bar);
  }
}

class Canvas {
 public:
  bool ok;
  const Fit fit;
  const Fonts fonts;

  Canvas(lv_obj_t* screen, int width, int height, const Fonts& given, void (*cut)(const char*))
      : ok(true), fit(width, height), fonts(fonts_for(fit, given)), screen_(screen), cut_(cut) {
    ok = draw::box(screen, 0, 0, width, height, kBg, LV_OPA_COVER, 0) != NULL;
  }
  void box(int x, int y, int w, int h, uint32_t fill, int radius) {
    const int ww = fit.px(x + w) - fit.px(x), hh = fit.py(y + h) - fit.py(y);
    if (ww < 1 || hh < 1) return;
    ok = draw::box(screen_, fit.ox + fit.px(x), fit.oy + fit.py(y), ww, hh, fill, LV_OPA_COVER, fit.px(radius)) && ok;
  }
  void outlined(const Box& b, uint32_t fill, uint32_t stroke) {
    box(b.x, b.y, b.w, b.h, stroke, 5);
    box(b.x + 2, b.y + 2, b.w - 4, b.h - 4, fill, 4);
  }
  /* One line centred on `y`. */
  void text(int x, int y, int w, const char* s, uint32_t ink, const lv_font_t* font, lv_text_align_t align) {
    if (!s[0]) return;
    if (cut_ && draw::text_width(s, font) > fit.px(w)) cut_(s);
    lv_obj_t* label = draw::label(screen_, s, font, ink, fit.ox + fit.px(x),
                                  fit.oy + fit.py(y) - lv_font_get_line_height(font) / 2, fit.px(w));
    if (label)
      lv_obj_set_style_text_align(label, align, 0);
    else
      ok = false;
  }
  int lines(const char* s, int w, const lv_font_t* font) const {
    lv_point_t size;
    lv_text_get_size(&size, s, font, 0, 0, fit.px(w), LV_TEXT_FLAG_NONE);
    return static_cast<int>(size.y / lv_font_get_line_height(font));
  }
  /* At most `most` lines, centred on `y`. */
  void paragraph(int x, int y, int w, const char* s, uint32_t ink, const lv_font_t* font, int most, lv_text_align_t align) {
    const int needs = lines(s, w, font);
    if (cut_ && needs > most) cut_(s);
    const int height = std::min(needs, most) * lv_font_get_line_height(font);
    lv_obj_t* label = draw::paragraph(screen_, s, font, ink, fit.ox + fit.px(x), fit.oy + fit.py(y) - height / 2, fit.px(w), most);
    if (label)
      lv_obj_set_style_text_align(label, align, 0);
    else
      ok = false;
  }
  void bar(int x, int y, int w, int level, uint32_t ink) {
    box(x, y, w, 6, kStroke, 3);
    if (level > 0) box(x, y, std::max(w * std::min(level, 1000) / 1000, 6), 6, ink, 3);
  }
  void button(const Box& b, const Button& what, bool focus) {
    outlined(b, kField, focus ? kOrange : kStroke);
    if (focus) {
      box(b.x + 4, b.y + 4, b.w - 8, b.h - 8, what.off ? kGrey : kCursor, 4);
      box(b.x + 7, b.y + 7, b.w - 14, b.h - 14, kField, 3);
    }
    text(b.x + 8, b.y + 24, b.w - 16, what.label, what.off ? kFaint : kWhite, fonts.item, kCenter);
  }
  /* Painted in one call; `square`: as high as it is wide on every screen. */
  void art(const Box& b, lv_event_cb_t paint, const void* data, bool square) {
    const int w = fit.px(b.x + b.w) - fit.px(b.x), h = square ? w : fit.py(b.y + b.h) - fit.py(b.y);
    if (w < 1 || h < 1) return;
    lv_obj_t* obj = draw::box(screen_, fit.ox + fit.px(b.x), fit.oy + fit.py(b.y + b.h * 0.5) - h / 2, w, h, 0, LV_OPA_TRANSP, 0);
    // LVGL hands the pointer back as it is; nobody writes through it.
    ok = obj && lv_obj_add_event_cb(obj, paint, LV_EVENT_DRAW_MAIN, const_cast<void*>(data)) && ok;
  }

 private:
  Canvas(const Canvas&);
  Canvas& operator=(const Canvas&);
  lv_obj_t* screen_;
  void (*cut_)(const char*);
};

void draw_home(Canvas& c, const View& v) {
  const Fonts& f = c.fonts;
  c.outlined(kWords, kPanel, v.home.talking ? kOrange : kStroke);
  c.text(60, 84, 400, v.home.label, kGrey, f.line, kLeft);
  c.text(480, 84, 260, v.home.when, kGrey, f.line, kRight);
  const Box wave = {72, 104, 656, 96};
  c.art(wave, paint_wave, &v, false);
  const char* const words = v.home.words;
  const bool large = c.lines(words, 680, f.title) <= 2;
  c.paragraph(60, 260, 680, words, kWhite, large ? f.title : f.item, large ? 2 : 3, kCenter);
  c.text(60, 336, 680, v.home.under, color(v.home.under_tone), f.line, kCenter);

  c.outlined(kWatching, kPanel, kStroke);
  c.text(804, 84, 416, "WATCHING", kGrey, f.line, kLeft);
  for (int i = 0; i < kGauges; ++i) {
    const Gauge& g = v.home.gauges[i];
    const int y = 126 + 60 * i;
    c.text(804, y, 180, g.name, kWhite, f.item, kLeft);
    c.text(984, y, 236, g.value, color(g.tone), f.item, kRight);
    c.bar(804, y + 24, 416, g.level, color(g.tone));
  }
}

void draw_drive(Canvas& c, const View& v) {
  for (int i = 0; i < kTiles; ++i) {
    const Tile& t = v.tiles[i];
    const Box b = tile(i);
    c.outlined(b, kPanel, kStroke);
    c.text(b.x + 24, b.y + 28, b.w - 48, t.name, kGrey, c.fonts.line, kLeft);
    const bool known = t.unit[0] != 0;
    c.text(b.x + 24, b.y + 78, b.w - 48, t.value, known ? kWhite : kFaint, known ? c.fonts.title : c.fonts.item, kLeft);
    const int taken = 24 + static_cast<int>(draw::text_width(t.value, c.fonts.title) / c.fit.x) + 14;
    if (known) c.text(b.x + taken, b.y + 83, b.w - taken - 24, t.unit, kGrey, c.fonts.item, kLeft);
    if (known && t.level >= 0) c.bar(b.x + 24, b.y + 118, b.w - 48, t.level, kOrange);
  }
  // Beside the button: how smooth the last drives were, this one bright.
  if (!v.trend[kTrend - 2]) return;  // nothing to compare with
  c.text(400, 398, 460, "Smoothness by drive", kGrey, c.fonts.line, kRight);
  for (int i = 0; i < kTrend; ++i) {
    const int x = 884 + 30 * i, h = 4 * v.trend[i] + 4;
    if (v.trend[i])
      c.box(x, 419 - h, 22, h, i == kTrend - 1 ? kOrange : kFaint, 3);
    else
      c.box(x, 417, 22, 2, kStroke, 0);
  }
}

void draw_test(Canvas& c, const View& v) {
  c.outlined(kWide, kPanel, kStroke);
  c.box(639, 72, 2, 276, kStroke, 0);
  for (int i = 0; i < kCells; ++i) {
    const Cell& s = v.cells[i];
    const int x = i < kCells / 2 ? 60 : 664, y = 87 + 49 * (i % (kCells / 2));
    c.text(x, y, s.raw[0] ? 176 : 330, s.name, kWhite, c.fonts.line, kLeft);
    c.text(x + 176, y, 184, s.raw, kGrey, c.fonts.line, kLeft);
    c.text(x + 360, y, 196, s.value, color(s.tone), c.fonts.line, kRight);
  }
}

void draw_journal(Canvas& c, const View& v) {
  c.outlined(kJournal, kPanel, kStroke);
  c.text(60, 82, 600, "NEWEST FIRST", kGrey, c.fonts.line, kLeft);
  if (!v.journal.total) c.text(60, 242, 1160, "Nothing yet", kGrey, c.fonts.item, kCenter);
  for (size_t i = 0; i < v.journal.count; ++i) {
    const Box b = journal_row(i);
    if (v.journal.first + i == v.focus) {
      c.box(b.x, b.y, b.w, b.h, kCursor, 4);
      c.box(b.x + 3, b.y + 3, b.w - 6, b.h - 6, kField, 3);
    }
    c.text(60, b.y + 19, 130, v.journal.rows[i].when, kGrey, c.fonts.line, kLeft);
    // Cut when long: the one in focus is whole below.
    c.text(200, b.y + 19, 1020, v.journal.rows[i].text, kWhite, c.fonts.line, kLeft);
  }
  c.box(44, 342, 1192, 2, kStroke, 0);
  if (v.journal.full[0]) c.paragraph(60, 384, 1160, v.journal.full, kGrey, c.fonts.line, 2, kLeft);
}

}  // namespace

Painter::Painter() : cut(NULL), view_(NULL), width_(0), height_(0) {
  custom_.draw = &Painter::draw;
  custom_.hit = &Painter::touched;
  custom_.context = this;
  custom_.key = 0;
}

void Painter::show(const View& view, nbt::ui::Page& page) {
  view_ = &view;
  // The kit draws only its middle part again when a Custom's key changes. The
  // voice's progress and the gauges are within that; all else, from the header
  // to the footer, goes into the page's layout, which draws the whole of it.
  const size_t from = offsetof(View, home) + offsetof(View::Home, played),
               to = offsetof(View, home) + sizeof(View::Home);
  const char* const p = reinterpret_cast<const char*>(&view);
  custom_.key = digest(2166136261u, p + from, to - from);
  page.detail_x = static_cast<int32_t>(digest(digest(2166136261u, p, from), p + to, sizeof(view) - to));
  page.custom = &custom_;
  page.backdrop = nbt::ui::kBackdropDim;
}

int Painter::draw(void* self, const nbt::ui::DrawContext& where) {
  Painter& p = *static_cast<Painter*>(self);
  lv_display_t* display = lv_obj_get_display(where.screen);
  if (!display || !p.view_) return -1;
  p.width_ = lv_display_get_horizontal_resolution(display);
  p.height_ = lv_display_get_vertical_resolution(display);
  if (p.width_ <= 0 || p.height_ <= 0) return -1;
  const View& v = *p.view_;
  Canvas c(where.screen, p.width_, p.height_, where.fonts, p.cut);
  const Box logo = {36, 9, 34, 34};
  c.art(logo, paint_logo, NULL, true);
  c.text(82, 27, 520, v.title, kWhite, c.fonts.item, kLeft);
  c.text(610, 27, 634, v.status, color(v.status_tone), c.fonts.line, kRight);
  c.box(36, 51, 1208, 2, kStroke, 0);
  c.box(36, 51, 128, 2, kOrange, 0);
  switch (v.layout) {
    case kHomeLayout: draw_home(c, v); break;
    case kDriveLayout: draw_drive(c, v); break;
    case kTestLayout: draw_test(c, v); break;
    case kJournalLayout: draw_journal(c, v); break;
  }
  for (size_t i = 0; i < v.button_count; ++i) c.button(button(i), v.buttons[i], i == v.focus);
  c.box(0, 433, 1280, 2, kStroke, 0);
  c.text(36, 457, 900, v.footer, color(v.footer_tone), c.fonts.line, kLeft);
  c.text(944, 457, 300, v.keys, kGrey, c.fonts.line, kRight);
  return c.ok ? 0 : -1;
}

int Painter::touched(void* self, int x, int y) {
  const Painter& p = *static_cast<const Painter*>(self);
  return p.view_ ? hit(*p.view_, p.width_, p.height_, x, y) : -1;
}

int Painter::hit(const View& v, int width, int height, int px, int py) {
  if (width <= 0 || height <= 0) return -1;
  const Fit fit(width, height);
  const double x = (px - fit.ox) / fit.x, y = (py - fit.oy) / fit.y;
  for (size_t i = 0; i < v.button_count; ++i)
    if (button(i).has(x, y)) return static_cast<int>(i);
  if (v.layout == kJournalLayout)
    for (size_t i = 0; i < v.journal.count; ++i)
      if (journal_row(i).has(x, y)) return static_cast<int>(v.journal.first + i);
  return -1;
}

}  // namespace crew
