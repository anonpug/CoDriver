#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Makes assets/voice/<name>.wav from lines.txt (needs flite and sox). The voice
# is Flite's Scottish "awb", made to sound like a rally car's intercom. It is a
# stand-in: a better voice only replaces these files. 16 kHz mono IMA ADPCM, a
# quarter of the size of plain sound; a little silence first, so that the car
# has lowered the music before the first word.
set -e
cd "$(dirname "$0")/../assets/voice"
rm -f ./*.wav
grep '^[a-z]' lines.txt | while IFS='|' read -r name words; do
  flite -voice awb --setf duration_stretch=0.95 -t "$words" -o "$name.tmp.wav"
  sox -D "$name.tmp.wav" -r 16000 -c 1 -e ima-adpcm -b 4 "$name.wav" gain -8 highpass 280 lowpass 4200 \
    compand 0.01,0.15 6:-70,-60,-18 -2 -90 0.02 overdrive 4 0 gain -n -2 pad 0.25 0.12
  rm "$name.tmp.wav"
done
