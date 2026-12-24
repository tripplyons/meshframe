#!/usr/bin/env python3
"""Runs a command when the machine has room for it.

    scripts/heavy.py COMMAND...           at most 3 of these run at a time
    scripts/heavy.py --alone COMMAND...   runs while none of the others do, for timings

All checkouts and agents on the machine share the places. MESHFRAME_SLOTS sets how many there are,
and must be the same for all. A command inside another one takes no second place.
"""
import fcntl
import os
import signal
import subprocess
import sys


def main():
    args = sys.argv[1:]
    alone = args[:1] == ["--alone"]
    if alone:
        args = args[1:]
    if not args or args[0] in ("-h", "--help"):
        print(__doc__.strip())
        return 0 if args else 2
    held = os.environ.get("MESHFRAME_HEAVY")
    if held == "alone" or held and not alone:
        return run(args, held)
    if held:
        print("heavy.py: --alone cannot start inside a command that shares the machine", file=sys.stderr)
        return 2

    folder = os.path.expanduser("~/.cache/meshframe/slots")
    os.makedirs(folder, exist_ok=True)
    count = max(1, int(os.environ.get("MESHFRAME_SLOTS", "3")))
    # Whoever holds the gate is next. So a command that needs every place gets its turn.
    gate = lock(os.path.join(folder, "gate"))
    places = [os.path.join(folder, str(i)) for i in range(count)]
    slots = [lock(p) for p in places] if alone else [lock_any(places)]
    gate.close()
    code = run(args, "alone" if alone else "shared")
    for s in slots:
        s.close()
    return code


def lock(path):
    f = open(path, "w")
    try:
        fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        print("heavy.py: waiting for other heavy commands", file=sys.stderr)
        fcntl.flock(f, fcntl.LOCK_EX)
    return f


def lock_any(paths):
    import time

    while True:
        for path in paths:
            f = open(path, "w")
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                return f
            except BlockingIOError:
                f.close()
        time.sleep(0.1)


def run(args, held):
    """Runs the command without the locks, so that a session it leaves behind holds no place."""
    try:
        child = subprocess.Popen(args, env=dict(os.environ, MESHFRAME_HEAVY=held))
    except OSError as e:
        print(f"heavy.py: {args[0]}: {e.strerror}", file=sys.stderr)
        return 127
    signal.signal(signal.SIGINT, signal.SIG_IGN)
    signal.signal(signal.SIGTERM, lambda *_: child.terminate())
    code = child.wait()
    return code if code >= 0 else 128 - code


sys.exit(main())
