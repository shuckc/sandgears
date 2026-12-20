#!/usr/bin/env python3
"""A simulated sandgears board, for trying the web player without the table.

    python3 firmware/tools/sgmock.py [--http-port 8080] [--host 127.0.0.1] [--speed 25] [-v]

Serves the real web player (sgweb.py) on a fake serial port that answers the
firmware commands the page uses, with the same replies the board prints:

- ``?``: the status table, the polar line, drivers, rlimit and the planner;
- ``job ...`` / ``pt <theta> <rho>`` / ``end``: streamed jobs, including
  click mode (``click=1``: ``? queue full`` past 64 points). The magnet moves
  from point to point in a straight line in (theta, rho), at the ball speed
  with the firmware's acceleration, and reports ``job: point N ...`` every
  200 ms, ``job: idle at point N ...`` when a click job comes to rest and
  ``job: done ...`` when an ended job drains;
- ``stop`` and ``!``: stop the job; ``on`` / ``off``: the drivers.

Anything else (homing, presets generated on the board with ``gen``, raw
axis moves) is answered with ``? not simulated``. The magnet starts at the
pattern centre, as after ``home all``.
"""

import argparse
import math
import os
import re
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
from sgterm import Board  # noqa: E402  (the same serial reader the terminal uses)

# The firmware's numbers (stepper-test.ino, motion.ino)
T_STEPS_PER_DEG = 40.0         # arm: Y steps per degree
R_STEPS_PER_MM = 48.50         # radius: X steps per mm
RCENTRE = 161                  # pattern centre, steps outside the homing point
RHO_MAX = 109.0                # mm: the default rlimit
PB_ADMIT = 64                  # points a job queues before click mode refuses more
BALL_ACCEL = 100.0             # mm/s^2
REPORT_S = 0.2                 # job: point lines, as often as the board prints them
TICK_S = 0.01


def rho_home():
    return -RCENTRE / R_STEPS_PER_MM   # rho (mm) at R = 0, the homing point


