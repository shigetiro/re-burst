#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Resolve the latest compatible sonarlib release tag from Git without manual pin bumps."""

import argparse
import re
import subprocess
import sys

SEMVER_RE = re.compile(r"^v(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z.-]+))?$")


def prerelease_key(pre):
    if not pre:
        return (1, ())
    parts = []
    for token in pre.split("."):
        if token.isdigit():
            parts.append((0, int(token), ""))
        else:
            parts.append((1, 0, token))
    return (0, tuple(parts))


def parse_version(tag):
    m = SEMVER_RE.match(tag)
    if not m:
        return None
    major, minor, patch = int(m.group(1)), int(m.group(2)), int(m.group(3))
    pre = m.group(4) or ""
    return (major, minor, patch, prerelease_key(pre))


def resolve(repo, series, allow_prerelease, fallback):
    pattern = f"{series}.*"
    try:
        out = subprocess.check_output(
            ["git", "ls-remote", "--tags", "--refs", repo, pattern],
            stderr=subprocess.DEVNULL,
            text=True,
            timeout=30,
        )
    except Exception:
        return fallback

    candidates = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 2:
            continue
        ref = parts[1]
        if not ref.startswith("refs/tags/"):
            continue
        tag = ref[len("refs/tags/"):]
        parsed = parse_version(tag)
        if parsed is None:
            continue
        is_stable = parsed[3][0] == 1
        if not is_stable and not allow_prerelease:
            continue
        candidates.append((parsed, tag))

    if not candidates:
        return fallback
    candidates.sort(key=lambda item: item[0])
    return candidates[-1][1]


def main():
    parser = argparse.ArgumentParser(description="Resolve latest compatible sonarlib release tag.")
    parser.add_argument("--repo", required=True)
    parser.add_argument("--series", required=True, help="Tag prefix such as v0 or v1")
    parser.add_argument("--fallback", required=True, help="Fallback tag if offline or no tags match")
    parser.add_argument("--tag", default="", help="Explicit tag or commit override")
    parser.add_argument("--allow-prerelease", action="store_true")
    args = parser.parse_args()

    if args.tag:
        print(args.tag)
        return 0
    print(resolve(args.repo, args.series, args.allow_prerelease, args.fallback))
    return 0


if __name__ == "__main__":
    sys.exit(main())
