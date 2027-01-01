// SPDX-License-Identifier: MPL-2.0
#include "app/speaker.hpp"

#include <string.h>

namespace crew {

namespace {
// A line goes to the mixer as a whole, so that a busy head unit or a paused
// screen can't cut its end. The mixer queues 8 s; of a longer one the rest follows.
const uint64_t kAheadMs = 7500;
// Silence after it: the car gives the sound back to the music soon after the
// last sample, and what is still on its way to the loudspeakers would be lost.
const size_t kTailSamples = kVoiceRate * 2 / 5;
const uint64_t kStallMs = 2000;  // the mixer ends a prompt that gets no sound for this long
// Until the mixer answers, after the last sound: the focus, the end of the
// prompt, and the focus given back (2 s, 0.5 s and 5.5 s at most).
const uint64_t kAnswerMs = 10000;
const uint64_t kLeftMs = 3000;  // the same without the giving back: it takes the next prompt meanwhile
// When it plays a line itself, NBT Manager's mixer can take it for stuck and
// throw the rest away (seen in SDK 0.24.1). The rest is sent again, from a
// pause before the place it got to, unless it is too late for that.
const uint64_t kUnsureMs = 300;  // how well that place is known
const uint64_t kLateMs = 4000;

/* When a line that a process wrote down is over, `more` after its sound; 0:
 * nothing is being said. */
uint64_t over_at(const Pair& said, uint64_t more) {
  if (!said.id || said.value >= kCueCount) return 0;
  const VoiceCue lines = voice(static_cast<Cue>(said.value));
  return said.extra < lines.count ? said.id + lines.lines[said.extra].count * 1000ull / kVoiceRate + more : 0;
}
}  // namespace

bool Speaker::finish(Spoken how) {
  prompts_.close();
  state_ = kIdle;
  last_ = how;
  const Pair silence = {0, 0, 0};
  (void)link_.put(mine_, silence);
  return true;
}

void Speaker::take_over(uint64_t now) {
  const Pair silence = {0, 0, 0};
  Pair said;
  // Said later than now: before the head unit started, and with it the clock.
  if (link_.get(other_, &said) && said.id > now) (void)link_.put(other_, silence);
  if (!link_.get(mine_, &said)) return;
  if (said.id > now) (void)link_.put(mine_, silence);
  else left_until_ = over_at(said, kLeftMs);
}

bool Speaker::other_busy(uint64_t now) const {
  if (now < left_until_) return true;
  Pair said;
  // A turn that cannot be read might be running: better to say nothing.
  if (!link_.get(other_, &said)) return link_.unreadable(other_);
  // One that was stopped in mid-sentence never writes that it is done.
  return said.id <= now && now < over_at(said, kAnswerMs);
}

bool Speaker::say(Cue cue, uint64_t now) {
  const VoiceCue lines = voice(cue);
  if (busy() || !can_say(cue) || other_busy(now)) return false;
  const uint32_t chance = static_cast<uint32_t>(now * 2654435761u >> 8);
  const bool adult = adult_ && has_lines(lines, true);
  size_t& turn = turn_[cue + (adult ? kCueCount : 0)];
  const size_t pick = pick_line(lines, mood_, units_, adult, turn, chance);
  if (pick >= lines.count) return false;
  // Told first and looked again after: of two that start at once, none goes on.
  const Pair words = {now, static_cast<uint64_t>(cue), static_cast<unsigned>(pick)};
  if (!link_.put(mine_, words)) return false;  // the other could not know
  if (other_busy(now)) {
    const Pair silence = {0, 0, 0};
    (void)link_.put(mine_, silence);
    return false;
  }
  cue_ = cue;
  line_ = lines.lines[pick];
  reader_.start(line_);
  held_ = false;
  drops_ = 0;
  from_ = 0;
  playing_since_ = now;
  if (!(line_.moods & kRare)) {  // after a rare one the turns go on where they were
    turn = pick + 1;
    if (keep_) (void)link_.put_turns(turn_, kTurns);
  }
  sent_ = 0;
  started_ = pumped_ = now;
  state_ = kSending;
  return true;
}

/* Dropped by the mixer itself, not by the car: goes on with the rest. */
bool Speaker::go_on(uint64_t now) {
  if (held_ || now - started_ > line_.count * 1000ull / kVoiceRate + kLateMs) return false;
  const uint64_t passed = now - playing_since_;
  const uint64_t heard = from_ + (passed > kUnsureMs ? passed - kUnsureMs : 0) * kVoiceRate / 1000;
  if (heard >= line_.count) return false;
  from_ = voice_pause(line_, static_cast<size_t>(heard));
  reader_.start(line_);
  reader_.skip(from_);
  if (!prompts_.begin(kVoiceRate, 1)) return false;
  sent_ = from_;
  playing_since_ = sending_since_ = pumped_ = now;
  state_ = kSending;
  return true;
}

bool Speaker::pump(uint64_t now) {
  if (state_ == kIdle) return false;
  if (state_ == kSending) {
    // Paused meanwhile: the rest of the sentence would come out of nowhere.
    if (now - pumped_ >= kStallMs) return finish(kDropped);
    pumped_ = now;
    if (!sent_ && !prompts_.is_open()) {
      if (!prompts_.open() || !prompts_.begin(kVoiceRate, 1)) return finish(kNoMixer);
      sending_since_ = now;
    }
    uint64_t due = from_ + (now - sending_since_ + kAheadMs) * kVoiceRate / 1000;
    if (due > line_.count) due = line_.count;
    int16_t pcm[1024];
    const size_t room = sizeof(pcm) / sizeof(pcm[0]);
    while (sent_ < due) {
      const size_t wanted = static_cast<size_t>(due) - sent_;
      const size_t part = reader_.read(pcm, wanted < room ? wanted : room);
      if (!part || !prompts_.write(pcm, part * sizeof(pcm[0]))) return finish(kDropped);
      sent_ += part;
    }
    if (sent_ < line_.count) return false;
    memset(pcm, 0, sizeof(pcm));
    for (size_t left = kTailSamples; left;) {
      const size_t part = left < room ? left : room;
      if (!prompts_.write(pcm, part * sizeof(pcm[0]))) return finish(kDropped);
      left -= part;
    }
    if (!prompts_.end()) return finish(kDropped);
    state_ = kWaiting;
    waiting_since_ = now + (line_.count - from_) * 1000ull / kVoiceRate;
  }
  for (int focus = prompts_.take_focus(); focus >= 0; focus = prompts_.take_focus()) {
    if (focus == nbt::app::kMixFocusHeld) held_ = true;
    if (focus == nbt::app::kMixFocusNone && !held_) playing_since_ = now;  // refused: it plays from now on
  }
  if (prompts_.played(nbt::app::kMixPromptPrompter)) return finish(kAsNavigation);
  if (prompts_.played(nbt::app::kMixPromptMix)) return finish(kInTheMix);
  if (prompts_.played(nbt::app::kMixPromptDropped) > drops_) {
    drops_ = prompts_.played(nbt::app::kMixPromptDropped);
    return go_on(now) ? false : finish(kDropped);
  }
  if (!prompts_.is_open() || (now > waiting_since_ && now - waiting_since_ >= kAnswerMs)) return finish(kNoAnswer);
  return false;
}

}  // namespace crew
