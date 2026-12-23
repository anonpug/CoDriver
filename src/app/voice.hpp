// SPDX-License-Identifier: MPL-2.0
/* The recorded lines, built into the program (assets/voice, embed_voice.py). */
#ifndef CREW_APP_VOICE_HPP
#define CREW_APP_VOICE_HPP

#include <stddef.h>
#include <stdint.h>

namespace crew {

enum { kVoiceRate = 16000 };  // mono
/* In the order of VOICE in the Makefile. */
enum Clip { kRadioCheck, kBackground, kOilWarm, kClipCount };
struct VoiceClip {
  const int16_t* samples;
  size_t count;
};
extern const VoiceClip kVoice[kClipCount];

}  // namespace crew

#endif
