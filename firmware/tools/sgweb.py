"""Web app for sgterm: load a theta-rho pattern, preview it, play it on the table.

Started by `sgterm --web`. Runs aiohttp on its own thread and event loop,
sharing sgterm's serial link (Board).

Theta-rho (.thr) files: one "theta rho" pair per line (space or comma
separated); '#' starts a comment. theta is in radians and cumulative (it keeps
counting past 2*pi, so a file can wind many turns); rho runs from 0 at the
centre to 1 at the edge. See https://duneweaver.com/docs/polar-kinematic-101.

Playback sends each point as the firmware's absolute polar move
"P <degrees> <mm>", where mm = rho * max radius. The firmware runs each one as
a single coordinated X/Y move, so between points the magnet follows a
straight line in (theta, rho), a spiral segment, which is how theta-rho
patterns are meant to be drawn, and it compensates the arm-to-radius
coupling. The next point is sent when the firmware reports "done:".
"""

import asyncio
import collections
import json
import math
import pathlib
import re
import subprocess
import threading
import time

from aiohttp import WSMsgType, web


HERE = pathlib.Path(__file__).resolve().parent
GENPTS = HERE / "genpts"  # the firmware's pattern generators, built for the PC (make -C firmware/tools)
LOG_KEEP = 300


def parse_thr(text):
    """Return ([(theta, rho), ...], number of unreadable lines)."""
    points, bad = [], 0
    for raw in text.splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        parts = re.split(r"[\s,]+", line)
        try:
            points.append((float(parts[0]), float(parts[1])))
        except (ValueError, IndexError):
            bad += 1
    return points, bad


