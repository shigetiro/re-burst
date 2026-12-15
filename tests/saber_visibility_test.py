#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regression test: equipped Saber blades stay visible (never marked unseen) across both split-screen views when
shadows, reflections, and bounce lighting are enabled (TEquippedItemDrawTask_render / TEquippedWeaponDrawTask_render).
"""
import argparse
import os
import shutil
import subprocess
import sys

SABER_TEXTURES = (
    "tex1_64x64_d06d579eac7a3e57_14",
    "tex1_64x64_d354d8b46a20e29d_14",
)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", required=True)
    parser.add_argument("--package", required=True)
    parser.add_argument("--script", required=True)
    parser.add_argument("--scenes", required=True)
    parser.add_argument("--out-dir", required=True)
    parser.add_argument("--lavapipe-icd", default="")
    args = parser.parse_args()

    if not os.path.exists(args.package):
        print(f"preburst_coop_saber_visibility: skipped, no package at {args.package}")
        return 0
    if not args.lavapipe_icd:
        print("preburst_coop_saber_visibility: skipped, no lavapipe ICD")
        return 0

    shutil.rmtree(args.out_dir, ignore_errors=True)
    os.makedirs(args.out_dir, exist_ok=True)

    env = dict(
        os.environ,
        SDL_VIDEO_DRIVER="offscreen",
        SDL_AUDIO_DRIVER="dummy",
        VK_DRIVER_FILES=args.lavapipe_icd,
    )
    cmd = [
        args.port,
        "--package",
        args.package,
        "--headless",
        "--ticks",
        "7650",
        "--input-script",
        args.script,
        "--start-floor",
        "1:1",
        "--display",
        "854x480",
        "--set",
        "sonar.video.shadows=medium",
        "--set",
        "sonar.video.reflections=screen",
        "--set",
        "sonar.video.bounce_lighting=true",
        "--goldens",
        args.scenes,
        args.out_dir,
    ]
    res = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=900)
    if res.returncode != 0:
        print(res.stdout[-4000:])
        print(res.stderr[-4000:], file=sys.stderr)
        print(f"preburst_coop_saber_visibility: preburst_port exited {res.returncode}")
        return 1

    for scene in ("gameplay", "radar", "menus"):
        tsv = os.path.join(args.out_dir, f"{scene}.classes.tsv")
        if not os.path.exists(tsv):
            print(f"preburst_coop_saber_visibility: missing {tsv}")
            return 1
        seen_views = {tex: set() for tex in SABER_TEXTURES}
        with open(tsv, encoding="utf-8") as f:
            for line in f:
                if line.startswith("#") or not line.strip():
                    continue
                cols = line.strip().split("\t")
                if len(cols) < 6:
                    continue
                view, flags, name = cols[1], cols[4], cols[5]
                if name in seen_views and "unseen" not in flags.split("|"):
                    seen_views[name].add(view)
        for tex, views in seen_views.items():
            if len(views) < 2:
                print(
                    f"preburst_coop_saber_visibility: {scene}: Saber texture {tex} visible in only "
                    f"{len(views)} view(s) ({sorted(views)}), expected 2"
                )
                return 1
        print(
            f"preburst_coop_saber_visibility: {scene} ok "
            f"(seen views: {sorted(seen_views[SABER_TEXTURES[0]])})"
        )

    print("preburst_coop_saber_visibility: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
