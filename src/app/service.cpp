// SPDX-License-Identifier: MPL-2.0
/* What goes on while maps or music are on the screen: the co-driver watches the
 * drive and talks about it, and what was seen and said is written down. */
#include "app/service.hpp"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app/speaker.hpp"
#include "core/codriver.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/log.hpp"

namespace crew {

namespace {

const uint64_t kLatestMs = 60000;  // a wish further off than this is not one
const uint64_t kDriveMs = 60000;   // moving for less than this is no drive to look back on
const uint64_t kWishEveryMs = 500;
const uint64_t kNoteEveryMs = 10000;  // for one value: the journal is on flash

class Watch {
 public:
  Watch(const Car& car, const Link& link) : car_(car), link_(link) {
    for (int i = 0; i < kReadingCount; ++i) {
      told_[i] = false;
      told_at_[i] = 0;
      noted_[i] = 0;
    }
  }
  /* The first value of each; then each step of 10 degrees or 5 litres, and each
   * change of the drive mode and the stability control. */
  void note_values(uint64_t now) {
    for (int i = 0; i < kReadingCount; ++i) {
      const Reading& r = car_.reading(i);
      const double step = i == kFuel ? 5 : i >= kDriveMode ? 1 : 10;
      if (!r.known) continue;
      if (told_[i]) {
        if (i > kFuel && i < kDriveMode) continue;
        if (fabs(r.raw - noted_[i]) < step || now - told_at_[i] < kNoteEveryMs) continue;
      }
      char value[32], line[96];
      reading_text(static_cast<ReadingId>(i), r, value, sizeof(value));
      snprintf(line, sizeof(line), "%s %s (car says %.1f)", kReadings[i].name, value, r.raw);
      link_.note(line);
      told_[i] = true;
      told_at_[i] = now;
      noted_[i] = r.raw;
    }
  }

 private:
  const Car& car_;
  const Link& link_;
  bool told_[kReadingCount];
  uint64_t told_at_[kReadingCount];
  double noted_[kReadingCount];
};

void note_trip(Codriver& codriver, const Link& link) {
  Codriver::Trip trip;
  if (!codriver.take_trip(&trip)) return;
  char line[160];
  int n = snprintf(line, sizeof(line), "Drive: %u min", static_cast<unsigned>(trip.driving_ms / 60000));
  if (trip.side_known) n += snprintf(line + n, sizeof(line) - n, ", side %.2f to %.2f", trip.side_min, trip.side_max);
  if (trip.wheel_known) n += snprintf(line + n, sizeof(line) - n, ", wheel %.0f to %.0f", trip.wheel_min, trip.wheel_max);
  if (trip.revs_known) snprintf(line + n, sizeof(line) - n, ", %.0f rpm", trip.revs_max);
  link.note(line);
  if (trip.moving_ms < kDriveMs) return;  // only moved the car: the last drive stays
  DriveRecord d;
  d.minutes = static_cast<int>(trip.driving_ms / 60000);
  d.corners = trip.side_known ? static_cast<int>(trip.corners) : -1;
  d.stops = static_cast<int>(trip.stops);
  d.side = trip.side_known ? static_cast<int>(fmax(-trip.side_min, trip.side_max) * 100 + 0.5) : -1;
  d.revs = trip.revs_known ? static_cast<int>(trip.revs_max) : -1;
  if (!link.put_drive(d)) nbt::app::log_info("the drive could not be written");
}

/* For the screen: the line that begins now. */
void note_words(const Speaker& speaker, uint64_t now, const Link& link) {
  const Pair words = {now, static_cast<uint64_t>(speaker.cue()), static_cast<unsigned>(speaker.line())};
  (void)link.put("words", words);
}

}  // namespace

int run_service(nbt::app::Lifecycle& lifecycle, Car& car, const Link& link) {
  nbt::app::log_info("ready, service, caps %s", lifecycle.bridge_caps());
  if (!lifecycle.send_ready()) return 1;
  const uint64_t started = nbt::app::monotonic_ms();
  link.note("Background started");
  Watch watch(car, link);
  car.set_period(200);
  Codriver codriver;
  codriver.set_talk(talk_from(lifecycle.settings().get("talk", "normal")));
  OilWarm oil;
  Speaker speaker;
  uint64_t speak_at = 0, wish_at = 0;
  Pair answer = {0, started, 0};
  bool oil_due = false;
  while (!lifecycle.stopping()) {
    const uint64_t now = nbt::app::monotonic_ms();
    Pair wish;
    const bool due_look = !wish_at || now - wish_at >= kWishEveryMs;
    if (due_look) wish_at = now;
    bool reply = false;
    if (due_look && link.get("request", &wish) && wish.id != answer.id) {
      answer.id = wish.id;
      reply = true;
      if (wish.id >= started) {  // else from before this service, or before the head unit started
        if (wish.extra == kWishTalk && wish.value >= now && wish.value - now <= kLatestMs) speak_at = wish.value;
        if (wish.extra == kWishQuiet) codriver.set_quiet(true);
        if (wish.extra == kWishNoQuiet) codriver.set_quiet(false);
      }
    }
    bool said = false;
    // Without news the values are old ones: as if nobody had looked.
    if (car.look(now) && car.awake(now)) {
      watch.note_values(now);
      if (oil.sample(car.reading(kOil), now)) oil_due = true;
      codriver.set_hour(car.hour());
      const Cue due = codriver.sample(car.readings(), now, speaker.busy());
      if (due != kCueCount) said = speaker.say(due, now);
      note_trip(codriver, link);
    }
    // "Oil's warm" can wait for its turn.
    if (oil_due && !codriver.wanted(kOilWarm)) oil_due = false;
    if (oil_due && codriver.has_room(now) && speaker.say(kOilWarm, now)) {
      oil_due = false;
      said = true;
      codriver.spoke(now);
    }
    if (speak_at && now >= speak_at && speaker.say(kBackground, now)) {
      speak_at = 0;
      said = true;
      codriver.spoke(now);
    }
    if (said) note_words(speaker, now, link);
    if (answer.extra != static_cast<unsigned>(codriver.quiet())) reply = true;
    answer.extra = codriver.quiet();
    if (reply && !link.put("answer", answer)) nbt::app::log_info("the answer could not be written");
    if (speaker.pump(now)) {
      char line[192];
      snprintf(line, sizeof(line), "%s: \"%s\"", spoken_text(speaker.last()), speaker.words());
      link.note(line);
      nbt::app::log_info("%s", line);
      if (speaker.last() == kDropped || speaker.last() == kNoMixer) {
        codriver.failed(speaker.cue(), now);
        if (speaker.cue() == kOilWarm) oil_due = true;
      }
    }
    bool changed = false;
    lifecycle.tick(now, "Running", &changed);
    if (changed) {
      apply_settings(lifecycle);
      codriver.set_talk(talk_from(lifecycle.settings().get("talk", "normal")));
    }
    const timespec rest = {0, (speaker.busy() ? 50 : 100) * 1000000L};
    nanosleep(&rest, NULL);
  }
  codriver.end_drive();
  note_trip(codriver, link);
  lifecycle.close_fds();
  return 0;
}

}  // namespace crew
