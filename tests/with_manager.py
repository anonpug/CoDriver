# SPDX-License-Identifier: MPL-2.0
"""CoDriver's desktop build under NBT Manager's own application host: both of
its programs, with the host's controller messages, mixer and settings, and its
pause behind iDrive. Not part of `make test`, because it needs NBT Manager
built for the desktop, with its submodule:

    M=$PWD/build/manager; make -C ../manager NBT_SDK_DIR=$PWD/../sdk BUILD_DIR=$M \\
        $M/managerd-test $M/test-app-host $M/libfake_dsi.so
    python3 tests/with_manager.py            # seven minutes; or words from the names

It borrows the set-up of NBT Manager's tests/test_app_host.py (0.60.6)."""

import hashlib
import os
from pathlib import Path
import random
import re
import signal
import socket
import subprocess
import sys
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
MGR_DIR = Path(os.environ.get("NBT_MGR_DIR", ROOT.parent / "manager")).resolve()
os.environ.setdefault("NBT_BUILD_DIR", str(ROOT / "build/manager"))
os.environ.setdefault("LD_LIBRARY_PATH", "/nbt-test/lib")  # the car's HMI always has one
sys.path[:0] = [str(MGR_DIR), str(ROOT / "tests")]
from tests import test_app_host as host  # noqa: E402
from test_app import APP, MIXER, words, xvfb  # noqa: E402

BACK, OPTION = 1, 2  # the keys' places in the controller's message
PACKAGE = (ROOT / "release/package.args").read_text().splitlines()


def package(option):
    return [value for name, value in zip(PACKAGE, PACKAGE[1:]) if name == option]


