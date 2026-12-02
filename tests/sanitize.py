#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs a sanitized build tree's tests and lists what AddressSanitizer and UndefinedBehaviorSanitizer reported.

    python3 tests/sanitize.py <tree> [<sonarlib>]

./preburst sanitize runs it on build-asan/, the asan preset's tree, with the sonarlib checkout the tree builds. Each
test runs on its own, so each report is the test's that made it, with the sanitizers recovering: a report does not stop
the run, and a test fails only as it would unsanitized, or where the program crashed. The logs go to
<tree>/sanitize/<test>/, and <tree>/sanitize.txt lists one line per site and check: the check, the source line, the
function, the access or the message, how many reports and the tests that made them; each test's folder holds the
functions its programs reached too (CMakePresets.json's asan), which `tests/soak.py --coverage` counts. A site is the
first frame of the stack outside the sanitizers' runtime and the host's headers and libraries, so a memset past a
block's end names the line that called it; an overflow of a heap block also names the line that allocated it. Paths are
relative to the checkout, or start sonarlib/. Standard library only; Python 3.9 or later."""

import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

TOP = Path(__file__).resolve().parent.parent

# ASan in recover mode reports each program counter once by default, and an intercepted call's reports all carry the
# interceptor's, so suppress_equal_pcs is off and the reports are merged by site here. Leaks are not checked: the game
# keeps what it allocates until the process ends, as on the console.
ASAN = "halt_on_error=0:suppress_equal_pcs=0:detect_leaks=0:symbolize=1"
UBSAN = "halt_on_error=0:print_stacktrace=1:report_error_type=1:symbolize=1"

ASAN_HEAD = re.compile(r"^==\d+==ERROR: AddressSanitizer: (\S+)")
ASAN_SUMMARY = re.compile(r"^SUMMARY: AddressSanitizer: (\S+)")
ASAN_ACCESS = re.compile(r"^(READ|WRITE) of size (\d+)")
UBSAN_HEAD = re.compile(r"^(\S+?:\d+(?::\d+)?): runtime error: (.*)$")
UBSAN_SUMMARY = re.compile(r"^SUMMARY: UndefinedBehaviorSanitizer: (\S+) ")
# A stack's frame, and one with its function, whose C++ signature may hold spaces, and its source line.
FRAME = re.compile(r"^\s*#\d+ 0x[0-9a-f]+\s")
FRAME_AT = re.compile(r"^\s*#\d+ 0x[0-9a-f]+ in (.+) (\S+?:\d+(?::\d+)?)\s*$")
# Frames in the sanitizers' runtime or under /usr/, the host's headers and its libraries' sources, which name no line
# of the program.
RUNTIME = re.compile(r"compiler-rt|sanitizer_common|/asan/|/ubsan/|libclang_rt|^/usr/")


class Paths:
    """Source paths relative to the checkout, or to sonarlib's checkout as sonarlib/."""

    def __init__(self, sonarlib):
        self.roots = [(str(Path(sonarlib).resolve()) + os.sep, "sonarlib/")] if sonarlib else []
        self.roots.append((str(TOP) + os.sep, ""))

    def short(self, text):
        for prefix, name in self.roots:
            text = text.replace(prefix, name)
        return text


def frames_of(lines):
    """The frames with a source line, (function, location), of a stack's lines."""
    return [(m.group(1), m.group(2)) for m in map(FRAME_AT.match, lines) if m]


def site(frames):
    """The first frame of a stack in the program's own code, (location, function), else the top frame."""
    for function, location in frames:
        if not RUNTIME.search(location):
            return location, function
    return (frames[0][1], frames[0][0]) if frames else ("?", "?")


def asan_report(lines):
    """(check, location, function, detail) of one ASan report's lines, from its head to its summary. The check is the
    summary's name for it, as the head's words may not name it ("attempting free on address ..." is a bad-free)."""
    check = next((m.group(1) for m in map(ASAN_SUMMARY.match, lines) if m), ASAN_HEAD.match(lines[0]).group(1))
    access = next((f"{m.group(1).lower()} of {m.group(2)}" for m in map(ASAN_ACCESS.match, lines) if m), "")
    # The access's stack ends at the first blank line after it; the allocation's follows "allocated by".
    stack = []
    for line in lines[1:]:
        if FRAME.match(line):
            stack.append(line)
        elif stack and not line.strip():
            break
    location, function = site(frames_of(stack))
    detail = access
    for k, line in enumerate(lines):
        if "allocated by thread" in line:
            allocated = []
            for after in lines[k + 1 :]:
                if not FRAME.match(after):
                    break
                allocated.append(after)
            where, _ = site(frames_of(allocated))
            detail += f", allocated at {where}"
            break
    return check, location, function, detail


def parse(text):
    """Yields (check, location, function, detail) for each report in one log's text."""
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        if ASAN_HEAD.match(lines[i]):
            end = i + 1
            while end < len(lines) and not lines[end].startswith("SUMMARY:"):
                end += 1
            yield asan_report(lines[i : end + 1])
            i = end + 1
            continue
        head = UBSAN_HEAD.match(lines[i])
        if head:
            check, stack = "undefined", []
            i += 1
            while i < len(lines) and not UBSAN_HEAD.match(lines[i]) and not ASAN_HEAD.match(lines[i]):
                summary = UBSAN_SUMMARY.match(lines[i])
                if summary:
                    check = summary.group(1)
                    i += 1
                    break
                stack.append(lines[i])
                i += 1
            # The stack's top frame is the head's line, with the path in full.
            location, function = site(frames_of(stack)) if frames_of(stack) else (head.group(1), "?")
            yield check, location, function, head.group(2)
            continue
        i += 1


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit("usage: sanitize.py <tree> [<sonarlib>]")
    tree = Path(sys.argv[1]).resolve()
    paths = Paths(sys.argv[2] if len(sys.argv) == 3 else tree / "_deps/sonarlib-src")
    shown = subprocess.run(
        ["ctest", "--test-dir", str(tree), "--show-only=json-v1"], check=True, capture_output=True, text=True
    )
    names = [test["name"] for test in json.loads(shown.stdout)["tests"]]
    logs = tree / "sanitize"
    sites = {}
    failed = []
    for n, name in enumerate(names, 1):
        folder = logs / name
        folder.mkdir(parents=True, exist_ok=True)
        for old in folder.iterdir():
            old.unlink()
        env = dict(os.environ)
        # The functions each test reached go beside its logs too, for tests/soak.py --coverage.
        env["ASAN_OPTIONS"] = f"{ASAN}:log_path={folder}/report:coverage=1:coverage_dir={folder}"
        env["UBSAN_OPTIONS"] = f"{UBSAN}:log_path={folder}/report"
        started = time.monotonic()
        with open(folder / "ctest.txt", "w") as out:
            ran = subprocess.run(
                ["ctest", "--test-dir", str(tree), "-R", f"^{re.escape(name)}$", "--output-on-failure"],
                env=env,
                stdout=out,
                stderr=subprocess.STDOUT,
            )
        seconds = time.monotonic() - started
        reports = 0
        for log in sorted(folder.glob("report.*")):
            for check, location, function, detail in parse(log.read_text(errors="replace")):
                entry = sites.setdefault(
                    (check, paths.short(location)), {"function": function, "detail": detail, "count": 0, "tests": []}
                )
                entry["count"] += 1
                if name not in entry["tests"]:
                    entry["tests"].append(name)
                reports += 1
        if ran.returncode != 0:
            failed.append(name)
        state = "passed" if ran.returncode == 0 else "FAILED"
        print(f"sanitize: {n}/{len(names)} {name}: {state}, {reports} reports, {seconds:.0f} s", flush=True)
    summary = tree / "sanitize.txt"
    with open(summary, "w") as out:
        for (check, location), entry in sorted(sites.items()):
            out.write(
                f"{check} {location} in {entry['function']}: {paths.short(entry['detail'])}; "
                f"{entry['count']} reports, by {', '.join(entry['tests'])}\n"
            )
    checks = {}
    for check, _ in sites:
        checks[check] = checks.get(check, 0) + 1
    by_check = ", ".join(f"{count} {check}" for check, count in sorted(checks.items())) or "none"
    print(f"sanitize: {len(sites)} sites ({by_check}), listed in {summary}")
    if failed:
        print(f"sanitize: {len(failed)} tests failed: {', '.join(failed)}; their logs are in {logs}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
