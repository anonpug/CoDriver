# Crew Chief for iDrive

> **Warning: installing or modifying this software can brick your head unit. Recovery may require professional service or replacement, at your expense. Provided AS IS; use at your own risk, subject to applicable law.** [Read the risk and liability disclaimer](DISCLAIMER.md).

A rally co-driver for your BMW. He talks over your music about how you drive: launches, big stops, corners, smooth stretches, traffic jams, long red lights, low fuel, and high revs on cold oil. "Lovely line. I barely spilled my tea."

He knows nothing about the road ahead, so he only comments on what has just happened. **Never drive by what he says.**

![The main screen with example values](docs/assets/main.png)

*A picture of the screen with example values, not an in-car photo.*

## What it does

- **Quiet until I park** silences him for the rest of the drive. Only a very hot engine or oil still gets a warning.
- **Last drive** shows its time, firm corners, hardest corner, big stops and top revs.
- **Nothing is locked while you drive:** every button and page works. Keep your eyes on the road and leave the reading for when you are parked.
- **His words** are at the bottom of the screen while he talks.
- **Talk about my driving**, in NBT Manager's settings for Crew Chief: normal, often, rarely, warnings only, or off. Warnings are cold oil, a hot engine, hot oil, low fuel and ice.
- **Start with the car**, in the same place, has him on every drive. Without it he starts when you open Crew Chief.

## Status

This is version 0.0.6, an early test version ([what changed](CHANGELOG.md)). It passes its tests on a computer, with simulated drives.

**Nothing has been checked in a car yet:** not the sound, not the readings and their units, and not whether it goes on while iDrive shows maps or music. He uses the navigation voice, so check that your real navigation and phone calls stay clear before you rely on them. His warnings do not replace the car's own.

## Install

It needs NBT Manager on an NBT Evo head unit, and a signed `crewchief-0.0.6.nbt`. It is not in the NBTFoundry catalog yet.

1. While parked, open **More → Downloads** in NBT Manager's phone app, pick the file and approve it on iDrive. Allow car data. It installs over an older version.
2. Open **Crew Chief** from **App Manager**, play some music and press **Talk now**.
3. Turn on **Start with the car** for Crew Chief in NBT Manager.

Then:

- **[Do the test in the car](docs/car-test.md)** (10 minutes parked, then a normal drive)
- [Everything he can say](assets/voice/lines.txt)
- [Build it](docs/development.md)

## Your data

It reads temperatures, fuel level, speed, revs, gear, side acceleration, steering angle, drive mode, stability control and the time from iDrive, and sends the car nothing. They stay on the head unit, and uninstalling Crew Chief deletes its log and the last drive. The voice is a Scottish computer voice, standing in for a better one.

[License: MPL-2.0](LICENSE) · [Notices](legal/README.md) · [Disclaimer](DISCLAIMER.md)

Not affiliated with or endorsed by BMW AG. BMW, iDrive and NBT are trademarks of BMW AG.
