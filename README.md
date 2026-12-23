# Crew Chief for iDrive

> **Warning: installing or modifying this software can brick your head unit. Recovery may require professional service or replacement, at your expense. Provided AS IS; use at your own risk, subject to applicable law.** [Read the risk and liability disclaimer](DISCLAIMER.md).

A rally co-driver for your BMW. He talks over your music about how you drive: launches, big stops, corners, smooth stretches, traffic jams, long red lights, low fuel, and high revs on cold oil. "Lovely line. I barely spilled my tea."

He knows nothing about the road ahead, so he only comments on what has just happened. **Never drive by what he says.**

**This version is a car test.** Nothing has been checked in a car yet. It has to show three things:

1. Does the voice reach the car's speakers?
2. Which readings does the car give, and are they right?
3. Does it keep working while iDrive shows maps or music?

![The test's screen with example values](docs/assets/main.png)

*A picture of the test's screen with example values, not an in-car photo.*

- **[Do the test in the car](docs/car-test.md)** (10 minutes parked, then a normal drive)
- [Everything he can say](assets/voice/lines.txt)
- [Build it](docs/development.md)

It reads temperatures, fuel level, speed, revs, gear, side acceleration, steering angle, drive mode, stability control and the time from iDrive, and sends the car nothing. They stay on the head unit. It needs NBT Manager on an NBT Evo head unit. The voice is a Scottish computer voice, standing in for a better one.

[License: MPL-2.0](LICENSE) · [Notices](legal/README.md) · [Disclaimer](DISCLAIMER.md)

Not affiliated with or endorsed by BMW AG. BMW, iDrive and NBT are trademarks of BMW AG.
