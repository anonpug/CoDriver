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
  char line[128];
  snprintf(line, sizeof(line), "Drive: side %.2f to %.2f, wheel %.0f to %.0f, %.0f rpm", trip.side_min,
           trip.side_max, trip.wheel_min, trip.wheel_max, trip.revs_max);
  link.note(line);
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
  uint64_t answered = 0, speak_at = 0, wish_at = 0;
  bool oil_due = false;
  Cue due = kCueCount;
  while (!lifecycle.stopping()) {
    const uint64_t now = nbt::app::monotonic_ms();
    Pair wish;
    const bool due_look = !wish_at || now - wish_at >= kWishEveryMs;
    if (due_look) wish_at = now;
    if (due_look && link.get("request", &wish) && wish.id != answered) {
      answered = wish.id;
      // One from before this service, or before the head unit started, is over.
      if (wish.id >= started && wish.value >= now && wish.value - now <= kLatestMs) speak_at = wish.value;
      const Pair reply = {wish.id, started};
      if (!link.put("answer", reply)) nbt::app::log_info("the answer could not be written");
    }
    if (car.look(now)) {
      watch.note_values(now);
      if (oil.sample(car.reading(kOil), now)) oil_due = true;
      codriver.set_hour(car.hour());
      due = codriver.sample(car.readings(), now, speaker.busy());
      note_trip(codriver, link);
    }
    // At once or not at all: a remark is about this moment. The oil can wait.
    if (due != kCueCount) (void)speaker.say(due, now);
    due = kCueCount;
    const bool talks = strcmp(lifecycle.settings().get("talk", "normal"), "off") != 0;
    if (oil_due && !talks) oil_due = false;
    if (oil_due && codriver.quiet(now) && speaker.say(kOilWarm, now)) {
      oil_due = false;
      codriver.spoke(now);
    }
    if (speak_at && now >= speak_at && speaker.say(kBackground, now)) {
      speak_at = 0;
      codriver.spoke(now);
    }
    if (speaker.pump(now)) {
      char line[192];
      snprintf(line, sizeof(line), "%s: \"%s\"", spoken_text(speaker.last()), speaker.words());
      link.note(line);
      nbt::app::log_info("%s", line);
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
  codriver.end_trip();
  note_trip(codriver, link);
  lifecycle.close_fds();
  return 0;
}

}  // namespace crew
