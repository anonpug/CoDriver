// SPDX-License-Identifier: MPL-2.0
#include "app/paint.hpp"

#include <algorithm>
#include <string.h>

#include "nbt/ui/draw.hpp"
#include "nbt/ui/fonts.hpp"

namespace crew {
namespace {

using nbt::ui::Fonts;
namespace draw = nbt::ui::draw;

const uint32_t kBg = 0x0d1013, kPanel = 0x181d21, kField = 0x2a3137, kEdge = 0x2c343a,
               kWhite = 0xeff3f7, kGrey = 0xa6b0b9, kFaint = 0x59646d, kIdle = 0x7d8790,
               kOrange = 0xff5500, kCursor = 0x74cdef, kGreen = 0x9ee0a3, kAmber = 0xffb454,
               kRed = 0xff5a5a;
const int kRound = 10;  // corners of cards; what is to press has 8
const lv_text_align_t kLeft = LV_TEXT_ALIGN_LEFT, kRight = LV_TEXT_ALIGN_RIGHT,
                      kCenter = LV_TEXT_ALIGN_CENTER;

struct Box {
  int x, y, w, h;
  bool has(double px, double py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
const int kGap = 14;
const Box kDial = {36, 62, 318, 362}, kHim = {36, 62, 250, 214}, kWords = {310, 62, 934, 214},
          kList = {36, 62, 800, 362}, kNote = {850, 62, 394, 362};
/* Place `i` of `count` equal ones in a line from `x`, `w` wide. */
Box share(int x, int y, int w, int h, int i, int count) {
  const int each = (w - kGap * (count - 1)) / count;
  const Box b = {x + i * (each + kGap), y, each, h};
  return b;
}
/* The last drive's is beside its dial. */
Box button(const View& v, size_t i) {
  const int x = v.layout == kDriveLayout ? 370 : 36;
  return share(x, 366, 1244 - x, 58, static_cast<int>(i), static_cast<int>(v.button_count));
}
Box journal_row(size_t i) {
  // The kit hands on no touch above its Custom, which begins at about 96.
  const Box b = {44, 98 + 40 * static_cast<int>(i), 784, 38};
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
  const Fonts small = nbt::ui::fonts(nbt::ui::language(), 1),
              large = nbt::ui::fonts(nbt::ui::language(), 2);
  Fonts out = small;
  out.line = small.item;
  out.item = small.title;
  out.title = large.item;
  out.code = small.code;
  return out;
}

uint32_t color(uint8_t tone) {
  switch (tone) {
    case kMuted:
      return kGrey;
    case kAccent:
      return kOrange;
    case kGood:
      return kGreen;
    case kCold:
      return kCursor;
    case kWarn:
      return kAmber;
    case kHot:
      return kRed;
  }
  return kWhite;
}

uint32_t mix(uint32_t from, uint32_t to, unsigned percent) {
  uint32_t out = 0;
  for (int shift = 0; shift < 24; shift += 8) {
    const unsigned a = from >> shift & 0xff, b = to >> shift & 0xff;
    out |= ((a * (100 - percent) + b * percent) / 100) << shift;
  }
  return out;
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
  fill.color = lv_color_hex(0xe05a13);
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
  arc.center.x = at.x1 + static_cast<int>(n * 0.49),
  arc.center.y = at.y1 + static_cast<int>(n * 0.5);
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
    fill.color = lv_color_hex(i < v.home.played ? kOrange : v.home.talking ? kIdle : kFaint);
    lv_draw_fill(lv_event_get_layer(e), &fill, &bar);
  }
}

uint32_t own_color(lv_obj_t* obj) {
  return lv_color_to_u32(lv_obj_get_style_text_color(obj, LV_PART_MAIN)) & 0xffffff;
}

/* The dot in front of the status. */
void paint_dot(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  lv_area_t at;
  lv_obj_get_coords(obj, &at);
  lv_draw_fill_dsc_t fill;
  lv_draw_fill_dsc_init(&fill);
  fill.base.obj = obj;
  fill.color = lv_color_hex(own_color(obj));
  fill.radius = LV_RADIUS_CIRCLE;
  lv_draw_fill(lv_event_get_layer(e), &fill, &at);
}

/* Three quarters of a circle; the user data: how much of it is filled, of 1000. */
void paint_dial(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  const int level = std::min(*static_cast<const int*>(lv_event_get_user_data(e)), 1000);
  lv_area_t at;
  lv_obj_get_coords(obj, &at);
  const int size = at.x2 - at.x1 + 1;
  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.base.obj = obj;
  arc.color = lv_color_hex(kField);
  arc.width = std::max(size * 75 / 1000, 1);
  arc.radius = static_cast<uint16_t>(size / 2 - 1);
  arc.center.x = at.x1 + arc.radius, arc.center.y = at.y1 + arc.radius;
  arc.start_angle = 135, arc.end_angle = 405;
  arc.rounded = 1;
  lv_draw_arc(lv_event_get_layer(e), &arc);
  if (level <= 0) return;
  arc.color = lv_color_hex(own_color(obj));
  arc.end_angle = 135 + std::max(level * 270 / 1000, 2);
  lv_draw_arc(lv_event_get_layer(e), &arc);
}

/* The co-driver, from the front: helmet, eyes in the visor, microphone. The
 * user data is the View. */
void paint_face(lv_event_t* e) {
  const uint8_t face = static_cast<const View*>(lv_event_get_user_data(e))->home.face;
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  lv_layer_t* layer = lv_event_get_layer(e);
  lv_area_t at;
  lv_obj_get_coords(obj, &at);
  const double u = (at.x2 - at.x1 + 1) / 100.0;
  const struct {
    lv_obj_t* obj;
    lv_layer_t* layer;
    int x, y;
    double u;
    void fill(double x1, double y1, double x2, double y2, double radius, uint32_t ink) const {
      lv_draw_fill_dsc_t d;
      lv_draw_fill_dsc_init(&d);
      d.base.obj = obj;
      d.color = lv_color_hex(ink);
      d.radius = static_cast<int32_t>(radius * u + 0.5);
      const lv_area_t a = {x + static_cast<int>(x1 * u + 0.5), y + static_cast<int>(y1 * u + 0.5),
                           x + static_cast<int>(x2 * u + 0.5) - 1,
                           y + static_cast<int>(y2 * u + 0.5) - 1};
      lv_draw_fill(layer, &d, &a);
    }
    void line(double x1, double y1, double x2, double y2, double width, uint32_t ink) const {
      lv_draw_line_dsc_t d;
      lv_draw_line_dsc_init(&d);
      d.base.obj = obj;
      d.color = lv_color_hex(ink);
      d.width = std::max(static_cast<int>(width * u + 0.5), 1);
      d.round_start = d.round_end = 1;
      d.p1.x = static_cast<lv_value_precise_t>(x + x1 * u),
      d.p1.y = static_cast<lv_value_precise_t>(y + y1 * u);
      d.p2.x = static_cast<lv_value_precise_t>(x + x2 * u),
      d.p2.y = static_cast<lv_value_precise_t>(y + y2 * u);
      lv_draw_line(layer, &d);
    }
  } pen = {obj, layer, at.x1, at.y1, u};
  const bool off = face == kOffFace;
  const uint32_t shell = off ? 0x46505a : kOrange, stripe = off ? kIdle : kWhite,
                 cup = off ? kField : kFaint;
  pen.fill(4, 42, 20, 70, 6, cup);  // the headset's cups
  pen.fill(80, 42, 96, 70, 6, cup);
  pen.fill(12, 6, 88, 94, 36, shell);
  pen.fill(43, 7, 57, 34, 0, stripe);
  pen.fill(12, 34, 88, 66, 14, mix(shell, 0, 35));  // the visor's frame
  pen.fill(17, 38, 83, 62, 11, 0x10161b);
  if (face == kQuietFace) {  // eyes shut
    pen.line(31, 51, 41, 51, 3, kWhite);
    pen.line(59, 51, 69, 51, 3, kWhite);
  } else if (!off) {
    const double tall = face == kTalkingFace ? 7 : 6;
    pen.fill(32, 50 - tall, 41, 50 + tall, 5, kWhite);
    pen.fill(59, 50 - tall, 68, 50 + tall, 5, kWhite);
  }
  for (int i = 0; i < 3; ++i)
    pen.line(40 + 10 * i, 76, 40 + 10 * i, 83, 3, mix(shell, 0, 45));  // vents
  pen.line(88, 66, 80, 79, 4, off ? kIdle : kWhite);                   // the microphone
  pen.line(80, 79, 70, 81, 4, off ? kIdle : kWhite);
  pen.fill(62, 76, 74, 86, 5, 0x10161b);
  pen.fill(64, 78, 72, 84, 3, off ? kIdle : face == kTalkingFace ? kGreen : kWhite);
}

/* The finish line: two rows of squares. */
void paint_finish(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  lv_area_t at;
  lv_obj_get_coords(obj, &at);
  const int side = std::max((at.y2 - at.y1 + 1) / 2, 1), count = (at.x2 - at.x1 + 1) / side;
  lv_draw_fill_dsc_t fill;
  lv_draw_fill_dsc_init(&fill);
  fill.base.obj = obj;
  for (int i = 0; i < count; ++i) {
    const int x = at.x1 + side * i, y = at.y1 + side * (i % 2);
    const lv_area_t square = {x, y, x + side - 1, y + side - 1};
    fill.color = lv_color_hex(kIdle);
    lv_draw_fill(lv_event_get_layer(e), &fill, &square);
  }
}

/* The bubble's tail, towards him: its edge, then its inside. */
void paint_tail(lv_event_t* e) {
  const bool talking = static_cast<const View*>(lv_event_get_user_data(e))->home.talking;
  lv_obj_t* obj = lv_event_get_current_target_obj(e);
  lv_area_t at;
  lv_obj_get_coords(obj, &at);
  const int edge = std::max((at.x2 - at.x1 + 1) / 8, 1), middle = (at.y1 + at.y2) / 2;
  for (int i = 0; i < 2; ++i) {
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.base.obj = obj;
    d.color = lv_color_hex(i ? own_color(obj) : talking ? kOrange : kEdge);
    d.p[0].x = at.x1 + i * edge * 2, d.p[0].y = middle;
    d.p[1].x = d.p[2].x = at.x2 + 1;
    d.p[1].y = at.y1 + i * edge, d.p[2].y = at.y2 - i * edge;
    lv_draw_triangle(lv_event_get_layer(e), &d);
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
  lv_obj_t* box(int x, int y, int w, int h, uint32_t fill, int radius) {
    const int ww = fit.px(x + w) - fit.px(x), hh = fit.py(y + h) - fit.py(y);
    if (ww < 1 || hh < 1) return NULL;
    lv_obj_t* o = draw::box(screen_, fit.ox + fit.px(x), fit.oy + fit.py(y), ww, hh, fill,
                            LV_OPA_COVER, fit.px(radius));
    ok = o && ok;
    return o;
  }
  void outlined(const Box& b, uint32_t fill, uint32_t stroke, int edge, int radius) {
    box(b.x, b.y, b.w, b.h, stroke, radius);
    box(b.x + edge, b.y + edge, b.w - 2 * edge, b.h - 2 * edge, fill, radius - edge);
  }
  void card(const Box& b) { outlined(b, kPanel, kEdge, 2, kRound); }
  /* A card in the accent, its fill fading downwards. */
  void lit(const Box& b) {
    box(b.x, b.y, b.w, b.h, kOrange, kRound);
    lv_obj_t* in = box(b.x + 3, b.y + 3, b.w - 6, b.h - 6, mix(kPanel, kOrange, 24), kRound - 3);
    if (!in) return;
    lv_obj_set_style_bg_grad_color(in, lv_color_hex(mix(kPanel, kOrange, 5)), 0);
    lv_obj_set_style_bg_grad_dir(in, LV_GRAD_DIR_VER, 0);
  }
  int width(const char* s, const lv_font_t* font) const {
    return static_cast<int>(draw::text_width(s, font) / fit.x) + 1;
  }
  const lv_font_t* fitting(const char* s, int w, const lv_font_t* large,
                           const lv_font_t* small) const {
    return draw::text_width(s, large) <= fit.px(w) ? large : small;
  }
  /* One line centred on `y`; `may_cut`: dots at its end are fine. */
  void text(int x, int y, int w, const char* s, uint32_t ink, const lv_font_t* font,
            lv_text_align_t align, bool may_cut = false) {
    if (!s[0]) return;
    if (cut_ && !may_cut && draw::text_width(s, font) > fit.px(w)) cut_(s);
    lv_obj_t* label =
        draw::label(screen_, s, font, ink, fit.ox + fit.px(x),
                    fit.oy + fit.py(y) - lv_font_get_line_height(font) / 2, fit.px(w));
    if (label)
      lv_obj_set_style_text_align(label, align, 0);
    else
      ok = false;
  }
  /* Turns the spaces at which `s` wraps into line breaks. Left to itself LVGL
   * also breaks after a sign, a point or a comma, in the middle of a number. */
  void at_spaces(char* s, int w, const lv_font_t* font) const {
    char *line = s, *space = NULL;
    for (char* p = s;; ++p) {
      if (*p && *p != ' ') continue;
      const char here = *p;
      *p = 0;
      const bool fits = draw::text_width(line, font) <= fit.px(w);
      *p = here;
      if (!fits && space) {
        *space = '\n';
        line = space + 1;
      }
      if (!here) return;
      space = p;
    }
  }
  int lines(const char* s, int w, const lv_font_t* font) const {
    lv_point_t size;
    lv_text_get_size(&size, s, font, 0, 0, fit.px(w), LV_TEXT_FLAG_NONE);
    return static_cast<int>(size.y / lv_font_get_line_height(font));
  }
  /* At most `most` lines, centred on `y`. */
  void paragraph(int x, int y, int w, const char* s, uint32_t ink, const lv_font_t* font, int most,
                 lv_text_align_t align) {
    const int needs = lines(s, w, font);
    if (cut_ && needs > most) cut_(s);
    const int height = std::min(needs, most) * lv_font_get_line_height(font);
    lv_obj_t* label = draw::paragraph(screen_, s, font, ink, fit.ox + fit.px(x),
                                      fit.oy + fit.py(y) - height / 2, fit.px(w), most);
    if (label)
      lv_obj_set_style_text_align(label, align, 0);
    else
      ok = false;
  }
  void bar(int x, int y, int w, int level, uint32_t ink = kOrange) {
    box(x, y, w, 8, kField, 4);
    if (level > 0) box(x, y, std::max(w * std::min(level, 1000) / 1000, 8), 8, ink, 4);
  }
  void button(const Box& b, const Button& what, const lv_font_t* font, bool focus) {
    if (focus) {  // a ring with a gap, so that it stands apart from any colour
      box(b.x - 6, b.y - 6, b.w + 12, b.h + 12, kCursor, 14);
      box(b.x - 3, b.y - 3, b.w + 6, b.h + 6, kBg, 11);
    }
    box(b.x, b.y, b.w, b.h, what.on ? kOrange : what.off ? kPanel : kField, 8);
    text(b.x + 4, b.y + b.h / 2, b.w - 8, what.label,
         what.on    ? kBg
         : what.off ? kIdle
                    : kWhite,
         font, kCenter);
  }
  /* "BACK: close" as a key and what it does, up to the right edge. */
  void key_hint(const char* s) {
    const char* const does = strstr(s, ": ");
    char key[16];
    if (!does || static_cast<size_t>(does - s) >= sizeof(key)) return;
    memcpy(key, s, static_cast<size_t>(does - s));
    key[does - s] = 0;
    const int w = width(does + 2, fonts.line), cap = width(key, fonts.line) + 20;
    text(1244 - w, 457, w, does + 2, kGrey, fonts.line, kLeft);
    const Box b = {1234 - w - cap, 442, cap, 30};
    outlined(b, kPanel, kField, 2, 6);
    text(b.x, 457, b.w, key, kWhite, fonts.line, kCenter);
  }
  /* Painted in one call; `square`: as high as it is wide on every screen. */
  void art(const Box& b, lv_event_cb_t paint, const void* data, bool square, uint32_t ink = 0) {
    const int w = fit.px(b.x + b.w) - fit.px(b.x), h = square ? w : fit.py(b.y + b.h) - fit.py(b.y);
    if (w < 1 || h < 1) return;
    lv_obj_t* obj = draw::box(screen_, fit.ox + fit.px(b.x),
                              fit.oy + fit.py(b.y + b.h * 0.5) - h / 2, w, h, 0, LV_OPA_TRANSP, 0);
    if (obj) lv_obj_set_style_text_color(obj, lv_color_hex(ink), 0);
    // LVGL hands the pointer back as it is; nobody writes through it.
    ok = obj && lv_obj_add_event_cb(obj, paint, LV_EVENT_DRAW_MAIN, const_cast<void*>(data)) && ok;
  }

 private:
  Canvas(const Canvas&);
  Canvas& operator=(const Canvas&);
  lv_obj_t* screen_;
  void (*cut_)(const char*);
};

/* `level` is read while the frame is drawn. */
void dial(Canvas& c, const int* level, uint32_t ink, const char* name) {
  c.card(kDial);
  const Box ring = {kDial.x + 58, kDial.y + 14, 202, 202};
  c.art(ring, paint_dial, level, true, ink);
  c.text(kDial.x + 20, kDial.y + 203, kDial.w - 40, name, kGrey, c.fonts.line, kCenter);
}

/* He, and what he says. */
void draw_him(Canvas& c, const View& v) {
  const Fonts& f = c.fonts;
  // He, and what there is to say about him.
  const Box face = {kHim.x + (kHim.w - 160) / 2, 60, 160, 160};
  c.art(face, paint_face, &v, true);
  c.paragraph(kHim.x, 250, kHim.w, v.home.under, color(v.home.under_tone), f.line, 2, kCenter);

  // What he says.
  if (v.home.talking)
    c.lit(kWords);
  else
    c.card(kWords);
  const Box tail = {kWords.x - 21, face.y + 82, 24, 40};
  c.art(tail, paint_tail, &v, false, v.home.talking ? mix(kPanel, kOrange, 16) : kPanel);
  const char* const words = v.home.words;
  const bool large = c.lines(words, kWords.w - 48, f.title) <= 2;
  const lv_font_t* const font = large ? f.title : f.item;
  // As narrow as the same number of lines allows: no word alone on the last.
  int wide = kWords.w - 48;
  for (const int lines = c.lines(words, wide, font);
       lines > 1 && wide > 400 && c.lines(words, wide - 20, font) == lines;)
    wide -= 20;
  c.paragraph(kWords.x + (kWords.w - wide) / 2, 141, wide, words, kWhite, font, 3, kCenter);
  c.text(kWords.x + 24, 196, kWords.w - 48, v.home.hint, kGrey, f.line, kCenter);
  c.text(kWords.x + 24, 246, 190, v.home.label, v.home.talking ? kWhite : kGrey, f.line, kLeft);
  c.text(kWords.x + kWords.w - 214, 246, 190, v.home.when, kGrey, f.line, kRight);
  const Box wave = {kWords.x + 230, 220, kWords.w - 460, 50};
  c.art(wave, paint_wave, &v, false);
}

void draw_home(Canvas& c, const View& v) {
  const Fonts& f = c.fonts;
  draw_him(c, v);
  // What he watches.
  for (int i = 0; i < kGauges; ++i) {
    const Gauge& g = v.home.gauges[i];
    const Box b = share(36, 288, 1208, 66, i, kGauges);
    c.card(b);
    const uint32_t ink =
        g.tone == kGood ? kOrange : color(g.tone);  // orange as long as all is well
    const int name = c.width(g.name, f.line) + 8;
    c.text(b.x + 16, b.y + 27, name, g.name, kGrey, f.line, kLeft);
    const bool number = g.value[0] <= '9';  // or a word instead of one: small
    c.text(b.x + 16 + name, b.y + 27, b.w - 32 - name, g.value, g.tone == kGood ? kWhite : ink,
           number ? c.fitting(g.value, b.w - 32 - name, f.item, f.line) : f.line, kRight);
    c.bar(b.x + 16, b.y + 51, b.w - 32, g.level, ink);
  }
}

void draw_welcome(Canvas& c, const View& v) {
  draw_him(c, v);
  const Box b = {36, 286, 1208, 70};
  c.card(b);
  for (int i = 0; i < 2; ++i) {
    const int y = b.y + 19 + 32 * i;
    const char number[2] = {static_cast<char>('1' + i), 0};
    c.text(b.x + 20, y, 24, number, kOrange, c.fonts.line, kLeft);
    c.text(b.x + 52, y, b.w - 72, v.steps[i], kWhite, c.fonts.line, kLeft);
  }
}

void draw_drive(Canvas& c, const View& v, int* level) {
  const Fonts& f = c.fonts;
  const Tile& score = v.tiles[0];
  *level = std::max<int>(score.level, 0);
  dial(c, level, kOrange, score.name);
  if (score.unit[0]) {
    c.text(kDial.x + 70, kDial.y + 98, 178, score.value, kWhite, f.code, kCenter);
    c.text(kDial.x + 70, kDial.y + 154, 178, score.unit, kGrey, f.line, kCenter);
  } else {
    c.paragraph(kDial.x + 84, kDial.y + 112, 150, score.value, kGrey, f.line, 3, kCenter);
  }
  // How smooth the last drives were, this one bright.
  const Box finish = {kDial.x + 21, kDial.y + 226, kDial.w - 42, 12};
  c.art(finish, paint_finish, NULL, false);
  c.text(kDial.x + 20, kDial.y + 262, kDial.w - 40, "Drive by drive", kGrey, f.line, kLeft);
  for (int i = 0; i < kTrend; ++i) {
    const int x = kDial.x + 21 + 24 * i, h = v.trend[i] ? 6 * v.trend[i] + 6 : 4;
    c.box(x, 408 - h, 16, h,
          !v.trend[i]       ? kField
          : i == kTrend - 1 ? kOrange
                            : kFaint,
          v.trend[i] ? 4 : 2);
  }

  for (int i = 1; i < kTiles; ++i) {
    const Tile& t = v.tiles[i];
    const Box b = i < 3 ? share(370, 62, 874, 138, i - 1, 2) : share(370, 214, 874, 138, i - 3, 3);
    c.card(b);
    const int x = b.x + 20, w = b.w - 40;
    c.text(x, b.y + 28, w, t.name, kGrey, f.line, kLeft);
    if (!t.unit[0]) {
      c.text(x, b.y + 78, w, t.value, kIdle, c.fitting(t.value, w, f.item, f.line), kLeft);
      continue;
    }
    const int y = b.y + (i < 3 ? 73 : 84), taken = c.width(t.value, f.title) + 12;
    const lv_font_t* const font = c.fitting(t.unit, w - taken, f.item, f.line);
    c.text(x, y, w, t.value, kWhite, f.title, kLeft);
    // Beside a long number on a small screen there may be no room for it.
    if (c.width(t.unit, font) <= w - taken) c.text(x + taken, y + 5, w - taken, t.unit, kGrey, font, kLeft);
    if (t.level >= 0) c.bar(x, b.y + 111, w, t.level);
  }
}

void draw_test(Canvas& c, const View& v) {
  for (int half = 0; half < 2; ++half) {
    const Box b = share(36, 62, 1208, 290, half, 2);
    c.card(b);
    for (int i = 0; i < kCells / 2; ++i) {
      const Cell& s = v.cells[half * kCells / 2 + i];
      const int x = b.x + 20, y = b.y + 27 + 47 * i;
      if (i) c.box(x, y - 24, b.w - 40, 1, kEdge, 0);
      c.text(x, y, s.raw[0] ? 170 : 330, s.name, kWhite, c.fonts.line, kLeft);
      c.text(x + 170, y, 184, s.raw, kGrey, c.fonts.line, kLeft);
      c.text(x + 354, y, b.w - 394, s.value, color(s.tone), c.fonts.line, kRight);
    }
  }
}

void draw_journal(Canvas& c, const View& v) {
  const Fonts& f = c.fonts;
  c.card(kList);
  c.text(60, 80, 600, "Newest first", kGrey, f.line, kLeft);
  if (!v.journal.total) c.text(60, 242, 752, "Nothing yet", kGrey, f.item, kCenter);
  for (size_t i = 0; i < v.journal.count; ++i) {
    const Box b = journal_row(i);
    const size_t row = v.journal.first + i;
    if (row == v.focus)
      c.outlined(b, kField, kCursor, 3, 7);
    else if (i && row != v.focus + 1)
      c.box(60, b.y - 1, 752, 1, kEdge, 0);
    c.text(60, b.y + 19, 190, v.journal.rows[i].when, kGrey, f.line, kLeft);
    // Cut when long: the one in focus is whole beside the list.
    c.text(256, b.y + 19, 560, v.journal.rows[i].text, kWhite, f.line, kLeft, true);
  }
  c.card(kNote);
  if (!v.journal.full[0]) return;
  c.text(872, 92, 350, v.journal.when, kWhite, f.item, kLeft);
  c.box(872, 116, 48, 3, kOrange, 1);
  const int high = static_cast<int>(lv_font_get_line_height(f.line) / c.fit.y) + 1;
  char full[sizeof(v.journal.full)];
  memcpy(full, v.journal.full, sizeof(full));
  c.at_spaces(full, 350, f.line);
  c.paragraph(872, 134 + c.lines(full, 350, f.line) * high / 2, 350, full, kGrey, f.line, 8, kLeft);
}

}  // namespace

Painter::Painter() : cut(NULL), view_(NULL), width_(0), height_(0), level_(0) {
  custom_.draw = &Painter::draw;
  custom_.hit = &Painter::touched;
  custom_.context = this;
  custom_.key = 0;
}

void Painter::show(const View& view, nbt::ui::Page& page) {
  view_ = &view;
  // The kit draws only its middle part again when a Custom's key changes. The
  // voice's wave is within that; all else, from the header to the footer, goes
  // into the page's layout, which draws the whole of it.
  const size_t from = offsetof(View, home) + offsetof(View::Home, played),
               to = from + sizeof(view.home.played);
  const char* const p = reinterpret_cast<const char*>(&view);
  custom_.key = digest(2166136261u, p + from, to - from);
  page.detail_x =
      static_cast<int32_t>(digest(digest(2166136261u, p, from), p + to, sizeof(view) - to));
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
  if (v.status[0]) {
    c.text(660, 27, 584, v.status, color(v.status_tone), c.fonts.line, kRight);
    if (v.status_tone != kMuted) {
      const Box dot = {1244 - c.width(v.status, c.fonts.line) - 22, 21, 12, 12};
      c.art(dot, paint_dot, NULL, true, color(v.status_tone));
    }
  }
  switch (v.layout) {
    case kHomeLayout:
      draw_home(c, v);
      break;
    case kWelcomeLayout:
      draw_welcome(c, v);
      break;
    case kDriveLayout:
      draw_drive(c, v, &p.level_);
      break;
    case kTestLayout:
      draw_test(c, v);
      break;
    case kJournalLayout:
      draw_journal(c, v);
      break;
  }
  const lv_font_t* labels = c.fonts.item;  // the same for all of them
  for (size_t i = 0; i < v.button_count; ++i)
    labels = c.fitting(v.buttons[i].label, button(v, i).w - 16, labels, c.fonts.line);
  for (size_t i = 0; i < v.button_count; ++i)
    c.button(button(v, i), v.buttons[i], labels, i == v.focus);
  c.box(36, 434, 1208, 1, kEdge, 0);
  c.text(36, 457, 930, v.footer, color(v.footer_tone), c.fonts.line, kLeft);
  c.key_hint(v.keys);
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
    if (button(v, i).has(x, y)) return static_cast<int>(i);
  if (v.layout == kJournalLayout)
    for (size_t i = 0; i < v.journal.count; ++i)
      if (journal_row(i).has(x, y)) return static_cast<int>(v.journal.first + i);
  return -1;
}

}  // namespace crew
