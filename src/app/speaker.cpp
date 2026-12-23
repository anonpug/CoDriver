// SPDX-License-Identifier: MPL-2.0
#include "app/speaker.hpp"

namespace crew {

namespace {
// The mixer queues 8 s, and the navigation focus can take 2 s of them.
const uint64_t kAheadMs = 1500;  // sound sent before it is due
const uint64_t kStallMs = 2000;  // the mixer ends a prompt that gets no sound for this long
// Until the mixer answers: the focus, the sent sound, and the focus given back
// (2 s, 1.5 s, 0.5 s and 5.5 s at most).
const uint64_t kAnswerMs = 10000;
}  // namespace

const char* spoken_text(Spoken how) {
  switch (how) {
    case kNotYet: return "Not yet";
    case kAsNavigation: return "Navigation voice";
    case kInTheMix: return "Mixed with music";
    case kDropped: return "Dropped";
    case kNoMixer: return "No sound path";
    case kNoAnswer: return "No answer";
  }
  return "";
}

bool Speaker::finish(Spoken how) {
  prompts_.close();
  state_ = kIdle;
  last_ = how;
  return true;
}

bool Speaker::say(Cue cue, uint64_t now) {
  const VoiceCue lines = voice(cue);
  if (busy() || !lines.count) return false;
  // The first of a run is any of them, or each drive would begin the same.
  if (!turn_[cue]) turn_[cue] = 1 + static_cast<size_t>(now / 7 % lines.count);
  cue_ = cue;
  index_ = turn_[cue] - 1;
  line_ = lines.lines[index_];
  reader_.start(line_);
  turn_[cue] = turn_[cue] % lines.count + 1;
  sent_ = 0;
  started_ = pumped_ = now;
  state_ = kSending;
  return true;
}

bool Speaker::pump(uint64_t now) {
  if (state_ == kIdle) return false;
  if (state_ == kSending) {
    // Paused meanwhile: the rest of the sentence would come out of nowhere.
    if (now - pumped_ >= kStallMs) return finish(kDropped);
    pumped_ = now;
    if (!sent_ && !prompts_.is_open() && (!prompts_.open() || !prompts_.begin(kVoiceRate, 1)))
      return finish(kNoMixer);
    uint64_t due = (now - started_ + kAheadMs) * kVoiceRate / 1000;
    if (due > line_.count) due = line_.count;
    while (sent_ < due) {
      int16_t pcm[1024];
      const size_t room = sizeof(pcm) / sizeof(pcm[0]), wanted = static_cast<size_t>(due) - sent_;
      const size_t part = reader_.read(pcm, wanted < room ? wanted : room);
      if (!part || !prompts_.write(pcm, part * sizeof(pcm[0]))) return finish(kDropped);
      sent_ += part;
    }
    if (sent_ < line_.count) return false;
    if (!prompts_.end()) return finish(kDropped);
    state_ = kWaiting;
    waiting_since_ = now;
  }
  if (prompts_.played(nbt::app::kMixPromptPrompter)) return finish(kAsNavigation);
  if (prompts_.played(nbt::app::kMixPromptMix)) return finish(kInTheMix);
  if (prompts_.played(nbt::app::kMixPromptDropped)) return finish(kDropped);
  if (!prompts_.is_open() || now - waiting_since_ >= kAnswerMs) return finish(kNoAnswer);
  return false;
}

}  // namespace crew
