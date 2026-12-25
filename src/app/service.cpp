// SPDX-License-Identifier: MPL-2.0
/* What goes on while maps or music are on the screen: the co-driver watches the
 * drive and talks about it, and what was seen and said is written down. */
#include "app/service.hpp"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app/phone.hpp"
#include "app/speaker.hpp"
#include "core/codriver.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/log.hpp"

namespace crew {

namespace {

const uint64_t kLatestMs = 60000;  // a wish further off than this is not one
const uint64_t kDriveMs = 60000;   // moving for less than this is no drive to look back on
const uint64_t kWishEveryMs = 500;
const uint64_t kSaveAgainMs = 30000;  // between tries at a save that failed
const uint64_t kSleptMs = 30000;      // this long without news: the car slept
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
  void note_values(uint64_t now, Units units) {
    for (int i = 0; i < kReadingCount; ++i) {
      const Reading& r = car_.reading(i);
      const double step = i == kFuel ? 5 : i >= kDriveMode ? 1 : 10;
      if (!r.known) continue;
      if (told_[i]) {
        if (i > kFuel && i < kDriveMode) continue;
        if (fabs(r.raw - noted_[i]) < step || now - told_at_[i] < kNoteEveryMs) continue;
      }
      char value[32], line[96];
      reading_text(static_cast<ReadingId>(i), r, units, value, sizeof(value));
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

/* After a drive: its numbers into the journal and the memory, and the last
 * words that the memory gives. True when the memory changed. */
bool note_trip(Codriver& codriver, const CarTime& time, const Link& link, Memory* memory) {
  Codriver::Trip trip;
  if (!codriver.take_trip(&trip)) return false;
  char line[160];
  int n = snprintf(line, sizeof(line), "Drive: %u min", static_cast<unsigned>(trip.driving_ms / 60000));
  if (trip.score >= 0) n += snprintf(line + n, sizeof(line) - n, ", smooth %d/10", trip.score);
  if (trip.side_known) n += snprintf(line + n, sizeof(line) - n, ", side %.2f to %.2f", trip.side_min, trip.side_max);
  if (trip.wheel_known) n += snprintf(line + n, sizeof(line) - n, ", wheel %.0f to %.0f", trip.wheel_min, trip.wheel_max);
  if (trip.revs_known) snprintf(line + n, sizeof(line) - n, ", %.0f rpm", trip.revs_max);
  link.note(line);
  if (trip.moving_ms < kDriveMs) return false;  // only moved the car
  DriveRecord d;
  d.minutes = static_cast<int>(trip.driving_ms / 60000);
  d.corners = trip.side_known ? static_cast<int>(trip.corners) : -1;
  d.stops = static_cast<int>(trip.stops);
  d.side = trip.side_known ? static_cast<int>(fmax(-trip.side_min, trip.side_max) * 100 + 0.5) : -1;
  d.revs = trip.revs_known ? static_cast<int>(trip.revs_max) : -1;
  d.score = trip.score;
  d.when = minutes_of(time);
  codriver.set_closing(look_back(*memory, d));
  remember(d, memory);
  return true;
}

Talk take_settings(const nbt::app::Lifecycle& lifecycle, Codriver& codriver, Speaker& speaker) {
  const Talk talk = talk_from(lifecycle.settings().get("talk", "normal"));
  codriver.set_talk(talk);
  speaker.set_manner(mood_from(lifecycle.settings().get("mood", "cheeky")),
                     units_from(lifecycle.settings().get("units", "imperial")));
  return talk;
}

/* The drives on flash. A history that could not be read is never written over,
 * and a write that fails is tried again. */
class History {
 public:
  History(const Link& link, const Memory& memory) : link_(link), memory_(memory), unsaved_(false), blocked_(false), tried_at_(0) {}
  void load(Memory* memory) {
    if (link_.load_memory(memory) != kUnreadable) return;
    blocked_ = !link_.set_aside_drives();
    link_.note(blocked_ ? "The earlier drives could not be read or set aside: new ones wait"
                        : "The earlier drives could not be read: kept as drives.unread");
  }
  void changed() {
    unsaved_ = true;
    tried_at_ = 0;
  }
  void save(uint64_t now, bool last = false) {
    if (!unsaved_ || (!last && tried_at_ && now - tried_at_ < kSaveAgainMs)) return;
    const bool first = !tried_at_;
    tried_at_ = now;
    if (blocked_) {
      Memory* const there = new Memory();
      blocked_ = link_.load_memory(there) != kNothingStored && !link_.set_aside_drives();
      delete there;
    }
    if (!blocked_ && link_.put_memory(memory_)) unsaved_ = false;
    else if (first) link_.note("The drive could not be saved yet: trying again");
  }

 private:
  const Link& link_;
  const Memory& memory_;
  bool unsaved_, blocked_;
  uint64_t tried_at_;
};

const char* state_text(Talk talk, bool quiet) {
  return talk == kTalkOff ? "Talk is off in the settings" : quiet ? "Quiet until you park" : talk == kTalkWarnings ? "Warnings only" : "Listening";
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
  OilWarm oil;
  Speaker speaker(link, "words", "words-screen");
  speaker.keep_turns();
  Memory* const memory = new Memory();  // kept until the end; too large for the stack
  History history(link, *memory);
  history.load(memory);
  Phone* const phone = new Phone();
  nbt::app::log_info("phone page %s", phone->start() ? "available" : "not granted");
  Talk talk = take_settings(lifecycle, codriver, speaker);
  uint64_t speak_at = 0, wish_at = 0;
  Pair answer = {0, started, 0};
  bool oil_due = false;
  CarTime seen = car.time();  // when the car was last awake: a drive that its sleep ended was over then
  uint64_t awake_at = 0;
  uint64_t mute_id = 0;
  while (!lifecycle.stopping()) {
    const uint64_t now = nbt::app::monotonic_ms();
    Pair wish;
    const bool due_look = !wish_at || now - wish_at >= kWishEveryMs;
    if (due_look) wish_at = now;
    bool reply = false;
    Pair mute;  // its own file: a wish that comes right after cannot replace it
    if (due_look && link.get("mute", &mute) && mute.id != mute_id) {
      mute_id = mute.id;
      if (mute.id >= started) {
        codriver.set_quiet(mute.extra == kWishQuiet);
        if (mute.extra == kWishQuiet) speak_at = 0;
      }
    }
    if (due_look && link.get("request", &wish) && wish.id != answer.id) {
      answer.id = wish.id;
      reply = true;
      if (wish.id >= started) {  // else from before this service, or before the head unit started
        if (wish.extra == kWishTalk && wish.value >= now && wish.value - now <= kLatestMs) speak_at = wish.value;
      }
    }
    // Without news the values are old ones: as if nobody had looked.
    if (car.look(now) && car.awake(now)) {
      watch.note_values(now, units_from(lifecycle.settings().get("units", "imperial")));
      if (oil.sample(car.reading(kOil), now)) oil_due = true;
      codriver.set_start(car.hour(), greeting(*memory, car.time()));
      const Cue due = codriver.sample(car.readings(), now, speaker.busy() || speaker.other_busy(now));
      if (due != kCueCount && !speaker.say(due, now)) codriver.failed(due, now, true);
      if (note_trip(codriver, seen, link, memory)) {
        history.changed();
        phone->renew();
      }
      // After a sleep the date from before it says nothing about the next drive.
      if (awake_at && now - awake_at > kSleptMs) seen = CarTime();
      awake_at = now;
      if (car.time().known) seen = car.time();
    }
    history.save(now);
    // "Oil's warm" can wait for its turn.
    if (oil_due && (!codriver.wanted(kOilWarm) || !car.awake(now) || !OilWarm::warm(car.reading(kOil)))) oil_due = false;
    if (oil_due && codriver.has_room(now) && speaker.say(kOilWarm, now)) {
      oil_due = false;
      codriver.spoke(now);
    }
    if (speak_at && (talk == kTalkOff || now > speak_at + kLatestMs)) speak_at = 0;  // nobody expects it now
    if (speak_at && now >= speak_at && speaker.say(kBackground, now)) {
      speak_at = 0;
      codriver.spoke(now);
    }
    if (answer.extra != static_cast<unsigned>(codriver.quiet())) reply = true;
    answer.extra = codriver.quiet();
    if (reply) phone->renew();  // quiet or not
    if (reply && !link.put("answer", answer)) nbt::app::log_info("the answer could not be written");
    if (speaker.pump(now)) {
      char line[192];
      snprintf(line, sizeof(line), "%s: \"%s\"", spoken_text(speaker.last()), speaker.words());
      link.note(line);
      phone->renew();
      nbt::app::log_info("%s", line);
      if (speaker.last() == kDropped || speaker.last() == kNoMixer) {
        codriver.failed(speaker.cue(), now, speaker.last() == kDropped);
        if (speaker.cue() == kOilWarm) oil_due = true;
      }
    }
    bool changed = false;
    lifecycle.tick(now, "Running", &changed);
    if (changed) {
      apply_settings(lifecycle);
      talk = take_settings(lifecycle, codriver, speaker);
      phone->renew();
    }
    phone->update(*memory, link, state_text(talk, codriver.quiet()), now);
    const timespec rest = {0, (speaker.busy() ? 50 : 100) * 1000000L};
    nanosleep(&rest, NULL);
  }
  codriver.end_drive();
  if (note_trip(codriver, seen, link, memory)) history.changed();
  history.save(nbt::app::monotonic_ms(), true);
  phone->last(*memory, link, "He isn't running");
  delete phone;
  delete memory;
  lifecycle.close_fds();
  return 0;
}

}  // namespace crew
