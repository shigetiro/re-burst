#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The measures: what the town's and Forest 1's frames cost the CPU and the GPU, to set a change against its base.

    python3 tests/measure.py cpu [--runs <n>] [--cpus <list>] <tree>
    python3 tests/measure.py gpu [--runs <n>] [--scale <n>] <tree> <layer>
    python3 tests/measure.py window [--runs <n>] [--size <w>x<h>] [--limit <hz>] [--sets <file>]
                                    [--set <key>=<value>]... [--pack <folder>] [--pipelines <folder>] <tree> <layer>

./preburst measure runs it on the default compiler's tree (docs/development.md, Measures); <layer> is the folder of
sonarlib's VK_LAYER_SONAR_gpu_timestamps (tools/gpu_timestamps), whose rows time each command buffer by the GPU's clock.
Each run is the tree's preburst_port from preburst.pkg, with no window on the desktop and no sound. The scenes are the
tests' presses: the town, tests/city_input.txt's walk in Pioneer 2 from tick 7500 to 9000, and Forest 1,
tests/forest_input.txt's, standing where the floor starts the player, from tick 9400 to 10400.

- cpu: the player's headless run, on the null sinks, under perf stat (Linux): the instructions and task-clock a tick of
  each scene, the run to its end less the same run to its start, so the boot and menus before it count for nothing;
  every processor's instructions, a hybrid CPU's two kinds summed, in user mode. --cpus pins the runs (taskset). With
  them the kits' counts a tick over the scene, from --models-report: the screen's draws, the chunk and Ginja kits'
  calls, sections and nodes, the vertices posed on the CPU, the draws of models no load bound and the GX calls left.
  The null sink records, checks and hashes each frame, but prepares and draws none.
- gpu: the measured run (--measure, adapter/preburst_port.c) on the host's GPU, at 640x480 times --scale, each frame
  of the scene presented once with the GPU idle before it, from the scene's first tick (--measure-from) to its end:
  the GPU's time a frame, the layer's rows from the run's start line for the measured part to its end, with
  gpu_timestamps.py's drop rule, over the frames measured; and the measure line's own figures, the host's clock: the
  game's, the prepare's and the present's median a frame, and from each present's submit to its end, the gpu.
- window: the player's window (--virtual, on the host's GPU), the forest's presses recorded headless first and replayed
  (--replay) in real time, at --size (default 2560x1440) with --limit's frame limiter (default 120), --sets' file of
  key=value lines and each --set over them, --pack's folder as the user directory's textures/GPOE8P (read-only, by a
  link) and --pipelines' folder's pipeline list and cache copied into its cache (Linux). Over each scene's ticks, by
  the port's fps lines: the presents a second, the CPU's share of a core and instructions a tick (perf stat -I 1000),
  and the GPU's share and time a present, by the layer's rows.

Each runs --runs rounds, one by default, and prints each round's figures, then each figure's median and its spread,
lowest to highest, over the rounds: a difference inside the spread is no difference. A figure is only as good as its
host was idle: run it alone. Standard library only; Python 3.9 or later."""

import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

TOP = Path(__file__).resolve().parent.parent
PACKAGE = TOP / "preburst.pkg"
# Each scene: its presses, its first tick and its end.
SCENES = {"town": ("city_input.txt", 7500, 9000), "forest": ("forest_input.txt", 9400, 10400)}
# The kit's counts a tick, as (line, word, label).
COUNTS = [("preburst", "draws", "screen draws"), ("preburst_chunk", "calls", "chunk calls"),
          ("preburst_chunk", "sections", "chunk sections"), ("preburst_chunk", "nodes", "chunk nodes"),
          ("preburst_chunk", "cpu_vertices", "cpu vertices"),
          ("preburst_chunk", "unbound_draws", "chunk unbound draws"),
          ("preburst_chunk", "gx_calls", "chunk gx calls"), ("preburst_ginja", "calls", "ginja calls"),
          ("preburst_ginja", "sections", "ginja sections"), ("preburst_ginja", "nodes", "ginja nodes"),
          ("preburst_ginja", "unbound_draws", "ginja unbound draws"), ("preburst_ginja", "gx_calls", "ginja gx calls")]
QUIET = {"SDL_VIDEO_DRIVER": "offscreen", "SDL_AUDIO_DRIVER": "dummy"}
FPS = re.compile(r"fps (\d+(?:\.\d+)?) tick (\d+)")
START = re.compile(r"preburst_measure: start tick \d+")


def fail(message):
    sys.exit(f"measure: {message}")


def port(tree):
    program = tree / ("preburst_port.exe" if os.name == "nt" else "preburst_port")
    if not program.is_file():
        fail(f"no {program}: ./preburst build builds it")
    return program


def line_fields(output, name):
    """The "<word> <number>" pairs of the output's lines beginning "<name>: ", as a dict."""
    lines = re.findall(rf"^{name}: (.*)$", output, re.M)
    if not lines:
        fail(f"the run printed no {name}: line")
    return {word: int(value) for line in lines for word, value in re.findall(r"(\S+) (\d+)(?= |$)", line)}


