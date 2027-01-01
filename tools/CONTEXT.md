<!-- SPDX-License-Identifier: MPL-2.0 -->
# tools: helper scripts

Run by hand or by the Makefile. None of them is part of the app.

## What to read

| Job | Read |
| --- | --- |
| Put the recordings into the program | embed_voice.py |
| Make app sounds from source recordings | make_voice.sh |
| Redraw the menu icon | make_icon.py |
| Rewrite legal/NOTICE.txt (`make notice`) | make_notice.py |
| Turn gallery pictures into PNG | ppm_to_png.py |

## Skip unless the job is about it

- All of it for app behavior: nothing here runs in the car.

## Careful

- Run `make notice` after a change of the SDK or toolchain, and commit legal/NOTICE.txt.
