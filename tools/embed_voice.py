#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""embed_voice.py OUT.cpp CLIP.wav...: the clips as arrays, in the order given
(src/app/voice.hpp's enum Clip)."""
import sys
import wave


def main():
    out, clips = sys.argv[1], sys.argv[2:]
    text = ['// Made by tools/embed_voice.py from assets/voice.', '#include "app/voice.hpp"', "namespace crew {", "namespace {"]
    rows = []
    for i, path in enumerate(clips):
        with wave.open(path) as w:
            if (w.getnchannels(), w.getsampwidth(), w.getframerate()) != (1, 2, 16000):
                sys.exit(f"{path}: not 16 kHz mono 16-bit")
            data = w.readframes(w.getnframes())
        samples = [int.from_bytes(data[k:k + 2], "little", signed=True) for k in range(0, len(data), 2)]
        text.append(f"const int16_t kClip{i}[] = {{")
        text += [",".join(map(str, samples[k:k + 24])) + "," for k in range(0, len(samples), 24)]
        text.append("};")
        rows.append(f"{{kClip{i}, {len(samples)}u}}")
    text += ["}  // namespace", f"const VoiceClip kVoice[kClipCount] = {{{', '.join(rows)}}};", "}  // namespace crew", ""]
    with open(out, "w") as f:
        f.write("\n".join(text))


if __name__ == "__main__":
    main()
