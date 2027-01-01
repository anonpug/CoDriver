// SPDX-License-Identifier: MPL-2.0
/* CoDriver. NBT Manager starts this program twice: once with the
 * screen (here) and once as the background service (app/service.cpp). */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "app/car.hpp"
#include "app/paint.hpp"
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
const uint64_t kPatienceMs = 20000;  // longer than any line and its answer
const uint64_t kAskEveryMs = 30000, kAnswerWithinMs = 3000;
const uint64_t kCoveredMs = 2000;  // no turn of the loop takes this long by itself
const uint64_t kDeafMs = 500;  // a push this soon after the page came up was not meant for it
const uint64_t kBreathMs = 800;
const uint64_t kLateMs = 1000;  // the sound comes a little after its start

/* The controller's link lost while BACK is down: all its keys read as up then,
 * but nobody let go of one. The Nav, which sees each state after this, would
 * take that for a press of BACK. */
class LostLink : public nbt::ui::InputObserver {
 public:
  explicit LostLink(nbt::ui::Nav& nav) : nav_(nav), down_(false) {}
  void on_controller(const nbt_controller_wire_state& state, const nbt::controller::Event&) override {
    if (down_ && !state.connected) nav_.drop();
    down_ = (state.keys & NBT_CONTROLLER_BACK) != 0;
  }

 private:
  nbt::ui::Nav& nav_;
  bool down_;
};

/* Whether the background is there: it answers a request. */
class Background {
 public:
  explicit Background(const Link& link)
      : link_(link), asked_(0), asked_id_(0), found_(0), started_(0), silent_(false), there_(false), quiet_(false), speak_at_(0), line_(), said_at_(0) {}
  void ask(uint64_t now, Wish wish, uint64_t when) {
    // Two wishes in one millisecond are still two.
    asked_id_ = now > asked_id_ ? now : asked_id_ + 1;
    const Pair request = {asked_id_, when, static_cast<unsigned>(wish)};
    const bool quiet_wish = wish == kWishQuiet || wish == kWishNoQuiet;
    // To be quiet goes into a file of its own first.
    const bool written = (!quiet_wish || link_.put("mute", request)) && link_.put("request", request);
    if (!written) log_info("the request could not be written");
    if (wish == kWishTalk) speak_at_ = written ? when : 0;
    if (wish == kWishQuiet && written) speak_at_ = 0;  // the service drops it too
    asked_ = now;
  }
  void look(uint64_t now, bool talk_off) {
    if (!asked_ || now - asked_ >= kAskEveryMs) ask(now, kWishAnswer, 0);
    Pair reply;
    const bool answered = link_.get("answer", &reply) && reply.id == asked_id_;
    Pair self;
    const bool named = answered && link_.get("service", &self);
    const bool ended = named && self.id == reply.value && self.value && kill(static_cast<pid_t>(self.value), 0) && errno == ESRCH;
    if (named && self.id > reply.value && self.id != found_) {  // a new one: ask it, once
      found_ = self.id;
      ask(now, kWishAnswer, 0);
    } else if (answered && !ended) {
      there_ = true;
      silent_ = false;
      started_ = reply.value;
      quiet_ = reply.extra != 0;
    } else if (ended || now - asked_ >= kAnswerWithinMs) {
      there_ = quiet_ = false;
      silent_ = true;
    }
    if (!there_ || talk_off || now >= speak_at_) speak_at_ = 0;  // nothing to count down to
    // What it says, for as long as that takes.
    line_ = VoiceLine();
    Pair said;
    if (!link_.get("words", &said) || said.id > now || said.value >= kCueCount) return;
    const VoiceCue lines = voice(static_cast<Cue>(said.value));
    if (said.extra >= lines.count) return;
    const VoiceLine& line = lines.lines[said.extra];
    if (now - said.id < line.count * 1000ull / kVoiceRate + kLateMs) {
      line_ = line;
      said_at_ = said.id;
    }
  }
  bool there() const { return there_; }
  bool quiet() const { return quiet_; }
  /* What it is saying, without words for nothing, and since when. */
  const VoiceLine& line() const { return line_; }
  uint64_t said_at() const { return said_at_; }
  void show(uint64_t now, Shown* s) const {
    s->service = there_;
    s->asked_service = silent_;
    s->quiet = quiet_;
    s->service_minutes = there_ && now > started_ ? static_cast<unsigned>((now - started_) / 60000) : 0;
    s->seconds_left = speak_at_ > now ? static_cast<int>((speak_at_ - now + 999) / 1000) : -1;
  }

