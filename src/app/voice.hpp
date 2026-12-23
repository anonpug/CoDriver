// SPDX-License-Identifier: MPL-2.0
/* The recorded lines, built into the program (assets/voice, embed_voice.py). */
#ifndef CREW_APP_VOICE_HPP
#define CREW_APP_VOICE_HPP

#include <stddef.h>
#include <stdint.h>

#include "core/cue.hpp"

namespace crew {

enum { kVoiceRate = 16000 };  // mono
struct VoiceLine {
  const char* words;
  const int16_t* samples;
  size_t count;
};
struct VoiceCue {
  const VoiceLine* lines;
  size_t count;
};
VoiceCue voice(Cue cue);

}  // namespace crew

#endif
