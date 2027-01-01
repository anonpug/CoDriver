<!-- SPDX-License-Identifier: MPL-2.0 -->
# CoDriver

A rally co-driver for BMW iDrive. He talks over the music about how you drive.
C++11 on the NBT App SDK, a native program for NBT Evo. NBT Manager starts it
twice: with the screen and as a background service.

## Where to go

Read PROJECT_STATE.md for where things stand, then the folder's CONTEXT.md.

| Job | Folder |
| --- | --- |
| Change a screen, a button or a color | src |
| Change what he says or when | assets (the words) and src (the timing) |
| Fix a bug | src, then tests |
| Build it, or test it in a car | docs |
| Prepare a new version | release |
| Redraw the icon or update notices | tools |

## Leave alone

- legal: its files go into the app package. Add nothing else there.
- LICENSES, LICENSE: license texts.
- build folders: made by the build.

## Rules

- His warnings never replace the car warnings.
- A new line needs a row in assets/voice/lines.txt and its recording.
- Never lock a control because the car is moving.
- Never commit keys, a VIN or private data.
- Run `make test` after a code change.