 private:
  const Link& link_;
  uint64_t asked_, asked_id_, found_, started_;
  bool silent_, there_, quiet_;
  uint64_t speak_at_;
  VoiceLine line_;
  uint64_t said_at_;
};

class Screen {
 public:
  Screen(nbt::app::Lifecycle& lifecycle, nbt::ui::Window& window, Car& car, const Link& link)
      : lifecycle_(lifecycle), window_(window), car_(car), link_(link), background_(link),
        speaker_(link, "words-screen", "words"), waiting_(kCueCount), waiting_since_(0), place_(kHomeLayout),
        next_cue_(kStart), step_(kSteps), step_at_(0), journal_at_(0), drive_at_(0), has_drive_(false), said_(), slots_(0) {
    journal_.count = 0;
    for (int i = 0; i < kLayouts; ++i) focus_[i] = 0;
    speaker_.take_over(monotonic_ms());
    Pair seen;
    if (link.is_open() && !link.get("welcome", &seen) && !link.unreadable("welcome")) {
      place_ = kWelcomeLayout;
      step_ = 0;
    }
  }
  void fill(uint64_t now);
  void draw(uint64_t now) { window_.show(page_, now); }
  void run();

 private:
  enum { kLayouts = kWelcomeLayout + 1, kSteps = 2 };
  void go(Layout place) {
    place_ = place;
    if (place != kHomeLayout) focus_[place] = 0;
    page_.focus = focus_[place];
  }
  /* From the home page BACK leaves the program. What he is saying still plays
   * to its end: the mixer has the whole line. */
  void back() {
    if (place_ == kWelcomeLayout) {  // seen, or skipped
      const Pair seen = {1, 0, 0};
      if (!link_.put("welcome", seen)) log_info("the welcome will come again");
      waiting_ = kCueCount;
      focus_[kHomeLayout] = kHomeHear;  // a second press too many must not make him quiet
    }
    if (place_ == kHomeLayout) {
      log_info("BACK: closing");
      lifecycle_.request_stop();
      return;
    }
    const Layout from = place_;
    place_ = from == kJournalLayout ? kTestLayout : kHomeLayout;
    page_.focus = focus_[place_];
  }
  void set_manner() {
    speaker_.set_manner(mood_from(lifecycle_.settings().get("mood", "cheeky")), units(),
                        !strcmp(lifecycle_.settings().get("adult", "off"), "on"));
  }
  Units units() const { return units_from(lifecycle_.settings().get("units", "imperial")); }
  Talk talk() const { return talk_from(lifecycle_.settings().get("talk", "normal")); }
  /* Whether the background can be told to talk or to be quiet. */
  bool can_ask() const { return background_.there() && talk() != kTalkOff; }
  void choose(size_t slot, uint64_t now);
  void listen(uint64_t now);
  void ask(Cue cue, uint64_t now) {
    if (speaker_.busy()) return;
    waiting_ = cue;
    waiting_since_ = now;
  }
  void say_waiting(uint64_t now);
  void welcome(uint64_t now);

  nbt::app::Lifecycle& lifecycle_;
  nbt::ui::Window& window_;
  Car& car_;
  const Link& link_;
  Background background_;
  Speaker speaker_;
  Cue waiting_;  // to be said as soon as the background is done; kCueCount: none
  uint64_t waiting_since_;
  Layout place_;
  int next_cue_;
  int step_;  // which of the welcome's lines comes next; kSteps: none
  uint64_t step_at_;
  uint64_t journal_at_, drive_at_;
  bool has_drive_;
  Memory memory_;
  Said said_;
  Journal journal_;
  View view_;
  Painter painter_;
  size_t focus_[kLayouts];  // where the cursor was on each page
  size_t slots_;
  // The page's items only count the focus's slots: the painter draws.
  nbt::ui::ItemList<kJournalRows> items_;
  nbt::ui::Page page_;
};