def perf_counts(path):
    """perf stat -x,'s instructions, summed over the CPU's kinds, and task-clock in ms; with -I, by interval."""
    by_time = {}
    with open(path) as f:
        for line in f:
            fields = line.strip().split(",")
            if line.startswith("#") or len(fields) < 3:
                continue
            at = None
            try:
                float(fields[1] or "x")
                at = float(fields[0])  # -I: the interval's end, in seconds from the start
                fields = fields[1:]
            except ValueError:
                pass
            try:
                value = float(fields[0])
            except ValueError:
                continue  # <not counted>: a kind of processor the run never ran on
            row = by_time.setdefault(at, {"instructions": 0.0, "task-clock": 0.0})
            if "instructions" in fields[2]:
                row["instructions"] += value
            elif "task-clock" in fields[2]:
                row["task-clock"] += value
    return by_time


def spread(values, digits):
    values = sorted(values)
    median = statistics.median(values)
    if len(values) == 1:
        return f"{median:.{digits}f}"
    return f"{median:.{digits}f} ({values[0]:.{digits}f} to {values[-1]:.{digits}f})"


def summary(title, rounds):
    """The figures' medians and spreads: rounds is a list of {scene: {label: value}}; a label's digits after ':'."""
    print(f"\n{title}, {len(rounds)} round{'s' if len(rounds) > 1 else ''}:")
    for scene in rounds[0]:
        for label in rounds[0][scene]:
            name, digits = label.rsplit(":", 1)
            print(f"  {scene:6} {name:34} {spread([r[scene][label] for r in rounds], int(digits))}")


def headless(tree, scene, ticks, extra, environment=None, prefix=()):
    """Runs the scene's presses headless to the ticks; gives back the stdout."""
    script = TOP / "tests" / SCENES[scene][0]
    command = [*prefix, str(port(tree)), "--package", str(PACKAGE), "--headless", "--ticks", str(ticks),
               "--input-script", str(script), *extra]
    result = subprocess.run(command, capture_output=True, text=True, env={**os.environ, **QUIET, **(environment or {})})
    if result.returncode != 0:
        fail(f"{' '.join(command)} exited {result.returncode}:\n" + "\n".join(result.stderr.splitlines()[-10:]))
    return result.stdout


