// SPDX-License-Identifier: MPL-2.0
/* Says one line at a time through NBT Manager's mixer, as a navigation prompt
 * (the SDK's MixPrompts): the car lowers the music and speaks. Nothing here
 * waits for the sound: call pump() often. The mixer has one queue for all
 * prompts and would scramble two at once, so the screen and the service take
 * turns: each writes down what it says while it does. */
#ifndef CREW_APP_SPEAKER_HPP
#define CREW_APP_SPEAKER_HPP

#include <stdint.h>

#include "app/voice.hpp"
#include "core/link.hpp"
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
  /* `mine`: the file this process tells its lines in; `other`: the other's. */
  Speaker(const Link& link, const char* mine, const char* other)
      : link_(link), mine_(mine), other_(other), cue_(kRadioCheck), line_(), index_(0), sent_(0), started_(0), pumped_(0), waiting_since_(0), state_(kIdle),
        last_(kNotYet) {
    for (int i = 0; i < kCueCount; ++i) turn_[i] = 0;
  }
  /* The next of the cue's lines. False while another is being said, here or
   * by the other process. */
  bool say(Cue cue, uint64_t now);
  /* True when a line has just ended: last() says how. */
  bool pump(uint64_t now);
  bool busy() const { return state_ != kIdle; }
  /* The other process is talking. */
  bool other_busy(uint64_t now) const;
  Cue cue() const { return cue_; }
  const char* words() const { return line_.words; }
  const VoiceLine& line() const { return line_; }
  uint64_t started() const { return started_; }
  Spoken last() const { return last_; }

 private:
  enum State { kIdle, kSending, kWaiting };
  bool finish(Spoken how);

  const Link& link_;
  const char* const mine_;
  const char* const other_;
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