class MockBoard:
    """Duck-types the pyserial port that sgterm.Board reads and writes."""

    def __init__(self, speed=25.0, verbose=False):
        self.speed = speed               # ball speed, mm/s (bspeed)
        self.verbose = verbose
        self.out = bytearray()
        self.cond = threading.Condition()
        self.inbuf = b""
        self.deg, self.mm = 0.0, 0.0      # magnet position
        self.v = 0.0                      # ball speed now, mm/s
        self.drivers = True
        self.job = None
        self.lock = threading.RLock()
        self.rlimit = round((RHO_MAX - rho_home()) * R_STEPS_PER_MM)
        threading.Thread(target=self._run, daemon=True).start()

    # ---- pyserial surface ----

    @property
    def in_waiting(self):
        with self.cond:
            return len(self.out)

    def read(self, n=1):
        with self.cond:
            if not self.out:
                self.cond.wait(0.1)
            data = bytes(self.out[:n])
            del self.out[:n]
            return data

    def write(self, data):
        self.inbuf += data
        if b"!" in self.inbuf:               # the immediate stop, even mid-line
            self.inbuf = self.inbuf.replace(b"!", b"")
            self._stop(immediate=True)
        while b"\n" in self.inbuf:
            line, self.inbuf = self.inbuf.split(b"\n", 1)
            line = line.decode("latin1").strip()
            if line:
                self._command(line)
        return len(data)

    def close(self):
        pass

    # ---- replies ----

    def _say(self, text):
        if self.verbose:
            print(f"  < {text}")
        with self.cond:
            self.out += (text + "\r\n").encode("latin1")
            self.cond.notify()

    def _polar(self):
        t = round(self.deg * T_STEPS_PER_DEG)
        r = round((self.mm - rho_home()) * R_STEPS_PER_MM)
        return f"T={t} ({self.deg:.2f} deg)  R={r} (rho {self.mm:.2f} mm)"

    def _status(self):
        t = round(self.deg * T_STEPS_PER_DEG)
        r = round((self.mm - rho_home()) * R_STEPS_PER_MM)
        x = r + round(2 * t / 9)   # the rack follows 2/9 of every arm step
        busy = self.job is not None and (self.job["queue"] or self.v > 0)
        self._say("axis      pos   target  speed/max   accel  hlimit  state")
        for name, pos in (("X", x), ("Y", t), ("Z", 0), ("E", 0)):
            self._say(f"  {name} {pos:9d} {pos:9d} {0:5d}/{1600:<5d} {3200:6d} {8000:7d}  "
                      + ("moving" if busy and name in "XY" else "idle"))
        self._say("switches: X=open(H) NC   Y=open(H) NC   Z=open(H) NC   E=open(L) NO   ")
        self._say(f"polar: {self._polar()}{', moving' if busy else ''}, coupling +, rcentre {RCENTRE}, "
                  f"rlimit {self.rlimit} (rho {rho_home() + self.rlimit / R_STEPS_PER_MM:.1f} mm)")
        self._say(f"drivers {'on' if self.drivers else 'off'}, homing speed 400")
        kind = "idle" if self.job is None else "stream"
        queued = len(self.job["queue"]) if self.job else 0
        self._say(f"planner: {kind}, points {queued}/{PB_ADMIT}, blocks {min(queued, 16)}/16, "
                  f"ball {self.speed:.1f} mm/s, {BALL_ACCEL:.0f} mm/s2, jerk 400 steps/s, underruns 0")
        self._say("play: preset 1 of 10, playnext off, autohome off")

    # ---- commands ----

    def _command(self, line):
        if self.verbose:
            print(f"  > {line}")
        with self.lock:
            words = line.split()
            cmd = words[0].lower()
            if cmd in ("?", "status"):
                self._status()
            elif cmd == "job":
                self._job(words[1:])
            elif cmd == "pt":
                self._pt(words[1:])
            elif cmd == "end":
                if self.job is None:
                    self._say("? no job running")
                else:
                    self.job["ending"] = True
            elif cmd == "stop":
                self._stop()
            elif cmd == "on":
                self.drivers = True
                self._say("drivers on")
            elif cmd == "off":
                self._stop(immediate=True)
                self.drivers = False
                self._say("drivers off (motors free; positions may no longer be true)")
            elif cmd == "bspeed" and len(words) > 1:
                self.speed = float(words[1])
                self._say("ok")
            else:
                self._say(f"? not simulated: {line}")

    def _job(self, args):
        if self.job is not None:
            if self.job["click"] and not self.job["queue"] and self.v == 0:
                self._finish("job: done ")   # an idle click job gives way, as on the board
            else:
                self._say("? motion busy")
                return
        settings = {"rmax": rho_home() + (self.rlimit - 1) / R_STEPS_PER_MM, "rot": 0.0, "mirror": 0.0,
                    "speed": 0.0, "dry": 0.0, "click": 0.0}
        for a in args:
            m = re.fullmatch(r"(\w+)=(-?[\d.]+)", a)
            if not m or m.group(1) not in settings:
                self._say("? usage: job rmax=<mm> rot=<deg> mirror=0|1 speed=<mm/s> dry=0|1 click=0|1")
                return
            settings[m.group(1)] = float(m.group(2))
        self.job = {"rmax": settings["rmax"], "rot": settings["rot"], "sign": -1 if settings["mirror"] else 1,
                    "speed": settings["speed"] or self.speed, "click": bool(settings["click"]),
                    "queue": [], "points": 0, "at": 0, "ending": False, "stopping": False,
                    "offset": None, "idle_said": False, "started": time.monotonic(), "reported": 0.0}
        self._say("job: started stream")

    def _pt(self, args):
        j = self.job
        if j is None or j["ending"]:
            self._say("? no streamed job (start one with job)")
            return
        try:
            th, rho = float(args[0]), float(args[1])
        except (IndexError, ValueError):
            self._say("? usage: pt <theta> <rho>")
            return
        if j["click"] and len(j["queue"]) >= PB_ADMIT:
            self._say("? queue full")
            return
        deg = j["sign"] * math.degrees(th) + j["rot"]
        if j["offset"] is None:   # the first point: the copy of its angle nearest the arm
            j["offset"] = 360.0 * round((self.deg - deg) / 360.0)
        j["points"] += 1
        j["queue"].append((j["points"], deg + j["offset"], min(max(rho, 0.0), 1.0) * j["rmax"]))
        j["idle_said"] = False
        self._say("ok")

    def _stop(self, immediate=False):
        with self.lock:
            j = self.job
            if j is None:
                if not immediate:
                    self._say("stopped")
                return
            if immediate:
                self.v = 0.0
                self._say(f"job: aborted at point {j['at']}")
                self._finish("job: ended after ")
            else:
                self._say("job: stopping")
                j["stopping"] = True

    def _finish(self, msg):
        j, self.job = self.job, None
        self.v = 0.0
        self._say(f"{msg}{j['points']} points {time.monotonic() - j['started']:.1f} s")

    # ---- motion ----

    @staticmethod
    def _length(p0, p1):
        """Ball path length (mm) of the (theta, rho) straight line from p0 to p1."""
        (t0, r0), (t1, r1) = p0, p1
        n = max(1, int(abs(t1 - t0) / 2) + 1)
        dt, dr = math.radians(t1 - t0) / n, (r1 - r0) / n
        return sum(math.hypot((r0 + dr * (k + 0.5)) * dt, dr) for k in range(n))

    def _run(self):
        last = time.monotonic()
        while True:
            time.sleep(TICK_S)
            now = time.monotonic()
            dt, last = now - last, now
            with self.lock:
                self._tick(dt, now)

    def _tick(self, dt, now):
        j = self.job
        if j is None:
            return
        if j["stopping"]:
            # decelerate along the path, then drop the rest of the queue
            self.v = max(0.0, self.v - BALL_ACCEL * dt)
            if self.v == 0.0 or not j["queue"]:
                self._say(f"job: stopped at point {j['at']}")
                self._finish("job: ended after ")
                return
        if not j["queue"]:
            if j["ending"]:
                self._finish("job: done ")
            elif j["click"] and not j["idle_said"]:
                j["idle_said"] = True
                self._say(f"job: idle at point {j['points']} {self._polar()}")
            return
        # the newest point always ends at rest: slow down to stop there
        path = [(self.deg, self.mm)] + [(d, m) for _, d, m in j["queue"]]
        remaining = sum(self._length(path[k], path[k + 1]) for k in range(len(path) - 1))
        vmax = min(j["speed"], math.sqrt(2 * BALL_ACCEL * remaining))
        self.v = min(vmax, self.v + BALL_ACCEL * dt) if not j["stopping"] else self.v
        step = self.v * dt
        while step > 0 and j["queue"]:
            n, deg, mm = j["queue"][0]
            j["at"] = n
            seg = self._length((self.deg, self.mm), (deg, mm))
            if seg <= step:
                self.deg, self.mm = deg, mm
                j["queue"].pop(0)
                step -= seg
            else:
                f = step / seg
                self.deg += (deg - self.deg) * f
                self.mm += (mm - self.mm) * f
                step = 0
        if not j["queue"]:
            self.v = 0.0
        if now - j["reported"] >= REPORT_S and (j["queue"] or self.v > 0):
            j["reported"] = now
            self._say(f"job: point {j['at']} {self._polar()}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--http-port", type=int, default=8080)
    ap.add_argument("--speed", type=float, default=25.0, help="ball speed, mm/s (the firmware's default is 25)")
    ap.add_argument("-v", "--verbose", action="store_true", help="print the serial traffic")
    args = ap.parse_args()
    try:
        import sgweb
    except ImportError as e:
        sys.exit(f"the web player needs aiohttp ({e}); run inside the venv that has it")

    port = MockBoard(speed=args.speed, verbose=args.verbose)
    board = Board(port)
    web = sgweb.WebApp(board, args.host, args.http_port, log=print)
    board.start()
    web.start()
    print("simulated board: Ctrl-C to quit")
    try:
        threading.Event().wait()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