def cpu(tree, runs, cpus):
    if shutil.which("perf") is None:
        fail("perf is not installed (docs/development.md, Measures)")
    pin = ("taskset", "-c", cpus) if cpus else ()
    rounds = []
    counts = {}
    with tempfile.TemporaryDirectory(prefix="measure.") as work:
        stat = os.path.join(work, "perf.csv")
        for n in range(1, runs + 1):
            figures = {}
            for scene, (_, start, end) in SCENES.items():
                at = {}
                for ticks in (start, end):
                    output = headless(tree, scene, ticks, ["--models-report"],
                                      prefix=("perf", "stat", "-x,", "-o", stat, "-e", "instructions:u,task-clock",
                                              "--", *pin))
                    total = perf_counts(stat)[None]
                    fields = {f"{line}.{word}": line_fields(output, line)[word] for line, word, _ in COUNTS}
                    at[ticks] = (total, line_fields(output, "preburst")["ticks"], fields)
                (before, _, counted_before), (after, ran, counted_after) = at[start], at[end]
                part = end - start
                figures[scene] = {
                    "M instructions a tick:2": (after["instructions"] - before["instructions"]) / part / 1e6,
                    "task-clock ms a tick:3": (after["task-clock"] - before["task-clock"]) / part,
                    "whole run M instructions a tick:2": after["instructions"] / ran / 1e6}
                scene_counts = {label: (counted_after[f"{line}.{word}"] - counted_before[f"{line}.{word}"]) / part
                                for line, word, label in COUNTS}
                if scene in counts and counts[scene] != scene_counts:
                    print(f"measure: the {scene}'s counts differ from the first round's: the run is not deterministic")
                counts[scene] = scene_counts
                print(f"round {n} {scene}: " + ", ".join(f"{k.rsplit(':', 1)[0]} {v:.3f}" for k, v in
                                                         figures[scene].items()), flush=True)
            rounds.append(figures)
    summary("instructions and task-clock (perf stat, user mode, null sinks)", rounds)
    print("\nthe kit's counts a tick:")
    for scene, values in counts.items():
        print(f"  {scene:6} " + ", ".join(f"{label} {value:.1f}" for label, value in values.items()))


def layer_rows(path):
    """The layer's rows as (cpu_begin, duration) in ns, the host's monotonic clock and the GPU's own."""
    rows = []
    with open(path) as f:
        for line in f:
            fields = line.split()
            if len(fields) != 6:
                continue
            try:
                begun, start, end = int(fields[1]), int(fields[2]), int(fields[3])
            except ValueError:
                continue
            if start > 0 and 0 <= end - start < 10**8:
                rows.append((begun, end - start))
    if not rows:
        fail(f"the layer wrote no rows into {path}")
    return rows


def kept_ns(gpu_timestamps, rows, low, high):
    """The kept GPU time of the rows begun from low to high, by gpu_timestamps.py's drop rule, and the dropped count."""
    kept, dropped, _ = gpu_timestamps.drop(d for begun, d in rows if low <= begun < high)
    return sum(kept), dropped


def stamped(command, environment, out_path, err_path):
    """Runs the command, its stdout into out_path and its stderr into err_path, and stamps its stderr's lines as they
    come on the host's monotonic clock, the layer's: gives back the stdout, the (ns, fps, tick) of each "fps <n> tick
    <t>" line, the ns of the measured part's start line, None without one, and of the run's end."""
    stamps = []
    started = None
    with open(out_path, "w") as out, open(err_path, "w") as err:
        process = subprocess.Popen(command, stdout=out, stderr=subprocess.PIPE, text=True, env=environment)
        for line in process.stderr:
            now = time.monotonic_ns()
            match = FPS.match(line)
            if match:
                stamps.append((now, float(match.group(1)), int(match.group(2))))
            elif started is None and START.match(line):
                started = now
            err.write(line)
        code = process.wait()
        ended = time.monotonic_ns()
    if code != 0:
        fail(f"{' '.join(command)} exited {code}; its stderr is in {err_path}")
    with open(out_path) as f:
        return f.read(), stamps, started, ended


def frames_between(stamps):
    """The frames from the first stamp to the last: each line's rate over the seconds since the line before."""
    return sum(fps * (at - before) / 1e9 for (before, _, _), (at, fps, _) in zip(stamps, stamps[1:]))


