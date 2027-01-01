<!-- SPDX-License-Identifier: MPL-2.0 -->
# assets: his voice

`voice/lines.txt` is everything he says, one row per line. `voice/*.wav` are the
recordings of those lines, built into the program by tools/embed_voice.py.

## What to read

| Job | Read |
| --- | --- |
| Read or change what he says | voice/lines.txt |
| Turn new recordings into app sounds | ../tools/make_voice.sh |
| Where the voice comes from and its license | ../legal/README.md |

## Skip unless the job is about it

- Every .wav file: over a thousand sound files. Never open or list them all.

## Careful

- Every row in lines.txt needs its .wav, and a row name is the file name.
- The sounds are 16 kHz mono IMA ADPCM.
