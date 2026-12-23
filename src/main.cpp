// SPDX-License-Identifier: MPL-2.0
/* Crew Chief's car test. NBT Manager starts this program twice: once with the
 * screen (here) and once as the background service (app/service.cpp). */
#include <stdio.h>
#include <string.h>

#include "app/car.hpp"
#include "app/screen.hpp"
#include "app/service.hpp"
#include "app/speaker.hpp"
#include "core/link.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/lifecycle.hpp"
#include "nbt/app/log.hpp"
#include "nbt/ui/window.hpp"

namespace crew {

void apply_settings(const nbt::app::Lifecycle& lifecycle) {
  nbt::app::log_set_debug(!strcmp(lifecycle.settings().get("debug_log", "off"), "on"));
}

namespace {

using nbt::app::log_info;
using nbt::app::monotonic_ms;

const uint64_t kLaterMs = 30000;
const uint64_t kAskEveryMs = 15000, kAnswerWithinMs = 3000;

/* Whether the background is there: it answers a request. */
class Background {
 public:
  explicit Background(const Link& link)
      : link_(link), asked_(0), started_(0), silent_(false), there_(false), speak_at_(0) {}
  void ask(uint64_t now, uint64_t speak_at) {
    const Pair wish = {now, speak_at};
    if (!link_.put("request", wish)) log_info("the request could not be written");
    if (speak_at) speak_at_ = speak_at;
    asked_ = now;
  }
  void look(uint64_t now) {
    if (speak_at_ && now >= speak_at_) speak_at_ = 0;
    if (!asked_ || now - asked_ >= kAskEveryMs) ask(now, 0);
    Pair reply;
    if (link_.get("answer", &reply) && reply.id == asked_) {
      there_ = true;
      silent_ = false;
      started_ = reply.value;
    } else if (now - asked_ >= kAnswerWithinMs) {
      there_ = false;
      silent_ = true;
    }
  }
  void show(uint64_t now, Shown* s) const {
    s->service = there_;
    s->asked_service = silent_;
    s->service_minutes = there_ && now > started_ ? static_cast<unsigned>((now - started_) / 60000) : 0;
    s->seconds_left = speak_at_ > now ? static_cast<int>((speak_at_ - now + 999) / 1000) : -1;
  }

 private:
  const Link& link_;
  uint64_t asked_, started_;
  bool silent_, there_;
  uint64_t speak_at_;
};

class Screen {
 public:
  Screen(nbt::app::Lifecycle& lifecycle, nbt::ui::Window& window, Car& car, const Link& link)
      : lifecycle_(lifecycle), window_(window), car_(car), link_(link), background_(link),
        in_journal_(false), next_cue_(kOilWarm), journal_at_(0) {}
  void fill(uint64_t now) {
    if (in_journal_) {
      if (!journal_at_ || now - journal_at_ >= 1000) {
        journal_at_ = now;
        (void)link_.tail(journal_, sizeof(journal_));
        fill_journal(journal_, lines_, journal_page_);
      }
      if (journal_page_.focus >= journal_page_.slots()) journal_page_.focus = 0;
      return;
    }
    Shown s = {&car_, speaker_.busy(), speaker_.cue(), speaker_.last(), -1, false, false, 0};
    background_.show(now, &s);
    fill_main(s, rows_, main_page_);
  }
  void draw(uint64_t now) { window_.show(page(), now); }
  void run();

 private:
  nbt::ui::Page& page() { return in_journal_ ? journal_page_ : main_page_; }
  void choose(size_t row, uint64_t now);

  nbt::app::Lifecycle& lifecycle_;
  nbt::ui::Window& window_;
  Car& car_;
  const Link& link_;
  Background background_;
  Speaker speaker_;
  bool in_journal_;
  int next_cue_;
  uint64_t journal_at_;
  char journal_[4096];
  nbt::ui::ItemList<kRowCount> rows_;
  nbt::ui::ItemList<kJournalRows> lines_;
  nbt::ui::Page main_page_, journal_page_;
};

void Screen::choose(size_t row, uint64_t now) {
  if (row == kRowTalk) {
    (void)speaker_.say(kRadioCheck, now);
  } else if (row == kRowChat) {
    // Round the cues, so that every line is heard in the end.
    if (speaker_.say(static_cast<Cue>(next_cue_), now) && ++next_cue_ == kCueCount) next_cue_ = kOilWarm;
  } else if (row == kRowLater) {
    link_.note("Asked the background to talk in 30 s");
    background_.ask(now, now + kLaterMs);
  } else if (row == kRowJournal) {
    in_journal_ = true;
    journal_at_ = 0;
    journal_page_.focus = 0;
  }
}

void Screen::run() {
  while (!lifecycle_.stopping()) {
    const uint64_t now = monotonic_ms();
    window_.poll(now);
    (void)car_.look(now);
    background_.look(now);
    for (nbt::ui::NavEvent event; window_.next(now, &event);) {
      const nbt::ui::Action action = window_.handle(page(), event);
      if (action.kind == nbt::ui::Action::kQuit) {
        log_info("BACK held: closing");
        lifecycle_.request_stop();
      } else if (action.kind == nbt::ui::Action::kBack) {
        in_journal_ = false;
      } else if (action.kind == nbt::ui::Action::kChoose && !in_journal_) {
        choose(action.index, now);
      }
      fill(now);
    }
    if (speaker_.pump(now)) {
      char line[192];
      snprintf(line, sizeof(line), "Screen, %s: \"%s\"", spoken_text(speaker_.last()), speaker_.words());
      link_.note(line);
      log_info("%s", line);
    }
    bool changed = false;
    lifecycle_.tick(now, "Car test", &changed);
    if (changed) apply_settings(lifecycle_);
    (void)lifecycle_.consume_show_requested();
    fill(now);
    draw(now);
    window_.wait(speaker_.busy() ? 50 : 250);
  }
}

int run_screen(nbt::app::Lifecycle& lifecycle, Car& car, const Link& link) {
  nbt::ui::Window window;
  const nbt::ui::WindowConfig look = {"Crew Chief", 0, 0, false, NULL, 0};
  if (!window.open(lifecycle, look)) return 1;
  Screen* screen = new Screen(lifecycle, window, car, link);  // large: not on the stack
  int result = 1;
  screen->fill(monotonic_ms());
  screen->draw(monotonic_ms());
  log_info("ready, %dx%d, caps %s", window.width(), window.height(), lifecycle.bridge_caps());
  if (lifecycle.send_ready()) {
    screen->run();
    result = 0;
  }
  delete screen;
  window.close();
  lifecycle.close_fds();
  return result;
}

}  // namespace
}  // namespace crew

int main(int argc, char** argv) {
  nbt::app::log_init("crewchief");
  nbt::app::Lifecycle lifecycle;
  const int started = lifecycle.init(argc, argv);
  if (started != 0) return started;
  nbt::app::log_install_crash_handlers();
  crew::apply_settings(lifecycle);

  crew::Car car;
  crew::Link link;
  if (!lifecycle.is_check_mode()) {  // a health check leaves the folder and the car alone
    nbt::app::log_info("car data %s", car.start() ? "available" : "not granted");
    if (!link.open(lifecycle.data_dir())) nbt::app::log_info("no data folder");
  }
  if (lifecycle.is_service()) return crew::run_service(lifecycle, car, link);
  return crew::run_screen(lifecycle, car, link);
}
