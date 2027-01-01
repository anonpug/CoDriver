<!-- SPDX-License-Identifier: MPL-2.0 -->
# src: the app's code

| Folder | What is in it |
| --- | --- |
| core | What there is to say, memory of drives, journal, link files |
| app | Screen, speaker, voice, service, phone page |
| main.cpp | Start-up and main loop of the screen program |

## What to read

| Job | Read |
| --- | --- |
| When he says something | core/codriver.hpp, then core/codriver.cpp |
| Car readings | core/readings.cpp, app/car.hpp |
| Drives remembered and journal | core/memory.cpp, core/journal.cpp |
| Screen and background program talking | core/link.hpp |
| Background program | app/service.cpp |
| Playing a line | app/speaker.cpp, app/voice_reader.cpp |
| What a page shows | app/screen.cpp, app/view.hpp |
| Drawing | app/paint.cpp |
| Phone page | app/phone.cpp |

## Skip unless the job is about it

- app/voice.hpp: declares the built-in recordings.

## Careful

- Each link file is written by one of the two programs only.
- Moments are said at once or not at all; conditions wait for a quiet moment.