def gpu(tree, layer, runs, scale):
    sys.path.insert(0, str(layer))
    import gpu_timestamps  # noqa: E402  (sonarlib's tools/gpu_timestamps, beside the layer)
    rounds = []
    with tempfile.TemporaryDirectory(prefix="measure.") as work:
        rows_path, out_path, err_path = (os.path.join(work, name) for name in ("rows", "out", "err"))
        for n in range(1, runs + 1):
            figures = {}
            for scene, (script, start, end) in SCENES.items():
                if os.path.exists(rows_path):
                    os.remove(rows_path)
                command = [str(port(tree)), "--package", str(PACKAGE), "--headless", "--ticks", str(end),
                           "--input-script", str(TOP / "tests" / script), "--measure", "--measure-from", str(start),
                           "--render-scale", str(scale)]
                output, _, started, ended = stamped(command, gpu_timestamps.layer_environment(str(layer), rows_path),
                                                    out_path, err_path)
                if started is None:
                    fail("the measured run printed no start line")
                gpu_ns, dropped = kept_ns(gpu_timestamps, layer_rows(rows_path), started, ended)
                measured = re.search(r"^preburst_measure: frames (\d+) .* game (\d+) \d+ \d+ prepare (\d+) \d+ \d+ "
                                     r"present (\d+) \d+ \d+ gpu \d+ \d+ (\d+) ", output, re.M)
                if measured is None:
                    fail("the measured run printed no measure line")
                frames, game, prepare, present, host_gpu = (int(v) for v in measured.groups())
                figures[scene] = {"GPU us a frame:1": gpu_ns / frames / 1e3,
                                  "game us a frame (median):1": game / 1e3,
                                  "prepare us a frame (median):1": prepare / 1e3,
                                  "present us a frame (median):1": present / 1e3,
                                  "host's gpu us a frame:1": host_gpu / frames / 1e3}
                print(f"round {n} {scene}: {frames} frames, {dropped} rows dropped, "
                      + ", ".join(f"{k.rsplit(':', 1)[0]} {v:.1f}" for k, v in figures[scene].items()), flush=True)
            rounds.append(figures)
    summary(f"the measured run at 640x480 x {scale}", rounds)


def window(tree, layer, runs, size, limit, sets, pack, pipelines):
    if shutil.which("perf") is None:
        fail("perf is not installed (docs/development.md, Measures)")
    sys.path.insert(0, str(layer))
    import gpu_timestamps  # noqa: E402
    chosen = {}  # a key once, its last value: --limit's over the sets'
    for kv in [*sets, f"sonar.video.frame_limit={limit}", "sonar.video.pacing=limiter"]:
        key, value = kv.split("=", 1)
        chosen[key.strip()] = value.strip()
    settings = [word for key, value in chosen.items() for word in ("--set", f"{key}={value}")]
    end = max(e for _, _, e in SCENES.values())
    rounds = []
    with tempfile.TemporaryDirectory(prefix="measure.") as work:
        # The forest's presses hold the town's walk too: one recording, both scenes.
        recording = os.path.join(work, "forest.rec")
        headless(tree, "forest", end, ["--record", recording])
        for n in range(1, runs + 1):
            run_dir = os.path.join(work, f"run{n}")
            user = os.path.join(run_dir, "user")
            os.makedirs(os.path.join(user, "cache"))
            if pipelines:
                for name in ("pipelines.slpc", "pipelines.slpd"):
                    if os.path.exists(os.path.join(pipelines, name)):
                        shutil.copy(os.path.join(pipelines, name), os.path.join(user, "cache", name))
            if pack:
                os.makedirs(os.path.join(user, "textures"))
                os.symlink(pack, os.path.join(user, "textures", "GPOE8P"))
            rows_path, stat = os.path.join(run_dir, "rows"), os.path.join(run_dir, "perf.csv")
            command = ["perf", "stat", "-I", "1000", "-x,", "-o", stat, "-e", "instructions:u,task-clock", "--",
                       str(port(tree)), "--package", str(PACKAGE), "--replay", recording, "--virtual", "--size",
                       size, "--user-dir", user, "--fps", *settings]
            begun = time.monotonic_ns()
            _, stamps, _, _ = stamped(command, gpu_timestamps.layer_environment(str(layer), rows_path),
                                os.path.join(run_dir, "out"), os.path.join(run_dir, "err"))
            rows = layer_rows(rows_path)
            intervals = perf_counts(stat)
            figures = {}
            for scene, (_, start, stop) in SCENES.items():
                inside = [s for s in stamps if start <= s[2] <= stop]
                if len(inside) < 3:
                    fail(f"the window's run printed too few fps lines from tick {start} to {stop}")
                low, high = inside[0][0], inside[-1][0]
                span = (high - low) / 1e9
                ticks = inside[-1][2] - inside[0][2]
                fps = frames_between(inside) / span
                # perf stat -I's rows end each second from its start, about when the run began.
                seconds = [v for at, v in intervals.items() if at is not None and low <= begun + at * 1e9 <= high]
                if not seconds:
                    fail("perf stat wrote no intervals inside the scene's seconds")
                task = sum(v["task-clock"] for v in seconds) / len(seconds)  # ms a second
                instructions = sum(v["instructions"] for v in seconds) / len(seconds) / (ticks / span)
                gpu_ns, _ = kept_ns(gpu_timestamps, rows, low, high)
                figures[scene] = {"presents a second:1": fps, "CPU % of a core (task-clock):1": task / 10,
                                  "M instructions a tick:2": instructions / 1e6,
                                  "GPU share %:2": gpu_ns / (span * 1e9) * 100,
                                  "GPU us a present:1": gpu_ns / span / fps / 1e3}
                print(f"round {n} {scene}: " + ", ".join(f"{k.rsplit(':', 1)[0]} {v:.2f}" for k, v in
                                                         figures[scene].items()), flush=True)
            rounds.append(figures)
            shutil.rmtree(run_dir)
    summary(f"the window at {size}, limiter {limit}", rounds)


