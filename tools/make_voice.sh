#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Makes assets/voice/<name>.wav for every line of lines.txt from the recordings
# in a folder, <name>.flac or .wav (needs sox): tools/make_voice.sh <folder>.
# 16 kHz mono IMA ADPCM, a quarter of the size of plain sound; a little silence
# first, so that the car has lowered the music before the first word.
# With no folder, a line without a sound gets a stand-in from Flite's "awb".
set -e
from=${1:+$(cd "$1" && pwd)}
cd "$(dirname "$0")/../assets/voice"
missing=0
for name in $(sed -n 's/^\([a-z][a-z_0-9]*\)|.*/\1/p' lines.txt); do
  if [ -z "$from" ]; then
    [ -f "$name.wav" ] && continue
    flite -voice awb --setf duration_stretch=0.95 -t "$(sed -n "s/^$name|[a-z]*|//p" lines.txt)" -o "$name.tmp.wav"
    sound=$name.tmp.wav
  elif [ -f "$from/$name.flac" ]; then
    sound=$from/$name.flac
  elif [ -f "$from/$name.wav" ]; then
    sound=$from/$name.wav
  else
    echo "no recording of $name" >&2
    missing=1
    continue
  fi
  sox -D -G "$sound" -r 16000 -c 1 -e ima-adpcm -b 4 "$name.new.wav" highpass 60 pad 0.25 0.12
  mv "$name.new.wav" "$name.wav"
  rm -f "$name.tmp.wav"
done
exit $missing
