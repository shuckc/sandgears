#!/usr/bin/env python3
"""Serial terminal for the sandgears controller, with readline editing.

    python3 firmware/tools/sgterm.py [port] [--baud 115200] [--reset]
                                     [--web] [--host 127.0.0.1] [--http-port 8080]

- Line editing and history (arrows, Ctrl-A/E, Ctrl-R search...), history kept
  in ~/.sandgears_history; Tab completes the firmware's commands.
- Lines from the board print above the line you are typing, without
  scrambling it.
- Ctrl-C sends "!" (the firmware's immediate stop) and keeps the session.
  Quit with q, quit, e or exit on a line of their own, or Ctrl-D.
- Reconnecting does not reset the board, so positions survive (the board
  resets when DTR falls; we leave DTR asserted on exit). The very first
  connection after plugging in may still reset it. --reset forces a reset.
- --web also serves a web page (sgweb.py, needs aiohttp) that loads a
  theta-rho (.thr) pattern, previews it and plays it on the table, with a
  console of its own. The terminal stays usable alongside it.
"""

import argparse
import atexit
import os
import readline
import sys
import termios
import threading
import time

import serial

HISTORY = os.path.expanduser("~/.sandgears_history")
PROMPT = "> "
# Typed alone, these quit here and are not sent ("e" alone is no firmware command:
# an E move needs a step count).
QUIT_WORDS = {"q", "quit", "e", "exit"}

WORDS = [
    "help", "status", "stop", "on", "off", "home", "zero", "speed", "accel",
    "hspeed", "hlimit", "rlimit", "invert", "homeinvert", "couple", "defaults", "all", "any", "quit", "exit",
    "job", "pt", "end", "gen", "list", "params", "hold", "resume", "bspeed", "baccel", "jerk", "rcentre",
    "X", "Y", "Z", "E", "T", "R", "P",
]

print_lock = threading.Lock()


def show(text):
    """Print a line above the prompt, then redraw the prompt."""
    with print_lock:
        buf = readline.get_line_buffer()
        sys.stdout.write("\r\x1b[K" + text + "\n" + PROMPT + buf)
        sys.stdout.flush()


class Board:
    """The serial link, shared by the terminal and the web app.

    One reader thread splits incoming data into lines and hands each to every
    listener (called on the reader thread, so listeners must be quick and
    thread-safe). send() may be called from any thread."""

    def __init__(self, port):
        self.port = port
        self.listeners = []
        self.write_lock = threading.Lock()
        self.stop = threading.Event()
        self.thread = threading.Thread(target=self._read, daemon=True)

    def add_listener(self, fn):
        self.listeners.append(fn)

    def start(self):
        self.thread.start()

    def send(self, line):
        with self.write_lock:
            self.port.write((line + "\n").encode("latin1"))

    def send_raw(self, data):
        with self.write_lock:
            self.port.write(data)

    def _emit(self, line):
        for fn in list(self.listeners):
            try:
                fn(line)
            except Exception as e:  # a broken listener must not kill the reader
                show(f"[listener error: {e}]")

    def _read(self):
        pending = b""
        while not self.stop.is_set():
            try:
                # Block for the first byte (up to the 0.1 s timeout), then take
                # whatever else is waiting: read(256) would sit out the whole
                # timeout on every short reply, adding 100 ms to each pattern point.
                data = self.port.read(max(1, self.port.in_waiting))
            except (serial.SerialException, OSError) as e:
                self._emit(f"[serial error: {e}]")
                self.stop.set()
                return
            if not data:
                continue
            pending += data
            while b"\n" in pending:
                line, pending = pending.split(b"\n", 1)
                self._emit(line.rstrip(b"\r").decode("latin1"))


def complete(text, state):
    matches = [w for w in WORDS if w.lower().startswith(text.lower())]
    return matches[state] if state < len(matches) else None


def keep_dtr_on_close(port):
    """Clear HUPCL so closing the port leaves DTR asserted: the next open then
    makes no DTR edge, and the board's auto-reset doesn't fire."""
    attrs = termios.tcgetattr(port.fd)
    attrs[2] &= ~termios.HUPCL
    termios.tcsetattr(port.fd, termios.TCSANOW, attrs)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("port", nargs="?", default="/dev/ttyUSB0")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--reset", action="store_true", help="reset the board on connect")
    ap.add_argument("--web", action="store_true", help="also serve the pattern web app")
    ap.add_argument("--host", default="127.0.0.1",
                    help="web app address (default 127.0.0.1: this computer only; 0.0.0.0 for the LAN)")
    ap.add_argument("--http-port", type=int, default=8080)
    args = ap.parse_args()

    web = None
    if args.web:
        try:
            import sgweb  # noqa: F401  (next to this file)
        except ImportError as e:
            sys.exit(f"--web needs aiohttp ({e}); run inside the venv that has it")

    try:
        readline.read_history_file(HISTORY)
    except (FileNotFoundError, OSError):
        pass
    readline.set_history_length(2000)
    atexit.register(readline.write_history_file, HISTORY)
    readline.set_completer(complete)
    readline.set_completer_delims(" \t=")
    readline.parse_and_bind("tab: complete")

    try:
        port = serial.Serial(args.port, args.baud, timeout=0.1)
    except serial.SerialException as e:
        sys.exit(f"cannot open {args.port}: {e.strerror or e}. Is the board plugged in and powered?")
    try:
        keep_dtr_on_close(port)
    except termios.error:
        pass  # not a real serial port (e.g. a test pty)
    if args.reset:
        # The board resets on both edges of a DTR pulse; keep it short so the
        # first boot is cut off before it prints and only one start-up is seen.
        port.dtr = False
        time.sleep(0.01)
        port.dtr = True

    board = Board(port)
    if args.web:
        web = sgweb.WebApp(board, args.host, args.http_port, log=show)
        board.add_listener(lambda line: None if web.quiet(line) else show(line))
    else:
        board.add_listener(show)
    board.start()
    if web:
        web.start()
    print(f"connected to {args.port} at {args.baud}. Ctrl-C = stop (!), q / quit / exit = quit, Tab completes.")

    while not board.stop.is_set():
        try:
            line = input(PROMPT)
        except KeyboardInterrupt:
            board.send_raw(b"!")
            with print_lock:
                sys.stdout.write("\n[sent ! stop]\n")
            continue
        except EOFError:
            print()
            break
        if line.strip().lower() in QUIT_WORDS:
            break
        board.send(line)

    board.stop.set()
    board.thread.join(timeout=0.5)
    port.close()


if __name__ == "__main__":
    # The symlink in ~/.local/bin points here; make sibling modules importable.
    sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
    main()
