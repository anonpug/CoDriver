#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""embed_voice.py OUT.cpp assets/voice/lines.txt: the recordings beside
lines.txt as arrays, by cue (src/app/voice.hpp). A cue without a line, or a
line of an unknown cue, does not compile."""
from pathlib import Path
import re
import struct
import sys


def adpcm(path):
    """A WAV file's sound and its number of samples: 16 kHz mono IMA ADPCM."""
    data, at, parts = path.read_bytes(), 12, {}
    while at + 8 <= len(data):
        name, size = struct.unpack("<4sI", data[at:at + 8])
        parts[name] = data[at + 8:at + 8 + size]
        at += 8 + size + size % 2
    fmt = struct.unpack("<HHIIHHHH", parts[b"fmt "][:20])
    if (fmt[0], fmt[1], fmt[2], fmt[4], fmt[5]) != (17, 1, 16000, 256, 4):
        sys.exit(f"{path}: not 16 kHz mono IMA ADPCM in blocks of 256 bytes")
    sound = parts[b"data"]
    # A block: its first sample, then two in each byte.
    room = sum(1 + 2 * (len(sound[k:k + 256]) - 4) for k in range(0, len(sound), 256))
    return sound, min(struct.unpack("<I", parts[b"fact"][:4])[0], room)


def main():
    out, lines = Path(sys.argv[1]), Path(sys.argv[2])
    text = ["// Made by tools/embed_voice.py from assets/voice.", '#include "app/voice.hpp"', "namespace crew {", "namespace {"]
    cues = {}
    for line in lines.read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        name, moods, words = line.split("|")
        if not moods or set(moods) - set("chkrimx") or not set(moods) & set("chk") or set("im") <= set(moods):
            sys.exit(f"{lines}: {line}")
        bits = sum({"c": 1, "h": 2, "k": 4, "r": 8, "i": 16, "m": 32, "x": 64}[m] for m in set(moods))
        cue, number = re.fullmatch(r"([a-z_]+)_(\d+)", name).groups()
        cues.setdefault(cue, [])
        if int(number) != len(cues[cue]) + 1 or '"' in words or "\\" in words:
            sys.exit(f"{lines}: {line}")
        sound, count = adpcm(lines.parent / f"{name}.wav")
        text.append(f"const uint8_t k_{name}[] = {{")
        text += [",".join(map(str, sound[k:k + 32])) + "," for k in range(0, len(sound), 32)]
        text.append("};")
        cues[cue].append(f'{{"{words}", {bits}u, k_{name}, {count}u}}')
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
