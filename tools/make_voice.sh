#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Makes assets/voice/*.wav (needs flite and sox). The voice is Flite's "rms",
# a stand-in for the car test: the clips are recordings, so a better voice only
# replaces these files. 16 kHz mono; a little silence first, so that the car
# has lowered the music before the first word.
set -e
cd "$(dirname "$0")/../assets/voice"
say() {
  flite -voice rms --setf duration_stretch=1.05 -t "$2" -o "$1.tmp.wav"
  sox -D "$1.tmp.wav" -b 16 -r 16000 -c 1 "$1.wav" gain -n -3 pad 0.25 0.15
  rm "$1.tmp.wav"
}
say radio_check "Crew chief here. Radio check. If you hear this, your speakers work."
say background "This is crew chief, talking from the background."
say oil_warm "Oil's warm. You're good."
