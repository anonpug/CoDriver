// SPDX-License-Identifier: MPL-2.0
#include "app/voice.hpp"

#include <string.h>

namespace crew {

namespace {
const int kStepMax = 88;
const int16_t kSteps[kStepMax + 1] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,
    25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,
    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,   253,   279,
    307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,   876,   963,
    1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,  3327,
    3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493,  10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
const int kMoves[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
const unsigned kBlockSamples = 1 + 2 * (kVoiceBlock - 4);

int within(int v, int low, int high) { return v < low ? low : v > high ? high : v; }
}  // namespace

void VoiceReader::start(const VoiceLine& line) {
  at_ = line.sound;
  left_ = line.count;
  sample_ = step_ = 0;
  in_block_ = 0;
}

size_t VoiceReader::read(int16_t* out, size_t max) {
  size_t n = 0;
  for (; n < max && left_; ++n, --left_) {
    if (!in_block_) {  // the block's head: a sample, and the size of the next step
      const int first = at_[0] | at_[1] << 8;
      sample_ = first >= 32768 ? first - 65536 : first;
      step_ = within(at_[2], 0, kStepMax);
      at_ += 4;
    } else {
      const unsigned code = in_block_ & 1 ? *at_ & 15u : *at_ >> 4;
      if (!(in_block_ & 1)) ++at_;
      const int step = kSteps[step_];
      int change = step >> 3;
      if (code & 1) change += step >> 2;
      if (code & 2) change += step >> 1;
      if (code & 4) change += step;
      sample_ = within(code & 8 ? sample_ - change : sample_ + change, -32768, 32767);
      step_ = within(step_ + kMoves[code & 7], 0, kStepMax);
    }
    out[n] = static_cast<int16_t>(sample_);
    if (++in_block_ == kBlockSamples) in_block_ = 0;
  }
  return n;
}

void VoiceReader::skip(size_t count) {
  int16_t pcm[256];
  while (count) {
    const size_t part = read(pcm, count < 256 ? count : 256);
    if (!part) return;
    count -= part;
  }
}

size_t voice_pause(const VoiceLine& line, size_t before) {
  const size_t kPart = kVoiceRate / 100, kPauseParts = 12;  // 10 ms; 120 ms
  const int kSilent = 500;
  int16_t pcm[kVoiceRate / 100];
  VoiceReader reader;
  reader.start(line);
  size_t pause = 0, quiet = 0;
  for (size_t at = 0; at + kPart <= before && reader.read(pcm, kPart) == kPart; at += kPart) {
    int loudest = 0;
    for (size_t i = 0; i < kPart; ++i) loudest = pcm[i] > loudest ? pcm[i] : -pcm[i] > loudest ? -pcm[i] : loudest;
    if (loudest < kSilent) {
      ++quiet;
    } else {
      if (quiet >= kPauseParts && at > 2 * kPart) pause = at - 2 * kPart;  // just before the voice is back
      quiet = 0;
    }
  }
  return pause;
}

Mood mood_from(const char* setting) {
  return !strcmp(setting, "hyped") ? kHyped : !strcmp(setting, "calm") ? kCalm : kCheeky;
}

bool has_lines(const VoiceCue& cue, bool adult) {
  for (size_t i = 0; i < cue.count; ++i)
    if (((cue.lines[i].moods & kAdult) != 0) == adult) return true;
  return false;
}

size_t pick_line(const VoiceCue& cue, Mood mood, Units units, bool adult, size_t last, uint32_t chance) {
  const unsigned other = units == kMetric ? kImperialOnly : kMetricOnly;
  const unsigned group = adult ? kAdult : 0;
  size_t rare = 0, usual = 0;
  for (size_t i = 0; i < cue.count; ++i)
    if ((cue.lines[i].moods & kAdult) == group && (cue.lines[i].moods & mood) && !(cue.lines[i].moods & other)) ++(cue.lines[i].moods & kRare ? rare : usual);
  const bool any = !usual && !rare;  // none for this mood: all but the rare ones will do
  if (rare && (!usual || chance % 10 == 0)) {
    size_t skip = chance / 10 % rare;
    for (size_t i = 0; i < cue.count; ++i) {
      const unsigned moods = cue.lines[i].moods;
      if ((moods & kAdult) == group && (moods & mood) && (moods & kRare) && !(moods & other) && !skip--) return i;
    }
  }
  size_t skip = last || any ? 0 : chance / 10 % usual;
  for (size_t k = 0; k < 2 * cue.count; ++k) {
    const size_t i = (last + k) % cue.count;
    const unsigned moods = cue.lines[i].moods;
    if ((moods & kAdult) == group && !(moods & (kRare | other)) && (any || (moods & mood)) && !skip--) return i;
  }
  return cue.count;
}

void voice_wave(const VoiceLine& line, uint8_t* out, size_t count) {
  VoiceReader reader;
  reader.start(line);
  for (size_t i = 0; i < count; ++i) out[i] = 0;
  if (!line.count || !count) return;
  int16_t pcm[512];
  size_t at = 0, part = 0;
  uint64_t sum = 0;
  unsigned loud[256] = {0}, most = 1;
  if (count > 256) return;
  for (size_t n; (n = reader.read(pcm, 512)) > 0;)
    for (size_t i = 0; i < n; ++i, ++at) {
      const size_t now = at * count / line.count;
      if (now != part) sum = 0, part = now;
      sum += static_cast<unsigned>(pcm[i] < 0 ? -pcm[i] : pcm[i]);
      if (part < count) loud[part] = static_cast<unsigned>(sum / (line.count / count + 1));
    }
  for (size_t i = 0; i < count; ++i)
    if (loud[i] > most) most = loud[i];
  for (size_t i = 0; i < count; ++i) out[i] = static_cast<uint8_t>(loud[i] * 255 / most);
}

}  // namespace crew
