<!-- SPDX-License-Identifier: MPL-2.0 -->
# tests: tests on a computer

`make test` runs all but with_manager.py (../docs/development.md has the how-to);
`make test-asan` adds memory checks.

## What to read

| Job | Read |
| --- | --- |
| When he talks | test_core.cpp |
| The real program: screen, service, phone, package | test_app.py |
| Both programs under NBT Manager | with_manager.py |
| Text that does not fit | render_gallery.cpp |
| Sound reaching the mixer | mixer.cpp |

## Careful

- The tests show that sound is sent, not that a car plays it.
