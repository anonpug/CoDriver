// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>

#include "app/screen.hpp"
#include "app/speaker.hpp"
#include "app/voice.hpp"
#include "core/codriver.hpp"
#include "core/journal.hpp"
#include "core/link.hpp"
#include "core/memory.hpp"
#include "core/readings.hpp"

#define CHECK(x) \
  do { if (!(x)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

using namespace crew;

static void readings() {
  const char* both = "{\"temperature\":{\"engine\":93,\"oil\":84}}";
  CHECK(take_reading(kOil, both).known && take_reading(kOil, both).raw == 84);
  CHECK(take_reading(kEngine, both).raw == 93);
  CHECK(take_reading(kOutside, "{\"temperatureExterior\":-3.5}").raw == -3.5);
  CHECK(take_reading(kFuel, "{\"fuel\":{\"range\":120,\"reserve\":0,\"tanklevel\":12}}").raw == 12);
  // No value yet is not the same as a value that cannot be true.
  CHECK(!take_reading(kOil, NULL).known && !take_reading(kOil, NULL).refused);
  CHECK(take_reading(kOil, "{\"temperature\":{\"engine\":93,\"oil\":255}}").refused);
  CHECK(take_reading(kFuel, "{\"fuel\":{\"tanklevel\":65535}}").refused);
  CHECK(take_reading(kOil, "").refused && take_reading(kOil, "{\"oil\":").refused);
  CHECK(take_reading(kOil, "{\"oil\":\"84\"}").refused && take_reading(kOil, "{\"oil\":84").refused);
  char text[32];
  reading_text(kOil, take_reading(kOil, both), kImperial, text, sizeof(text));
  CHECK(!strcmp(text, "183 \xC2\xB0" "F"));
  reading_text(kFuel, take_reading(kFuel, "{\"tanklevel\":12}"), kImperial, text, sizeof(text));
  CHECK(!strcmp(text, "3.2 gal"));
  const char* const metric[][2] = {
      {"84 \xC2\xB0" "C", "{\"oil\":84}"}, {"12 L", "{\"tanklevel\":12}"},
      {"50 km/h", "{\"speedActual\":50}"}, {"-4 \xC2\xB0" "C", "{\"temperatureExterior\":-4}"}};
  const ReadingId ids[] = {kOil, kFuel, kSpeed, kOutside};
  for (int i = 0; i < 4; ++i) {
    char json[64];
    snprintf(json, sizeof(json), "{\"%s\":%s", kReadings[ids[i]].key, strchr(metric[i][1], ':') + 1);
    reading_text(ids[i], take_reading(ids[i], json), kMetric, text, sizeof(text));
    CHECK(!strcmp(text, metric[i][0]));
  }
  CHECK(units_from("metric") == kMetric && units_from("imperial") == kImperial && units_from("") == kImperial);
}

static Reading oil(double c) {
  const Reading r = {true, false, c};
  return r;
}

static void oil_warm() {
  const Reading none = {false, false, 0};
  OilWarm warm;
  CHECK(!warm.sample(oil(90), 0));  // warm from the start: nothing to say
  CHECK(!warm.sample(oil(0), 1000) && !warm.sample(oil(90), 2000));  // one odd value
  CHECK(!warm.sample(oil(20), 3000) && !warm.sample(none, 8000) && !warm.sample(oil(20), 14000));
  CHECK(!warm.sample(oil(90), 15000));  // the gap started the cold time anew
  CHECK(!warm.sample(oil(20), 20000) && !warm.sample(oil(64), 30000));
  CHECK(!warm.sample(oil(81.9), 40000) && warm.sample(oil(82), 41000));
  CHECK(!warm.sample(oil(95), 42000) && !warm.sample(oil(70), 43000) && !warm.sample(oil(82), 44000));
  CHECK(!warm.sample(oil(40), 50000) && !warm.sample(oil(40), 60000) && warm.sample(oil(83), 61000));
  // Warm after a time nobody saw: not a word.
  CHECK(!warm.sample(oil(20), 70000) && !warm.sample(oil(20), 81000) && !warm.sample(oil(90), 200000));
  // What waits to be said holds only while the oil is seen to be warm.
  CHECK(OilWarm::warm(oil(82)) && !OilWarm::warm(oil(81)) && !OilWarm::warm(none));
}

/* A drive: values go on until set again, looked at five times a second. */
struct Drive {
  Codriver codriver;
  Reading r[kReadingCount];
  unsigned long long now;
  unsigned long long busy_until;
  int said[kCueCount];
  Drive() : now(100000), busy_until(0) {
    memset(r, 0, sizeof(r));
    memset(said, 0, sizeof(said));
    set(kSpeed, 0);
    set(kSide, 0);
    set(kRevs, 800);
    set(kOil, 90);
    set(kGear, 5);
  }
  void set(ReadingId id, double v) {
    r[id].known = true;
    r[id].raw = v;
  }
  void run(double seconds) {
    for (int i = 0; i < seconds * 5; ++i, now += 200) {
      const Cue cue = codriver.sample(r, now, now < busy_until);
      if (cue != kCueCount) ++said[cue];
    }
  }
  /* To `speed` at an even rate, in whole km/h as the car gives it. */
  void to(double speed, double seconds) {
    const double from = r[kSpeed].raw;
    const int steps = static_cast<int>(seconds * 5);
    for (int i = 1; i <= steps; ++i) {
      set(kSpeed, static_cast<int>(from + (speed - from) * i / steps));
      run(0.2);
    }
  }
  int reports() const {
    int n = 0;
    for (int i = kReportTwo; i <= kReportTen; ++i) n += said[i];
    return n;
  }
  int total() const {
    int n = 0;
    for (int i = 0; i < kCueCount; ++i) n += said[i];
    return n;
  }
  void has_park() {
    set(kGear, 3);
    run(1);
    set(kGear, 5);
  }
  void rolling() {  // past the first "off we go" and the pause after it
    run(2);
    to(60, 12);
    run(30);
    CHECK(said[kStart] == 1 && total() == 1);
  }
};

static void driving() {
  {  // calm: pulling away, stopping and bends as usual
    Drive d;
    d.rolling();
    for (int i = 0; i < 4; ++i) {
      d.set(kSide, i % 2 ? 2.5 : -2.5);
      d.run(4);
      d.set(kSide, 0);
      d.to(0, 7);
      d.run(5);
      d.to(60, 9);
      d.run(10);
    }
    CHECK(d.total() == 1);
  }
  {  // a launch, then a hard stop
    Drive d;
    d.rolling();
    d.to(0, 8);
    d.run(5);
    d.to(60, 3);
    CHECK(d.said[kLaunch] == 1 && d.total() == 2);
    d.run(30);
    d.to(10, 3);
    CHECK(d.said[kBrake] == 1 && d.total() == 3);
  }
  {  // the car skips a beat: one odd speed is no braking and no launch
    Drive d;
    d.rolling();
    d.set(kSpeed, 0);
    d.run(0.2);
    d.set(kSpeed, 60);
    d.run(30);
    CHECK(d.total() == 1);
  }
  {  // corners either way, said on the way out, and a bump is not one
    Drive d;
    d.rolling();
    d.set(kSide, -4.5);
    d.run(2);
    CHECK(d.said[kCorner] == 0);
    d.set(kSide, -1);
    d.run(1);
    CHECK(d.said[kCorner] == 1);
    d.run(30);
    d.set(kSide, 7);
    d.run(2);
    d.set(kSide, 0);
    d.run(30);
    CHECK(d.said[kBigCorner] == 1 && d.total() == 3);
    d.set(kSide, 8);
    d.run(0.4);
    d.set(kSide, 0);
    d.run(5);
    CHECK(d.total() == 3);
  }
  {  // how often it talks
    const char* const settings[] = {"off", "rarely", "normal", "often"};
    int last = -1;
    for (int k = 0; k < 4; ++k) {
      Drive d;
      d.codriver.set_talk(talk_from(settings[k]));
      d.to(60, 12);
      for (int i = 0; i < 40; ++i) {
        d.set(kSide, 5);
        d.run(2);
        d.set(kSide, 0);
        d.run(3);
      }
      CHECK(k ? d.total() > last : d.total() == 0);
      last = d.total();
    }
  }
  {  // cold oil: only with revs, and not all the time
    Drive d;
    d.set(kOil, 30);
    d.rolling();
    d.set(kRevs, 4500);
    d.run(60);
    CHECK(d.said[kOilCold] == 1 && d.total() == 2);
    d.set(kOil, 90);
    d.run(180);
    CHECK(d.said[kOilCold] == 1);
  }
  {  // smooth for five minutes, then parked: the stage is over
    Drive d;
    d.rolling();
    d.set(kSide, 3);
    d.run(290);
    CHECK(d.said[kSmooth] == 1);
    d.to(0, 8);
    Codriver::Trip trip;
    CHECK(!d.codriver.take_trip(&trip));
    d.set(kGear, 3);
    d.run(20);
    CHECK(d.said[kReportTen] == 1 && d.said[kFinish] == 1 && d.codriver.take_trip(&trip) && !d.codriver.take_trip(&trip));
    CHECK(trip.score == 10);
    CHECK(trip.side_max == 3 && trip.side_min == 0 && trip.corners == 0 && trip.stops == 0);
    CHECK(trip.driving_ms > 330000 && trip.driving_ms < 345000);
    d.set(kGear, 5);
    d.to(40, 10);
    CHECK(d.said[kStart] == 2);
  }
  {  // the car says nothing
    Drive d;
    memset(d.r, 0, sizeof(d.r));
    d.run(1000);
    CHECK(d.total() == 0);
  }
}

/* What lasts, and the rarer moments. Each drive says its cue and nothing else. */
static void more_driving() {
  {  // traffic: five stops in a few minutes, once
    Drive d;
    d.rolling();
    for (int i = 0; i < 9; ++i) {
      d.to(0, 5);
      d.run(8);
      d.to(20, 5);
      d.run(8);
    }
    CHECK(d.said[kTraffic] == 1 && d.total() == 2);
  }
  {  // a jam that never gets above walking pace is traffic too, and no red light
    Drive d;
    d.has_park();
    d.rolling();
    d.to(0, 9);
    for (int i = 0; i < 20; ++i) {
      d.to(0, 3);
      d.run(10);
      d.to(8, 3);
      d.run(6);
    }
    CHECK(d.said[kTraffic] == 1 && d.total() == 2);
  }
  {  // the road is free again before he gets a word in
    Drive d;
    d.rolling();
    d.busy_until = d.now + 130000;
    for (int i = 0; i < 5; ++i) {
      d.to(0, 5);
      d.run(8);
      d.to(20, 5);
      d.run(8);
    }
    d.to(60, 10);
    d.run(60);
    CHECK(d.total() == 1);
  }
  {  // back and forth into a tight space: parking, not traffic
    Drive d;
    d.rolling();
    d.to(0, 8);
    for (int i = 0; i < 8; ++i) {
      d.set(kGear, i % 2 ? 5 : 2);
      d.to(7, 2);
      d.to(0, 2);
      d.run(2);
    }
    d.run(60);
    CHECK(d.said[kReverse] == 1 && d.said[kTraffic] == 0);
  }
  {  // moving up a little at a red light: still the same one
    Drive d;
    d.has_park();
    d.rolling();
    d.to(0, 8);
    for (int i = 0; i < 6; ++i) {
      d.run(40);
      d.to(5, 1);
      d.run(1);
      d.to(0, 1);
    }
    CHECK(d.total() == 1);
    for (int i = 0; i < 2; ++i) {
      d.run(100);
      d.to(5, 1);
      d.to(0, 1);
    }
    CHECK(d.said[kWaiting] == 1 && d.total() == 2);
  }
  {  // a long red light, once; the next one again; never in Park or without a gear
    Drive d;
    d.has_park();
    d.rolling();
    d.to(0, 8);
    d.run(70);
    CHECK(d.total() == 1);
    d.run(200);
    CHECK(d.said[kWaiting] == 1 && d.total() == 2);
    d.to(50, 10);
    d.to(0, 10);
    d.run(100);
    CHECK(d.said[kWaiting] == 2);
    d.to(50, 10);
    d.to(0, 10);
    d.r[kGear].known = false;
    d.run(200);
    d.set(kGear, 3);
    d.run(200);
    CHECK(d.said[kWaiting] == 2 && d.total() == 3);
  }
  {  // reverse, not when the lever only passes it
    Drive d;
    d.rolling();
    d.to(0, 8);
    d.set(kGear, 2);
    d.run(0.4);
    d.set(kGear, 5);
    d.run(5);
    CHECK(d.total() == 1);
    d.set(kGear, 2);
    d.run(10);
    CHECK(d.said[kReverse] == 1 && d.total() == 2);
  }
  {  // backing out of a parking space is not the start yet
    Drive d;
    d.set(kGear, 2);
    d.to(8, 3);
    d.to(0, 3);
    CHECK(d.said[kReverse] == 1 && d.total() == 1);
    d.set(kGear, 5);
    d.to(40, 10);
    CHECK(d.said[kStart] == 1 && d.total() == 2);
  }
  {  // another drive mode: the first value is none, and passing one is none
    Drive d;
    d.set(kDriveMode, 3);
    d.rolling();
    d.set(kDriveMode, 4);
    d.run(1);
    d.set(kDriveMode, 3);
    d.run(5);
    CHECK(d.total() == 1);
    d.set(kDriveMode, 5);
    d.run(30);
    CHECK(d.said[kMode] == 1 && d.total() == 2);
  }
  {  // high revs on warm oil
    Drive d;
    d.rolling();
    d.set(kRevs, 6200);
    d.run(2);
    CHECK(d.said[kHighRevs] == 1 && d.said[kOilCold] == 0 && d.total() == 2);
  }
  {  // a push on the move; the same gain over ten seconds is none
    Drive d;
    d.rolling();
    d.to(95, 10);
    CHECK(d.total() == 1);
    d.to(60, 15);
    d.to(100, 4);
    d.run(5);
    CHECK(d.said[kPush] == 1 && d.total() == 2);
  }
  {  // corner after corner
    Drive d;
    d.codriver.set_talk(kTalkOften);
    d.rolling();
    for (int i = 0; i < 4; ++i) {
      d.set(kSide, i % 2 ? 4.5 : -4.5);
      d.run(2);
      d.set(kSide, 0);
      d.run(8);
    }
    CHECK(d.said[kTwisty] == 1 && d.said[kCorner] == 3);
  }
  {  // a long straight at one speed, instead of the smooth remark
    Drive d;
    d.rolling();
    d.to(105, 15);
    d.run(245);
    CHECK(d.said[kCruise] == 1 && d.said[kSmooth] == 0);
    d.run(240);
    CHECK(d.said[kCruise] == 1);
  }
  {  // a bend in it, or high revs on the way: neither smooth nor straight for minutes
    Drive bend, revs;
    bend.rolling();
    bend.to(105, 15);
    bend.run(200);
    bend.set(kSide, 4);
    bend.run(2);
    bend.set(kSide, 0);
    bend.run(200);
    CHECK(bend.said[kCorner] == 1 && bend.total() == 2);
    bend.run(60);
    CHECK(bend.said[kCruise] == 1);
    revs.rolling();
    revs.run(200);
    revs.set(kRevs, 6000);
    revs.run(2);
    revs.set(kRevs, 2000);
    revs.run(250);
    CHECK(revs.said[kHighRevs] == 1 && revs.total() == 2);
    revs.run(60);
    CHECK(revs.said[kSmooth] == 1);
  }
  {  // low on fuel: once, until filled up; not for a moment's slosh
    Drive d;
    d.set(kFuel, 20);
    d.rolling();
    d.run(20);
    d.set(kFuel, 7);
    d.run(5);
    d.set(kFuel, 9);
    d.run(5);
    CHECK(d.total() == 1);
    d.set(kFuel, 7);
    d.run(120);
    CHECK(d.said[kLowFuel] == 1 && d.total() == 2);
    d.set(kFuel, 50);
    d.run(5);
    d.set(kFuel, 6);
    d.run(30);
    CHECK(d.said[kLowFuel] == 2);
  }
  {  // the weather, once a drive
    Drive cold, hot;
    cold.set(kOutside, 1);
    hot.set(kOutside, 38);
    cold.rolling();
    hot.rolling();
    cold.run(150);
    hot.run(150);
    CHECK(cold.said[kFreezing] == 1 && cold.total() == 2);
    CHECK(hot.said[kHotDay] == 1 && hot.total() == 2);
  }
  {  // a hot engine is said, again after five minutes, and keeps nothing else back
    Drive d;
    d.set(kEngine, 105);
    d.rolling();
    CHECK(d.said[kEngineHot] == 0);
    d.set(kEngine, 121);
    d.run(60);
    CHECK(d.said[kEngineHot] == 1);
    d.to(20, 3);
    CHECK(d.said[kBrake] == 1);
    d.run(300);
    CHECK(d.said[kEngineHot] == 2);
  }
  {  // two hours, then the long finish
    Drive d;
    d.rolling();
    d.run(3500);
    CHECK(d.said[kLongDrive] == 0);
    d.run(3700);
    CHECK(d.said[kLongDrive] == 2);
    d.to(0, 8);
    d.set(kGear, 3);
    d.run(12);
    CHECK(d.reports() == 1 && d.said[kLongFinish] == 1 && d.said[kFinish] == 0);
  }
  for (int off = 0; off < 2; ++off) {  // an hour that was over while he had to be silent: not told later
    Drive d;
    d.rolling();
    if (off) d.codriver.set_talk(kTalkOff);
    else d.codriver.set_quiet(true);
    d.run(2.5 * 3600);
    d.codriver.set_talk(kTalkNormal);
    d.codriver.set_quiet(false);
    d.run(1200);
    CHECK(d.said[kLongDrive] == 0);
    d.run(900);
    CHECK(d.said[kLongDrive] == 1);
  }
  {  // the first words go by the clock
    const int hours[] = {-1, 0, 3, 4, 8, 9, 21, 22};
    const Cue cues[] = {kStart, kNightStart, kNightStart, kMorningStart,
                        kMorningStart, kStart, kStart, kNightStart};
    for (int i = 0; i < 8; ++i) {
      Drive d;
      d.codriver.set_start(hours[i], kCueCount);
      d.to(40, 10);
      CHECK(d.said[cues[i]] == 1 && d.total() == 1);
    }
  }
}

/* What went wrong once, or could. */
/* What a drive does besides: parking, turning round, crawling, filling up. */
static void little_things() {
  {  // the third hard stop in five minutes, and again only after three more
    Drive d;
    d.rolling();
    for (int i = 0; i < 4; ++i) {
      d.to(60, 12);
      d.run(30);
      d.to(10, 3);
      d.run(5);
    }
    CHECK(d.said[kBrake] == 3 && d.said[kManyStops] == 1);
  }
  {  // he counts to three: when there was no room for it at the third, the fourth is none
    Drive d;
    d.rolling();
    for (int i = 0; i < 4; ++i) {
      d.to(60, 12);
      d.run(30);
      if (i == 2) d.busy_until = d.now + 8000;
      d.to(10, 3);
      d.run(5);
    }
    CHECK(d.said[kBrake] == 3 && d.said[kManyStops] == 0);
  }
  {  // three times backwards in a row
    Drive d;
    d.rolling();
    d.to(0, 9);
    for (int i = 0; i < 3; ++i) {
      d.set(kGear, 2);
      d.run(12);
      d.set(kGear, 5);
      d.run(15);
    }
    CHECK(d.said[kReverse] == 1 && d.said[kShuffle] == 1);
  }
  {  // turning round, not parking
    Drive d;
    d.rolling();
    d.set(kWheel, -480);
    d.run(5);  // too fast for it to be true
    d.set(kWheel, 0);
    CHECK(!d.said[kFullLock]);
    d.to(15, 8);
    d.set(kWheel, -480);
    d.run(1);
    d.set(kWheel, 100);
    d.run(10);
    CHECK(!d.said[kFullLock]);
    d.set(kWheel, 480);
    d.run(4);
    d.set(kWheel, 0);
    d.run(30);
    CHECK(d.said[kFullLock] == 1);
  }
  {  // crawling along, once in a while
    Drive d;
    d.rolling();
    d.to(8, 9);
    d.run(60);
    CHECK(!d.said[kCrawl]);
    d.run(200);
    CHECK(d.said[kCrawl] == 1);
  }
  {  // filled up, also with the gauge at nothing while the car wakes up
    Drive d;
    d.set(kFuel, 20);
    d.rolling();
    d.run(60);
    d.set(kFuel, 0);  // an odd value, and it sloshes
    d.run(1);
    d.set(kFuel, 25);
    d.run(10);
    d.set(kFuel, 20);
    d.run(10);
    d.to(0, 9);
    d.set(kFuel, 0);
    d.run(5);
    d.set(kFuel, 20);
    d.to(60, 12);
    d.run(60);
    CHECK(!d.said[kRefuel]);
    d.to(0, 9);
    d.set(kFuel, 50);
    d.run(5);
    d.to(60, 12);
    d.run(120);
    CHECK(d.said[kRefuel] == 1);
  }
  {  // a little fuel for the way home is no full tank
    Drive d;
    d.set(kFuel, 10);
    d.rolling();
    d.to(0, 9);
    d.set(kFuel, 25);
    d.run(60);
    d.to(60, 12);
    d.run(120);
    CHECK(d.said[kRefuel] == 0);
    d.to(0, 9);
    d.set(kFuel, 40);
    d.run(60);
    d.to(60, 12);
    d.run(120);
    CHECK(d.said[kRefuel] == 1);
  }
  {  // warnings only: a full tank that is not mentioned keeps no ice warning back, and is not brought up later
    Drive d;
    d.codriver.set_talk(kTalkWarnings);
    d.set(kFuel, 20);
    d.set(kOutside, 10);
    d.run(2);
    d.to(60, 12);
    d.run(60);
    d.to(0, 9);
    d.set(kFuel, 50);
    d.run(5);
    d.to(60, 12);
    d.run(60);
    d.set(kOutside, 1);
    d.run(60);
    CHECK(d.said[kFreezing] == 1 && d.total() == 1);
    d.codriver.set_talk(kTalkNormal);
    d.run(120);
    CHECK(!d.said[kRefuel]);
  }
  {  // midnight on the road
    Drive d;
    d.codriver.set_start(23, kCueCount);
    d.run(2);
    d.to(60, 12);
    d.run(120);
    d.codriver.set_start(0, kCueCount);
    d.run(120);
    CHECK(d.said[kMidnight] == 1);
    Drive later;  // and not when setting off after it
    later.codriver.set_start(0, kCueCount);
    later.run(2);
    later.to(60, 12);
    later.run(200);
    CHECK(!later.said[kMidnight]);
    Drive silent;  // nor half an hour late, when he had to be silent
    silent.codriver.set_start(23, kCueCount);
    silent.to(60, 12);
    silent.run(60);
    silent.codriver.set_quiet(true);
    silent.codriver.set_start(0, kCueCount);
    silent.run(1500);
    silent.codriver.set_quiet(false);
    silent.run(300);
    CHECK(!silent.said[kMidnight]);
  }
  {  // a very short drive; only moving the car is none
    Drive d;
    d.rolling();
    d.run(20);
    d.to(0, 9);
    d.set(kGear, 3);
    d.run(120);
    CHECK(d.said[kShortHop] == 1 && !d.reports() && !d.said[kFinish]);
    Drive moved;
    moved.run(2);
    moved.to(25, 6);
    moved.run(5);
    moved.to(0, 6);
    moved.set(kGear, 3);
    moved.run(120);
    CHECK(!moved.said[kShortHop]);
  }
}

static void corner_cases() {
  {  // a warning, a start and a finish wait for the line being said
    Drive d;
    d.busy_until = d.now + 12000;
    d.to(40, 10);
    CHECK(d.total() == 0);
    d.run(3);
    CHECK(d.said[kStart] == 1);
    d.busy_until = d.now + 15000;
    d.set(kEngine, 125);
    d.run(14);
    CHECK(d.said[kEngineHot] == 0);
    d.run(2);
    CHECK(d.said[kEngineHot] == 1);
    d.set(kEngine, 90);
    d.run(200);
    d.to(0, 8);
    d.busy_until = d.now + 6000;
    d.set(kGear, 3);
    d.run(5);
    CHECK(d.reports() == 0);
    d.run(5);
    CHECK(d.reports() == 1);
    d.run(5);
    CHECK(d.said[kFinish] == 1);
  }
  {  // but not for long: the first words do not come in the middle of a drive
    Drive d;
    d.busy_until = d.now + 40000;
    d.to(40, 10);
    d.run(60);
    CHECK(d.total() == 0);
  }
  {  // a corner is not said late
    Drive d;
    d.rolling();
    d.set(kSide, 5);
    d.run(2);
    d.busy_until = d.now + 3000;
    d.set(kSide, 0);
    d.run(20);
    CHECK(d.total() == 1);
  }
  {  // others talk too: a remark keeps its distance
    Drive d;
    d.rolling();
    CHECK(d.codriver.has_room(d.now));
    d.codriver.spoke(d.now);
    CHECK(!d.codriver.has_room(d.now));
    d.set(kRevs, 6500);
    d.run(20);
    CHECK(d.total() == 1);
    d.run(10);
    CHECK(d.said[kHighRevs] == 1);
  }
  {  // hours in Park are not hours at the wheel, and a new drive starts anew
    Drive d;
    d.rolling();
    d.to(0, 8);
    d.set(kGear, 3);
    d.run(3 * 3600);
    CHECK(d.total() == 2 && d.said[kShortHop] == 1);
    d.set(kGear, 5);
    d.to(40, 10);
    d.run(100);
    CHECK(d.said[kStart] == 2 && d.said[kLongDrive] == 0);
  }
  {  // the car slept: nothing from before counts
    Drive d;
    d.rolling();
    d.to(0, 8);
    d.set(kGear, 2);
    d.set(kEngine, 125);
    d.run(0.4);
    const int before = d.total();
    d.now += 8 * 3600000ull;
    d.run(0.4);
    CHECK(d.total() == before);
    d.set(kEngine, 40);
    d.set(kGear, 5);
    d.set(kSpeed, 0);
    d.run(5);
    d.to(40, 10);
    CHECK(d.said[kStart] == 2 && d.said[kEngineHot] == 0);
  }
  {  // no speed from the car: the warnings still work
    Drive d;
    d.r[kSpeed].known = false;
    d.set(kEngine, 125);
    d.run(10);
    CHECK(d.said[kEngineHot] == 1);
    d.set(kOil, 20);
    d.set(kRevs, 5000);
    d.run(10);
    CHECK(d.said[kOilCold] == 1 && d.total() == 2);
  }
  {  // no gear from the car: a long stop ends the drive
    Drive d;
    d.r[kGear].known = false;
    d.rolling();
    d.to(0, 8);
    d.run(900);
    d.to(40, 10);
    CHECK(d.said[kStart] == 2 && d.total() == 2);
  }
  {  // a gearbox without Park: a parked car is not waiting at a light
    Drive d;
    d.rolling();
    d.to(0, 8);
    d.run(900);
    CHECK(d.total() == 1);
    d.to(40, 10);
    CHECK(d.said[kStart] == 2 && d.total() == 2);
  }
  {  // the car wakes up and sets its mode: nobody pressed anything
    Drive d;
    d.set(kDriveMode, 0);
    d.run(3);
    d.set(kDriveMode, 3);
    d.run(30);
    CHECK(d.total() == 0);
  }
  {  // the program ends in the middle of a drive: its numbers are kept
    Drive d;
    d.rolling();
    Codriver::Trip trip;
    CHECK(!d.codriver.take_trip(&trip));
    d.codriver.end_drive();
    CHECK(d.codriver.take_trip(&trip) && !d.codriver.take_trip(&trip));
    d.codriver.end_drive();
    CHECK(!d.codriver.take_trip(&trip));
  }
  {  // the car slept and the first look after it is of the next drive: the last one's numbers stay
    Drive d;
    d.rolling();
    d.set(kSide, 5);
    d.run(2);
    d.set(kSide, 0);
    d.run(1);
    d.now += 3600000;
    d.set(kSide, 9);
    d.run(1);
    Codriver::Trip trip;
    CHECK(d.codriver.take_trip(&trip) && trip.side_max == 5 && trip.corners == 1);
  }
  {  // short drives do not add up to a long one, and each has its own numbers
    Drive d;
    Codriver::Trip trip;
    for (int i = 0; i < 4; ++i) {
      d.set(kGear, 5);
      d.set(kSide, 0);
      d.to(40, 10);
      d.set(kSide, i);
      d.run(80);
      d.to(0, 8);
      d.set(kGear, 3);
      d.run(30);
      CHECK(!d.codriver.take_trip(&trip));  // a moment in Park is no end yet
      d.run(40);
      CHECK(d.codriver.take_trip(&trip) && trip.side_max == i && trip.driving_ms < 110000);
    }
    CHECK(d.said[kStart] == 4 && d.said[kFinish] == 0);
  }
  {  // the engine goes off in Park after a short drive, and with it the values
    Drive d;
    d.rolling();
    d.to(0, 8);
    d.set(kGear, 3);
    d.run(20);
    d.now += 120000;
    d.set(kGear, 5);
    d.to(40, 10);
    CHECK(d.said[kStart] == 2);
  }
  {  // the speed goes before the lever is in Park: it is parked all the same
    Drive d;
    d.rolling();
    d.run(200);
    d.to(0, 8);
    d.r[kSpeed].known = false;
    d.run(2);
    Codriver::Trip trip;
    CHECK(!d.codriver.take_trip(&trip));
    d.set(kGear, 3);
    d.run(20);
    CHECK(d.reports() == 1 && d.said[kFinish] == 1 && d.codriver.take_trip(&trip) && trip.stops == 0);
  }
  {  // with talking off nothing is said, and a hot engine does not hide the drive
    Drive d;
    d.codriver.set_talk(kTalkOff);
    d.set(kEngine, 125);
    d.to(60, 10);
    d.run(300);
    d.to(0, 8);
    d.set(kGear, 3);
    d.run(1);
    Codriver::Trip trip;
    CHECK(d.total() == 0 && d.codriver.take_trip(&trip));
  }
  {  // what did not reach the speakers is said again, after a minute's rest
    Drive d;
    d.set(kFuel, 5);
    d.set(kEngine, 125);
    d.run(6);
    CHECK(d.said[kEngineHot] == 1);
    d.codriver.failed(kEngineHot, d.now);
    d.run(58);
    CHECK(d.total() == 1);
    d.run(4);
    CHECK(d.said[kEngineHot] == 2);
    d.set(kEngine, 90);
    d.to(60, 12);
    d.run(60);
    CHECK(d.said[kLowFuel] == 1);
    d.codriver.failed(kLowFuel, d.now);
    d.run(90);
    CHECK(d.said[kLowFuel] == 2);
  }
  {  // cut short: a warning is repeated soon
    Drive d;
    d.set(kEngine, 125);
    d.run(6);
    CHECK(d.said[kEngineHot] == 1);
    d.codriver.failed(kEngineHot, d.now, true);
    d.run(8);
    CHECK(d.total() == 1);
    d.run(4);
    CHECK(d.said[kEngineHot] == 2);
  }
}

/* The setting "warnings", and quiet until Park. */
static void restraint() {
  {  // only what the car needs him to say
    Drive d;
    d.codriver.set_talk(talk_from("warnings"));
    d.set(kOutside, 38);
    d.set(kFuel, 30);
    d.to(60, 3);
    d.run(120);
    d.set(kSide, 5);
    d.run(2);
    d.set(kSide, 0);
    d.run(400);
    d.set(kRevs, 6500);
    d.run(30);
    CHECK(d.total() == 0);
    d.set(kFuel, 5);
    d.run(30);
    CHECK(d.said[kLowFuel] == 1);
    d.set(kOil, 135);
    d.run(10);
    CHECK(d.said[kOilHot] == 1);
    d.set(kEngine, 125);
    d.run(10);
    CHECK(d.said[kEngineHot] == 1);
    d.set(kOil, 30);
    d.run(10);
    CHECK(d.said[kOilCold] == 1 && d.total() == 4);
    CHECK(!d.codriver.wanted(kOilWarm) && !d.codriver.wanted(kFinish) && d.codriver.wanted(kFreezing));
  }
  {  // hot oil: not for a moment, and again after five minutes
    Drive d;
    d.rolling();
    d.set(kOil, 131);
    d.run(4);
    d.set(kOil, 129);
    d.run(30);
    CHECK(d.said[kOilHot] == 0);
    d.set(kOil, 131);
    d.run(200);
    CHECK(d.said[kOilHot] == 1);
    d.run(200);
    CHECK(d.said[kOilHot] == 2);
  }
  {  // quiet to the end of the drive, the last words too; the next one is as always
    Drive d;
    d.rolling();
    d.codriver.set_quiet(true);
    d.set(kFuel, 5);
    d.run(400);
    CHECK(d.total() == 1);
    d.set(kEngine, 125);
    d.run(10);
    CHECK(d.said[kEngineHot] == 1);
    d.set(kEngine, 90);
    d.to(0, 8);
    d.set(kGear, 3);
    d.run(20);
    CHECK(!d.codriver.quiet() && d.total() == 2);
    d.set(kGear, 5);
    d.to(40, 10);
    CHECK(d.said[kStart] == 2);
  }
  {  // asked for before setting off: for the drive that follows, not for tomorrow's
    Drive d;
    d.set(kGear, 3);
    d.codriver.set_quiet(true);
    d.run(300);
    CHECK(d.codriver.quiet());
    d.set(kGear, 5);
    d.to(40, 10);
    CHECK(d.total() == 0);
    Drive e;
    e.set(kGear, 3);
    e.run(1);
    e.codriver.set_quiet(true);
    e.now += 8 * 3600000ull;
    e.run(1);
    CHECK(!e.codriver.quiet());
  }
}

/* The stage report and what follows it. */
static void reports() {
  {  // each hard stop costs; a drive too short has none
    int last = 11;
    for (int stops = 0; stops < 7; stops += 2) {
      Drive d;
      d.rolling();
      for (int i = 0; i < stops; ++i) {
        d.run(8);
        d.to(20, 2);
        d.run(2);
        d.to(60, 12);
      }
      d.run(200);
      d.to(0, 8);
      d.set(kGear, 3);
      d.run(8);
      Codriver::Trip trip;
      CHECK(d.codriver.take_trip(&trip) && static_cast<int>(trip.stops) == stops);
      CHECK(trip.score >= 2 && trip.score < last && d.said[kReportTwo + trip.score - 2] == 1);
      last = trip.score;
    }
    CHECK(last <= 4);
    Drive d;
    d.rolling();
    d.to(0, 8);
    d.codriver.end_drive();
    Codriver::Trip trip;
    CHECK(d.codriver.take_trip(&trip) && trip.score == -1);
  }
  {  // a car that never says the sideways pull: corners unknown, so no score
    Drive d;
    d.r[kSide].known = false;
    d.rolling();
    d.run(200);
    d.to(0, 8);
    d.codriver.end_drive();
    Codriver::Trip trip;
    CHECK(d.codriver.take_trip(&trip) && !trip.side_known && trip.score == -1);
  }
  {  // the same car in Park: the last words, and nothing out of place before them
    Drive d;
    d.r[kSide].known = false;
    d.rolling();
    d.run(200);
    const int before = d.total();
    d.to(0, 8);
    d.set(kGear, 3);
    d.run(30);
    CHECK(d.reports() == 0 && d.said[kFinish] == 1 && d.total() == before + 1);
  }
  for (int late = 0; late < 2; ++late) {  // the memory's words instead of the usual ones, also when told a moment later
    Drive d;
    d.rolling();
    d.run(200);
    d.to(0, 8);
    d.set(kGear, 3);
    if (late) d.run(0.4);
    else d.busy_until = d.now + 200, d.run(0.2);
    d.codriver.set_closing(kSmoother);
    d.run(20);
    CHECK(d.reports() == 1 && d.said[kSmoother] == 1 && d.said[kFinish] == 0);
    d.run(60);
    CHECK(d.total() == 3);
  }
  {  // off again: the last drive is no longer talked about
    Drive d;
    d.rolling();
    d.run(200);
    d.to(0, 8);
    d.set(kGear, 3);
    d.run(1);
    CHECK(d.reports() == 1);
    d.set(kGear, 5);
    d.to(40, 3);
    d.run(30);
    CHECK(d.said[kFinish] == 0 && d.said[kStart] == 2);
  }
  {  // talking rarely: the report alone. Quiet, off or warnings: nothing
    const char* const settings[] = {"rarely", "warnings", "off", "normal"};
    for (int k = 0; k < 4; ++k) {
      Drive d;
      d.codriver.set_talk(talk_from(settings[k]));
      d.to(60, 12);
      if (k == 3) d.codriver.set_quiet(true);
      d.run(260);
      d.to(0, 8);
      d.set(kGear, 3);
      d.run(40);
      CHECK(d.reports() == (k == 0) && d.said[kFinish] == 0);
    }
  }
  {  // the greeting takes the place of the hour's words
    Drive d;
    d.codriver.set_start(22, kChristmas);
    d.to(40, 10);
    CHECK(d.said[kChristmas] == 1 && d.total() == 1);
  }
}

static CarTime at(int year, int month, int day, int hour, int minute) {
  const CarTime t = {true, year, month, day, hour, minute};
  return t;
}

static void memories() {
  CarTime t = take_time("{\"time\":{\"hour\":22,\"minute\":5,\"second\":0,\"date\":23,\"month\":12,\"weekday\":3,\"year\":2026}}");
  CHECK(t.known && t.year == 2026 && t.month == 12 && t.day == 23 && t.hour == 22 && t.minute == 5);
  CHECK(minutes_of(t) == 29967725);  // date -u -d "2026-12-23 22:05" +%s, by 60
  CHECK(!take_time(NULL).known && !take_time("{\"hour\":5}").known && !take_time("{\"hour\":5,\"minute\":1,\"date\":0,\"month\":1,\"year\":2026}").known);
  Memory m;
  memset(&m, 0, sizeof(m));
  CHECK(greeting(m, at(2026, 12, 23, 9, 0)) == kCueCount && greeting(m, take_time(NULL)) == kCueCount);
  CHECK(greeting(m, at(2026, 12, 25, 9, 0)) == kChristmas && greeting(m, at(2027, 1, 1, 0, 10)) == kNewYear);
  CHECK(greeting(m, at(2027, 7, 4, 9, 0)) == kIndependence && greeting(m, at(2026, 10, 31, 9, 0)) == kHalloween);
  CHECK(greeting(m, at(2026, 11, 26, 9, 0)) == kThanksgiving && greeting(m, at(2027, 11, 25, 9, 0)) == kThanksgiving);
  CHECK(greeting(m, at(2027, 2, 14, 9, 0)) == kValentines && greeting(m, at(2027, 4, 1, 9, 0)) == kAprilFools);
  CHECK(greeting(m, at(2026, 12, 21, 8, 0)) == kMonday && greeting(m, at(2026, 12, 21, 13, 0)) == kCueCount);
  CHECK(greeting(m, at(2026, 12, 18, 17, 0)) == kFriday && greeting(m, at(2026, 12, 18, 9, 0)) == kCueCount);
  CHECK(greeting(m, at(2026, 11, 19, 9, 0)) == kCueCount && greeting(m, at(2026, 11, 27, 9, 0)) == kCueCount);
  DriveRecord d = {20, 5, 2, 400, 4000, 7, minutes_of(at(2026, 12, 25, 10, 0))};
  remember(d, &m);
  CHECK(greeting(m, at(2026, 12, 25, 10, 15)) == kBackSoon);  // the day's wish only once
  CHECK(greeting(m, at(2026, 12, 25, 12, 0)) == kCueCount);
  CHECK(greeting(m, at(2026, 12, 31, 12, 0)) == kLongTime && greeting(m, at(2026, 12, 24, 12, 0)) == kChristmas);
  CHECK(greeting(m, at(2026, 12, 20, 12, 0)) == kCueCount);  // the clock was set back
  remember(d, &m);
  CHECK(greeting(m, at(2026, 12, 25, 18, 0)) == kBusyDay);
  {  // a drive too short to be kept had its first words too
    Memory none;
    memset(&none, 0, sizeof(none));
    const long long said = minutes_of(at(2026, 12, 25, 9, 0));
    CHECK(greeting(none, at(2026, 12, 25, 9, 10), said) == kBackSoon);
    CHECK(greeting(none, at(2026, 12, 25, 12, 0), said) == kCueCount);
    CHECK(greeting(none, at(2026, 12, 26, 9, 0), said) == kCueCount && greeting(none, at(2027, 1, 1, 9, 0), said) == kNewYear);
    CHECK(greeting(m, at(2026, 12, 31, 12, 0), minutes_of(at(2026, 12, 31, 9, 0))) == kCueCount);  // not five days
  }
  // Against the drives before: too few of them say nothing.
  d.score = 10;
  CHECK(look_back(m, d) == kCueCount);
  d.score = 7;
  remember(d, &m);
  CHECK(look_back(m, d) == kCueCount);
  d.score = 9;
  CHECK(look_back(m, d) == kSmoother);
  d.score = 5;
  CHECK(look_back(m, d) == kRougher);
  {  // better than most, and than the last: "smoother than last time" is one of his lines
    Memory one = m;
    DriveRecord last = d;
    last.score = 9;
    for (int i = 0; i < 4; ++i) {
      last.score = i < 3 ? 5 : 9;
      remember(last, &one);
    }
    last.score = 9;
    CHECK(look_back(one, last) == kCueCount);
    last.score = 10;
    CHECK(look_back(one, last) == kSmoother);
  }
  d.score = -1;
  CHECK(look_back(m, d) == kCueCount);
  d.score = 7, d.stops = 0;
  CHECK(look_back(m, d) == kSofterBrakes);
  d.stops = 4;
  CHECK(look_back(m, d) == kHarderBrakes);
  d.stops = 2, d.minutes = 45;
  CHECK(look_back(m, d) != kLongestYet);  // of three
  d.minutes = 20;
  remember(d, &m), remember(d, &m);
  d.minutes = 45;
  CHECK(look_back(m, d) == kLongestYet);
  d.minutes = 20;
  for (unsigned total = m.total; total < 120; ++total) {
    const Cue cue = look_back(m, d);
    CHECK((cue == kTenthDrive) == (total == 9) && (cue == kFiftiethDrive) == (total == 49) && (cue == kHundredthDrive) == (total == 99));
    remember(d, &m);
  }
  CHECK(m.count == 30);
  {  // "our longest drive yet": the longest stays, whatever came after it
    Memory all;
    memset(&all, 0, sizeof(all));
    for (int i = 0; i < 100; ++i) {
      d.minutes = i == 7 ? 300 : 20 + i % 5;
      d.when = 29967000 + i;
      remember(d, &all);
    }
    CHECK(all.count == 30 && all.total == 100 && all.drives[0].minutes == 300 && all.drives[0].when == 29967007);
    for (int i = 1; i < 30; ++i) CHECK(all.drives[i].when == 29967070 + i);
    char text[4096];
    Memory back;
    CHECK(write_memory(all, text, sizeof(text)) && read_memory(text, &back) && !memcmp(back.drives, all.drives, sizeof(all.drives)));
    d.minutes = 250;
    CHECK(look_back(back, d) != kLongestYet);
    d.minutes = 301;
    CHECK(look_back(back, d) == kLongestYet);
    remember(d, &back);  // the new one takes its place, in time
    for (int i = 0; i < 40; ++i) d.minutes = 20, remember(d, &back);
    CHECK(back.drives[0].minutes == 301);
    d.minutes = 20;
  }
  const char* const bad[] = {"", "drives1", "drives1 5 31\n", "drives1 1 1\n", "drives1 0 1\n1 2 3 4 5 6 7 end\n", "drives1 1 1\n1 2 3 4 5 6 7 en\n",
                             "drives1 1 1\n-1 2 3 4 5 6 7 end\n"};
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) CHECK(!read_memory(bad[i], &m));
}

/* Each mood has its own lines in turn, none in the other units, and a rare one
 * now and then. What is said with a number is said in both units. */
static void moods() {
  CHECK(mood_from("hyped") == kHyped && mood_from("calm") == kCalm && mood_from("cheeky") == kCheeky && mood_from("?") == kCheeky);
  const Mood all[] = {kCheeky, kHyped, kCalm};
  for (int c = 0; c < kCueCount; ++c) {
    const VoiceCue cue = voice(static_cast<Cue>(c));
    int in_units[2] = {0, 0};
    for (size_t i = 0; i < cue.count; ++i) {
      if (cue.lines[i].moods & kImperialOnly) ++in_units[0];
      if (cue.lines[i].moods & kMetricOnly) ++in_units[1];
      const char* const names[] = {"gallon", " mile", "liter", "kilometer", "degree"};
      for (int u = 0; u < 5; ++u)
        if (strstr(cue.lines[i].words, names[u])) CHECK(cue.lines[i].moods & (kImperialOnly | kMetricOnly));
    }
    CHECK(in_units[0] == in_units[1]);
    // 18+ lines are for every mood, each cue has some, and only chatter has no others.
    CHECK(has_lines(cue, true) && has_lines(cue, false) == (c != kChatter));
    for (int k = 0; k < 12; ++k) {
      const bool adult = k >= 6;
      if (!has_lines(cue, adult)) {
        CHECK(pick_line(cue, all[k / 2 % 3], kImperial, adult, 0, 7) == cue.count);
        continue;
      }
      const unsigned group = adult ? kAdult : 0;
      const Mood mood = all[k / 2 % 3];
      const Units units = k % 2 ? kMetric : kImperial;
      const unsigned other = k % 2 ? kImperialOnly : kMetricOnly;
      size_t usual = 0, rare = 0, last = 0;
      for (size_t i = 0; i < cue.count; ++i)
        if ((cue.lines[i].moods & kAdult) == group && (cue.lines[i].moods & mood) && !(cue.lines[i].moods & other)) ++(cue.lines[i].moods & kRare ? rare : usual);
      if (c != kRadioCheck && c != kBackground) CHECK(usual);
      std::string heard(cue.count, '.');
      for (size_t turn = 0; turn < usual; ++turn) {
        last = pick_line(cue, mood, units, adult, last, 1) + 1;
        CHECK(last <= cue.count && heard[last - 1] == '.' && (cue.lines[last - 1].moods & mood) &&
              !(cue.lines[last - 1].moods & (kRare | other)));
        heard[last - 1] = 'x';
      }
      if (rare) CHECK(cue.lines[pick_line(cue, mood, units, adult, last, 10)].moods & kRare);
      for (uint32_t chance = 0; chance < 500; ++chance) {
        const size_t pick = pick_line(cue, mood, units, adult, 0, chance);
        CHECK(pick < cue.count && !(cue.lines[pick].moods & other) && (cue.lines[pick].moods & kAdult) == group);
      }
    }
  }
}

/* With the 18+ lines he also talks when nothing is going on, and only then. */
static void chatter() {
  for (int talk = kTalkOff; talk <= kTalkOften; ++talk)
    for (int on = 0; on < 2; ++on) {
      Drive d;
      d.codriver.set_chatter(on);
      d.rolling();
      d.codriver.set_talk(static_cast<Talk>(talk));
      for (int i = 0; i < 40 * 6; ++i) {  // forty minutes in town, now and then a gentle change
        d.to(i % 2 ? 45 : 58, 5);
        d.run(5);
      }
      const bool may = on && talk >= kTalkRarely;
      CHECK(may ? d.said[kChatter] >= 2 && d.said[kChatter] <= 20 : d.said[kChatter] == 0);
      const int before = d.said[kChatter];
      d.to(0, 8);  // standing: other lines are for that
      d.run(1200);
      CHECK(d.said[kChatter] == before);
    }
  Drive d;  // quiet until Park
  d.codriver.set_chatter(true);
  d.rolling();
  d.codriver.set_quiet(true);
  d.run(1800);
  CHECK(d.said[kChatter] == 0);
}

/* Hours of values that make no sense: no crash, and never two remarks at once. */
static void nonsense() {
  unsigned seed = 1;
  for (int round = 0; round < 40; ++round) {
    Codriver driver;
    driver.set_talk(kTalkOften);
    driver.set_chatter(round % 2);
    Reading r[kReadingCount];
    memset(r, 0, sizeof(r));
    unsigned long long now = 1, last = 0;
    for (int i = 0; i < 20000; ++i) {
      seed = seed * 1103515245u + 12345u;
      const int id = static_cast<int>((seed >> 16) % kReadingCount);
      seed = seed * 1103515245u + 12345u;
      char json[64];
      snprintf(json, sizeof(json), "{\"%s\":%d}", kReadings[id].key,
               static_cast<int>((seed >> 16) % 400) - (id == kSide || id == kWheel ? 200 : 20));
      r[id] = take_reading(static_cast<ReadingId>(id), (seed >> 8) % 9 ? json : NULL);
      now += (seed >> 20) % 977 ? 200 : 700000;
      const Cue cue = driver.sample(r, now, false);
      if (cue == kCueCount) continue;
      CHECK(cue > kBackground && cue < kCueCount && (!last || now - last >= 5000));
      last = now;
    }
  }
}

/* Anything at all in place of the car's text. */
static void garbage() {
  unsigned seed = 7;
  const char letters[] = "{}\":,.-+eE0123456789 oilgearnainf";
  for (int i = 0; i < 200000; ++i) {
    char text[64];
    seed = seed * 1103515245u + 12345u;
    const size_t n = (seed >> 16) % (sizeof(text) - 1);
    for (size_t k = 0; k < n; ++k) {
      seed = seed * 1103515245u + 12345u;
      text[k] = letters[(seed >> 16) % (sizeof(letters) - 1)];
    }
    text[n] = 0;
    const char* const starts[] = {"{\"oil\":", "{\"gear\":", ""};
    const std::string all = std::string(starts[i % 3]) + text;
    const Reading oil = take_reading(kOil, all.c_str()), gear = take_reading(kGear, all.c_str());
    CHECK(oil.known != oil.refused && (!oil.known || (oil.raw >= -50 && oil.raw <= 200)));
    CHECK(gear.known != gear.refused && (!gear.known || (gear.raw >= 1 && gear.raw <= 14)));
  }
}

/* Every line there is can be played, and has a voice in it. */
static void voices() {
  for (int c = 0; c < kCueCount; ++c) {
    const VoiceCue cue = voice(static_cast<Cue>(c));
    CHECK(cue.count);
    for (size_t i = 0; i < cue.count; ++i) {
      VoiceReader reader;
      reader.start(cue.lines[i]);
      int16_t pcm[333];
      size_t all = 0, n;
      double power = 0;
      while ((n = reader.read(pcm, 333)) != 0) {
        for (size_t k = 0; k < n; ++k) power += static_cast<double>(pcm[k]) * pcm[k];
        all += n;
      }
      CHECK(all == cue.lines[i].count && all > 16000 && all < 16000 * 12);
      size_t last = 0;
      for (size_t before = 0; before <= all; before += 4000) {
        const size_t pause = voice_pause(cue.lines[i], before);
        CHECK(pause <= before && pause >= last);
        last = pause;
      }
      VoiceReader whole, rest;  // the same from there on
      whole.start(cue.lines[i]);
      for (size_t at = 0; at < last; ++at) whole.read(pcm, 1);
      rest.start(cue.lines[i]);
      rest.skip(last);
      int16_t a[333], b[333];
      CHECK(whole.read(a, 333) == rest.read(b, 333) && !memcmp(a, b, sizeof(a)));
      CHECK(power / all > 500.0 * 500 && power / all < 12000.0 * 12000);
    }
  }
}

static void link_files() {
  char dir[] = "/tmp/codriver-XXXXXX";
  CHECK(mkdtemp(dir));
  Link link;
  Pair p = {0, 0, 0};
  CHECK(!link.put("request", p) && !link.get("request", &p));  // not open
  CHECK(!link.open("relative", false) && link.open(dir, false));
  CHECK(!link.get("request", &p));
  const Pair wish = {123456789012ull, 5, 2};
  CHECK(link.put("request", wish) && link.get("request", &p) && p.id == wish.id && p.value == 5 && p.extra == 2);
  Memory memory, back;
  memset(&memory, 0, sizeof(memory));
  CHECK(!link.get_memory(&back) && link.put_memory(memory) && link.get_memory(&back) && !back.count);
  for (int i = 0; i < 40; ++i) {
    const DriveRecord drive = {i, 6, 2, 451, 5200, 8, 29967000ll + i};
    remember(drive, &memory);
  }
  CHECK(link.put_memory(memory) && link.get_memory(&back) && back.count == 30 && back.total == 40);
  CHECK(!memcmp(&back.drives[29], &memory.drives[29], sizeof(DriveRecord)) && back.drives[0].minutes == 10);
  CHECK(system((std::string("cd ") + dir + " && head -c 700 drives >cut && mv cut drives").c_str()) == 0 && !link.get_memory(&back));
  CHECK(back.count == 30);  // left alone
  // What cannot be read is set aside, so that the next drive does not write over it.
  CHECK(link.set_aside_drives() && !link.get_memory(&back) && !link.set_aside_drives());
  CHECK(system((std::string("test -s ") + dir + "/drives.unread").c_str()) == 0);
  // A second one does not replace the first; with no name left, nothing moves.
  for (int i = 2; i <= 10; ++i) {
    char make[160];
    snprintf(make, sizeof(make), "printf 'bad %d' >%s/drives", i, dir);
    CHECK(system(make) == 0 && link.load_memory(&back) == kUnreadable);
    CHECK(link.set_aside_drives() == (i <= 9));
  }
  CHECK(system((std::string("cd ") + dir + " && test $(wc -c <drives.unread) -gt 600 && grep -q 'bad 2' drives.unread.2 && "
                "grep -q 'bad 9' drives.unread.9 && grep -q 'bad 10' drives && rm drives").c_str()) == 0);
  CHECK(link.load_memory(&back) == kNothingStored);
  // Nothing may follow the drives, and nothing may be missing.
  const char* const wrong[] = {"drives1 0 0\nmore\n", "drives1 1 1\n5 1 1 1 1 8 9 end\ngarbage", "drives1 1 1\n5 1 1 1 1 8 9 ended\n",
                               "drives1 1 1\n5 1 1 1 1 8 9 end", "drives1 1 1\n5 1 1 1 1 -7 9 end\n"};
  for (size_t i = 0; i < sizeof(wrong) / sizeof(wrong[0]); ++i) CHECK(!read_memory(wrong[i], &back));
  CHECK(read_memory("drives1 1 1\n5 1 1 1 1 -1 9 end\n", &back) && back.count == 1);
  size_t turns[3] = {4, 0, 12}, kept[3] = {9, 9, 9};
  CHECK(!link.get_turns(kept, 3) && !kept[0] && link.put_turns(turns, 3) && link.get_turns(kept, 3));
  CHECK(kept[0] == 4 && kept[1] == 0 && kept[2] == 12);
  CHECK(!link.get_turns(kept, 2) && !kept[0]);  // another version's cues
  CHECK(system((std::string("printf 'turns1 3 4 0' >") + dir + "/turns").c_str()) == 0 && !link.get_turns(kept, 3) && !kept[0]);
  const char* const short_turns[] = {"turns1 3 4 0 end\n", "turns1 3 4 x 2 end\n", "turns1 3 4 0 2 7 end\n", "turns1 3 4 -1 2 end\n"};
  for (size_t i = 0; i < sizeof(short_turns) / sizeof(short_turns[0]); ++i) {
    FILE* t = fopen((std::string(dir) + "/turns").c_str(), "w");
    fputs(short_turns[i], t);
    fclose(t);
    CHECK(!link.get_turns(kept, 3) && !kept[0] && !kept[2]);
  }
  CHECK(!link.unreadable("nothing") && !link.unreadable("turns"));
  CHECK(system((std::string("mkdir ") + dir + "/aside").c_str()) == 0 && link.unreadable("aside"));
  char tail[64];
  CHECK(link.tail(tail, sizeof(tail)) == 0);
  link.note("first");
  CHECK(strstr(tail, "first") == NULL && link.tail(tail, sizeof(tail)) && strstr(tail, " first\n"));
  for (int i = 0; i < 20; ++i) link.note("a longer line");
  const size_t n = link.tail(tail, sizeof(tail));  // only whole lines
  CHECK(n == strlen(tail) && n && tail[0] >= '0' && tail[0] <= '9' && tail[n - 1] == '\n');
  for (int i = 0; i < 2000; ++i) link.note("filling the journal up");
  FILE* f = fopen((std::string(dir) + "/journal").c_str(), "r");
  fseek(f, 0, SEEK_END);
  CHECK(ftell(f) <= static_cast<long>(Link::kJournalMax) + 256);
  CHECK(ftell(f) >= static_cast<long>(Link::kJournalMax) / 2 - 256);  // the newer half stays
  fclose(f);
  link.note(std::string(1000, 'x').c_str());
  {  // the screen writes a journal of its own; both are read as one, by time
    Link screen;
    CHECK(system((std::string("cd ") + dir + " && printf '100 a\\n300 c\\n' >journal && printf '200 b\\n400 d\\n' "
                  ">journal-screen").c_str()) == 0);
    CHECK(screen.open(dir, true));
    char all[128];
    CHECK(screen.tail(all, sizeof(all)) == 24 && !strcmp(all, "100 a\n200 b\n300 c\n400 d\n"));
    screen.note("e");
    CHECK(system((std::string("grep -q e ") + dir + "/journal-screen && ! grep -q e " + dir + "/journal").c_str()) == 0);
  }
  {  // a full journal that cannot be made smaller stays as it is
    const std::string d(dir);
    CHECK(system(("yes '1 full' | head -c 33000 >" + d + "/journal && mkdir " + d + "/journal.next").c_str()) == 0);
    link.note("no room");
    CHECK(system(("test $(stat -c %s " + d + "/journal) = 33000 && rmdir " + d + "/journal.next").c_str()) == 0);
    link.note("room");
    CHECK(system(("test $(stat -c %s " + d + "/journal) -lt 17000 && tail -1 " + d + "/journal | grep -q room").c_str()) == 0);
  }
  CHECK(system((std::string("rm -rf ") + dir).c_str()) == 0);
}

/* Who may talk when one of the two was stopped in the middle of a line. */
static void left_lines() {
  char dir[] = "/tmp/codriver-XXXXXX";
  CHECK(mkdtemp(dir));
  Link link;
  CHECK(link.open(dir, false));
  const uint64_t now = 1000000, line = voice(kStart).lines[3].count * 1000ull / kVoiceRate;
  const Pair before = {now + 500000, kStart, 3}, just = {now - 2000, kStart, 3}, silence = {0, 0, 0};
  Pair found;
  {  // the power went: the clock began anew, and comes by that time again
    CHECK(link.put("words", before) && link.put("words-screen", before));
    Speaker service(link, "words", "words-screen");
    service.take_over(now);
    CHECK(link.get("words", &found) && !found.id && link.get("words-screen", &found) && !found.id);
    CHECK(!service.other_busy(now) && !service.other_busy(before.id + 1000));
  }
  {  // closed in mid-sentence and opened again: the mixer still plays the line
    CHECK(link.put("words", silence) && link.put("words-screen", just));
    Speaker screen(link, "words-screen", "words"), service(link, "words", "words-screen");
    screen.take_over(now);
    service.take_over(now);
    CHECK(!screen.say(kRadioCheck, now) && !screen.say(kRadioCheck, now - 2000 + line) && !service.say(kRadioCheck, now));
    CHECK(link.get("words-screen", &found) && found.id == just.id);  // the other goes by it
    CHECK(!service.other_busy(now - 2000 + line + 10000) && !screen.other_busy(now - 2000 + line + 3000));
    CHECK(screen.say(kRadioCheck, now + line + 3000) && service.other_busy(now + line + 3000));
  }
  {  // nothing, and nonsense
    Speaker screen(link, "words-screen", "words");
    const Pair odd[] = {silence, {now - 10, kCueCount, 0}, {now - 10, kStart, 900}, {now - 900000, kStart, 3}};
    for (size_t i = 0; i < sizeof(odd) / sizeof(odd[0]); ++i) {
      CHECK(link.put("words", odd[i]) && link.put("words-screen", odd[i]));
      screen.take_over(now);
      CHECK(!screen.other_busy(now));
    }
  }
  CHECK(system((std::string("rm -rf ") + dir).c_str()) == 0);
}

static void journal_cursor() {
  Journal before, after;
  setenv("TZ", "UTC", 1);
  tzset();
  read_journal("1798000000 one\n", &before);
  CHECK(!strcmp(before.rows[0].when, "Dec 23 04:26"));  // which day, too
  read_journal("1798000000 one\n", &before, -300);  // the car's clock, in New York
  CHECK(!strcmp(before.rows[0].when, "Dec 22 23:26") && before.rows[0].at == 1798000000);
  read_journal("1798000000 one\n1798000001 two\n1798000002 three\n", &before);
  read_journal("1798000000 one\n1798000001 two\n1798000002 three\n1798000003 four\n", &after);
  CHECK(follow_row(before, 0, after) == 0);  // on the newest: stays on the newest
  CHECK(follow_row(before, 1, after) == 2 && !strcmp(after.rows[2].text, "two"));
  read_journal("1798000003 four\n", &after);
  CHECK(follow_row(before, 2, after) == 2);  // its line is gone
  // The same words at the same time of another day are another line.
  read_journal("1798000000 one\n1798000001 two\n1798000002 three\n", &before);
  read_journal("1798000000 one\n1798000001 two\n1798000002 three\n1798086401 two\n", &after);
  CHECK(follow_row(before, 1, after) == 2 && after.rows[2].at == 1798000001);
}

/* The first page says why he is silent, and what helps. */
static void first_page() {
  static const Car car;  // no car data
  Shown s;
  memset(&s, 0, sizeof(s));
  s.car = &car;
  s.now = 100000;
  s.talk = kTalkNormal;
  s.seconds_left = -1;
  s.waiting = kCueCount;
  static View v;
  const auto quiet_works = [&]() { view_home(s, kHomeQuiet, &v); return !v.buttons[kHomeQuiet].off; };
  const auto later_works = [&]() { view_test(s, kTestLater, &v); return !v.buttons[kTestLater].off; };
  CHECK(!quiet_works() && !strcmp(v.status, "Checking") && !v.home.hint[0]);
  s.asked_service = true;
  CHECK(!later_works() && strstr(v.footer, "Start with the car"));
  CHECK(!quiet_works() && !strcmp(v.status, "Not running") && strstr(v.home.hint, "Start with the car"));
  s.asked_service = false, s.service = s.quiet = true;
  CHECK(later_works() && !quiet_works() && !strcmp(v.status, "No car data") && v.home.hint[0]);
  CHECK(!strcmp(v.buttons[kHomeQuiet].label, "Quiet") && !strcmp(v.home.gauges[0].value, "No data"));
  s.talk = kTalkOff;
  CHECK(!later_works() && !quiet_works() && !strcmp(v.status, "Talk is off in Settings") && v.home.hint[0]);
  s.talk = kTalkNormal;
  setenv("NBT_CDS_DIR", "/nowhere", 1);
  static Car told;
  CHECK(told.start());
  s.car = &told;
  CHECK(quiet_works() && !strcmp(v.status, "Quiet until you park") && !strcmp(v.buttons[kHomeQuiet].label, "Talk again"));
  s.quiet = false;
  CHECK(quiet_works() && !strcmp(v.status, "Listening") && !v.home.hint[0] && !strcmp(v.home.gauges[0].value, "Waiting"));
  // What he said last stays, with the time since; a line he is saying has the status only.
  s.said.line = voice(kStart).lines[0];
  s.said.at = s.now - 65000;
  CHECK(quiet_works() && !strcmp(v.home.label, "Last said") && !strcmp(v.home.when, "1 min ago"));
  s.said.now = true;
  CHECK(quiet_works() && !strcmp(v.status, "Talking") && !v.home.label[0] && v.home.talking);
}

int main() {
  readings();
  oil_warm();
  driving();
  more_driving();
  corner_cases();
  little_things();
  restraint();
  reports();
  memories();
  moods();
  chatter();
  nonsense();
  garbage();
  voices();
  link_files();
  left_lines();
  journal_cursor();
  first_page();
  puts("core: ok");
}