/* What is being said, here or in the background, and what was said last. */
void Screen::listen(uint64_t now) {
  const bool mine = speaker_.busy();
  const VoiceLine& line = mine ? speaker_.line() : background_.line();
  const uint64_t at = mine ? speaker_.started() : background_.said_at();
  if (line.words && (at != said_.at || line.words != said_.line.words)) {
    said_.line = line;
    said_.at = at;
    voice_wave(line, said_.wave, kWaveBars);
  }
  said_.now = line.words != NULL && now - said_.at < line.count * 1000ull / kVoiceRate + kLateMs;
  said_.how = said_.at == speaker_.started() && !mine ? speaker_.last() : kNotYet;
}

void Screen::fill(uint64_t now) {
  listen(now);
  focus_[place_] = page_.focus;
  size_t slots = 0;
  if (!drive_at_ || now - drive_at_ >= 2000) {
    drive_at_ = now;
    has_drive_ = link_.get_memory(&memory_) && memory_.count;
    if (!has_drive_ && place_ == kDriveLayout) back();
  }
  if (place_ == kJournalLayout) {
    if (!journal_at_ || now - journal_at_ >= 1000) {
      char text[4096];
      const bool fresh = !journal_at_;  // just opened: from the newest
      journal_at_ = now;
      (void)link_.tail(text, sizeof(text));
      const Journal before = journal_;
      read_journal(text, &journal_, car_.ahead());
      if (!fresh) page_.focus = follow_row(before, page_.focus, journal_);
    }
    if (page_.focus >= journal_.count) page_.focus = journal_.count ? journal_.count - 1 : 0;
    slots = journal_.count;
    view_journal(journal_, page_.focus, &view_);
  } else if (place_ == kDriveLayout) {
    slots = kDriveButtons;
    view_drive(memory_, &view_);
  } else {
    Shown s;
    memset(&s, 0, sizeof(s));
    s.car = &car_;
    s.now = now;
    s.said = said_;
    s.talk = talk();
    s.units = units();
    s.talking = speaker_.busy();
    s.checked = speaker_.cue();
    s.spoken = speaker_.last();
    s.waiting = waiting_;
    s.awake = car_.awake(now);
    s.drive = has_drive_ ? &memory_.drives[memory_.count - 1] : NULL;
    background_.show(now, &s);
    if (place_ == kTestLayout) {
      slots = kTestButtons;
      view_test(s, page_.focus, &view_);
    } else if (place_ == kWelcomeLayout) {
      slots = kWelcomeButtons;
      view_welcome(s, page_.focus, &view_);
    } else {
      slots = kHomeButtons;
      view_home(s, page_.focus, &view_);
    }
  }
  if (slots != slots_) {
    slots_ = slots;
    items_.clear();
    for (size_t i = 0; i < slots; ++i) items_.add("");
  }
  page_.items = &items_;
  painter_.show(view_, page_);
}

void Screen::choose(size_t slot, uint64_t now) {
  if (place_ == kDriveLayout || (place_ == kWelcomeLayout && slot == kWelcomeDone)) {
    back();
  } else if (place_ == kWelcomeLayout) {
    if (waiting_ == kCueCount && !speaker_.busy()) step_ = 0;
  } else if (place_ == kHomeLayout) {
    if (slot == kHomeQuiet) {
      if (!can_ask() || !car_.granted()) return;
      if (!background_.quiet()) waiting_ = kCueCount;  // nor a line still waiting here
      background_.ask(now, background_.quiet() ? kWishNoQuiet : kWishQuiet, 0);
    } else if (slot == kHomeHear) {
      set_manner();
      if (!speaker_.can_say(static_cast<Cue>(next_cue_)) && ++next_cue_ == kCueCount) next_cue_ = kStart;
      ask(static_cast<Cue>(next_cue_), now);
    } else if (slot == kHomeDrive) {
      if (has_drive_) go(kDriveLayout);
    } else if (slot == kHomeTest) {
      go(kTestLayout);
    }
  } else if (place_ == kTestLayout) {
    if (slot == kTestCheck) {
      ask(kRadioCheck, now);
    } else if (slot == kTestLater) {
      if (!can_ask()) return;
      link_.note("Asked the background to talk in 30 s");
      background_.ask(now, kWishTalk, now + kLaterMs);
    } else if (slot == kTestJournal) {
      journal_at_ = 0;
      go(kJournalLayout);
    } else {
      back();
    }
  }
}

void Screen::say_waiting(uint64_t now) {
  if (waiting_ == kCueCount) return;
  set_manner();
  if (speaker_.say(waiting_, now)) {
    // Round the cues, so that every line is heard in the end.
    if (waiting_ > kWelcomeStart && ++next_cue_ == kCueCount) next_cue_ = kStart;
    waiting_ = kCueCount;
  } else if (now - waiting_since_ >= kPatienceMs) {
    waiting_ = kCueCount;  // the screen was paused meanwhile: nobody waits for it now
  }
}

