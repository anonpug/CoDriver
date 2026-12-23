// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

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
  link_files();
  puts("core: ok");
}
