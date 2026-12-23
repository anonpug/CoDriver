// SPDX-License-Identifier: MPL-2.0
/* The recorded lines, built into the program (assets/voice, embed_voice.py). */
#ifndef CREW_APP_VOICE_HPP
#define CREW_APP_VOICE_HPP

#include <stddef.h>
#include <stdint.h>

#include "core/cue.hpp"

namespace crew {

enum { kVoiceRate = 16000 };  // mono
/* The setting "mood"; a line is for one or more of them. */
enum Mood { kCheeky = 1, kHyped = 2, kCalm = 4 };
enum { kRare = 8 };  // now and then only
Mood mood_from(const char* setting);

struct VoiceLine {
  const char* words;
  unsigned moods;
  const uint8_t* sound;  // IMA ADPCM, in WAV's blocks of kVoiceBlock bytes
  size_t count;          // samples
};
struct VoiceCue {
  const VoiceLine* lines;
  size_t count;
};
VoiceCue voice(Cue cue);
/* Which of `cue`'s lines comes next: those for `mood` in turn after `last`
 * (from 1; 0: any, or each drive would begin the same), one time in ten a rare
 * one. `chance`: any number. */
size_t pick_line(const VoiceCue& cue, Mood mood, size_t last, uint32_t chance);

enum { kVoiceBlock = 256 };
/* Turns a line's sound into samples, from its start. */
class VoiceReader {
 public:
  VoiceReader() : at_(NULL), left_(0), sample_(0), step_(0), in_block_(0) {}
  void start(const VoiceLine& line);
  /* The next samples, `max` at most; 0 at the end. */
  size_t read(int16_t* out, size_t max);

 private:
  const uint8_t* at_;
  size_t left_;
  int sample_, step_;
  unsigned in_block_;  // samples read of this block
};

/* How loud the line is over its length, in `count` parts: the loudest is 255. */
void voice_wave(const VoiceLine& line, uint8_t* out, size_t count);

}  // namespace crew

#endif
