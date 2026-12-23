// SPDX-License-Identifier: MPL-2.0
/* What goes on while maps or music are on the screen: it watches the oil, says
 * when it is warm, says a line when the screen asked for one, and writes down
 * what it saw. */
#include "app/service.hpp"

#include <math.h>
#include <stdio.h>
#include <time.h>

#include "app/speaker.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/log.hpp"

namespace crew {

namespace {

const uint64_t kLatestMs = 60000;  // a wish further off than this is not one

class Watch {
 public:
  Watch(const Car& car, const Link& link) : car_(car), link_(link) {
    for (int i = 0; i < kReadingCount; ++i) {
      told_[i] = false;
      noted_[i] = 0;
    }
  }
  /* The first value of each, then each step of 10 degrees or 5 litres. */
  void note_values() {
    for (int i = 0; i < kReadingCount; ++i) {
      const Reading& r = car_.reading(i);
      const double step = i == kFuel ? 5 : 10;
      if (!r.known || (told_[i] && fabs(r.raw - noted_[i]) < step)) continue;
      char value[32], line[96];
      reading_text(static_cast<ReadingId>(i), r, value, sizeof(value));
      snprintf(line, sizeof(line), "%s %s (car says %.1f)", kReadings[i].name, value, r.raw);
      link_.note(line);
      told_[i] = true;
      noted_[i] = r.raw;
    }
  }

 private:
  const Car& car_;
  const Link& link_;
  bool told_[kReadingCount];
  double noted_[kReadingCount];
};

}  // namespace

int run_service(nbt::app::Lifecycle& lifecycle, Car& car, const Link& link) {
  nbt::app::log_info("ready, service, caps %s", lifecycle.bridge_caps());
  if (!lifecycle.send_ready()) return 1;
  const uint64_t started = nbt::app::monotonic_ms();
  link.note("Background started");
  Watch watch(car, link);
  OilWarm oil;
  Speaker speaker;
  uint64_t answered = 0, speak_at = 0;
  bool oil_due = false;
  while (!lifecycle.stopping()) {
    const uint64_t now = nbt::app::monotonic_ms();
    Pair wish;
    if (link.get("request", &wish) && wish.id != answered) {
      answered = wish.id;
      // One from before this service, or before the head unit started, is over.
      if (wish.value >= now && wish.value - now <= kLatestMs) speak_at = wish.value;
      const Pair reply = {wish.id, started};
      if (!link.put("answer", reply)) nbt::app::log_info("the answer could not be written");
    }
    if (car.look(now)) {
      watch.note_values();
      if (oil.sample(car.reading(kOil), now)) oil_due = true;
    }
    if (oil_due && speaker.say(kOilWarm, now)) oil_due = false;
    if (speak_at && now >= speak_at && speaker.say(kBackground, now)) speak_at = 0;
    if (speaker.pump(now)) {
      char line[96];
      snprintf(line, sizeof(line), "Background said \"%s\": %s",
               speaker.clip() == kOilWarm ? "Oil's warm" : "Talking", spoken_text(speaker.last()));
      link.note(line);
      nbt::app::log_info("%s", line);
    }
    bool changed = false;
    lifecycle.tick(now, "Running", &changed);
    if (changed) apply_settings(lifecycle);
    const timespec rest = {0, (speaker.busy() ? 50 : 200) * 1000000L};
    nanosleep(&rest, NULL);
  }
  lifecycle.close_fds();
  return 0;
}

}  // namespace crew
