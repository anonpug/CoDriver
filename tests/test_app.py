# SPDX-License-Identifier: MPL-2.0
"""The desktop build as NBT Manager starts it: the health check, the screen
under Xvfb with the iDrive controller's socket, the background service beside
it, both speaking into the SDK's own mixer; the signed package."""

import os
from pathlib import Path
import array
import re
import select
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
APP = Path(os.environ.get("NBT_CODRIVER_APP", ROOT / "build/nbt-codriver-host"))
MGR_DIR = Path(os.environ.get("NBT_MGR_DIR", ROOT.parent / "manager"))
SDK_DIR = Path(os.environ.get("NBT_SDK_DIR", ROOT.parent / "sdk"))
MIXER = Path(os.environ.get("NBT_CODRIVER_MIXER", ROOT / "build/tests/host/mixer"))

PUSH, BACK = 1 << 0, 1 << 2  # the SDK's nbt/controller_wire.h


def controller_state(sequence, keys=0, rotation=0, connected=1):
    return struct.pack("<BBBBIIi", 0x43, 1, connected, 0, sequence, keys, rotation)


def xvfb():
    r, w = os.pipe()
    proc = subprocess.Popen(
        ["Xvfb", "-displayfd", str(w), "-screen", "0", "1280x480x24", "-nolisten", "tcp"],
        pass_fds=(w,), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.close(w)
    number = b""
    while not number.endswith(b"\n"):
        ready, _, _ = select.select([r], [], [], 10)
        chunk = os.read(r, 1) if ready else b""
        if not chunk:
            break
        number += chunk
    os.close(r)
    return proc, ":" + number.decode().strip()


class App:
    """The application, its log (standard error) read by line."""

    def __init__(self, env, args=(), pass_fds=(), page=None):
        full = {k: v for k, v in os.environ.items() if not k.startswith("NBT_")}
        full.update(env)
        command = [str(APP), *args]
        if page:  # NBT Manager hands the phone's page over as descriptor 11
            command = [sys.executable, "-c", "import os, sys; fd = os.open(sys.argv[1], os.O_RDWR); os.dup2(fd, 11);"
                       "os.execv(sys.argv[2], sys.argv[2:])", str(page), *command]
        self.proc = subprocess.Popen(command, stdout=subprocess.DEVNULL,
                                     stderr=subprocess.PIPE, env=full, pass_fds=pass_fds)
        self.lines, self.seen, self.buf = [], [], b""

    def wait(self, pattern, timeout=20.0):
        regex, deadline = re.compile(pattern), time.monotonic() + timeout
        while True:
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                line = raw.decode(errors="replace")
                self.lines.append(line)
                self.seen.append(line)
            for i, line in enumerate(self.lines):
                if regex.search(line):
                    del self.lines[: i + 1]
                    return line
            fd = self.proc.stderr.fileno()
            left = deadline - time.monotonic()
            ready, _, _ = select.select([fd], [], [], max(0.0, left)) if left > 0 else ([], [], [])
            chunk = os.read(fd, 4096) if ready else b""
            if not chunk:
                raise AssertionError(f"no line matching {pattern!r}; saw {self.seen[-30:]!r}")
            self.buf += chunk

    def stop(self, sig=signal.SIGTERM):
        """Sends `sig` (None: only waits for the end) and returns the status."""
        if sig is not None and self.proc.poll() is None:
            self.proc.send_signal(sig)
        _, err = self.proc.communicate(timeout=20)
        self.buf += err
        return self.proc.returncode


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
class CheckLaunchTest(unittest.TestCase):
    def test_reports_ready_without_a_window(self):
        with tempfile.TemporaryDirectory() as data:
            lease_fd = os.open(Path(data) / "lease", os.O_CREAT | os.O_RDWR, 0o600)
            rfd, wfd = os.pipe()
            app = App({"NBT_LAUNCH": "check", "NBT_DATA_DIR": data},
                      ["--ready-fd", str(wfd), "--lease-fd", str(lease_fd)], (wfd, lease_fd))
            os.close(wfd)
            try:
                app.wait(r"ready, 1280x480")
                for _ in range(2):  # ready, then a heartbeat
                    readable, _, _ = select.select([rfd], [], [], 5.0)
                    self.assertEqual(os.read(rfd, 1) if readable else b"", b"R")
                self.assertEqual(app.stop(), 0, app.seen[-20:])
                self.assertEqual(os.listdir(data), ["lease"])  # it leaves the folder alone
            finally:
                if app.proc.poll() is None:
                    app.proc.kill()
                os.close(rfd)
                os.close(lease_fd)


def words(cue, mood="", without="x"):
    """A pattern for any of a cue's lines, or of those with one mark and without others: 18+ ones only when asked for."""
    lines = (line.split("|") for line in (ROOT / "assets/voice/lines.txt").read_text().splitlines() if "|" in line and line[0] != "#")
    return '"(' + "|".join(re.escape(text) for name, moods, text in lines
                           if re.fullmatch(cue + r"_\d+", name) and mood in moods and not set(without) & set(moods)) + ')"'


@unittest.skipUnless(os.access(APP, os.X_OK) and os.access(MIXER, os.X_OK), "not built")
class LaunchTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="nbt-codriver-"))
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.data, self.car = self.tmp / "data", self.tmp / "car"
        self.data.mkdir()
        self.car.mkdir()
        (self.data / "welcome").write_text("1 0 0\n")  # not the first time
        self.sequence = 0
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.address = "127.0.0.1:%d" % s.getsockname()[1]
        self.sound = self.tmp / "sound"

    def mixer(self):
        env = dict(os.environ, NBT_MIX_CAPTURE=str(self.sound), NBT_PROMPT_EP="0", NBT_AUDIO_CONN="0",
                   NBT_MIX_STATE=str(self.tmp / "level"))
        proc = subprocess.Popen([str(MIXER), self.address], env=env, stderr=subprocess.DEVNULL)
        self.addCleanup(lambda: (proc.kill(), proc.wait()))
        for _ in range(100):
            hold = socket.socket()
            self.addCleanup(hold.close)
            try:  # NBT Manager's host holds the mixer as long as its program runs
                hold.connect(("127.0.0.1", int(self.address.split(":")[1])))
                hold.sendall(b"NBTMIXH\n")
                self.assertEqual(hold.recv(16), b"NBTMIXH 1\n")
                return
            except ConnectionRefusedError:
                time.sleep(0.05)
        self.fail("the mixer does not answer")

    def value(self, name, text):
        """As NBT Manager writes iDrive's values."""
        self.sequence += 1
        path = self.car / f"nbt-bridge1-cds-{name}"
        new = path.with_suffix(".next")
        new.write_text(f"{self.sequence} {text}\n")
        new.replace(path)

    def temperatures(self, engine, oil):
        self.value("engine.temperature", '{"temperature":{"engine":%d,"oil":%d}}' % (engine, oil))

    def launch(self, env, ready, fds=(), page=None):
        full = {"NBT_LAUNCH": "user", "NBT_DATA_DIR": str(self.data), "NBT_CDS_DIR": str(self.car),
                "NBT_AUDIO_MIXER": self.address, "NBT_NO_AUDIO": "1"}
        full.update(env)
        app = App(full, pass_fds=fds, page=page)
        self.addCleanup(lambda: app.proc.poll() is None and app.proc.kill())
        app.wait(ready)
        return app

    def service(self):
        return self.launch({"NBT_ROLE": "service", "NBT_BRIDGE_CAPS": "service,car-data"}, r"ready, service")

    def screen(self, early=(), **settings):
        """`early`: the keys that the controller reports while it loads."""
        x, display = xvfb()
        self.addCleanup(lambda: (x.terminate(), x.wait(timeout=5)))
        theirs, self.controller = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        glass, self.finger = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        for end in (theirs, self.controller, glass, self.finger):
            self.addCleanup(end.close)
        self.inputs, self.turned, self.touches = 0, 0, 0
        for keys in early:
            self.move(keys)
        app = self.launch({"NBT_ROLE": "app", "DISPLAY": display, "LIBGL_ALWAYS_SOFTWARE": "1",
                           "NBT_BRIDGE_CAPS": "show,controller,touch,car-data", "NBT_TOUCH_FD": str(glass.fileno()),
                           "NBT_CONTROLLER_FD": str(theirs.fileno()), **settings}, r"ready, 1280x480", (theirs.fileno(), glass.fileno()))
        if not early:
            self.move()  # keys count once all were seen up
            time.sleep(0.6)  # and a push only when the page has been there a moment
        return app

    def move(self, keys=0, turn=0):
        self.inputs += 1
        self.turned += turn
        self.controller.send(controller_state(self.inputs, keys, self.turned))

    def touch(self, *places, held=0.1):
        """A finger: down on the first place, over the others, and up from the last."""
        for state, (x, y) in [(1, places[0]), *((2, place) for place in places[1:]), (3, places[-1])]:
            self.touches += 1
            self.finger.send(struct.pack("<cBBBIHHBBHH", b"T", 1, 1, 0, self.touches, 1280, 480, 0, state, x, y))
            time.sleep(held)
        time.sleep(0.3)

    def push(self):
        self.move(PUSH)
        time.sleep(0.1)
        self.move()

    def back(self, held=0.1):
        self.move(BACK)
        time.sleep(held)
        self.move()
        time.sleep(0.3)

    def car_test(self):
        """From the first button of the home page to the first of the test's."""
        self.go(3)
        self.push()
        time.sleep(0.3)

    def go(self, rows):
        for _ in range(abs(rows)):
            self.move(turn=1 if rows > 0 else -1)
        time.sleep(0.3)

    def journal(self):
        return "".join(p.read_text() for p in (self.data / "journal", self.data / "journal-screen") if p.exists())

    def until(self, what, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if what():
                return
            time.sleep(0.1)
        self.fail("not in time; journal: " + self.journal())

    def loudest(self):
        data = self.sound.read_bytes() if self.sound.exists() else b""
        return max(map(abs, array.array("h", data[:len(data) // 2 * 2])), default=0)

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_the_screen_talks(self):
        self.mixer()
        app = self.screen()
        self.car_test()
        self.push()  # "Radio check"
        app.wait(r'Screen, Mixed with music: "Co-driver here', 15)
        self.assertGreater(self.loudest(), 8000)
        self.move(BACK)
        app.wait(r"BACK held: closing", 3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_back_leaves_from_the_home_page_only(self):
        """One short press a page, the last one closes the screen; he finishes his sentence and the background stays."""
        self.mixer()
        service, app = self.service(), self.screen()
        self.car_test()
        self.go(2)
        self.push()  # "Journal"
        time.sleep(0.3)
        self.back()  # to the test in the car
        self.back()  # home
        self.assertIsNone(app.proc.poll())
        self.push()  # home it was, with the cursor where it had been: the test opens again
        time.sleep(0.3)
        self.push()  # "Radio check"
        time.sleep(1.2)
        self.back(0.8)  # a firm press counts as well, and once
        self.assertIsNone(app.proc.poll())
        self.move(BACK)
        time.sleep(0.6)
        self.inputs += 1  # the controller's link is lost: nobody let go of the key
        self.controller.send(controller_state(self.inputs, 0, self.turned, connected=0))
        time.sleep(0.4)
        self.assertIsNone(app.proc.poll())
        self.move()
        self.back(0.6)
        app.wait(r"BACK: closing", 3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])
        heard = self.sound.stat().st_size
        time.sleep(1.5)
        self.assertGreater(self.sound.stat().st_size, heard)  # still talking
        self.assertIsNone(service.proc.poll())
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_a_second_push_on_its_entry(self):
        """While it loads, right after, and when it comes back: not for the button that the cursor is on."""
        (self.data / "welcome").unlink()
        service, app = self.service(), self.screen(early=(0, PUSH, 0, PUSH))
        time.sleep(0.1)
        self.move()
        self.push()
        time.sleep(1)
        self.assertFalse((self.data / "welcome").exists())
        self.push()  # "Let's go"
        self.until(lambda: (self.data / "welcome").exists(), 3)
        self.go(-1)  # "Quiet"
        quiet = lambda: (self.data / "answer").read_text().split()[2] == "1"
        for away in (0.5, 3):
            app.proc.send_signal(signal.SIGSTOP)
            if away == 3:
                self.push()  # from just before iDrive came
            time.sleep(away)
            app.proc.send_signal(signal.SIGCONT)
            app.proc.send_signal(signal.SIGUSR1)  # NBT Manager: be on the screen again
            time.sleep(0.1)
            self.push()
            time.sleep(1)
            self.assertFalse(quiet())
        self.push()
        self.until(quiet, 3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_a_finger(self):
        """A button takes a tap and a long press alike; a swipe to the right goes back."""
        self.mixer()
        app = self.screen()
        self.touch((640, 200))  # his words: no button
        self.touch((1090, 395))  # "Car test"
        self.touch((180, 395), held=1.3)  # "Radio check"
        app.wait(r'Screen, Mixed with music: "Co-driver here', 15)
        self.touch((300, 200), (700, 210))
        self.assertIsNone(app.proc.poll())
        self.touch((300, 200), (700, 210))
        app.wait(r"BACK: closing", 3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_the_welcome_comes_once(self):
        """He says who he is and what he needs by himself, again when asked, and never after "Let's go"."""
        self.mixer()
        (self.data / "welcome").unlink()
        app = self.screen()
        app.wait(f"Screen, Mixed with music: {words('welcome')}", 20)
        self.go(1)  # the cursor alone changes nothing
        app.wait(f"Screen, Mixed with music: {words('welcome_start')}", 20)
        self.assertFalse((self.data / "welcome").exists())
        self.push()  # "Say it again"
        app.wait(f"Screen, Mixed with music: {words('welcome')}", 20)
        self.go(-1)
        self.push()  # "Let's go": the second line is not said any more
        self.until(lambda: (self.data / "welcome").exists(), 3)
        self.push()  # on "Hear a line"
        app.wait(f"Screen, Mixed with music: {words('start')}", 15)
        self.back()
        app.wait(r"BACK: closing", 3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])
        app = self.screen()
        time.sleep(2)
        self.back()  # the first page again, not the welcome
        app.wait(r"BACK: closing", 3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_back_skips_the_welcome(self):
        """One press goes to the first page, and he drops what he had yet to say."""
        self.mixer()
        (self.data / "welcome").unlink()
        app = self.screen()
        self.back()
        self.assertTrue((self.data / "welcome").exists())
        time.sleep(2)
        self.assertIsNone(app.proc.poll())
        self.assertNotIn("Start with the car", self.journal())
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_the_welcome_with_talk_off(self):
        """He says nothing by himself, but does when asked."""
        self.mixer()
        (self.data / "welcome").unlink()
        app = self.screen(NBT_SETTING_TALK="off")
        time.sleep(3)
        self.assertNotIn("music", self.journal())
        self.go(1)
        self.push()  # "Say it again"
        app.wait(f"Screen, Mixed with music: {words('welcome')}", 20)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_no_mixer_is_said_so(self):
        app = self.screen()
        self.car_test()
        self.push()
        app.wait(r'Screen, No sound path: "Co-driver here', 5)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_the_background_talks_after_the_screen_is_gone(self):
        """What maps or music on the screen come to: only the service is left."""
        self.mixer()
        service, app = self.service(), self.screen()
        self.until(lambda: (self.data / "answer").exists(), 3)
        self.car_test()
        self.go(1)
        self.push()
        self.until(lambda: "Asked the background" in self.journal(), 3)
        time.sleep(0.5)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertEqual(self.loudest(), 0)
        service.wait(r'Mixed with music: "Still here', 45)
        self.assertGreater(self.loudest(), 8000)
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_the_background_says_the_oil_is_warm_once(self):
        self.mixer()
        self.temperatures(20, 20)
        self.value("sensors.fuel", '{"fuel":{"range":120,"reserve":0,"tanklevel":12}}')
        service = self.service()
        time.sleep(12)  # cold for 10 s
        self.temperatures(90, 84)
        service.wait(f"Mixed with music: {words('oil_warm', without='mx')}", 15)
        self.assertGreater(self.loudest(), 8000)
        self.temperatures(95, 95)
        time.sleep(3)
        self.assertEqual(service.stop(), 0, service.seen[-20:])
        journal = self.journal()
        self.assertEqual(journal.count('music: "Oil'), 1, journal)
        self.assertIn("Background started", journal)
        for reading in ("car says", "Fuel", "\u00b0F"):  # the journal is no log of the car
            self.assertNotIn(reading, journal)

    def test_metric(self):
        self.mixer()
        self.temperatures(20, 20)
        self.value("sensors.fuel", '{"fuel":{"range":120,"reserve":0,"tanklevel":12}}')
        service = self.launch({"NBT_ROLE": "service", "NBT_BRIDGE_CAPS": "service,car-data",
                               "NBT_SETTING_UNITS": "metric"}, r"ready, service")
        time.sleep(1)
        self.temperatures(90, 135)
        service.wait(f"Mixed with music: {words('oil_hot', without='ix')}", 20)
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_18_plus_lines_only_when_asked_for(self):
        """Off by default; with them on they take the place of the others."""
        self.mixer()
        self.temperatures(90, 135)
        for setting, pattern in ((None, words("oil_hot")), ("off", words("oil_hot")), ("on", words("oil_hot", "x", "-"))):
            env = {"NBT_ROLE": "service", "NBT_BRIDGE_CAPS": "service,car-data"}
            if setting:
                env["NBT_SETTING_ADULT"] = setting
            service = self.launch(env, r"ready, service")
            time.sleep(1)
            self.temperatures(90, 136)
            service.wait(f"Mixed with music: {pattern}", 25)
            self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_the_background_talks_about_the_driving(self):
        self.mixer()
        self.value("driving.gear", '{"gear":5}')
        self.value("vehicle.time", '{"time":{"hour":22,"minute":5,"second":0,"date":23,"month":12,"weekday":3,"year":2026}}')
        self.value("driving.speedActual", '{"speedActual":0}')
        service = self.service()
        time.sleep(1)
        self.value("driving.speedActual", '{"speedActual":50}')
        service.wait(f"Mixed with music: {words('night_start')}", 8)
        self.assertGreater(self.loudest(), 8000)
        time.sleep(24)
        self.value("driving.acceleration", '{"acceleration":{"lateral":-4.51,"longitudinal":0.20}}')
        time.sleep(2)
        self.value("driving.acceleration", '{"acceleration":{"lateral":-0.40,"longitudinal":0.20}}')
        service.wait(f"Mixed with music: {words('corner')}", 8)
        self.value("driving.speedActual", '{"speedActual":0}')
        self.value("driving.gear", '{"gear":3}')
        self.assertEqual(service.stop(), 0, service.seen[-20:])
        self.assertIn("side -4.51 to ", self.journal())

    def test_the_phone_page_and_the_memory(self):
        """What earlier drives left, on the phone and in his first words."""
        self.mixer()
        drive = "23 6 2 451 5240 8 %d end\n"
        end = 29967725  # 2026-12-23 22:05 in minutes
        (self.data / "drives").write_text("drives1 12 2\n" + drive % (end - 600) + drive.replace(" 8 ", " 6 ") % (end - 10))
        (self.data / "journal").write_text('1798000000 Navigation voice: "Hello there"\n1798000001 Dropped: "Not heard"\n')
        self.value("vehicle.time", '{"time":{"hour":22,"minute":5,"second":0,"date":23,"month":12,"weekday":3,"year":2026}}')
        self.value("driving.gear", '{"gear":5}')
        self.value("driving.speedActual", '{"speedActual":0}')
        page = self.tmp / "page"
        page.touch()
        service = self.launch({"NBT_ROLE": "service", "NBT_BRIDGE_CAPS": "service,car-data,companion", "NBT_COMPANION_FD": "11",
                               "NBT_COMPANION_EVENTS": str(self.tmp / "events"), "NBT_SETTING_MOOD": "calm"}, r"ready, service", page=page)
        self.until(lambda: "Hello there" in page.read_text(), 3)
        text = page.read_text()
        for line in ("title\tCoDriver", "text\tListening", "progress\tSmoothness: 6 out of 10\t60", "text\t23 min, 2 big stops",
                     "text\t6 firm corners, the hardest 0.46 g", "text\tSmoothness before that: 8"):
            self.assertIn(line + "\n", text)
        self.assertNotIn("Not heard", text)
        # By the car's clock, whatever the head unit's own one says.
        ahead = end - int(time.time()) // 60
        when = [time.strftime("%b %-d %H:%M", time.gmtime(1798000000 + 60 * (ahead + late))) for late in (0, 1)]
        self.assertTrue(any(f'text\t{at}  "Hello there"\n' in text for at in when), (when, text))
        time.sleep(1)
        self.value("driving.speedActual", '{"speedActual":50}')
        service.wait(f"Mixed with music: {words('back_soon', 'k')}", 10)
        self.until(lambda: "comfortable" in page.read_text(), 8)
        self.assertEqual(service.stop(), 0, service.seen[-20:])
        self.assertIn("text\tHe isn't running\n", page.read_text())  # not "Listening" for ever

    def test_quiet_calls_off_the_test_sentence(self):
        self.mixer()
        service = self.service()
        now = int(time.monotonic() * 1000)
        (self.data / "request").write_text(f"{now} {now + 3000} 1\n")  # talk in 3 s
        time.sleep(1)
        now = int(time.monotonic() * 1000)
        (self.data / "mute").write_text(f"{now} 0 2\n")  # quiet, and before the service looks
        (self.data / "request").write_text(f"{now + 1} 0 0\n")  # another wish takes the request's place
        time.sleep(4)
        self.assertEqual(self.loudest(), 0)
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_no_talking_when_the_screen_cannot_be_told(self):
        """Two processes share one voice: what cannot be announced is not said."""
        self.mixer()
        (self.data / "words").mkdir()  # nothing can be written there
        service = self.service()
        now = int(time.monotonic() * 1000)
        (self.data / "request").write_text(f"{now} {now + 500} 1\n")
        time.sleep(3)
        self.assertEqual(self.loudest(), 0)
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_an_unreadable_history_is_kept(self):
        (self.data / "drives").write_text("drives9 from a later version\n")
        service = self.service()
        self.until(lambda: "drives.unread" in self.journal(), 3)
        self.assertEqual((self.data / "drives.unread").read_text(), "drives9 from a later version\n")
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_a_drive_that_the_car_slept_after(self):
        """It ended when the car was last awake, not when it woke up."""
        clock = '{"time":{"hour":%d,"minute":5,"second":0,"date":%d,"month":12,"weekday":3,"year":2026}}'
        self.value("vehicle.time", clock % (22, 22))
        self.value("driving.gear", '{"gear":3}')
        self.value("driving.speedActual", '{"speedActual":0}')
        service = self.service()
        time.sleep(1)
        self.value("driving.gear", '{"gear":5}')
        for i in range(66):
            self.value("driving.speedActual", '{"speedActual":%d}' % (50 + i % 2))
            time.sleep(1)
        self.value("driving.speedActual", '{"speedActual":0}')
        self.value("driving.gear", '{"gear":3}')
        time.sleep(95)  # awake for 30 s, then asleep for a minute and more
        self.assertFalse((self.data / "drives").exists())
        (self.data / "drives.next").mkdir()  # the drive cannot be written at first
        self.value("driving.speedActual", '{"speedActual":0}')  # awake, the clock not heard from yet
        self.until(lambda: "could not be saved" in self.journal(), 5)
        (self.data / "drives.next").rmdir()
        self.until(lambda: (self.data / "drives").exists(), 35)  # tried again
        self.assertIn(" 29966285 end", (self.data / "drives").read_text())  # 22:05 the evening before
        self.value("driving.gear", '{"gear":5}')
        self.value("driving.speedActual", '{"speedActual":40}')
        service.wait(f": {words('start')}", 10)  # not "Back already?" by the clock from before the sleep
        for i in range(66):  # a second drive, and the clock is never heard from
            self.value("driving.speedActual", '{"speedActual":%d}' % (40 + i % 2))
            time.sleep(1)
        self.assertEqual(service.stop(), 0, service.seen[-20:])
        records = (self.data / "drives").read_text().splitlines()[1:]
        self.assertEqual(len(records), 2, records)
        self.assertTrue(records[1].endswith(" 0 end"), records)  # no date, rather than the first drive's

    def test_a_sentence_ends_though_the_program_is_paused(self):
        self.mixer()
        self.value("driving.speedActual", '{"speedActual":0}')
        service = self.service()
        time.sleep(1)
        self.value("driving.speedActual", '{"speedActual":50}')
        self.until(lambda: self.loudest() > 8000, 5)
        service.proc.send_signal(signal.SIGSTOP)
        time.sleep(1.6)  # what was sent ahead before 0.0.7
        heard = self.sound.stat().st_size
        time.sleep(5)
        service.proc.send_signal(signal.SIGCONT)
        service.wait(f"Mixed with music: {words('start')}", 3)
        rest = array.array("h", self.sound.read_bytes()[heard:])
        self.assertGreater(max(map(abs, rest)), 4000)
        # Stopped on the road: what the drive showed is written down all the same.
        self.assertEqual(service.stop(), 0, service.seen[-20:])
        self.assertIn("Drive: 0 min", self.journal())

    def test_a_restart_in_mid_sentence(self):
        """The mixer plays the line to its end, and the next one waits for that. What the files
        say from before the head unit started is not being said."""
        self.mixer()
        ahead = int(time.monotonic() * 1000) + 3600000
        for name in ("words", "words-screen"):
            (self.data / name).write_text(f"{ahead} 4 0\n")
        said = lambda name="words": (self.data / name).read_text().split()
        self.value("driving.speedActual", '{"speedActual":0}')
        service = self.service()
        self.until(lambda: said() == said("words-screen") == ["0", "0", "0"], 3)
        time.sleep(1)
        self.value("driving.speedActual", '{"speedActual":50}')
        self.until(lambda: self.loudest() > 8000, 5)
        first = said()
        self.assertEqual(first[1], "4")  # one of "start"
        service.proc.kill()
        service.proc.wait()
        self.value("driving.speedActual", '{"speedActual":0}')  # on the move he would greet again first
        service = self.service()
        now = int(time.monotonic() * 1000)
        (self.data / "request").write_text(f"{now} {now + 600} 1\n")
        self.until(lambda: said()[1] == "1", 15)  # the test sentence
        recording = (ROOT / f"assets/voice/start_{int(first[2]) + 1}.wav").read_bytes()
        length = struct.unpack_from("<I", recording, recording.index(b"fact") + 8)[0] / 16
        self.assertGreater(int(said()[0]) - int(first[0]), length)
        service.wait(f"Mixed with music: {words('background')}", 15)
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_the_rest_of_a_dropped_sentence(self):
        """NBT Manager's mixer can throw away the rest of a line that it plays itself."""
        server = socket.create_server(("127.0.0.1", int(self.address.split(":")[1])))
        self.addCleanup(server.close)
        prompts, times = [], []

        def mix():
            client = server.accept()[0]
            stream = client.makefile("rb")
            stream.read(8)
            client.sendall(b"NBTMIXP 1\n")
            while len(head := stream.read(4)) == 4:
                data = stream.read(head[2] | head[3] << 8)
                if head[:1] == b"B":
                    prompts.append(b"")
                    times.append([time.monotonic()])
                elif head[:1] == b"P":
                    prompts[-1] += data
                else:
                    times[-1].append(time.monotonic())
                    first = len(prompts) == 1
                    time.sleep(1.5 if first else 0.3)
                    client.sendall(bytes([ord("D"), 0, 1, 0, 0 if first else 2]))
            client.close()

        threading.Thread(target=mix, daemon=True).start()
        self.temperatures(120, 120)
        service = self.service()
        service.wait(f"Mixed with music: {words('engine_hot')}", 25)
        self.assertEqual(service.stop(), 0, service.seen[-20:])
        self.assertEqual(len(prompts), 2)
        whole, rest = prompts
        self.assertLess(times[0][1] - times[0][0], 0.5)  # sent at once
        self.assertTrue(whole.endswith(bytes(12800)))  # 0.4 s of silence
        self.assertTrue(whole.endswith(rest))
        self.assertGreater(len(rest), len(whole) - 2 * 16000 * 1.5)  # none is lost

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_everything_works_while_driving(self):
        self.mixer()
        self.value("driving.speedActual", '{"speedActual":0}')
        service, app = self.service(), self.screen()
        self.until(lambda: (self.data / "answer").exists(), 3)
        time.sleep(0.5)
        self.push()
        self.until(lambda: (self.data / "answer").read_text().endswith(" 1\n"), 3)
        self.value("driving.speedActual", '{"speedActual":50}')
        time.sleep(1.5)
        self.go(1)
        self.push()  # "Hear a line"
        app.wait(f"Screen, Mixed with music: {words('start')}", 15)
        self.go(-1)
        self.car_test()
        self.push()  # "Radio check"
        app.wait(r'Screen, Mixed with music: "Co-driver here', 15)
        self.go(1)
        self.push()
        self.until(lambda: "Asked the background" in self.journal(), 3)
        self.go(1)
        self.push()  # "Journal", and back home to where the cursor was
        self.back()
        self.back()
        self.go(-3)
        self.push()
        self.until(lambda: (self.data / "answer").read_text().endswith(" 0\n"), 3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_the_screen_and_the_background_take_turns(self):
        """The mixer scrambles two prompts at once."""
        self.mixer()
        self.value("driving.speedActual", '{"speedActual":0}')
        service, app = self.service(), self.screen()
        talks = lambda name: (self.data / name).exists() and not (self.data / name).read_text().startswith("0 ")
        both, done = [], threading.Event()

        def watch():
            while not done.is_set():
                # What is still said on a second look was said at the same time.
                if talks("words") and talks("words-screen") and talks("words"):
                    both.append(time.monotonic())
                time.sleep(0.01)

        watcher = threading.Thread(target=watch)
        watcher.start()
        self.addCleanup(lambda: (done.set(), watcher.join()))
        self.car_test()
        self.value("driving.speedActual", '{"speedActual":50}')
        self.until(lambda: talks("words"), 8)
        self.push()  # "Radio check", in the middle of his sentence
        app.wait(r'Screen, Mixed with music: "Co-driver here', 25)
        journal = self.journal()
        self.assertEqual(journal.count("music"), 2, journal)
        # And the other way round: the background waits for the screen.
        self.back()
        self.go(-2)
        self.push()
        self.until(lambda: talks("words-screen"), 3)
        self.temperatures(135, 100)
        service.wait(f"Mixed with music: {words('engine_hot')}", 25)
        app.wait(f"Screen, Mixed with music: {words('start')}", 5)
        self.assertEqual(both, [])
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_the_screen_finds_a_restarted_service(self):
        """NBT Manager starts a service that crashed again."""
        first, app = self.service(), self.screen()
        answer = lambda: (self.data / "answer").read_text().split() if (self.data / "answer").exists() else ["", "", ""]
        self.until(lambda: answer()[0], 3)
        began = answer()[1]
        time.sleep(0.5)
        self.push()
        self.until(lambda: answer()[2] == "1", 3)
        first.proc.kill()
        first.proc.wait()
        time.sleep(1)
        second = self.service()
        # The new one answers what the screen asked last, and is not quiet.
        self.until(lambda: answer()[1] != began and answer()[2] == "0", 3)
        time.sleep(0.5)
        self.push()  # which the screen knows: this asks for quiet, not for its end
        self.until(lambda: answer()[2] == "1", 3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertEqual(second.stop(), 0, second.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_the_screen_notices_that_the_service_ended(self):
        """However it ended, and long before the screen asks again."""
        service, app = self.service(), self.screen()
        self.until(lambda: (self.data / "answer").exists(), 3)
        time.sleep(0.5)
        service.proc.kill()
        service.proc.wait()
        time.sleep(1)
        self.push()  # "Quiet", with nobody there to be quiet
        time.sleep(1)
        self.assertFalse((self.data / "mute").exists())
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    @unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
    def test_a_waiting_line_is_dropped_when_the_screen_is_covered(self):
        """NBT Manager pauses the program while iDrive has the screen."""
        for covered in (False, True):
            self.mixer() if not covered else None
            app = self.screen()
            self.car_test()
            # The background is in the middle of a sentence.
            (self.data / "words").write_text("%d 0 0\n" % (time.monotonic() * 1000))
            self.push()  # "Radio check" waits for it
            time.sleep(0.5)
            self.assertNotIn("Screen,", self.journal())
            if covered:
                app.proc.send_signal(signal.SIGSTOP)
                time.sleep(3)
                app.proc.send_signal(signal.SIGCONT)
            (self.data / "words").write_text("0 0 0\n")
            if covered:
                time.sleep(8)
                self.assertNotIn("Screen,", self.journal())
            else:
                self.until(lambda: "Screen," in self.journal(), 12)
                (self.data / "journal-screen").unlink()
            self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_old_values_are_not_news(self):
        """The car sleeps: its last values stay in their files, and say nothing."""
        self.mixer()
        self.temperatures(20, 20)
        self.value("driving.speedActual", '{"speedActual":0}')
        service = self.service()
        time.sleep(34)
        self.temperatures(125, 20)  # one more, and no other: awake for 30 s
        service.wait(f"Mixed with music: {words('engine_hot')}", 15)
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_a_missing_mixer_is_tried_again(self):
        self.temperatures(125, 90)
        service = self.service()
        service.wait(f"No sound path: {words('engine_hot')}", 15)
        self.mixer()
        for _ in range(65):
            self.temperatures(125 + _ % 2, 90)
            time.sleep(1)
        service.wait(f"Mixed with music: {words('engine_hot')}", 15)
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_talk_off_is_quiet(self):
        self.mixer()
        self.value("driving.speedActual", '{"speedActual":0}')
        service = self.launch({"NBT_ROLE": "service", "NBT_BRIDGE_CAPS": "service,car-data",
                               "NBT_SETTING_TALK": "off"}, r"ready, service")
        time.sleep(1)
        self.value("driving.speedActual", '{"speedActual":50}')
        time.sleep(3)
        self.assertNotIn("music", self.journal())
        self.assertEqual(service.stop(), 0)

    def test_an_old_request_is_not_said(self):
        self.mixer()
        # From before the head unit started: its clock began again, so the time can lie ahead.
        (self.data / "request").write_text("5 %d 1\n" % (time.monotonic() * 1000 + 2500))
        service = self.service()
        self.until(lambda: (self.data / "answer").exists(), 3)
        time.sleep(4)
        self.assertNotIn("Still", self.journal())
        self.assertEqual(service.stop(), 0)

    def test_quiet_from_before_a_restart_is_over(self):
        """The clock begins anew with the head unit: an old wish can look like a later one."""
        self.mixer()
        now = int(time.monotonic() * 1000)
        (self.data / "mute").write_text(f"{now + 3600000} 0 2\n")
        (self.data / "request").write_text(f"{now + 3600000} {now + 3500} 1\n")
        service = self.service()
        time.sleep(4)
        self.assertEqual((self.data / "answer").read_text().split()[2], "0")
        self.assertEqual(self.loudest(), 0)
        now = int(time.monotonic() * 1000)  # a new one counts, though its number is lower
        (self.data / "mute").write_text(f"{now} 0 2\n")
        self.until(lambda: (self.data / "answer").read_text().split()[2] == "1", 3)
        self.assertEqual(service.stop(), 0, service.seen[-20:])

    def test_a_history_that_can_be_read_later_is_kept(self):
        good = "drives1 7 1\n20 3 1 400 4000 8 0 end\n"
        (self.data / "drives").write_text("damaged\n")
        for i in range(1, 10):
            (self.data / ("drives.unread" if i == 1 else f"drives.unread.{i}")).write_text("earlier\n")
        self.value("driving.gear", '{"gear":5}')
        self.value("driving.speedActual", '{"speedActual":50}')
        service = self.service()
        self.until(lambda: "new ones wait" in self.journal(), 3)
        (self.data / "drives").write_text(good)
        for i in range(66):
            self.value("driving.speedActual", '{"speedActual":%d}' % (50 + i % 2))
            time.sleep(1)
        self.assertEqual(service.stop(), 0, service.seen[-20:])
        kept = (self.data / "drives").read_text().splitlines()
        self.assertEqual((kept[0], kept[1], len(kept)), ("drives1 8 2", good.splitlines()[1], 3))


class PackageTest(unittest.TestCase):
    def test_nbt_manager_takes_the_package(self):
        """`make package` with this checkout's program, signed with a throw-away key."""
        verify, program = MGR_DIR / "build/nbt-verify", ROOT / "build/nbt-codriver-native"
        if not verify.exists() or not program.exists():
            if os.environ.get("NBT_REQUIRE_PACKAGES"):
                self.fail("the program or build/nbt-verify is missing")
            self.skipTest("the program or the manager's build/nbt-verify is not built")
        with tempfile.TemporaryDirectory() as tmp:
            key, public, out = Path(tmp) / "app.key", Path(tmp) / "app.pub", Path(tmp) / "app.nbt"
            subprocess.run(["openssl", "genrsa", "-out", key, "3072"], check=True, capture_output=True)
            subprocess.run(["openssl", "rsa", "-in", key, "-pubout", "-out", public], check=True, capture_output=True)
            made = subprocess.run(["make", "package", f"PACKAGE_INPUT={program}", f"PACKAGE={out}", f"APP_KEY={key}",
                                   f"NBT_MGR_DIR={MGR_DIR.resolve()}", f"NBT_SDK_DIR={SDK_DIR.resolve()}"],
                                  cwd=ROOT, capture_output=True, text=True)
            self.assertEqual(made.returncode, 0, made.stdout + made.stderr)
            lines = subprocess.run([str(verify), "--platform", "qnx6.5-armv7le", str(out), str(public), "codriver",
                                    "nbt_6.5_armv7"], check=True, capture_output=True, text=True).stdout.splitlines()
            for line in ("app=codriver", "bridge=1.10", "bridge-uses=show,controller",
                         "bridge-optional=status,live-settings,touch,car-data,service,companion,number-keys",
                         "bridge-cds=engine.temperature,sensors.temperatureExterior,sensors.fuel,driving.speedActual,"
                         "engine.RPMSpeed,driving.gear,driving.acceleration,driving.steeringWheel,"
                         "driving.mode,driving.DSCActive,vehicle.time"):
                self.assertIn(line, lines)


class NoticeTest(unittest.TestCase):
    def test_the_notices_are_current(self):
        check = subprocess.run([sys.executable, str(ROOT / "tools/make_notice.py"), "--check"],
                               env=dict(os.environ, NBT_SDK_DIR=str(SDK_DIR)), capture_output=True, text=True)
        if "no picolibc notices" in check.stderr:
            self.skipTest("no NBT toolchain for its notices")
        self.assertEqual(check.returncode, 0, check.stderr)


if __name__ == "__main__":
    unittest.main()
