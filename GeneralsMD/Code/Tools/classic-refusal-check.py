#!/usr/bin/env python3
"""Regression for clean early rejection, using an existing read-only game root and built executable.

Usage: python3 Tools/classic-refusal-check.py --generals /path/generals --root /isolated/game/root
       --overlay /path/overlay --work /path/evidence

Runs only removed-content CLI inputs. Every case must return 1 with an actionable message and no
frame-limit CRC. User data and captured logs are isolated under --work. No game files are staged.
"""
import argparse
from pathlib import Path
import os
import subprocess
import uuid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ("generals", "root", "overlay", "work"):
        parser.add_argument("--" + flag, type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=90)
    args = parser.parse_args()
    executable = args.generals.resolve()
    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    cases = [(mode, ["-randommap", "3", "2", "small", mode])
             for mode in ("lane", "directstrike", "aod", "apocalypse")]
    cases.append(("turkiye", ["-randommap", "3", "2", "small", "-side", "0", "FactionTurkiye"]))
    failed = 0
    for name, switches in cases:
        case = work / name
        case.mkdir(exist_ok=True)
        # The engine stores the prefix in a 32-byte buffer, including its terminator.
        prefix = "refusal_" + uuid.uuid4().hex[:20] + "_"
        log = executable.parent / (prefix + "DebugLogFile.txt")
        command = [str(executable), "-headless", "-root", str(args.root.resolve()),
                   "-overlay", str(args.overlay.resolve()), "-quickstart", "-noshellmap",
                   "-multiInstance", "-noFPSLimit", "-logPrefix", prefix,
                   *switches, "-autoskirmish", "2", "-maxframes", "15"]
        environment = dict(os.environ, ZH_UNATTENDED="1", ZH_USER_DATA_DIR=str(case / "user"))
        try:
            result = subprocess.run(command, cwd=args.root.resolve(), env=environment,
                                    capture_output=True, timeout=args.timeout)
        except subprocess.TimeoutExpired as error:
            (case / "stdout").write_bytes(error.stdout or b"")
            (case / "stderr").write_bytes(error.stderr or b"")
            print(name + ": FAIL timed out")
            failed += 1
            continue
        (case / "stdout").write_bytes(result.stdout)
        (case / "stderr").write_bytes(result.stderr)
        full_log = log.read_bytes() if log.exists() else b""
        (case / "full-log").write_bytes(full_log)
        message = result.stdout + result.stderr
        okay = (result.returncode == 1
                and b"requires removed Reforged content" in message
                and b"Choose an original Zero Hour army/map" in message
                and b"HEADLESS CRC AT LIMIT" not in message + full_log)
        print(f"{name}: {'PASS' if okay else 'FAIL'} exit={result.returncode}")
        if not okay:
            failed += 1
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
