<!-- SPDX-License-Identifier: MPL-2.0 -->
# Build

CoDriver is C++11 on the [NBT App SDK](https://github.com/NBTFoundry/sdk), a native program for NBT Evo. It is not a module like GarageBook: at the pinned SDK commit, modules have no voice prompts (`MixPrompts`).

NBT Manager starts the program twice: with the screen (`src/main.cpp`) and as a background service (`src/app/service.cpp`). They share a few small files in the app's data folder (`src/core/link.hpp`).

Put the SDK next to this repository at the commit in `release/sdk.ref`, with its submodules, then:

```sh
make test                  # everything that runs on a desktop
make test-asan             # the same under AddressSanitizer and UBSan
make gallery               # the screens as pictures in build/gallery
make -C ../sdk toolchain   # once
make native                # build/nbt-codriver-native
make package APP_KEY=/path/to/your.key APP_SEQ=1   # needs NBT Manager's repository as ../manager
```

Raise `APP_SEQ` with every package you install, and keep the key out of the repository. The tests play into the SDK's own mixer, so they show that the sound is sent, not that a car plays it.

`tests/with_manager.py` runs both programs under NBT Manager's own host on a desktop: real controller messages, settings that change, and the pause while iDrive has the screen. What it needs is at its top.

What he says is in `assets/voice/lines.txt`; `tools/make_voice.sh <folder>` turns the recordings into the app's sounds. When he says it is in `src/core/codriver.cpp`: launches and braking from the speed, corners from the side acceleration. Moments, such as a corner, are said at once or not at all; conditions, such as traffic or low fuel, wait for a quiet moment. A sentence that fails to play does not count as said. A new line needs only a row in `lines.txt` and its recording.

`legal/README.md` has the voice's sources. Without a folder the script gives new lines a stand-in from Flite, so that they can be tested. The sounds are 16 kHz mono IMA ADPCM in blocks of 256 bytes, about 8 KB a second.
