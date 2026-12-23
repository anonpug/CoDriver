#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""embed_voice.py OUT.cpp assets/voice/lines.txt: the recordings beside
lines.txt as arrays, by cue (src/app/voice.hpp). A cue without a line, or a
line of an unknown cue, does not compile."""
from pathlib import Path
import re
import sys
import wave


def main():
    out, lines = Path(sys.argv[1]), Path(sys.argv[2])
    text = ["// Made by tools/embed_voice.py from assets/voice.", '#include "app/voice.hpp"', "namespace crew {", "namespace {"]
    cues = {}
    for line in lines.read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        name, words = line.split("|")
        cue, number = re.fullmatch(r"([a-z_]+)_(\d+)", name).groups()
        cues.setdefault(cue, [])
        if int(number) != len(cues[cue]) + 1 or '"' in words or "\\" in words:
            sys.exit(f"{lines}: {line}")
        with wave.open(str(lines.parent / f"{name}.wav")) as w:
            if (w.getnchannels(), w.getsampwidth(), w.getframerate()) != (1, 2, 16000):
                sys.exit(f"{name}.wav: not 16 kHz mono 16-bit")
            data = w.readframes(w.getnframes())
        samples = [int.from_bytes(data[k:k + 2], "little", signed=True) for k in range(0, len(data), 2)]
        text.append(f"const int16_t k_{name}[] = {{")
        text += [",".join(map(str, samples[k:k + 24])) + "," for k in range(0, len(samples), 24)]
        text.append("};")
        cues[cue].append(f'{{"{words}", k_{name}, {len(samples)}u}}')
    for cue, rows in cues.items():
        text.append(f"const VoiceLine k_{cue}[] = {{{', '.join(rows)}}};")
    text += ["const VoiceCue kNone = {0, 0};", "}  // namespace", "VoiceCue voice(Cue cue) {", "  switch (cue) {"]
    for cue, rows in cues.items():
        enum = "k" + "".join(part.capitalize() for part in cue.split("_"))
        text += [f"    case {enum}: {{", f"      const VoiceCue v = {{k_{cue}, {len(rows)}u}};", "      return v;", "    }"]
    text += ["    case kCueCount: break;", "  }", "  return kNone;", "}", "}  // namespace crew", ""]
    out.write_text("\n".join(text))


if __name__ == "__main__":
    main()