def main(argv):
    if not argv or argv[0] not in ("cpu", "gpu", "window"):
        sys.exit(__doc__.split("\n\n")[1])
    what, argv = argv[0], argv[1:]
    runs, cpus, scale, size, limit, sets, pack, pipelines, rest = 1, None, 1, "2560x1440", 120, [], None, None, []
    i = 0
    while i < len(argv):
        option, value = argv[i], argv[i + 1] if i + 1 < len(argv) else None
        if option in ("--runs", "--cpus", "--scale", "--size", "--limit", "--sets", "--set", "--pack",
                      "--pipelines") and value is not None:
            if option == "--runs" and value.isdigit() and int(value) > 0:
                runs = int(value)
            elif option == "--cpus" and what == "cpu":
                cpus = value
            elif option == "--scale" and what == "gpu" and value.isdigit() and 1 <= int(value) <= 16:
                scale = int(value)
            elif option == "--size" and what == "window" and re.fullmatch(r"[1-9]\d*x[1-9]\d*", value):
                size = value
            elif option == "--limit" and what == "window" and value.isdigit() and int(value) > 0:
                limit = int(value)
            elif option == "--sets" and what == "window":
                with open(value) as f:
                    sets += [line.strip() for line in f if line.strip() and not line.startswith("#")]
            elif option == "--set" and what == "window" and "=" in value:
                sets.append(value)
            elif option == "--pack" and what == "window" and os.path.isdir(value):
                pack = os.path.abspath(value)
            elif option == "--pipelines" and what == "window" and os.path.isdir(value):
                pipelines = os.path.abspath(value)
            else:
                fail(f"{what} takes no {option} {value}:\n" + __doc__.split("\n\n")[1])
            i += 2
        else:
            rest.append(option)
            i += 1
    if len(rest) != (1 if what == "cpu" else 2):
        sys.exit(__doc__.split("\n\n")[1])
    if not PACKAGE.is_file():
        fail("no preburst.pkg: ./preburst import writes it from your disc")
    tree = Path(rest[0]).resolve()
    if what == "cpu":
        cpu(tree, runs, cpus)
    elif what == "gpu":
        gpu(tree, Path(rest[1]).resolve(), runs, scale)
    else:
        window(tree, Path(rest[1]).resolve(), runs, size, limit, sets, pack, pipelines)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