class WithManager(host.AppHostTests):
    def value(self, name, text):
        """As NBT Manager's plugin does: over the old line, then cut."""
        self.values += 1
        line = f"{self.values} {text}\n".encode()
        fd = os.open(self.root / f"nbt-bridge1-cds-{name}", os.O_WRONLY | os.O_CREAT, 0o644)
        os.write(fd, line)
        os.ftruncate(fd, len(line))
        os.close(fd)

    def private(self, path, text, mode=0o600):
        (self.root / path).write_text(text)
        (self.root / path).chmod(mode)

    def launch(self, first=False, slow=0, meanwhile=None):
        """Starts it as its entry does. `first`: for the first time. `meanwhile`:
        while its screen loads, which takes `slow` seconds longer."""
        x, display = xvfb()
        self.addCleanup(lambda: (x.terminate(), x.wait()))
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            address = "127.0.0.1:%d" % s.getsockname()[1]
        runner = Path(self.tmp.name) / "runner"  # the host starts it as the mixer
        runner.write_text(f"#!/bin/sh\nexport NBT_MIX_CAPTURE={self.tmp.name}/sound NBT_PROMPT_EP=0 NBT_AUDIO_CONN=0 "
                          f"NBT_MIX_STATE={self.tmp.name}/level\nexec {MIXER} \"$2\" 2>/dev/null\n")
        runner.chmod(0o700)
        self.addCleanup(subprocess.run, ["pkill", "-f", f"{MIXER} {address}"], check=False)
        self.enterContext(host.mock.patch.dict(
            os.environ, {"NBT_TEST_RUNNER": str(runner), "NBT_TEST_MIXER_ADDRESS": address}))
        self.most_environment([])
        self.messages = self.root / "dsi-script"  # the controller's, as they come
        self.messages.unlink()
        os.mkfifo(self.messages)
        program = ("#!/usr/bin/python3\nimport os, sys, time\n"
                   f"os.environ.update(DISPLAY={display!r}, LIBGL_ALWAYS_SOFTWARE='1', NBT_NO_AUDIO='1')\n"
                   f"time.sleep({slow} if os.environ.get('NBT_ROLE') == 'app' else 0)\n"
                   f"os.execv({str(APP)!r}, [{str(APP)!r}] + sys.argv[1:])\n")
        self.private("apps/test/bin/app", program, 0o700)
        self.private("state/test/installed",
                     "NBTSTATE5\nsequence=00000000000000000001\nhighwater=00000000000000000001\n"
                     f"version=v1\nsha256={hashlib.sha256(program.encode()).hexdigest()}\n"
                     f"bridge={package('--bridge')[0]}\nbridge-uses={package('--bridge-uses')[0]}\n"
                     f"bridge-optional={package('--bridge-optional')[0]}\nbridge-cds={package('--bridge-cds')[0]}\n")
        self.private("state/test/settings.schema",
                     "NBTSETTINGS1\n" + "".join(f"setting={s}\n" for s in package("--setting")))
        self.data = self.root / "data/test"
        if not first:
            self.private("data/test/welcome", "1 0 0\n")
        self.values = 0
        self.value("engine.temperature", '{"temperature":{"engine":60,"oil":50}}')
        self.value("driving.speedActual", '{"speedActual":0}')
        self.value("driving.gear", '{"gear":3}')
        _, self.command = self.worker()
        self.open(meanwhile)

    def open(self, meanwhile=None):
        opened, had = [], self.app_log().count("ready, 1280x480")
        opener = threading.Thread(target=lambda: opened.append(open(self.messages, "w", buffering=1)), daemon=True)
        opener.start()
        self.assertEqual(self.command("START test"), "OK screen")
        opener.join(8)
        self.assertTrue(opened, self.app_log())
        self.controller, self.place = opened[0], 0x8001
        self.addCleanup(self.controller.close)
        self.knob()
        if meanwhile:
            meanwhile()
        self.wait_for(lambda: self.app_log().count("ready, 1280x480") > had)
        if not meanwhile:
            time.sleep(0.1)
            self.knob()  # the first place that a new host hears of is no turn
            time.sleep(0.7)

    def knob(self, down=0):
        data = bytes([0x4C, self.place >> 8, self.place & 0xFF, down, 0, 0, 0, 0xFF])
        self.controller.write(self.most_message(0xC46, data, fblock=0xE5, inst=3) + "\n")

    def turn(self, by):
        for _ in range(abs(by)):
            self.place += 1 if by > 0 else -1
            self.knob()
            time.sleep(0.05)

    def push(self, wait=0.3):
        self.knob(1)
        time.sleep(0.08)
        self.knob()
        time.sleep(wait)

    def key(self, place, held=0.08):
        for down in (1, 0):
            data = bytes(down if i == place else 0 for i in range(7))
            self.controller.write(self.most_message(0xC47, data, fblock=0xE5, inst=3) + "\n")
            time.sleep(held)
        time.sleep(0.4)

    def process_state(self):
        pid = host.lock_holder(self.lease)
        return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[0] if pid else "-"

    def idrive_comes(self, wait=0.0):
        os.kill(host.lock_holder(self.host_lock), signal.SIGUSR2)
        self.wait_for(lambda: self.process_state() == "T")
        time.sleep(wait)

    def idrive_goes(self):
        self.assertEqual(self.command("START test"), "OK screen")
        self.wait_for(lambda: self.process_state() != "T")

    def answer(self, place):
        """Of the background: whom it answered, when it began, whether it is quiet."""
        path = self.data / "answer"
        return path.read_text().split()[place] if path.exists() else ""

    def quiet(self):
        return self.answer(2) == "1"

    def screen_said(self, cue, mood="c", seconds=20):
        self.wait_for(lambda: re.search(f"Screen, Mixed with music: {words(cue, mood)}", self.app_log()), seconds)

    def ended(self, seconds=8):
        self.wait_for(lambda: self.command("RUNNING") == "RUNNING\t0", seconds)

    def stop(self, again=0):
        self.assertEqual(self.command("STOP test"), "OK")
        self.ended()
        self.wait_for(lambda: self.command("SERVICES") == "SERVICES\t0")
        self.assertEqual(self.command("QUIT"), "OK")
        self.assertNotRegex(self.app_log() + self.service_log(), r"crash|ended by signal|exited with status [1-9]")
        self.assertEqual(self.service_log().count("starting it again"), again)

    def test_cd_another_push_on_its_entry(self):
        """While it loads, held until it is there, right after, and when it comes back."""
        self.launch(first=True, slow=1, meanwhile=lambda: (time.sleep(0.3), self.push(), self.knob(1)))
        time.sleep(0.2)
        self.knob()
        self.push(wait=1)
        self.assertFalse((self.data / "welcome").exists())
        self.screen_said("welcome")
        self.screen_said("welcome_start")
        self.push()  # "Let's go"
        self.wait_for(lambda: (self.data / "welcome").exists())
        self.turn(-1)  # "Quiet"
        self.idrive_comes(3)
        self.idrive_goes()
        self.push(wait=1)
        self.assertFalse(self.quiet())
        self.push()
        self.wait_for(self.quiet)
        self.stop()

    def test_cd_back(self):
        self.launch()
        self.turn(3)
        self.push()  # "Car test"
        self.turn(2)
        self.push()  # "Journal"
        self.key(BACK)
        self.key(BACK, held=0.7)
        self.assertEqual(self.command("RUNNING").split("\t")[1], "1", self.app_log())
        self.key(BACK)
        self.ended()
        self.assertEqual(self.command("SERVICES"), "SERVICES\t1\ttest")
        self.open()
        self.turn(1)
        self.push()  # "Hear a line"
        self.screen_said("start")
        self.stop()

    def test_cd_idrive_comes_in_mid_sentence(self):
        self.launch()
        self.turn(1)
        self.push(wait=0.8)
        for away in (1, 4, 15):
            self.idrive_comes(away)
            self.idrive_goes()
            time.sleep(1)
        self.screen_said("start")
        self.push()
        self.screen_said("morning_start")
        self.stop()

    def test_cd_two_minutes_behind_idrive(self):
        """NBT Manager ends the screen then; the background talks on."""
        self.launch()
        self.idrive_comes()
        self.value("driving.gear", '{"gear":5}')
        for second in range(135):
            self.value("driving.speedActual", '{"speedActual":%d}' % (60 + second % 2))
            time.sleep(1)
        self.ended()
        self.assertEqual(self.command("SERVICES"), "SERVICES\t1\ttest")
        self.assertIn("Mixed with music", self.service_log())
        self.open()
        self.push()
        self.wait_for(self.quiet)
        self.stop()

    def test_cd_the_background_is_started_again(self):
        self.launch()
        self.wait_for(lambda: self.answer(1))
        began = self.answer(1)
        os.kill(int((self.data / "service").read_text().split()[1]), signal.SIGKILL)
        self.wait_for(lambda: self.answer(1) != began)
        time.sleep(0.5)
        self.push()
        self.wait_for(self.quiet)
        self.assertEqual(self.command("STOP test"), "OK")
        self.ended()
        self.assertEqual(self.command("QUIT"), "OK")

    def test_cd_settings_while_it_runs(self):
        self.launch()
        self.wait_for(lambda: self.answer(1))
        self.assertEqual(self.command("SET test talk off"), "OK")
        time.sleep(3)
        self.push(wait=1)  # "Quiet" is of no use now
        self.assertFalse((self.data / "mute").exists())
        self.value("driving.gear", '{"gear":5}')
        for second in range(5):
            self.value("driving.speedActual", '{"speedActual":%d}' % (50 + second % 2))
            time.sleep(1)
        self.assertNotIn("Mixed", self.service_log())
        self.assertEqual(self.command("SET test mood calm"), "OK")
        self.assertEqual(self.command("SET test talk often"), "OK")
        time.sleep(3)
        self.turn(1)
        self.push()
        self.screen_said("start", "k")
        self.stop()

    def test_cd_stop_in_mid_sentence(self):
        self.launch()
        for again in (True, True, False):
            self.turn(1)
            self.push(wait=0.9)
            began = time.monotonic()
            self.assertEqual(self.command("STOP test"), "OK")
            self.ended()
            self.wait_for(lambda: self.command("SERVICES") == "SERVICES\t0")
            self.assertLess(time.monotonic() - began, 3)
            if again:
                self.open()
        self.assertEqual(self.command("QUIT"), "OK")

    def test_cd_random(self):
        """Two minutes of anything: nothing crashes, hangs or ends by itself."""
        dice = random.Random(int(os.environ.get("SEED", "1")))
        self.launch(first=dice.random() < 0.5)
        speed, end = 0, time.monotonic() + float(os.environ.get("SECONDS_LONG", "120"))
        while time.monotonic() < end:
            what = dice.random()
            if self.command("RUNNING") == "RUNNING\t0":
                self.open()
            if what < 0.35:
                self.turn(dice.choice((-3, -1, 1, 1, 2, 5)))
            elif what < 0.60:
                self.push(wait=dice.choice((0, 0.05, 0.4)))
            elif what < 0.68:
                self.key(BACK, held=dice.choice((0.05, 0.1, 0.5, 1.2)))
            elif what < 0.70:
                self.key(OPTION)
            elif what < 0.80:
                speed = max(0, speed + dice.choice((-60, -20, -5, 5, 20, 40)))
                self.value("driving.speedActual", '{"speedActual":%d}' % speed)
            elif what < 0.83:
                self.value("driving.gear", '{"gear":%d}' % dice.choice((2, 3, 5)))
            elif what < 0.87:
                key, _, _, values = dice.choice(package("--setting")).split("|")
                self.assertEqual(self.command(f"SET test {key} {dice.choice(values.split(','))}"), "OK")
            elif what < 0.93:
                self.idrive_comes()
                if dice.random() < 0.3:
                    self.push(wait=0)
                time.sleep(dice.choice((0.1, 0.5, 2, 3.5, 6, 11)))
                self.idrive_goes()
            else:
                time.sleep(dice.choice((0.3, 1, 3)))
        self.stop()


if __name__ == "__main__":
    names = [n for n in dir(WithManager) if n.startswith("test_cd_")]
    wanted = [n for n in names if not sys.argv[1:] or any(word in n for word in sys.argv[1:])]
    result = unittest.TextTestRunner(verbosity=2).run(unittest.TestSuite(map(WithManager, wanted)))
    sys.exit(not result.wasSuccessful())
