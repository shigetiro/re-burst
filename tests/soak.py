#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The soak: plays every floor of both episodes for a few minutes each and lists what failed, by class.

    python3 tests/soak.py <tree> [--floors <e:f>,...] [--ticks <n>] [--jobs <n>] [--watchdog <s>] [<sonarlib>]
    python3 tests/soak.py --coverage <tree> <folder>...

./preburst soak runs it on a build tree (docs/development.md, Soak, replays and recordings). Each floor, 1:0 to 1:17
and 2:0 to 2:17, the lobby and the boss arenas among them, has two headless runs of the tree's preburst_port from preburst.pkg, started on it by
--start-floor (adapter/preburst_port.c), as the floor tests are:

- walk: the episode's presses to Pioneer 2 (tests/episode<e>_input.txt), then, from retrace 8200, the stick held one
  way for 40 retraces at a time and a button pressed now and then, from a seed of the floor's, the right shoulder held
  under some for the palette's second row: attacks, techniques, the menu and its items. It is recorded (--record), so
  `./preburst replay [--sanitize] <recording>` plays a failure again.
- rooms: the same presses to Pioneer 2, then --rooms, which puts the player at each of the floor's rooms and enemy rows
  in turn and makes its waves, with the buttons pressed as in the walk and no stick: the fights. --rooms is not
  recorded; the run is deterministic, so it is run again as it is.

