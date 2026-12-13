#!/usr/bin/env python3
"""Serial terminal for the sandgears controller, with readline editing.

    python3 firmware/tools/sgterm.py [port] [--baud 115200] [--reset]

- Line editing and history (arrows, Ctrl-A/E, Ctrl-R search...), history kept
  in ~/.sandgears_history; Tab completes the firmware's commands.
- Lines from the board print above the line you are typing, without
  scrambling it.
- Ctrl-C sends "!" (the firmware's immediate stop) and keeps the session.
  Quit with q, quit, e or exit on a line of their own, or Ctrl-D.
- Reconnecting does not reset the board, so positions survive (the board
  resets when DTR falls; we leave DTR asserted on exit). The very first
  connection after plugging in may still reset it. --reset forces a reset.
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
    "X", "Y", "Z", "E", "T", "R", "P",
]

print_lock = threading.Lock()


def show(text):
    """Print a line from the board above the prompt, then redraw the prompt."""
    with print_lock:
        buf = readline.get_line_buffer()
        sys.stdout.write("\r\x1b[K" + text + "\n" + PROMPT + buf)
        sys.stdout.flush()


def reader(port, stop):
    pending = b""
    while not stop.is_set():
        try:
            data = port.read(256)
        except (serial.SerialException, OSError) as e:
            show(f"[serial error: {e}]")
            stop.set()
            return
        if not data:
            continue
        pending += data
        while b"\n" in pending:
            line, pending = pending.split(b"\n", 1)
            show(line.rstrip(b"\r").decode("latin1"))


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
    args = ap.parse_args()

    try:
        readline.read_history_file(HISTORY)
    except (FileNotFoundError, OSError):
        pass
    readline.set_history_length(2000)
    atexit.register(readline.write_history_file, HISTORY)
    readline.set_completer(complete)
    readline.set_completer_delims(" \t=")
    readline.parse_and_bind("tab: complete")

    port = serial.Serial(args.port, args.baud, timeout=0.1)
    keep_dtr_on_close(port)
    if args.reset:
        # The board resets on both edges of a DTR pulse; keep it short so the
        # first boot is cut off before it prints and only one start-up is seen.
        port.dtr = False
        time.sleep(0.01)
        port.dtr = True

    stop = threading.Event()
    t = threading.Thread(target=reader, args=(port, stop), daemon=True)
    t.start()
    print(f"connected to {args.port} at {args.baud}. Ctrl-C = stop (!), q / quit / exit = quit, Tab completes.")

    while not stop.is_set():
        try:
            line = input(PROMPT)
        except KeyboardInterrupt:
            port.write(b"!")
            with print_lock:
                sys.stdout.write("\n[sent ! stop]\n")
            continue
        except EOFError:
            print()
            break
        if line.strip().lower() in QUIT_WORDS:
            break
        port.write((line + "\n").encode("latin1"))

    stop.set()
    t.join(timeout=0.5)
    port.close()


if __name__ == "__main__":
    main()