/* The first time: he says who he is and what he needs, with a breath between. */
void Screen::welcome(uint64_t now) {
  if (place_ != kWelcomeLayout || step_ >= kSteps || speaker_.busy() || waiting_ != kCueCount || now < step_at_) return;
  ask(step_ ? kWelcomeStart : kWelcome, now);
  ++step_;
}

void Screen::run() {
  LostLink lost(window_.nav());
  window_.observe(&lost);
  // Who pushed twice to open it, or to come back to it, did not mean the
  // button the cursor is on.
  uint64_t last = monotonic_ms(), deaf_until = last + kDeafMs;
  window_.poll(last);
  window_.nav().drop();
  step_at_ = last + kBreathMs;
  // He starts by himself only where he may talk.
  if (talk() == kTalkOff) step_ = kSteps;
  while (!lifecycle_.stopping()) {
    const uint64_t now = monotonic_ms();
    window_.poll(now);
    // iDrive had the screen, and the program stood still: what was asked for before was for then.
    const bool covered = now - last >= kCoveredMs, shown = lifecycle_.consume_show_requested();
    last = now;
    if (covered) waiting_ = kCueCount;
    if (covered || shown) {
      window_.nav().drop();
      deaf_until = now + kDeafMs;
    }
    (void)car_.look(now);
    background_.look(now, talk() == kTalkOff);
    for (nbt::ui::NavEvent event; window_.next(now, &event);) {
      if (now < deaf_until && (event.key == nbt::ui::kNavSelect || event.key == nbt::ui::kNavTap ||
                               event.key == nbt::ui::kNavHold)) continue;
      const nbt::ui::Action action = window_.handle(page_, event);
      if (action.kind == nbt::ui::Action::kQuit) {
        log_info("BACK held: closing");
        lifecycle_.request_stop();
      } else if (action.kind == nbt::ui::Action::kBack) {
        back();
      } else if (action.kind == nbt::ui::Action::kChoose || action.kind == nbt::ui::Action::kHold) {
        choose(action.index, now);  // a finger that stays a while on a button presses it too
      } else if (action.kind == nbt::ui::Action::kOther) {  // the buttons are side by side
        if (event.key == nbt::ui::kNavLeft) (void)nbt::ui::move_focus(page_, nbt::ui::kNavPrev, 1);
        if (event.key == nbt::ui::kNavRight) (void)nbt::ui::move_focus(page_, nbt::ui::kNavNext, 1);
      }
      fill(now);
    }
    welcome(now);
    say_waiting(now);
    if (speaker_.pump(now)) {
      step_at_ = now + kBreathMs;
      char line[192];
      snprintf(line, sizeof(line), "Screen, %s: \"%s\"", spoken_text(speaker_.last()), speaker_.words());
      link_.note(line);
      log_info("%s", line);
    }
    bool changed = false;
    lifecycle_.tick(now, "Ready", &changed);
    if (changed) apply_settings(lifecycle_);
    fill(now);
    draw(now);
    window_.wait(speaker_.busy() || waiting_ != kCueCount ? 50 : said_.now ? 100 : 250);
  }
  window_.observe(NULL);
}

int run_screen(nbt::app::Lifecycle& lifecycle, Car& car, const Link& link) {
  nbt::ui::Window window;
  const nbt::ui::WindowConfig look = {"CoDriver", 0, 0, false, NULL, 0};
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
  nbt::app::log_init("codriver");
  nbt::app::Lifecycle lifecycle;
  const int started = lifecycle.init(argc, argv);
  if (started != 0) return started;
  nbt::app::log_install_crash_handlers();
  crew::apply_settings(lifecycle);

  crew::Car car;
  crew::Link link;
  if (!lifecycle.is_check_mode()) {  // a health check leaves the folder and the car alone
    nbt::app::log_info("car data %s", car.start() ? "available" : "not granted");
    if (!link.open(lifecycle.data_dir(), !lifecycle.is_service())) nbt::app::log_info("no data folder");
  }
  if (lifecycle.is_service()) return crew::run_service(lifecycle, car, link);
  return crew::run_screen(lifecycle, car, link);
}
