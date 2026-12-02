#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Records tests/forest_fight_input.txt, preburst_forest's presses, again.

    python3 tests/record_forest.py <tree>

./preburst record-forest runs it on build/, the default compiler's tree, after building it. preburst_forest replays
fixed presses through a fight, so a change that moves a frame or a position, in the game, in sonarlib or in what the
importer writes, can make them miss; this command plays the fight again on the build as it is and writes the presses
down.

It runs <tree>/preburst_port headless under gdb, with no window and no sound, from preburst.pkg, with
tests/forest_input.txt's presses to Forest 1 moved SHIFT retraces later, and sources tests/record_forest_gdb.py, the
driver, which chooses the pad at each read from the game's state. The run's files go to <tree>/record/: the shifted
presses (forest_prefix.txt), the driver's lines and its log (forest.lines, forest.lines.log) and gdb's output
(forest.out). When the driver's log shows every stage reached and no task given up or failed, it writes
tests/forest_fight_input.txt and prints the ticks preburst_forest's runs end at, for its entry in CMakeLists.txt;
else it prints what the log shows, leaves the test's file as it is and exits 1. What the test checks of the items,
the meseta and the card (tests/forest_test.cmake) is for the test to say: run it after recording.

It needs gdb, a build with debug information and an x86-64 host. Standard library only; Python 3.9 or later."""

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

TOP = Path(__file__).resolve().parent.parent
PREFIX = TOP / "tests" / "forest_input.txt"
SCRIPT = TOP / "tests" / "forest_fight_input.txt"
DRIVER = TOP / "tests" / "record_forest_gdb.py"

# The prefix's presses from the title's Start, at retrace FROM in tests/forest_input.txt, on are moved SHIFT retraces
# later. The game seeds what its enemies and boxes drop once, as the offline game starts (TItemDrop::create_drop), from
# rand(), whose state there follows the retraces of the presses before it, so the shift decides what the fight leaves
# on the floor, and where Forest 1 starts the player: of the even shifts to 50, only 0, 2, 6, 18, 20, 28, 46, 48 and 50
# start the player at (-9.7, 23.0), where the driver's route begins. The test wants a weapon picked up and equipped, and
# meseta: at 2 and 6 the player fell in the fight, at 0, 18, 20, 28, 46 and 48 the fight left no Handgun, and at 50 an
# enemy of the room drops one. When a change moves the drops, try other shifts, and name the weapon in the driver
# (WEAPON).
FROM = 1600
SHIFT = 50
# The run's limit, past the plan's end: the driver's log says where the plan ended.
TICKS = 19500
# preburst_forest's runs to TICKS end this many ticks after the time set scene began.
IN_TIME_SET = 149
STAGES = ("start", "before", "fought", "middle", "after", "end")

HEAD = """\
# Forest 1's first room fought and the way back to Pioneer 2, the item pack there and End game's save, as a device
# script (sonar/dev/input_script.h) on a gamepad added at retrace 0 to port 0: tests/forest_input.txt's presses to
# Forest 1 with a new HUcaseal, then the walk to the first room, the room's fight, the way back past two boxes, the
# main menu's item pack in Pioneer 2 and End game. A frame is two retraces. preburst_forest's presses
# (tests/forest_test.cmake).
#
# `./preburst record-forest` wrote this file (tests/record_forest.py): record it again rather than edit it. After the
# presses to Forest 1, the presses were not written by hand: a driver in gdb (tests/record_forest_gdb.py) read the
# game's state at each of pad 0's reads, the player's position, facing, motion and HP, the enemies' entities and HP,
# the floor's item records, the item registry and the lock-on cursor's target, and in Pioneer 2 the main menu's
# windows, their lists' rows and cursors and the main phase, and chose the stick and the buttons for that read. Its
# choices were written down as they were made, and this file is them replayed: a headless run is deterministic from
# its inputs, whatever the host's load, so the same presses give the same game. A change that moves a frame or a
# position can make them miss; the test then fails on what it checks, and the command records them again. The driver's
# comments give the retrace, the read (a read a tick), the player's position and the HP where each stage starts.
#
# First tests/forest_input.txt's presses, which its comments explain, each from the title's Start (retrace {start}
# there) on {shift} retraces later. The game seeds what its enemies and boxes drop once, as the offline game starts
# (TItemDrop::create_drop), from rand(), whose state there follows the retraces of the presses before it; this shift
# leaves a weapon and meseta for the test (tests/record_forest.py, SHIFT).
"""


def fail(text):
    print("record-forest: " + text, file=sys.stderr)
    sys.exit(1)


def shifted(lines):
    out = []
    for line in lines:
        head, _, rest = line.partition(" ")
        if head.isdigit() and int(head) >= FROM:
            line = "%d %s" % (int(head) + SHIFT, rest)
        out.append(line)
    return out


def main():
    if len(sys.argv) != 2:
        fail("usage: python3 tests/record_forest.py <tree>")
    tree = Path(sys.argv[1]).resolve()
    port = tree / "preburst_port"
    package = TOP / "preburst.pkg"
    if not port.is_file():
        fail("no %s: ./preburst build builds it" % port)
    if not package.is_file():
        fail("no preburst.pkg: ./preburst import writes it from your disc")
    if shutil.which("gdb") is None:
        fail("gdb is not installed: the driver runs in it")
    work = tree / "record"
    work.mkdir(exist_ok=True)
    prefix = shifted(PREFIX.read_text().splitlines(keepends=True))
    (work / "forest_prefix.txt").write_text("".join(prefix))
    lines = work / "forest.lines"
    log = Path(str(lines) + ".log")
    for stale in (lines, log):
        stale.unlink(missing_ok=True)

    command = ["gdb", "-q", "-batch"]
    # The same addresses every run, as the game's are; no questions, and no downloads of debug information.
    for setting in ("pagination off", "disable-randomization off", "print thread-events off",
                    "debuginfod enabled off", "confirm off"):
        command += ["-ex", "set " + setting]
    command += ["-ex", "source %s" % DRIVER, "-ex", "run", "--args", str(port), "--package", str(package),
                "--headless", "--ticks", str(TICKS), "--input-script", str(work / "forest_prefix.txt")]
    environment = dict(os.environ, RECORD_OUT=str(lines), SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy")
    print("record-forest: playing the fight under gdb, to %s" % work, flush=True)
    with open(work / "forest.out", "w") as out:
        subprocess.run(command, cwd=TOP, env=environment, stdout=out, stderr=subprocess.STDOUT, check=False)
    if not log.is_file():
        fail("the driver wrote no log; gdb's output is in %s" % (work / "forest.out"))

    marks = {}
    phases = {}
    wrong = []
    done = False
    for line in log.read_text().splitlines():
        mark = re.match(r"MARK (\S+) read (\d+) retrace (\d+)", line)
        phase = re.match(r"PHASE (\d+) read (\d+)", line)
        if mark:
            marks[mark.group(1)] = int(mark.group(2))
            print("record-forest: " + line)
        elif phase:
            phases[int(phase.group(1))] = int(phase.group(2))
        elif "GAVE UP" in line or "FAILED" in line:
            wrong.append(line)
        elif line.startswith("DONE"):
            done = True
    missing = [stage for stage in STAGES if stage not in marks]
    if wrong or missing or not done or 9 not in phases:
        for line in wrong[:20]:
            print("record-forest: " + line, file=sys.stderr)
        if missing:
            print("record-forest: the plan did not reach %s" % ", ".join(missing), file=sys.stderr)
        fail("the fight was not played to its end; %s is as it was, and the driver's log is %s" %
             (SCRIPT.relative_to(TOP), log))

    presses = [line for line in prefix if not line.startswith("#")]
    text = HEAD.format(start=FROM, shift=SHIFT) + "".join(presses) + lines.read_text()
    held = SCRIPT.read_text() if SCRIPT.is_file() else ""

    def only_presses(script):
        return [line for line in script.splitlines() if not line.startswith("#")]

    same = only_presses(held) == only_presses(text)
    SCRIPT.write_text(text)
    print("record-forest: wrote %s, %s" % (SCRIPT.relative_to(TOP),
                                          "the presses it held" if same else "other presses than it held"))
    print("record-forest: preburst_forest's entry in CMakeLists.txt takes -DTICKS=%d -DAFTER=%d -DMIDDLE=%d "
          "-DBEFORE=%d; `./preburst test` then runs it" %
          (phases[9] + IN_TIME_SET, marks["after"], marks["middle"], marks["before"]))


if __name__ == "__main__":
    main()