class WebApp:
    def __init__(self, board, host, port, log):
        self.board = board
        self.host, self.port = host, port
        self.log = log                      # prints to the terminal
        self.loop = None
        self.sockets = set()
        self.lines = collections.deque(maxlen=LOG_KEEP)
        self.replies = None                 # asyncio.Queue while the player waits on the board

        self.name = None
        self.points = []
        self.preset = None                  # (generator key, param=value args) when a preset is loaded
        self.playing = False
        self.paused = False
        self.stop_req = False
        self.index = 0
        self.error = None
        self.started = None
        self.t_first = None                 # time the first pattern point was reached
        self.i_first = 0
        self.last_state = 0.0
        self.opts = {}
        self.pos = None                     # last known (degrees, rho mm) from the board
        self.last_pos = 0.0
        self.click = None                   # click mode: an open click=1 job (see _click)
        self.click_lock = asyncio.Lock()
        self.axes = {}                      # raw motor positions, X/Y/Z/E -> steps
        self.drivers = None                 # motor drivers on/off as the board last reported
        self.rmax_default = None            # mm: the board's rlimit radius, the default max radius
        board.add_listener(self._on_line)
        self.catalogue = self._load_generators()

    # ---- presets: the firmware's generators, via genpts ----

    def _load_generators(self):
        """Build genpts if it is missing or older than its sources, then read
        its catalogue. Presets are the same C++ the board runs."""
        srcs = [HERE / "genpts.cpp", HERE.parent / "libraries/sandgen/src/sandgen.cpp",
                HERE.parent / "libraries/sandgen/src/sandgen.h"]
        if not GENPTS.exists() or any(p.stat().st_mtime > GENPTS.stat().st_mtime for p in srcs):
            r = subprocess.run(["make", "-C", str(HERE), "genpts"], capture_output=True, text=True)
            if r.returncode != 0:
                self.log(f"[web] could not build genpts, so no presets: {r.stderr.strip()[-300:]}")
                return []
        r = subprocess.run([str(GENPTS), "--list"], capture_output=True, text=True)
        if r.returncode != 0:
            self.log(f"[web] genpts --list failed: {r.stderr.strip()}")
            return []
        return json.loads(r.stdout)

    async def _generate(self, key, values):
        spec = next((g for g in self.catalogue if g["key"] == key), None)
        if spec is None:
            raise RuntimeError(f"no preset {key!r}")
        args = []
        for p in spec["params"]:
            v = float(values.get(p["key"], p["default"]))
            args.append(f"{p['key']}={v:g}")
        # for the board's gen command, only parameters that differ from their defaults
        changed = [a for a, p in zip(args, spec["params"]) if float(a.split("=", 1)[1]) != float(p["default"])]
        proc = await asyncio.create_subprocess_exec(str(GENPTS), key, *args, stdout=asyncio.subprocess.PIPE,
                                                    stderr=asyncio.subprocess.PIPE)
        out, err = await proc.communicate()
        if proc.returncode != 0:
            raise RuntimeError(f"genpts {key}: {err.decode().strip()}")
        points, _ = parse_thr(out.decode())
        return points, f"{spec['name']} ({', '.join(args)})", changed

    # ---- plumbing ----

    def start(self):
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        asyncio.run(self._main())

    async def _main(self):
        self.loop = asyncio.get_running_loop()
        app = web.Application(client_max_size=64 * 1024 * 1024)
        app.router.add_get("/", self._index)
        app.router.add_get("/ws", self._ws)
        runner = web.AppRunner(app)
        await runner.setup()
        try:
            await web.TCPSite(runner, self.host, self.port).start()
        except OSError as e:
            self.log(f"[web] could not listen on {self.host}:{self.port}: {e}")
            return
        self.log(f"[web] pattern player on http://{'localhost' if self.host in ('127.0.0.1', '0.0.0.0') else self.host}:{self.port}/")
        await asyncio.Event().wait()

    def quiet(self, line):
        """True for board lines the terminal should not echo: the per-point
        chatter while a pattern plays (the web page shows progress instead)."""
        busy = self.playing or self.click is not None
        return busy and (line == "ok" or line.startswith(("job: point", "done", "(coupling off")))

    def _on_line(self, line):  # reader thread
        if self.loop:
            self.loop.call_soon_threadsafe(self._dispatch, line)

    def _dispatch(self, line):  # event loop
        if self.replies is not None:
            self.replies.put_nowait(line)
        self._track_position(line)
        self._track_axes(line)
        if self.click is not None and not self.playing:
            self._click_line(line)
        if (self.playing or self.click is not None) and (line == "ok" or line.startswith("job: point")):
            return  # too chatty for the page's console too; progress covers it
        self.lines.append(line)
        self._broadcast({"type": "line", "text": line})

    POS_RE = re.compile(r"T=-?\d+ \((-?[\d.]+) deg\)\s+R=-?\d+ \(rho (-?[\d.]+) mm\)")

    AXIS_ROW_RE = re.compile(r"^\s+([XYZE])\s+(-?\d+)\s+-?\d+\s")      # status table row
    AXIS_AT_RE = re.compile(r"\b([XYZE]) at (-?\d+)")                  # done: / stopped ... X at 200
    AXIS_HOMED_RE = re.compile(r"^([XYZE]) homed:")                    # ... position set to 0
    MACHINE_RE = re.compile(r"^(home [XYZE]|home all|zero [XYZE]|[XYZE] -?\d+|[XYZE]=0|on|off|stop|\?)$")
    DRIVERS_RE = re.compile(r"^drivers (on|off)\b")                   # change reports and the status line
    RLIMIT_RE = re.compile(r"rlimit -?\d+ \(rho (-?[\d.]+) mm\)")      # in the status line

    def _track_axes(self, line):
        """Raw motor positions for the Machine panel, from what the board prints."""
        changed = False
        m = self.AXIS_ROW_RE.match(line) or self.AXIS_AT_RE.search(line)
        if m:
            self.axes[m.group(1)] = int(m.group(2))
            changed = True
        m = self.AXIS_HOMED_RE.match(line)
        if m:
            self.axes[m.group(1)] = 0
            changed = True
        r = self.RLIMIT_RE.search(line)
        if r:
            # just inside the limit: the board prints it rounded to 0.1 mm
            mm = math.floor(float(r.group(1)) * 10) / 10 - 0.1
            if mm != self.rmax_default:
                self.rmax_default = mm
                self._broadcast({"type": "limits", "rmax": mm})
        d = self.DRIVERS_RE.match(line)
        if d:
            self.drivers = d.group(1) == "on"
            self._broadcast({"type": "drivers", "on": self.drivers})
        if line == "zeroed":
            self.board.send("?")  # it doesn't say which axis: ask for the table
        if changed and not self.playing:
            self._broadcast({"type": "axes", "axes": self.axes})

    def _track_position(self, line):
        """Pick the magnet's position out of status and done: lines, for the
        marker on the preview (throttled while a pattern streams)."""
        m = self.POS_RE.search(line)
        if not m:
            return
        self.pos = (float(m.group(1)), float(m.group(2)))
        now = time.monotonic()
        if not self.playing or now - self.last_pos > 0.2:
            self.last_pos = now
            self._broadcast({"type": "pos", "deg": self.pos[0], "mm": self.pos[1]})

    def _broadcast(self, msg):
        data = json.dumps(msg)
        for ws in list(self.sockets):
            if not ws.closed:
                asyncio.ensure_future(ws.send_str(data))

    def _state(self, force=False):
        now = time.monotonic()
        if not force and now - self.last_state < 0.2:
            return
        self.last_state = now
        eta = None
        if self.playing and self.t_first and self.index > self.i_first:
            per = (now - self.t_first) / (self.index - self.i_first)
            eta = per * (len(self.points) - self.index)
        self._broadcast({
            "type": "state", "name": self.name, "total": len(self.points), "index": self.index,
            "playing": self.playing, "paused": self.paused, "error": self.error,
            "elapsed": (now - self.started) if self.playing and self.started else None, "eta": eta,
        })

    # ---- HTTP ----

    async def _index(self, request):
        return web.FileResponse(HERE / "sgweb.html")

    async def _ws(self, request):
        ws = web.WebSocketResponse(heartbeat=20)
        await ws.prepare(request)
        self.sockets.add(ws)
        await ws.send_str(json.dumps({"type": "log", "lines": list(self.lines)}))
        await ws.send_str(json.dumps({"type": "presets", "presets": self.catalogue}))
        if self.axes:
            await ws.send_str(json.dumps({"type": "axes", "axes": self.axes}))
        if self.drivers is not None:
            await ws.send_str(json.dumps({"type": "drivers", "on": self.drivers}))
        if self.rmax_default is not None:
            await ws.send_str(json.dumps({"type": "limits", "rmax": self.rmax_default}))
        if self.click is not None:
            c = self.click
            await ws.send_str(json.dumps({"type": "clickq", "active": True, "ending": c["ending"],
                                          "points": [[t, r] for _, t, r in c["queued"]]}))
        if self.pos:
            await ws.send_str(json.dumps({"type": "pos", "deg": self.pos[0], "mm": self.pos[1]}))
        if self.pos is None or self.drivers is None or self.rmax_default is None:
            self.board.send("?")  # learn where the magnet is and whether the motors are on
        if self.points:
            await ws.send_str(json.dumps(self._pattern_msg()))
        self._state(force=True)
        try:
            async for msg in ws:
                if msg.type != WSMsgType.TEXT:
                    continue
                try:
                    await self._command(json.loads(msg.data))
                except Exception as e:
                    await ws.send_str(json.dumps({"type": "line", "text": f"[web error: {e}]"}))
        finally:
            self.sockets.discard(ws)
        return ws

    def _pattern_msg(self):
        th = [p[0] for p in self.points]
        rh = [p[1] for p in self.points]
        return {"type": "pattern", "name": self.name, "points": self.points,
                "turns": (max(th) - min(th)) / (2 * math.pi), "rho_min": min(rh), "rho_max": max(rh)}

    async def _command(self, m):
        cmd = m.get("cmd")
        if cmd == "load":
            points, bad = parse_thr(m.get("text", ""))
            if not points:
                raise RuntimeError("no theta-rho points found in that file")
            note = f" ({bad} unreadable lines skipped)" if bad else ""
            self._set_pattern(m.get("name", "pattern"), points, note)
        elif cmd == "preset":
            key = m.get("key")
            points, name, args = await self._generate(key, m.get("values", {}))
            self._set_pattern(name, points, "", quiet=True)
            self.preset = (key, args)  # played on the board with gen
        elif cmd == "goto":
            await self._click(float(m.get("deg", 0)), float(m.get("rho", 0)), float(m.get("rmax", 100)),
                              float(m.get("speed") or 0), bool(m.get("dry")))
        elif cmd == "clickend":
            asyncio.ensure_future(self._click_end())
        elif cmd == "clickclear":
            asyncio.ensure_future(self._click_end(clear=True))
        elif cmd == "play":
            if self.playing:
                return
            if not self.points:
                raise RuntimeError("load a pattern first")
            self.opts = m
            asyncio.ensure_future(self._play())
        elif cmd == "pause":
            if self.playing:
                self.paused = not self.paused
                self.board.send("hold" if self.paused else "resume")
                self._state(force=True)
        elif cmd == "stop":
            if self.playing:
                self.stop_req = True
                self.board.send("stop")
        elif cmd == "machine":
            # Buttons on the Machine panel: a short whitelist of raw commands.
            line = m.get("line", "").strip()
            if not self.MACHINE_RE.match(line):
                raise RuntimeError(f"not a machine command: {line!r}")
            if self.playing and line not in ("stop", "?"):
                raise RuntimeError("a pattern is playing; stop it first")
            if line == "stop":
                self.board.send_raw(b"!")  # immediate, even mid-line
                if self.playing:
                    self.stop_req = True
                return
            self.lines.append("> " + line)
            self._broadcast({"type": "line", "text": "> " + line})
            self.board.send(line)
        elif cmd == "send":
            line = m.get("line", "").strip()
            if line:
                self.lines.append("> " + line)
                self._broadcast({"type": "line", "text": "> " + line})
                self.board.send(line)

    def _set_pattern(self, name, points, note, quiet=False):
        if self.playing:
            raise RuntimeError("stop the pattern before loading another")
        self.name, self.points, self.index, self.error = name, points, 0, None
        self.preset = None
        if not quiet:  # presets regenerate as sliders move: don't flood the terminal
            self.log(f"[web] loaded {self.name}: {len(points)} points{note}")
        self._broadcast(self._pattern_msg())
        self._state(force=True)

    # ---- click mode: clicked points queued on the board ----
    #
    # The first click opens a streamed job with click=1; each click is a "pt".
    # The board answers "ok" (queued) or "? queue full" (refused: not drawn).
    # The newest point is always planned to end at rest, so the magnet waits
    # at the last click; "job: point N" (moving towards point N) and
    # "job: idle at point N" retire the points already reached. "end" (End
    # clicks, or Play) finishes the job once the queue drains; "stop" (Clear)
    # stops and empties it.

    def _click_broadcast(self):
        c = self.click
        self._broadcast({"type": "clickq", "active": c is not None, "ending": bool(c and c["ending"]),
                         "points": [[t, r] for _, t, r in c["queued"]] if c else []})

    async def _click(self, deg, rho, rmax, speed, dry=False):
        if self.playing:
            raise RuntimeError("a pattern is playing; stop it first")
        async with self.click_lock:
            rho = min(max(rho, 0.0), 1.0)
            if self.click is None:
                settings = f"rmax={rmax:g} click=1" + (f" speed={speed:g}" if speed > 0 else "") + (" dry=1" if dry else "")
                self.replies = asyncio.Queue()
                try:
                    start_deg = await self._current_degrees()
                    self.board.send(f"job {settings}")
                    line = await self._reply(lambda l: l.startswith(("job: started", "? ")), timeout=3)
                    if line.startswith("? motion busy") and await self._close_idle_stream():
                        self.board.send(f"job {settings}")
                        line = await self._reply(lambda l: l.startswith(("job: started", "? ")), timeout=3)
                finally:
                    self.replies = None
                if not line.startswith("job: started"):
                    raise RuntimeError(line)
                self.click = {"pending": collections.deque(), "queued": [], "accepted": 0,
                              "last": math.radians(start_deg), "ending": False, "ended": asyncio.Event()}
                self.log(f"[web] click mode: {settings}")
            c = self.click
            if c["ending"]:
                raise RuntimeError("click mode is finishing; wait for it to end")
            # the copy of the clicked angle nearest the previous point, so the arm
            # never winds round needlessly
            a = math.radians(deg)
            d = (a - c["last"] + math.pi) % (2 * math.pi) - math.pi
            theta = c["last"] + d
            c["pending"].append((theta, rho, c["last"]))
            c["last"] = theta
            self.board.send(f"pt {theta:.5f} {rho:.5f}")

    async def _close_idle_stream(self):
        """A streamed job left open on the board (say, click mode from a page or
        server that has since gone), resting with nothing queued: end it so a
        new one can start. Anything still moving or queued is left alone."""
        self.board.send("?")
        try:
            line = await self._reply(lambda l: l.startswith("planner:"), timeout=2)
        except asyncio.TimeoutError:
            return False
        if not (line.startswith("planner: stream") and " points 0/" in line and " blocks 0/" in line):
            return False
        self.board.send("end")
        try:
            await self._reply(lambda l: l.startswith(("job: done", "job: ended")), timeout=5)
        except asyncio.TimeoutError:
            return False
        self.log("[web] ended a streamed job left open on the board")
        return True

    def _click_line(self, line):
        """Board lines while click mode is open (event loop)."""
        c = self.click
        if line == "ok" and c["pending"]:
            theta, rho, _ = c["pending"].popleft()
            c["accepted"] += 1
            c["queued"].append((c["accepted"], theta, rho))
            self._click_broadcast()
        elif line.startswith("? ") and c["pending"]:
            _, _, prev = c["pending"].popleft()
            c["last"] = prev if not c["pending"] else c["last"]
            self._broadcast({"type": "clickreject", "reason": line[2:]})
        elif line.startswith(("job: point", "job: idle at point")):
            m = re.search(r"point (\d+)", line)
            if m:
                n = int(m.group(1))
                reached = n if line.startswith("job: idle") else n - 1
                before = len(c["queued"])
                c["queued"] = [q for q in c["queued"] if q[0] > reached]
                if len(c["queued"]) != before:
                    self._click_broadcast()
        elif line.startswith(("job: done", "job: ended", "job: aborted", "job: error")):
            if line.startswith(("job: done", "job: ended")):
                self.click = None
                c["ended"].set()
                self.log("[web] click mode ended")
                self._click_broadcast()

    async def _click_end(self, clear=False):
        c = self.click
        if c is None:
            return
        if clear:
            self.board.send("stop")
        elif not c["ending"]:
            self.board.send("end")
        c["ending"] = True
        self._click_broadcast()
        await c["ended"].wait()

    # ---- player ----

    async def _reply(self, want, timeout=None):
        """Next board line for which want(line) is true."""
        async def wait():
            while True:
                line = await self.replies.get()
                if want(line):
                    return line
        return await asyncio.wait_for(wait(), timeout)

    async def _current_degrees(self):
        self.board.send("?")
        try:
            line = await self._reply(lambda l: l.startswith("polar:"), timeout=2)
        except asyncio.TimeoutError:
            return 0.0
        m = re.search(r"\((-?[\d.]+) deg\)", line)
        return float(m.group(1)) if m else 0.0

    WINDOW = 56  # bytes of sent but unanswered lines: under the board's 64-byte receive buffer

    async def _play(self):
        """Play the loaded pattern through the board's motion planner: a preset
        as one `gen` command (the board generates the same points genpts drew),
        anything else streamed as `pt` lines under character-counting flow
        control. The board picks the copy of the first point nearest the arm's
        angle, plans the speeds and reports progress."""
        o = self.opts
        rmax = float(o.get("rmax", 100))
        start = max(0, min(int(o.get("start", 0)), len(self.points) - 1))
        # only what differs from the board's defaults: lines stay short
        settings = f"rmax={rmax:g}"
        if float(o.get("rotate", 0)):
            settings += f" rot={float(o['rotate']):g}"
        if o.get("mirror"):
            settings += " mirror=1"
        if float(o.get("speed") or 0) > 0:
            settings += f" speed={float(o['speed']):g}"
        if o.get("dry"):
            settings += " dry=1"

        if self.click is not None:  # finish the clicked points first
            self.log("[web] finishing click mode before playing")
            await self._click_end()
        self.replies = asyncio.Queue()
        self.playing, self.paused, self.stop_req, self.error = True, False, False, None
        self.started, self.t_first, self.index = time.monotonic(), None, start
        self._state(force=True)
        try:
            on_board = self.preset is not None and start == 0
            if on_board:
                key, args = self.preset
                self.board.send(f"gen {key} {' '.join(args)} {settings}")
            else:
                self.board.send(f"job {settings}")
            line = await self._reply(lambda l: l.startswith(("job: started", "? ")), timeout=3)
            if not line.startswith("job: started"):
                raise RuntimeError(line)
            self.log(f"[web] playing {self.name} from point {start + 1} of {len(self.points)} "
                     f"({'generated on the board' if on_board else 'streamed'}), {settings}")

            inflight = collections.deque()  # byte lengths of unanswered pt lines
            i = start
            sent_end = on_board
            while True:
                while not on_board and i < len(self.points) and not self.stop_req and \
                        sum(inflight) + 24 <= self.WINDOW:
                    th, rho = self.points[i]
                    msg = f"pt {th:.5f} {rho:.5f}"
                    self.board.send(msg)
                    inflight.append(len(msg) + 1)
                    i += 1
                if not on_board and not sent_end and i >= len(self.points) and not inflight:
                    self.board.send("end")
                    sent_end = True
                line = await self._reply(lambda l: True)
                if line == "ok":
                    if inflight:
                        inflight.popleft()
                elif line.startswith("job: point"):
                    m = re.match(r"job: point (\d+)", line)
                    if m:
                        self.index = start + int(m.group(1))
                        if self.t_first is None:
                            self.t_first, self.i_first = time.monotonic(), self.index
                        self._state()
                elif line.startswith("job: error"):
                    self.error = line[len("job: error "):]
                elif line.startswith(("job: done", "job: ended")):
                    if line.startswith("job: done"):
                        self.index = len(self.points)
                    break
                elif line.startswith("? ") and not self.error:
                    self.error = line
                    self.board.send("stop")
            if self.stop_req and not self.error:
                self.error = f"stopped at point {self.index} of {len(self.points)}"
        except Exception as e:
            self.error = f"player error: {e}"
        finally:
            self.replies = None
            self.playing = self.paused = False
            self.log(f"[web] {self.error or 'pattern finished'}")
            self._state(force=True)