Each run has --models-report and --watchdog, which ends a run whose game makes no tick for that many seconds by an
abort on the game thread, so its crash report names where it hung. A sanitized tree's runs log each report of
AddressSanitizer and UndefinedBehaviorSanitizer to the run's folder, recovering, as tests/sanitize.py's do, and write
the functions they reached at their end (CMakePresets.json's asan: -fsanitize-coverage=func). The runs go into
<tree>/soak/<e>-<f>-<kind>/: the presses, the recording, stdout, stderr, the sanitizers' reports and the coverage.

<tree>/soak.txt has one line a run: its exit, seconds, ticks and frames, the floor line, and what failed in it; then
the failures by class, each with the floors that had it, the class that breaks the most floors first. A class is a
crash (the cause and the first function of the game's or the port's on the crashed thread), a hang (the same, from
the watchdog's abort), a sanitizer's report (its check and site, as tests/sanitize.py names them), a file of the disc
the run asked for that the port does not convert yet, a run that never arrived on its floor, an exit that was not 0,
or a count of draws the run's lines show missed: dropped, refused, untextured, stale or unbound draws, views refused,
3D draws that fell on GX's stubs, strips dropped or refused, and models or kits' draws that failed.

--coverage tallies the functions the runs of a sanitized tree reached, from the folders' coverage files (each run's,
and tests/sanitize.py's), against every function the tree's preburst_port holds: by kind (the game's, the port's
overrides, its seams, the rest of the port, the library) and the game's by system (decomp/src/pso/<system>).
Standard library only, with sancov and llvm-symbolizer for --coverage; Python 3.9 or later."""

import json
import os
import random
import re
import shutil
import subprocess
import sys
import time
from bisect import bisect_right
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sanitize  # noqa: E402  (tests/sanitize.py, beside this file)

TOP = Path(__file__).resolve().parent.parent
FLOORS = [f"{e}:{f}" for e in (1, 2) for f in range(18)]
# Where the walk's presses start: the floor tests' runs stand on their floor from about retrace 8000.
WALK_FROM = 8200
BUTTONS = ["south", "east", "west", "north", "start", "dpad-up", "dpad-down", "dpad-left", "dpad-right"]
# The counts of the run's lines that are draws missed, by the line's name and the count's: (line, word).
MISSES = [
    ("preburst", "dropped"),
    ("preburst", "refused"),
    ("preburst", "untextured"),
    ("preburst", "stale"),
    ("preburst", "unbound"),
    ("preburst_view", "refused"),
    ("preburst_view", "gx_draws"),
    ("preburst_strip", "dropped"),
    ("preburst_strip", "refused"),
    ("preburst_strip", "untextured"),
    ("preburst_lights", "refused"),
    ("preburst_chunk", "failures"),
    ("preburst_ginja", "failures"),
    ("preburst_models", "failures"),
    ("preburst_models", "shape_failures"),
]
# The SDK kit's lines for a file the game opens and the package does not hold: left for a later step of the port (a
# failure), of no use to the port (its native code stands in), or not on the disc (as the console finds it).
MISSING = re.compile(r"(\w+)\(\): '([^']+)' (is not in the package: the port does not convert it yet|"
                     r"is not in the package: the port has no use for it|was not found)")
WATCHDOG = re.compile(r"^preburst_watchdog: (.*)$", re.M)
CRASH_CAUSE = re.compile(r"^cause: (.*)$", re.M)
PORT_LINE = re.compile(r"^(phase|floor): (.*)$", re.M)
# A frame of the crash report's stack, "path(name+0xoffset) [0xaddress]" or "path(+0xoffset) [0xaddress]", and the
# frames that are the handler's, the C library's or the sanitizers' runtime, which name no cause.
CRASH_FRAME = re.compile(r"^\s*(\S+?)\(([^+)]*)(?:\+(0x[0-9a-f]+))?\)\s*\[0x[0-9a-f]+\]")
NOT_CAUSE = re.compile(r"libc\.so|libasan|libubsan|/src/core/log/|__sanitizer|__asan|^abort$|^raise$|pthread_kill")


def presses(episode, seed, until, stick):
    """The episode's presses to Pioneer 2, then the soak's own, as a device script (sonar/dev/input_script.h)."""
    lines = (TOP / f"tests/episode{episode}_input.txt").read_text().splitlines()
    rng = random.Random(seed)
    for r in range(WALK_FROM, until, 40):
        if stick:
            lines.append(f"{r} 0 axis left-x {rng.randrange(-32768, 32768)}")
            lines.append(f"{r} 0 axis left-y {rng.randrange(-32768, 32768)}")
        if rng.random() < 0.7:
            button = rng.choice(BUTTONS)
            shoulder = rng.random() < 0.25
            if shoulder:
                lines.append(f"{r + 4} 0 press right-shoulder")
            lines.append(f"{r + 10} 0 press {button}")
            lines.append(f"{r + 18} 0 release {button}")
            if shoulder:
                lines.append(f"{r + 22} 0 release right-shoulder")
    return "\n".join(lines) + "\n"


def counts(line):
    """The words followed by a number in a run's line, as {word: number}; the first of each word."""
    found = {}
    words = line.split()
    for word, value in zip(words, words[1:]):
        if re.fullmatch(r"-?\d+", value) and word not in found:
            found[word] = int(value)
    return found


def symbolized(path, name, offset):
    """A frame's function and source line, (function, location): by llvm-symbolizer from the module's offset, or by
    the name backtrace_symbols gave."""
    if not name and offset:
        found = subprocess.run(["llvm-symbolizer", "--obj", path, "--output-style=JSON", offset],
                               capture_output=True, text=True)
        try:
            answer = json.loads(found.stdout)
            symbol = (answer[0] if isinstance(answer, list) else answer)["Symbol"][0]
            return symbol["FunctionName"], f"{symbol['FileName']}:{symbol['Line']}"
        except (IndexError, KeyError, ValueError):
            return "?", path
    if name:
        found = subprocess.run(["c++filt", name], capture_output=True, text=True)
        return found.stdout.strip() or name, path
    return "?", path


def crash_site(stderr, paths):
    """A crash report's cause, the first three frames on its stack outside the handler's and the runtime's, as
    "function (location)", and its phase, or None without a report."""
    cause = CRASH_CAUSE.search(stderr)
    if not cause:
        return None
    stack = stderr[cause.end() :].split("\nstack:\n", 1)[-1].split("\n\n", 1)[0]
    frames = []
    for line in stack.splitlines():
        frame = CRASH_FRAME.match(line)
        if not frame or len(frames) == 3:
            continue
        function, location = symbolized(*frame.groups())
        if not NOT_CAUSE.search(f"{frame.group(1)} {location}") and not NOT_CAUSE.search(function):
            frames.append(f"{function} ({paths.short(location)})")
    port = dict(PORT_LINE.findall(stderr[cause.end() :]))
    return cause.group(1).split(",")[0], frames or ["?"], port.get("phase", "?")


def run(tree, floor, kind, ticks, watchdog, sanitized, paths):
    """One run of a floor; returns its result as a dict."""
    episode, number = (int(part) for part in floor.split(":"))
    label = f"{episode}-{number}-{kind}"
    folder = tree / "soak" / label
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    script = folder / "input.txt"
    script.write_text(presses(episode, episode * 100 + number + (50 if kind == "rooms" else 0), ticks * 2 - 100,
                              kind == "walk"))
    port = tree / ("preburst_port.exe" if os.name == "nt" else "preburst_port")
    command = [str(port), "--package", str(TOP / "preburst.pkg"), "--headless", "--ticks", str(ticks), "--input-script",
               str(script), "--start-floor", floor, "--models-report", "--watchdog", str(watchdog)]
    command += ["--record", str(folder / "run.rec")] if kind == "walk" else ["--rooms"]
    env = dict(os.environ, SDL_AUDIO_DRIVER="dummy", SDL_VIDEO_DRIVER="offscreen")
    if sanitized:
        env["ASAN_OPTIONS"] = f"{sanitize.ASAN}:log_path={folder}/report:coverage=1:coverage_dir={folder}"
        env["UBSAN_OPTIONS"] = f"{sanitize.UBSAN}:log_path={folder}/report"
    started = time.monotonic()
    with open(folder / "stdout.txt", "w") as out, open(folder / "stderr.txt", "w") as err:
        # The watchdog ends a hung run; the limit here is for one whose watchdog never fired.
        try:
            code = subprocess.run(command, env=env, stdout=out, stderr=err, stdin=subprocess.DEVNULL,
                                  timeout=ticks + 1800).returncode
        except subprocess.TimeoutExpired:
            code = "timeout"
    seconds = time.monotonic() - started
    stdout = (folder / "stdout.txt").read_text(errors="replace")
    stderr = (folder / "stderr.txt").read_text(errors="replace")
    lines = {}
    for line in stdout.splitlines():
        name, _, rest = line.partition(": ")
        if name.startswith("preburst") and name not in lines:
            lines[name] = rest
    failures = []
    crash = crash_site(stderr, paths)
    hung = WATCHDOG.search(stderr)
    if hung or code == "timeout":
        failures.append(f"hang in {crash[1][0] if crash else '?'}")
    elif crash:
        failures.append(f"crash: {crash[0]} in {crash[1][0]}")
    elif code != 0:
        failures.append(f"exit {code}")
    for log in sorted(folder.glob("report.*")):
        for check, location, function, _ in sanitize.parse(log.read_text(errors="replace")):
            failures.append(f"{check} at {paths.short(location)} in {function}")
    # A file the port has yet to convert fails. One the port has no use for (movie.rel, whose player is native code)
    # is no failure, nor one the disc does not have, which the game asks for on the console too: listed with the run.
    absent = sorted({path for _, path, state in MISSING.findall(stderr) if state == "was not found"})
    for _, path, state in MISSING.findall(stderr):
        if state.endswith("does not convert it yet"):
            failures.append(f"missing file {path}")
    floor_line = lines.get("preburst_floor", "")
    if lines.get("preburst_floor") is not None and re.search(r" arrived - ", floor_line):
        failures.append("never arrived on its floor")
    missed = {}
    for name, word in MISSES:
        value = counts(lines.get(name, "")).get(word, 0)
        if value:
            missed[f"{name}.{word}"] = value
            failures.append(f"missed: {name} {word}")
    run_counts = counts("preburst " + lines.get("preburst", ""))
    return {
        "floor": floor,
        "kind": kind,
        "exit": code,
        "seconds": round(seconds),
        "ticks": run_counts.get("ticks"),
        "frames": run_counts.get("frames"),
        "floor_line": floor_line,
        "rooms": lines.get("preburst_rooms"),
        "items": lines.get("preburst_items"),
        "missed": missed,
        "failures": sorted(set(failures)),
        "crash": crash,
        "absent": absent,
        "watchdog": hung.group(1) if hung else None,
    }


def guard_functions(binary, cache):
    """Every function of the binary with a coverage guard, as sorted guard addresses and their source files."""
    stamp = f"{binary.stat().st_size}:{binary.stat().st_mtime_ns}"
    if cache.exists():
        held = json.loads(cache.read_text())
        if held.get("stamp") == stamp:
            return held["pcs"], held["files"]
    listed = subprocess.run(["sancov", "-print-coverage-pcs", str(binary)], check=True, capture_output=True,
                            text=True).stdout.split()
    pcs = sorted({int(pc, 16) for pc in listed})
    symbolized = subprocess.run(["llvm-symbolizer", "--obj", str(binary), "--no-inlines", "--functions=none",
                                 "--output-style=JSON"], input="\n".join(hex(pc) for pc in pcs), check=True,
                                capture_output=True, text=True).stdout.splitlines()
    files = []
    for line in symbolized:
        symbol = json.loads(line).get("Symbol") or [{}]
        files.append(symbol[0].get("FileName", ""))
    cache.write_text(json.dumps({"stamp": stamp, "pcs": pcs, "files": files}))
    return pcs, files


def kind_of(path):
    """The kind of a function's source, and the game's system: (kind, system or None)."""
    game = re.search(r"(?:/decomp/|/sl_port/tree/)src/pso/([^/]+)/", path)
    if game:
        return "game", game.group(1)
    if re.search(r"(?:/decomp/|/sl_port/tree/)src/", path):
        return "game", "(other)"
    port = str(TOP) + os.sep
    if path.startswith(port) and not path.startswith(port + "build"):
        return path[len(port) :].split("/", 1)[0], None
    return "library", None


def coverage(tree, folders):
    binary = tree / "preburst_port"
    pcs, files = guard_functions(binary, tree / "soak-guards.json")
    reached = set()
    count = 0
    for folder in folders:
        for found in Path(folder).rglob("preburst_port.*.sancov"):
            data = found.read_bytes()
            width = 8 if data[:8] == (0xC0BFFFFFFFFFFF64).to_bytes(8, "little") else 4
            count += 1
            for at in range(8, len(data) - width + 1, width):
                pc = int.from_bytes(data[at : at + width], "little")
                # The runtime keeps the address in the function after the guard's call; the guard's function is the
                # one whose guard comes last before it.
                index = bisect_right(pcs, pc) - 1
                if index >= 0 and pc - pcs[index] < 64:
                    reached.add(index)
    by_kind, by_system = {}, {}
    for index, path in enumerate(files):
        kind, system = kind_of(path)
        hit = index in reached
        by_kind.setdefault(kind, [0, 0])
        by_kind[kind][0] += 1
        by_kind[kind][1] += hit
        if system:
            by_system.setdefault(system, [0, 0])
            by_system[system][0] += 1
            by_system[system][1] += hit
    out = [f"coverage: {count} files, {len(reached)} of {len(pcs)} functions reached"]
    for kind, (total, hit) in sorted(by_kind.items()):
        out.append(f"  {kind:10s} {hit:6d} of {total:6d} = {100.0 * hit / max(total, 1):5.1f}%")
    out.append("  the game by system:")
    for system, (total, hit) in sorted(by_system.items(), key=lambda item: -item[1][0]):
        out.append(f"    {system:12s} {hit:6d} of {total:6d} = {100.0 * hit / max(total, 1):5.1f}%")
    return "\n".join(out)


def main(argv):
    if argv[:1] in (["-h"], ["--help"]):
        print(__doc__.split("\n\n")[1])
        return 0
    if argv[:1] == ["--coverage"]:
        if len(argv) < 3:
            sys.exit("usage: soak.py --coverage <tree> <folder>...")
        print(coverage(Path(argv[1]).resolve(), argv[2:]))
        return 0
    floors, ticks, jobs, watchdog, rest = FLOORS, 12000, 1, 120, []
    i = 0
    while i < len(argv):
        if argv[i] in ("--floors", "--ticks", "--jobs", "--watchdog") and i + 1 < len(argv):
            value = argv[i + 1]
            if argv[i] == "--floors":
                floors = value.split(",")
            elif argv[i] == "--ticks":
                ticks = int(value)
            elif argv[i] == "--jobs":
                jobs = int(value)
            else:
                watchdog = int(value)
            i += 2
        else:
            rest.append(argv[i])
            i += 1
    if len(rest) not in (1, 2) or any(not re.fullmatch(r"[12]:\d+", floor) for floor in floors):
        sys.exit(__doc__.split("\n\n")[1])
    tree = Path(rest[0]).resolve()
    paths = sanitize.Paths(rest[1] if len(rest) == 2 else tree / "_deps/sonarlib-src")
    sanitized = "-fsanitize=address" in (tree / "CMakeCache.txt").read_text(errors="replace")
    work = [(floor, kind) for floor in floors for kind in ("walk", "rooms")]
    results = []
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        futures = [pool.submit(run, tree, floor, kind, ticks, watchdog, sanitized, paths) for floor, kind in work]
        for n, future in enumerate(futures, 1):
            result = future.result()
            results.append(result)
            print(f"soak: {n}/{len(work)} {result['floor']} {result['kind']}: exit {result['exit']}, "
                  f"{result['seconds']} s, {len(result['failures'])} failures", flush=True)
    classes = {}
    for result in results:
        for failure in result["failures"]:
            classes.setdefault(failure, set()).add(result["floor"])
    with open(tree / "soak.txt", "w") as out:
        for result in results:
            out.write(f"{result['floor']} {result['kind']}: exit {result['exit']} {result['seconds']} s ticks "
                      f"{result['ticks']} frames {result['frames']}; floor {result['floor_line'] or '-'}"
                      f"{'; rooms ' + result['rooms'] if result['rooms'] else ''}; "
                      f"{'; '.join(result['failures']) or 'clean'}\n")
        out.write("\nby class, the floors each breaks:\n")
        for failure, where in sorted(classes.items(), key=lambda item: (-len(item[1]), item[0])):
            floors = sorted(where, key=lambda f: [int(p) for p in f.split(":")])
            out.write(f"{len(where):3d} {failure}: {' '.join(floors)}\n")
    (tree / "soak.json").write_text(json.dumps(results, indent=1))
    failing = sum(1 for result in results if result["failures"])
    print(f"soak: {failing} of {len(results)} runs failed, {len(classes)} classes, listed in {tree / 'soak.txt'}")
    return 1 if failing else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
