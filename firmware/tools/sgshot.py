#!/usr/bin/env python3
"""Record the web player in click mode, for the README.

    python3 firmware/tools/sgshot.py [images/webui.gif] [--chrome google-chrome] [--width 960]

Starts the simulated board (sgmock.py) and the real web player on a spare
port, opens the page in headless Chrome, clicks a few points on the table and
records the page while the magnet catches up with them, then writes an
animated GIF. Headless Chrome draws no mouse pointer, so the page gets a
drawn one, with a ripple on each click.

Needs the web player's venv (aiohttp, pyserial) plus Pillow, and Google
Chrome or Chromium. Talks to Chrome over its DevTools protocol with aiohttp,
so nothing else is needed.
"""

import argparse
import asyncio
import base64
import io
import json
import math
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time

import aiohttp
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import sgmock  # noqa: E402
import sgweb  # noqa: E402
from sgterm import Board  # noqa: E402

VIEW_W, VIEW_H = 1180, 800     # browser viewport, CSS pixels
FPS = 10
# Clicked points: (degrees, fraction of the table's radius), and the pause before each click
# Clicked faster than the magnet (at the firmware's default 25 mm/s) can follow, so the queue builds up
CLICKS = [(35, 0.82, 0.3), (110, 0.45, 0.3), (165, 0.9, 0.3), (235, 0.6, 0.3), (300, 0.88, 0.3), (0, 0.0, 0.5)]

CURSOR_JS = r"""
(() => {
  const c = document.createElement("div");
  c.id = "fakecursor";
  c.innerHTML = '<svg width="22" height="30" viewBox="0 0 22 30"><path d="M1 1 L1 24 L7 18 L11 28 L15 26 L11 17 L19 17 Z" ' +
                'fill="#fff" stroke="#000" stroke-width="1.5" stroke-linejoin="round"/></svg>';
  Object.assign(c.style, {position: "fixed", left: "0", top: "0", pointerEvents: "none", zIndex: 99999,
                          transform: "translate(-100px,-100px)"});
  document.body.appendChild(c);
  const st = document.createElement("style");
  st.textContent = "@keyframes rip { from { transform: translate(-50%,-50%) scale(.2); opacity: .9 } " +
                   "to { transform: translate(-50%,-50%) scale(1); opacity: 0 } }";
  document.head.appendChild(st);
  window.__cursor = (x, y) => { c.style.transform = `translate(${x - 1}px,${y - 1}px)`; };
  window.__ripple = (x, y) => {
    const r = document.createElement("div");
    Object.assign(r.style, {position: "fixed", left: x + "px", top: y + "px", width: "44px", height: "44px",
                            borderRadius: "50%", border: "3px solid #e0662f", pointerEvents: "none",
                            zIndex: 99998, animation: "rip .5s ease-out forwards"});
    document.body.appendChild(r);
    setTimeout(() => r.remove(), 600);
  };
})();
"""


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Chrome:
    """Just enough of the DevTools protocol: commands, and their replies by id."""

    def __init__(self, ws):
        self.ws, self.next_id, self.waiting = ws, 0, {}
        self.reader = asyncio.ensure_future(self._read())

    async def _read(self):
        async for msg in self.ws:
            m = json.loads(msg.data)
            fut = self.waiting.pop(m.get("id"), None)
            if fut and not fut.done():
                fut.set_result(m)

    async def send(self, method, **params):
        self.next_id += 1
        fut = asyncio.get_running_loop().create_future()
        self.waiting[self.next_id] = fut
        await self.ws.send_str(json.dumps({"id": self.next_id, "method": method, "params": params}))
        m = await asyncio.wait_for(fut, 20)
        if "error" in m:
            raise RuntimeError(f"{method}: {m['error']}")
        return m.get("result", {})

    async def js(self, expr):
        r = await self.send("Runtime.evaluate", expression=expr, returnByValue=True, awaitPromise=True)
        if "exceptionDetails" in r:
            raise RuntimeError(f"page script failed: {r['exceptionDetails'].get('text')} in {expr[:60]!r}")
        return r["result"].get("value")


