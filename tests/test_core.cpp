// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "core/codriver.hpp"
#include "core/link.hpp"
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
  reading_text(kOil, take_reading(kOil, both), text, sizeof(text));
  CHECK(!strcmp(text, "183 \xC2\xB0" "F"));
  reading_text(kFuel, take_reading(kFuel, "{\"tanklevel\":12}"), text, sizeof(text));
  CHECK(!strcmp(text, "3.2 gal"));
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
}

/* A drive: values go on until set again, looked at five times a second. */
struct Drive {
  Codriver codriver;
  Reading r[kReadingCount];
  unsigned long long now;
  int said[kCueCount];
  Drive() : now(100000) {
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
      const Cue cue = codriver.sample(r, now);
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
  int total() const {
    int n = 0;
    for (int i = 0; i < kCueCount; ++i) n += said[i];
    return n;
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
    for (int i = 0; i < 5; ++i) {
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
    CHECK(d.said[kFinish] == 1 && d.codriver.take_trip(&trip) && !d.codriver.take_trip(&trip));
    CHECK(trip.side_max == 3 && trip.side_min == 0);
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

static void link_files() {
  char dir[] = "/tmp/crewchief-XXXXXX";
  CHECK(mkdtemp(dir));
  Link link;
  Pair p = {0, 0};
  CHECK(!link.put("request", p) && !link.get("request", &p));  // not open
  CHECK(!link.open("relative") && link.open(dir));
  CHECK(!link.get("request", &p));
  const Pair wish = {123456789012ull, 5};
  CHECK(link.put("request", wish) && link.get("request", &p) && p.id == wish.id && p.value == 5);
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
  fclose(f);
  link.note(std::string(1000, 'x').c_str());
  CHECK(system((std::string("rm -rf ") + dir).c_str()) == 0);
}

int main() {
  readings();
  oil_warm();
  driving();
  link_files();
  puts("core: ok");
}
