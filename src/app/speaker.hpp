// SPDX-License-Identifier: MPL-2.0
/* Says one line at a time through NBT Manager's mixer, as a navigation prompt
 * (the SDK's MixPrompts): the car lowers the music and speaks. Nothing here
 * waits for the sound: call pump() often. */
#ifndef CREW_APP_SPEAKER_HPP
#define CREW_APP_SPEAKER_HPP

#include <stdint.h>

#include "app/voice.hpp"
#include "nbt/app/audio_mix.hpp"

namespace crew {

/* How the last line went, as far as the program can tell. */
enum Spoken {
  kNotYet,
  kAsNavigation,  // on the car's navigation voice
  kInTheMix,      // with the other apps' sound: the navigation voice was refused
  kDropped,       // the mixer let it go
  kNoMixer,       // no way to the speakers
  kNoAnswer,      // sent, and nothing came back
};
const char* spoken_text(Spoken how);

class Speaker {
 public:
  Speaker()
      : cue_(kRadioCheck), line_(), index_(0), sent_(0), started_(0), pumped_(0), waiting_since_(0), state_(kIdle),
        last_(kNotYet) {
    for (int i = 0; i < kCueCount; ++i) turn_[i] = 0;
  }
  /* The next of the cue's lines. False while another is being said. */
  bool say(Cue cue, uint64_t now);
  /* True when a line has just ended: last() says how. */
  bool pump(uint64_t now);
  bool busy() const { return state_ != kIdle; }
  Cue cue() const { return cue_; }
  const char* words() const { return line_.words; }
  /* Which of the cue's lines words() is. */
  size_t line() const { return index_; }
  Spoken last() const { return last_; }

 private:
  enum State { kIdle, kSending, kWaiting };
  bool finish(Spoken how);

  nbt::app::MixPrompts prompts_;
  Cue cue_;
  VoiceLine line_;
  VoiceReader reader_;
  size_t turn_[kCueCount];
  size_t index_;
  size_t sent_;
  uint64_t started_, pumped_, waiting_since_;
  State state_;
  Spoken last_;
};

}  // namespace crew

#endif
