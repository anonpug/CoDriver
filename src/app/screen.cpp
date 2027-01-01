// SPDX-License-Identifier: MPL-2.0
#include "app/screen.hpp"

#include <stdio.h>
#include <string.h>

namespace crew {

namespace {

const uint64_t kSoundAfterMs =
    300;  // the car takes about this long to give the navigation voice its turn
const char kNotRunning[] = "He isn't running: turn on Start with the car in NBT Manager";

template <size_t N>
void put(char (&out)[N], const char* text) {
  snprintf(out, N, "%s", text);
}

void add_button(View* v, const char* label, bool off = false, bool on = false) {
  Button& b = v->buttons[v->button_count++];
  put(b.label, label);
  b.off = off;
  b.on = on;
}

void begin(View* v, Layout layout, const char* title, size_t focus) {
  memset(v, 0, sizeof(*v));
  v->layout = static_cast<uint8_t>(layout);
  v->focus = focus;
  put(v->title, title);
  v->footer_tone = kMuted;
}

void put_status(const Shown& s, View* v) {
  v->status_tone = kWarn;
  if (s.said.now) {
    put(v->status, "Talking");
    v->status_tone = kAccent;
  } else if (!s.service) {
    put(v->status, s.asked_service ? "Not running" : "Checking");
    if (!s.asked_service) v->status_tone = kMuted;
  } else if (s.talk == kTalkOff) {
    put(v->status, "Talk is off in Settings");
  } else if (!s.car->granted()) {
    put(v->status, "No car data");
  } else if (s.quiet) {
    put(v->status, "Quiet until you park");
  } else {
    put(v->status, s.talk == kTalkWarnings ? "Warnings only" : "Listening");
    v->status_tone = kGood;
  }
}

/* Why he does not say a word about the driving; NULL: he does. */
const char* why_silent(const Shown& s) {
  return !s.service           ? kNotRunning
         : s.talk == kTalkOff ? "He is silent already: Talk is off in Settings"
         : !s.car->granted()  ? "He has nothing to say without car data"
                              : NULL;
}

uint8_t gauge_tone(int id, double v) {
  switch (id) {
    case kOil:
      return v < 80 ? kCold : v >= 130 ? kHot : kGood;
    case kEngine:
      return v < 70 ? kCold : v >= 118 ? kHot : kGood;
    case kFuel:
      return v <= 8 ? kWarn : kGood;
    case kOutside:
      return v <= 3 ? kCold : v >= 35 ? kWarn : kGood;
  }
  return kPlain;
}

void put_gauge(const Shown& s, int id, double low, double high, Gauge* g) {
  const Reading& r = s.car->reading(id);
  put(g->name, kReadings[id].name);
  g->tone = kMuted;
  if (!s.car->granted()) return put(g->value, "No data");
  reading_text(static_cast<ReadingId>(id), r, s.units, g->value, sizeof(g->value));
  if (!r.known) return;
  const double level = (r.raw - low) / (high - low) * 1000;
  g->level = static_cast<uint16_t>(level < 0 ? 0 : level > 1000 ? 1000 : level);
  if (s.awake) g->tone = gauge_tone(id, r.raw);
}

void put_words(const Shown& s, View* v) {
  const Said& said = s.said;
  v->home.face = said.now                        ? kTalkingFace
                 : !s.service                    ? kOffFace
                 : s.quiet || s.talk == kTalkOff ? kQuietFace
                                                 : kReadyFace;
  v->home.under_tone = kMuted;
  put(v->home.under, "Can't see the road ahead");
  if (said.line.words) {
    put(v->home.words, said.line.words);
    memcpy(v->home.wave, said.wave, sizeof(v->home.wave));
    const uint64_t passed = s.now > said.at ? s.now - said.at : 0;
    if (said.now) {
      v->home.talking = true;
      const uint64_t length = said.line.count * 1000ull / kVoiceRate + 1;
      const uint64_t bars =
          passed > kSoundAfterMs ? (passed - kSoundAfterMs) * kWaveBars / length : 0;
      // In steps of three: each one draws the page again.
      v->home.played = static_cast<uint8_t>(bars >= kWaveBars ? static_cast<uint64_t>(kWaveBars)
                                                              : bars / 3 * 3 + 1);
      return;
    }
    const bool unsure = said.how == kDropped || said.how == kNoMixer || said.how == kNoAnswer;
    put(v->home.label, unsure ? "Unconfirmed" : "Last said");
    v->home.played = kWaveBars;
    if (passed < 60000)
      put(v->home.when, "Just now");
    else if (passed < 3600000)
      snprintf(v->home.when, sizeof(v->home.when), "%u min ago",
               static_cast<unsigned>(passed / 60000));
    else
      snprintf(v->home.when, sizeof(v->home.when), "%u h ago",
               static_cast<unsigned>(passed / 3600000));
    if (unsure) {
      put(v->home.under, spoken_text(said.how));
      v->home.under_tone = kWarn;
    }
    return;
  }
  // Nothing said yet: why not, and what helps.
  if (!s.service) {
    put(v->home.words, s.asked_service ? "Off duty" : "Looking for him");
    if (s.asked_service) put(v->home.hint, "Turn on Start with the car in NBT Manager");
  } else if (s.talk == kTalkOff) {
    put(v->home.words, "Lips sealed");
    put(v->home.hint, "Talk about my driving is off in NBT Manager's settings");
  } else if (!s.car->granted()) {
    put(v->home.words, "This car tells me nothing");
    put(v->home.hint, "Without car data he can't comment on your driving");
  } else if (s.quiet) {
    put(v->home.words, "Lips sealed");
  } else {
    put(v->home.words, "Strapped in and ready");
    for (int i = 0; i < kWaveBars; ++i) {  // a wave at rest; a flat line while he is silent
      static const uint8_t kRest[] = {10, 24, 44, 30, 60, 38, 20, 34, 52, 26};
      const int from_end = i < kWaveBars / 2 ? i : kWaveBars - 1 - i;
      v->home.wave[i] = static_cast<uint8_t>(kRest[i % 10] * from_end / 12);
    }
  }
}

}  // namespace

void view_home(const Shown& s, size_t focus, View* v) {
  begin(v, kHomeLayout, "CoDriver", focus);
  put_status(s, v);
  put_words(s, v);
  put_gauge(s, kOil, 20, 150, &v->home.gauges[0]);
  put_gauge(s, kEngine, 20, 130, &v->home.gauges[1]);
  put_gauge(s, kFuel, 0, 60, &v->home.gauges[2]);
  put_gauge(s, kOutside, -20, 45, &v->home.gauges[3]);
  const char* const silent = why_silent(s);
  const bool quiet = s.quiet && !silent;
  add_button(v, quiet ? "Talk again" : "Quiet", silent != NULL, quiet);
  add_button(v, "Hear a line");
  add_button(v, "Last drive", !s.drive);
  add_button(v, "Car test");
  switch (focus) {
    case kHomeQuiet:
      put(v->footer, silent  ? silent
                     : quiet ? "He starts talking again"
                             : "Nothing but engine warnings until you park");
      break;
    case kHomeHear:
      put(v->footer, s.waiting != kCueCount ? "In a moment" : "Plays his lines one by one");
      break;
    case kHomeDrive:
      if (s.drive)
        snprintf(v->footer, sizeof(v->footer), "%d minute%s in numbers", s.drive->minutes,
                 s.drive->minutes == 1 ? "" : "s");
      else
        put(v->footer, "No drive yet");
      break;
    case kHomeTest:
      put(v->footer, "The sound, and what the car tells him");
      break;
  }
  put(v->keys, "BACK: close");
}

void view_welcome(const Shown& s, size_t focus, View* v) {
  begin(v, kWelcomeLayout, "Welcome to CoDriver", focus);
  if (s.said.now) {
    put(v->status, "Talking");
    v->status_tone = kAccent;
  }
  put_words(s, v);
  if (!s.said.line.words) {
    put(v->home.words, "Welcome aboard");
    v->home.hint[0] = 0;
  }
  // He is awake here, whatever the background does.
  if (!s.said.now) v->home.face = kReadyFace;
  put(v->steps[0], "Heard nothing? Turn the volume up while he talks.");
  put(v->steps[1], "Turn on Start with the car in NBT Manager, or he sleeps through your drives.");
  add_button(v, "Let's go");
  add_button(v, "Say it again");
  put(v->footer, "He only knows what has happened: never drive by his words");
  put(v->keys, "BACK: skip");
}

void view_test(const Shown& s, size_t focus, View* v) {
  begin(v, kTestLayout, "Car test", focus);
  // How the radio check went, and nothing else: it is what the test asks.
  if (s.waiting != kCueCount) {
    put(v->status, "In a moment");
    v->status_tone = kMuted;
  } else if (s.talking) {
    put(v->status, "Talking");
    v->status_tone = kAccent;
  } else if (s.spoken != kNotYet) {
    put(v->status, spoken_text(s.spoken));
    v->status_tone = s.spoken == kAsNavigation ? kGood : kWarn;
  }
  for (int i = 0; i < kReadingCount; ++i) {
    const Reading& r = s.car->reading(i);
    Cell& c = v->cells[i];
    put(c.name, kReadings[i].name);
    c.tone = kMuted;
    if (!s.car->granted()) {
      put(c.value, "No data");
      c.tone = kWarn;
      continue;
    }
    reading_text(static_cast<ReadingId>(i), r, s.units, c.value, sizeof(c.value));
    if (r.known) {
      snprintf(c.raw, sizeof(c.raw), "Car: %.1f", r.raw);
      if (s.awake) c.tone = kGood;
    } else if (r.refused) {  // its number, when it gave one
      double number;
      if (json_number(s.car->text(i), kReadings[i].key, &number))
        snprintf(c.raw, sizeof(c.raw), "Car: %.0f", number);
      c.tone = kWarn;
    }
  }
  Cell& back = v->cells[kReadingCount];
  put(back.name, "Background");
  if (s.service)
    snprintf(back.value, sizeof(back.value), "On, %u min", s.service_minutes);
  else
    put(back.value, s.asked_service ? "Not running" : "Checking");
  back.tone = s.service ? kGood : s.asked_service ? kWarn : kMuted;
  add_button(v, "Radio check");
  add_button(v, "Talk in 30 s", !s.service || s.talk == kTalkOff);
  add_button(v, "Journal");
  add_button(v, "Back");
  if (s.seconds_left >= 0) {
    snprintf(v->footer, sizeof(v->footer), "He talks in %d s: open maps or music now",
             s.seconds_left);
    v->footer_tone = kAccent;
  } else if (focus == kTestCheck) {
    put(v->footer, "He says one line: listen for it over the music");
  } else if (focus == kTestLater) {
    put(v->footer, !s.service           ? kNotRunning
                   : s.talk == kTalkOff ? "Not now: Talk is off in Settings"
                                        : "Time to open maps or music and hear him there");
  } else if (focus == kTestJournal) {
    put(v->footer, "All he said and saw, with the time");
  } else if (!s.awake) {
    put(v->footer, "The car's values are not changing: is it asleep?");
  }
  put(v->keys, "BACK: home");
}

void view_drive(const Memory& m, View* v) {
  begin(v, kDriveLayout, "Last drive", 0);
  const DriveRecord& d = m.drives[m.count - 1];
  const char* const unknown = "Not reported";
  Tile* t = v->tiles;
  put(t[0].name, "Smoothness");
  put(t[1].name, "Hardest corner");
  put(t[2].name, "Top revs");
  put(t[3].name, "Time");
  put(t[4].name, "Firm corners");
  put(t[5].name, "Big stops");
  for (int i = 0; i < kTiles; ++i) t[i].level = -1;
  if (d.score < 0) {
    put(t[0].value, d.side < 0 ? unknown : "Too short to say");
  } else {
    snprintf(t[0].value, sizeof(t[0].value), "%d", d.score);
    put(t[0].unit, "of 10");
    t[0].level = static_cast<int16_t>(d.score * 100);
  }
  if (d.side < 0) {
    put(t[1].value, unknown);
  } else {
    snprintf(t[1].value, sizeof(t[1].value), "%.2f", d.side / 980.665);
    put(t[1].unit, "g");
    t[1].level = static_cast<int16_t>(d.side > 1000 ? 1000 : d.side);  // full at 10 m/s2
  }
  if (d.revs < 0) {
    put(t[2].value, unknown);
  } else {
    snprintf(t[2].value, sizeof(t[2].value), "%d", d.revs);
    put(t[2].unit, "rpm");
    t[2].level = static_cast<int16_t>(d.revs > 7000 ? 1000 : d.revs / 7);
  }
  snprintf(t[3].value, sizeof(t[3].value), "%d", d.minutes);
  put(t[3].unit, "min");
  if (d.corners < 0) {
    put(t[4].value, unknown);
  } else {
    snprintf(t[4].value, sizeof(t[4].value), "%d", d.corners);
    put(t[4].unit, d.corners == 1 ? "corner" : "corners");
  }
  snprintf(t[5].value, sizeof(t[5].value), "%d", d.stops);
  put(t[5].unit, d.stops == 1 ? "stop" : "stops");
  size_t at = kTrend;
  for (size_t i = m.count; i-- && at;)
    if (m.drives[i].score > 0) v->trend[--at] = static_cast<uint8_t>(m.drives[i].score);
  add_button(v, "Back");
  snprintf(v->status, sizeof(v->status), "%u %s together", m.total,
           m.total == 1 ? "drive" : "drives");
  v->status_tone = kMuted;
  put(v->footer, "As the car's sensors tell it");
  put(v->keys, "BACK: home");
}

void view_journal(const Journal& j, size_t focus, View* v) {
  begin(v, kJournalLayout, "Journal", focus);
  v->journal.total = j.count;
  // The cursor in the middle, but no empty rows at the ends.
  size_t first = focus > kJournalInSight / 2 ? focus - kJournalInSight / 2 : 0;
  if (first + kJournalInSight > j.count)
    first = j.count > kJournalInSight ? j.count - kJournalInSight : 0;
  v->journal.first = first;
  for (size_t i = first; i < j.count && i < first + kJournalInSight; ++i)
    v->journal.rows[v->journal.count++] = j.rows[i];
  if (focus < j.count) {
    put(v->journal.full, j.rows[focus].text);
    put(v->journal.when, j.rows[focus].when);
    snprintf(v->status, sizeof(v->status), "%u of %u", static_cast<unsigned>(focus + 1),
             static_cast<unsigned>(j.count));
    v->status_tone = kMuted;
  }
  put(v->footer, j.count ? "The whole line is beside the list" : "He writes down what he says");
  put(v->keys, "BACK: car test");
}

}  // namespace crew
