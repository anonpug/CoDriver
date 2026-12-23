# Crew Chief for iDrive

> **Warning: installing or modifying this software can brick your head unit. Recovery may require professional service or replacement, at your expense. Provided AS IS; use at your own risk, subject to applicable law.** [Read the risk and liability disclaimer](DISCLAIMER.md).

A voice in your BMW that tells you what matters: "Oil's warm. You're good." It is meant to keep talking while maps or music are on the screen.

**So far this is only a car test.** It answers three questions before the real app is built, and nothing has been checked in a car yet:

1. Does the voice reach the car's speakers?
2. Which temperatures does the car give, and are they right?
3. Does it keep working while iDrive shows something else?

![The test's screen with example values](docs/assets/main.png)

*A picture of the test's screen with example values, not an in-car photo.*

- **[Do the test in the car](docs/car-test.md)** (about 10 minutes, parked, plus one cold start)
- [Build it](docs/development.md)

It reads the engine and oil temperature, the outside temperature and the fuel level from iDrive, and sends the car nothing. It needs NBT Manager on an NBT Evo head unit. The voice is a computer voice standing in for a better one.

[License: MPL-2.0](LICENSE) · [Notices](legal/README.md) · [Disclaimer](DISCLAIMER.md)

Not affiliated with or endorsed by BMW AG. BMW, iDrive and NBT are trademarks of BMW AG.
