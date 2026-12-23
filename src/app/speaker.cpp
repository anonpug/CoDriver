// SPDX-License-Identifier: MPL-2.0
#include "app/speaker.hpp"

namespace crew {

namespace {
const uint64_t kAheadMs = 400;    // sound sent before it is due
const uint64_t kAnswerMs = 6000;  // the focus takes 2 s at most, then the sent sound plays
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

bool Speaker::say(Clip clip, uint64_t now) {
  if (busy()) return false;
  clip_ = clip;
  sent_ = 0;
  started_ = now;
  state_ = kSending;
  return true;
}

bool Speaker::pump(uint64_t now) {
  if (state_ == kIdle) return false;
  const VoiceClip& voice = kVoice[clip_];
  if (state_ == kSending) {
    if (!sent_ && !prompts_.is_open() && (!prompts_.open() || !prompts_.begin(kVoiceRate, 1)))
      return finish(kNoMixer);
    uint64_t due = (now - started_ + kAheadMs) * kVoiceRate / 1000;
    if (due > voice.count) due = voice.count;
    const size_t part = static_cast<size_t>(due) - sent_;
    if (due > sent_ && !prompts_.write(voice.samples + sent_, part * sizeof(int16_t)))
      return finish(kDropped);
    if (due > sent_) sent_ += part;
    if (sent_ < voice.count) return false;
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
