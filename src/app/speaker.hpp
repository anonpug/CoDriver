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
#include "core/journal.hpp"
#include "core/link.hpp"
#include "nbt/app/audio_mix.hpp"

namespace crew {

class Speaker {
 public:
  /* `mine`: the file this process tells its lines in; `other`: the other's. */
  Speaker(const Link& link, const char* mine, const char* other)
      : link_(link), mine_(mine), other_(other), cue_(kRadioCheck), line_(), mood_(kCheeky),
        units_(kImperial), adult_(false), keep_(false), sent_(0), from_(0), held_(false),
        drops_(0), started_(0), pumped_(0), waiting_since_(0), sending_since_(0), playing_since_(0), left_until_(0), state_(kIdle), last_(kNotYet) {
    for (int i = 0; i < kTurns; ++i) turn_[i] = 0;
  }
  /* Goes on with the lines where the last run stopped, and keeps the place:
   * the head unit starts anew with every drive. */
  void keep_turns() {
    keep_ = true;
    (void)link_.get_turns(turn_, kTurns);
  }
  /* At the start: what earlier runs left in the files. A line that went with
   * the power is not being said; one that the mixer still plays to its end is. */
  void take_over(uint64_t now);
  /* `adult`: the 18+ lines, in place of a cue's others. */
  void set_manner(Mood mood, Units units, bool adult) {
    mood_ = mood;
    units_ = units;
    adult_ = adult;
  }
  /* Some cues have 18+ lines only. */
  bool can_say(Cue cue) const { return has_lines(voice(cue), false) || (adult_ && has_lines(voice(cue), true)); }
  /* The next of the cue's lines for the mood and the units. False while another
   * is being said, here or by the other process. */
  bool say(Cue cue, uint64_t now);
  /* True when a line has just ended: last() says how. */
  bool pump(uint64_t now);
  bool busy() const { return state_ != kIdle; }
  /* The other process is talking, or what an earlier run said still plays. */
  bool other_busy(uint64_t now) const;
  Cue cue() const { return cue_; }
  const char* words() const { return line_.words; }
  const VoiceLine& line() const { return line_; }
  uint64_t started() const { return started_; }
  Spoken last() const { return last_; }

 private:
  enum { kTurns = 2 * kCueCount };  // the 18+ lines have turns of their own
  enum State { kIdle, kSending, kWaiting };
  bool finish(Spoken how);
  bool go_on(uint64_t now);

  const Link& link_;
  const char* const mine_;
  const char* const other_;
  nbt::app::MixPrompts prompts_;
  Cue cue_;
  VoiceLine line_;
  VoiceReader reader_;
  size_t turn_[kTurns];  // the last line said, from 1; 0: none
  Mood mood_;
  Units units_;
  bool adult_;
  bool keep_;
  size_t sent_;
  size_t from_;     // where this sending began: 0, or the place of a drop
  bool held_;       // the car gave the navigation voice
  unsigned drops_;  // the mixer's, for this line
  uint64_t started_, pumped_, waiting_since_, sending_since_, playing_since_, left_until_;
  State state_;
  Spoken last_;
};

}  // namespace crew

#endif