async def record(chrome_bin, url):
    profile = tempfile.mkdtemp(prefix="sgshot-")
    dport = free_port()
    proc = subprocess.Popen([chrome_bin, "--headless=new", f"--remote-debugging-port={dport}",
                             f"--user-data-dir={profile}", "--no-first-run", "--hide-scrollbars",
                             "--force-color-profile=srgb", "--force-prefers-color-scheme=light",
                             f"--window-size={VIEW_W},{VIEW_H}", "about:blank"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    frames = []
    try:
        async with aiohttp.ClientSession() as http:
            for _ in range(100):  # wait for Chrome to listen
                try:
                    async with http.get(f"http://127.0.0.1:{dport}/json/list") as r:
                        targets = await r.json()
                    page = next(t for t in targets if t["type"] == "page")
                    break
                except (aiohttp.ClientError, StopIteration):
                    await asyncio.sleep(0.1)
            else:
                raise RuntimeError("Chrome did not start")
            async with http.ws_connect(page["webSocketDebuggerUrl"], max_msg_size=0) as ws:
                cdp = Chrome(ws)
                await cdp.send("Emulation.setDeviceMetricsOverride", width=VIEW_W, height=VIEW_H,
                               deviceScaleFactor=1, mobile=False)
                await cdp.send("Page.enable")
                await cdp.send("Page.navigate", url=url)
                for _ in range(100):
                    await asyncio.sleep(0.1)
                    if await cdp.js("document.readyState === 'complete' && "
                                    "document.getElementById('conn')?.textContent === 'connected' && "
                                    "typeof pos !== 'undefined' && pos !== null"):
                        break
                else:
                    raise RuntimeError("the page did not connect to the web player")
                await cdp.js(CURSOR_JS)
                box = await cdp.js("(() => { const b = cv.getBoundingClientRect(); "
                                   "return [b.left, b.top, b.width, (cv.width / 2 - 14) * b.width / cv.width]; })()")
                cx, cy, radius = box[0] + box[2] / 2, box[1] + box[2] / 2, box[3]

                stop = asyncio.Event()

                async def grab():
                    t0 = time.monotonic()
                    while not stop.is_set():
                        t = time.monotonic()
                        shot = await cdp.send("Page.captureScreenshot", format="png")
                        frames.append((t - t0, base64.b64decode(shot["data"])))
                        await asyncio.sleep(max(0, 1 / FPS - (time.monotonic() - t)))

                grabber = asyncio.ensure_future(grab())
                x, y = cx + radius * 1.1, cy + radius * 0.75   # the pointer starts off the table
                await cdp.js(f"__cursor({x}, {y})")
                await asyncio.sleep(0.8)
                for deg, frac, pause in CLICKS:
                    tx = cx + frac * radius * math.cos(math.radians(deg))
                    ty = cy - frac * radius * math.sin(math.radians(deg))
                    n = 12
                    for k in range(1, n + 1):  # glide there, easing in and out
                        f = (1 - math.cos(math.pi * k / n)) / 2
                        px, py = x + (tx - x) * f, y + (ty - y) * f
                        await cdp.send("Input.dispatchMouseEvent", type="mouseMoved", x=px, y=py)
                        await cdp.js(f"__cursor({px}, {py})")
                        await asyncio.sleep(0.03)
                    x, y = tx, ty
                    await asyncio.sleep(0.15)
                    for kind in ("mousePressed", "mouseReleased"):
                        await cdp.send("Input.dispatchMouseEvent", type=kind, x=x, y=y, button="left", clickCount=1)
                    await cdp.js(f"__ripple({x}, {y})")
                    await asyncio.sleep(pause)
                # move the pointer aside and let the magnet catch up with every queued point
                await cdp.js(f"__cursor({cx + radius * 1.15}, {cy + radius * 0.9})")
                await cdp.send("Input.dispatchMouseEvent", type="mouseMoved", x=VIEW_W - 5, y=VIEW_H - 5)
                for _ in range(600):
                    await asyncio.sleep(0.1)
                    if await cdp.js("clickq.points.length === 0"):
                        break
                await asyncio.sleep(1.5)
                stop.set()
                await grabber
                cdp.reader.cancel()
    finally:
        proc.terminate()
        proc.wait(timeout=10)
        shutil.rmtree(profile, ignore_errors=True)
    return frames


def write_gif(frames, path, width):
    images, durations = [], []
    for i, (t, png) in enumerate(frames):
        im = Image.open(io.BytesIO(png)).convert("RGB")
        if width and im.width != width:
            im = im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)
        images.append(im)
        nxt = frames[i + 1][0] if i + 1 < len(frames) else t + 2.0   # hold the last frame
        durations.append(max(20, round((nxt - t) * 1000)))
    # one palette for every frame, from a frame with the most colours on it, so flat areas don't flicker
    palette = max(images[::5], key=lambda im: len(im.getcolors(1 << 20) or [])).quantize(colors=255)
    out = [im.quantize(palette=palette, dither=Image.Dither.NONE) for im in images]
    out[0].save(path, save_all=True, append_images=out[1:], duration=durations, loop=0, optimize=True,
                disposal=1)
    return len(out), sum(durations) / 1000


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("out", nargs="?", default="images/webui.gif")
    ap.add_argument("--chrome", default=shutil.which("google-chrome") or shutil.which("chromium") or "chromium")
    ap.add_argument("--width", type=int, default=960, help="GIF width in pixels (the page is recorded at %d)" % VIEW_W)
    args = ap.parse_args()

    port = free_port()
    board = Board(sgmock.MockBoard())
    web = sgweb.WebApp(board, "127.0.0.1", port, log=lambda s: None)
    board.start()
    web.start()
    time.sleep(0.5)
    frames = asyncio.run(record(args.chrome, f"http://127.0.0.1:{port}/"))
    n, secs = write_gif(frames, args.out, args.width)
    print(f"wrote {args.out}: {n} frames, {secs:.1f} s, {os.path.getsize(args.out) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
