# CoDriver for iDrive

> **Warning: installing or modifying this software can brick your head unit. Recovery may require professional service or replacement, at your expense. Provided AS IS; use at your own risk, subject to applicable law.** [Read the risk and liability disclaimer](DISCLAIMER.md).

A rally co-driver for your BMW. He talks over your music about how you drive: launches, big stops, corners, smooth stretches, traffic jams, long red lights, parking in three goes, a full tank, low fuel, and high revs on cold oil. "Lovely line! I barely spilled my tea! Barely!"

He knows nothing about the road ahead, so he only comments on what has just happened. **Never drive by what he says.**

![He says a line in his speech bubble, above the oil, engine, fuel and outside temperature](docs/assets/main.png)

| | |
| --- | --- |
| ![High revs on cold oil: he says so, and the readings are blue](docs/assets/cold.png)<br>**Cold oil, high revs.** He says so, and the readings stay blue until they are warm. | ![The last drive: smoothness, hardest corner, top revs, time, firm corners and big stops](docs/assets/drive.png)<br>**Last drive.** How smooth it was, with the drives before. |
| ![Quiet: his eyes are shut and Talk again is lit](docs/assets/quiet.png)<br>**Quiet.** One press, and only an engine warning gets through until you park. | ![The welcome: he introduces himself and asks for Start with the car](docs/assets/welcome.png)<br>**The first time.** He introduces himself, which tests the sound. |

*Pictures of the screens with example values, not in-car photos.*

## What it does

- **1,104 lines in a computer voice**: 535 regular ones, with rare ones, some for holidays and jokes about BMWs, and 569 for adults (below).
- **A welcome** the first time you open CoDriver: he introduces himself, which also tests the sound, and tells you which setting he needs.
- **A stage report when you park:** how smooth the drive was, out of ten, and what he thinks of it. Hard stops, launches and big corners cost points; speed has no part in it.
- **He remembers your drives:** whether this one was smoother, how long you were away, and your tenth, fiftieth and hundredth.
- **Mood**, in NBT Manager's settings for CoDriver: cheeky, hyped or calm.
- **18+ lines (swearing)**, in the same settings and off by default. Turned on, swearing and sex jokes take the place of the regular lines, and he also tells a joke when nothing has happened for a few minutes on the move (none on "warnings only"). They show on the screen and the phone page too. **Mind who is in the car.**
- **Units**, in the same place: °F, gallons and mph, or °C, liters and km/h, on the screen and in what he says.
- **A phone page** in NBT Manager's app: the last drive and what he said.
- **Quiet** silences him for the rest of the drive, never the next one. Only a very hot engine or oil still gets a warning.
- **Last drive** shows its smoothness, hardest corner, top revs, time, firm corners and big stops, and how smooth the drives before were.
- **BACK works as in iDrive:** a press goes back a page, and from the first page it leaves CoDriver. He keeps talking in the background.
- **Nothing is locked while you drive:** every button and page works. Keep your eyes on the road and leave the reading for when you are parked.
- **On the screen** he sits in his helmet and says his lines in a speech bubble, above the oil, engine, fuel and outside temperature. His eyes are shut while he is quiet.
- **Talk about my driving**, in the same settings: normal, often, rarely, warnings only, or off. Warnings are cold oil, a hot engine, hot oil, low fuel and ice.
- **Start with the car**, in the same place, has him on every drive. Without it he starts when you open CoDriver.

## Status

This is version 1.0.2 ([what changed](CHANGELOG.md)), tested on a desktop. The version before it is in use in one car, a 2017 340i with NBT Evo. There he is heard to the end of every line, keeps talking over maps and music, gets along with the car's navigation and phone calls, and shows the right temperatures and fuel level.

**Your car may differ.** He uses the navigation voice and can't tell when the car's own directions or a call are on, so check on your first drive that those stay clear. Readings your car doesn't give, such as the drive mode, only cost him a few remarks. His warnings do not replace the car's own.

## Install

It needs NBT Manager on an NBT Evo head unit.

1. While parked, open **Apps** in NBT Manager's phone app, choose CoDriver and approve it on iDrive. Car data is among what it asks for: that is how he knows how you drive. A new version is listed as a beta first, for those who turned on **Beta releases** there. You can also [build it](docs/development.md) with your own key.
2. Open **CoDriver** from **App Manager**, play some music and listen to him introduce himself. Heard nothing? Turn the volume up while he talks.
3. Turn on **Start with the car** for CoDriver in NBT Manager.

Then:

- [Check the sound and the readings in your car](docs/car-test.md) (10 minutes parked, then a normal drive)
- [Everything he can say](assets/voice/lines.txt)
- [Build it](docs/development.md)

## Your data

It reads temperatures, fuel level, speed, revs, gear, side acceleration, steering angle, drive mode, stability control and the time from iDrive, and sends the car nothing. They stay on the head unit, and uninstalling CoDriver deletes its log and the drives it remembers (the last 30, in numbers only). Its phone page goes to your own phone, through NBT Manager. The voice is a computer's, not a real person's ([how it was made](legal/README.md)).

[License: MPL-2.0](LICENSE) · [Notices](legal/README.md) · [Disclaimer](DISCLAIMER.md)

Not affiliated with or endorsed by BMW AG. BMW, iDrive and NBT are trademarks of BMW AG.
