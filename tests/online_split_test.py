#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Online split-screen (2P) end-to-end tests against local newserv instances on 127.0.0.1.

    python3 tests/online_split_test.py --port <preburst_port> --package <preburst.pkg>
                                       --newserv <newserv> --system <newserv's system folder> --work <folder>

Runs three scenarios in parallel on isolated 127.0.0.1 ports with fresh memory cards (no checked-in saves, no external
network traffic):
  1. 2P Online Split-Screen (Host Room):
     - Stage 1A: 2 local players create characters from scratch -> connect with 2 auto-generated licenses in one
       user:servers/<entry>/license.toml (top-level P1 + [seat.2] with distinct serials) -> P1 navigates Lobby and
       creates room "A" -> P2 auto-joins -> both spawn in split-screen Pioneer 2 -> both walk together onto Ragol's
       teleporter and warp in lockstep to Forest 1 -> movement, equipped weapon swings, and online menus work with
       equipped items preserved.
     - Stage 1B (same live newserv + saved user_dir): reloads both saved characters and reuses both persisted licenses
       (made 0, given >= 2) -> creates room "A" -> P2 auto-joins -> P1 takes Pioneer 2's Lobby Teleporter -> both seats
       upload 0x98, restore 1P full-screen (views 1), and rejoin Lobby 1 -> Quit Game sends 0x05 for both seats and
       saves both characters cleanly via TAdMultiSaveGC (phase 7 -> 9, PSO_CHARACTER updated).
  2. Mixed Party (Non-Zero Server client_ids):
     - A remote 1P client creates room "A" in slot 0; a 2P split-screen client joins into slots 1 & 2 -> verifies
       cids=1,2, views=2, independent pad 0 / pad 1 movement, remote slot 0 visibility on both processes, outbound 6x
       on both seats, echo filtering, and broadcast deduplication.
  3. Room-Capacity Guard:
     - A 2P host + 1P remote filler bring room "A" to 3/4 players; a 2P split-screen guest attempts to join and is
       cleanly refused (refusals >= 1) without splitting the party, staying together in Lobby 1 (views 1, comp_lobby 1).

No package: prints a skip line and returns 0.
"""
import argparse
import concurrent.futures
import math
import os
import re
import shutil
import socket
import subprocess
import sys
import time

WRITTEN = ("players", "licenses", "teams")
SERVER_SECONDS = 600
PORT_SECONDS = 2600


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def write_config(example, path, port, server_name):
    with open(example, encoding="utf-8") as source:
        lines = source.read().split("\n")
    values = {
        "ServerName": f'"{server_name}"',
        "WorkerThreads": "1",
        "LocalAddress": '"127.0.0.1"',
        "ExternalAddress": '"127.0.0.1"',
        "DNSServerPort": "0",
        "IPStackListen": "[]",
        "PPPStackListen": "[]",
        "PPPRawListen": "[]",
        "HTTPListen": "[]",
        "AllowUnregisteredUsers": "true",
    }
    found = set()
    out = []
    index = 0
    while index < len(lines):
        line = lines[index]
        if line == '  "PortConfiguration": {':
            end = lines.index("  },", index)
            out.append(f'  "PortConfiguration": {{"gc-us3": [["127.0.0.1", {port}], "gc", "game_server"]}},')
            found.add("PortConfiguration")
            index = end + 1
            continue
        match = re.match(r'^  "([A-Za-z]+)": .*?(,?)$', line)
        if match and match.group(1) in values:
            out.append(f'  "{match.group(1)}": {values[match.group(1)]}{match.group(2)}')
            found.add(match.group(1))
        else:
            out.append(line)
        index += 1
    missing = (set(values) | {"PortConfiguration"}) - found
    if missing:
        raise RuntimeError(f"newserv's example config lacks {', '.join(sorted(missing))}: {example}")
    with open(path, "w", encoding="utf-8") as config:
        config.write("\n".join(out))


class NewservInstance:
    def __init__(self, newserv_bin, system_src, work_dir, name):
        self.work_dir = work_dir
        self.name = name
        self.port = free_port()
        self.log_path = os.path.join(work_dir, "newserv.log")
        self.proc = None
        self.log_file = None
        self.newserv_bin = os.path.abspath(newserv_bin)
        self.system_src = os.path.abspath(system_src)

    def start(self):
        shutil.rmtree(self.work_dir, ignore_errors=True)
        system = os.path.join(self.work_dir, "system")
        os.makedirs(system)
        for entry in os.listdir(self.system_src):
            if entry in WRITTEN or entry.startswith("config"):
                continue
            os.symlink(os.path.join(self.system_src, entry), os.path.join(system, entry))
        for entry in WRITTEN:
            os.makedirs(os.path.join(system, entry))
        cfg = os.path.join(system, "config.json")
        write_config(os.path.join(self.system_src, "config.example.json"), cfg, self.port, self.name)
        self.log_file = open(self.log_path, "w", encoding="utf-8")
        self.proc = subprocess.Popen(
            [self.newserv_bin, f"--config={cfg}"],
            cwd=self.work_dir,
            stdin=subprocess.DEVNULL,
            stdout=self.log_file,
            stderr=subprocess.STDOUT,
        )
        deadline = time.monotonic() + SERVER_SECONDS
        while True:
            if self.proc.poll() is not None:
                raise RuntimeError(f"{self.name}: newserv exited {self.proc.returncode} before listening:\n"
                                   f"{self.read_log()[-4000:]}")
            try:
                with socket.create_connection(("127.0.0.1", self.port), timeout=1):
                    return
            except OSError:
                pass
            if time.monotonic() > deadline:
                raise RuntimeError(f"{self.name}: newserv did not listen on 127.0.0.1:{self.port} in {SERVER_SECONDS}s")
            time.sleep(0.25)

    def read_log(self):
        with open(self.log_path, encoding="utf-8", errors="replace") as f:
            return f.read()

    def stop(self):
        if self.proc is not None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=20)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
            self.proc = None
        if self.log_file is not None:
            self.log_file.close()
            self.log_file = None


# --- Input script builders (deterministic retrace-timed gamepad actions) ----------------------------------------------

def tap(t, port, btn, dur=8):
    return [(t, f"{t} {port} press {btn}"), (t + dur, f"{t + dur} {port} release {btn}")]


def axis(t0, t1, port, name, val):
    return [(t0, f"{t0} {port} axis {name} {val}"), (t1, f"{t1} {port} axis {name} 0")]


def render_script(header_lines, events):
    events_sorted = sorted(events, key=lambda item: item[0])
    return "\n".join(list(header_lines) + [line for _, line in events_sorted]) + "\n"


def events_1p_create_to_lobby():
    """Fresh card -> ONLINE GAME -> SINGLE MODE -> create HUcaseal 'AAA' -> connect -> Lobby 1 (by ~8500)."""
    ev = [(0, "0 0 add gamepad")]
    ev += tap(1200, 0, "dpad-up", 10)
    ev += tap(1240, 0, "south", 10)
    ev += tap(1320, 0, "south", 10)
    ev += tap(1600, 0, "start")
    ev += tap(1760, 0, "south")  # ONLINE GAME
    ev += tap(2200, 0, "south")  # SINGLE MODE
    ev += tap(2500, 0, "south")  # empty slot 0
    ev += tap(2600, 0, "dpad-up")
    ev += tap(2700, 0, "south")  # YES -> TCharaMaking
    ev += tap(3200, 0, "south")  # HUNTER
    ev += tap(3260, 0, "dpad-down")
    ev += tap(3300, 0, "dpad-down")
    ev += tap(3340, 0, "dpad-down")
    ev += tap(3400, 0, "south")  # HUcaseal
    ev += tap(3600, 0, "south")  # HEAD
    ev += tap(3800, 0, "dpad-right")
    ev += tap(3900, 0, "south")
    ev += tap(4100, 0, "dpad-down")
    ev += tap(4140, 0, "dpad-down")
    ev += tap(4180, 0, "dpad-down")
    ev += tap(4400, 0, "south")  # CHARACTER NAME
    ev += tap(4600, 0, "dpad-down")
    ev += tap(4700, 0, "south")  # A
    ev += tap(4760, 0, "south")  # A
    ev += tap(4820, 0, "south")  # A
    ev += tap(5400, 0, "dpad-up")
    ev += tap(5440, 0, "dpad-up")
    ev += tap(5480, 0, "dpad-up")
    ev += tap(5540, 0, "dpad-right")
    ev += tap(5620, 0, "south")  # OK
    ev += tap(5800, 0, "dpad-down")
    ev += tap(5840, 0, "dpad-down")
    ev += tap(5900, 0, "south")  # OK
    ev += tap(6100, 0, "south")  # CONFIRM
    # License agreement -> Server list -> Go to lobby
    ev += tap(6800, 0, "dpad-up")
    ev += tap(6900, 0, "south")
    ev += tap(7400, 0, "south")
    ev += tap(8200, 0, "south")
    return ev


def events_2p_create_to_lobby():
    """Fresh card -> ONLINE GAME -> MULTI MODE -> create 'AAA' (P1) & 'BBB' (P2) -> connect 2P -> Lobby 1 (by ~13800)."""
    ev = [(0, "0 0 add gamepad"), (0, "0 1 add gamepad")]
    ev += tap(20, 0, "start", 10)
    ev += tap(40, 1, "start", 10)
    ev += tap(1200, 0, "dpad-up", 10)
    ev += tap(1240, 0, "south", 10)
    ev += tap(1320, 0, "south", 10)
    ev += tap(1600, 0, "start")
    ev += tap(1760, 0, "south")      # ONLINE GAME
    ev += tap(2260, 0, "dpad-down")
    ev += tap(2320, 0, "south")      # MULTI MODE (Split-Screen)
    # P1 creates AAA in Slot 0
    ev += tap(2560, 0, "south")
    ev += tap(2660, 0, "dpad-up")
    ev += tap(2760, 0, "south")
    ev += tap(3260, 0, "south")
    ev += tap(3320, 0, "dpad-down")
    ev += tap(3360, 0, "dpad-down")
    ev += tap(3400, 0, "dpad-down")
    ev += tap(3460, 0, "south")
    ev += tap(3660, 0, "south")
    ev += tap(3800, 0, "dpad-right")
    ev += tap(3960, 0, "south")
    ev += tap(4160, 0, "dpad-down")
    ev += tap(4200, 0, "dpad-down")
    ev += tap(4240, 0, "dpad-down")
    ev += tap(4460, 0, "south")
    ev += tap(4660, 0, "dpad-down")
    ev += tap(4820, 0, "south")
    ev += tap(4880, 0, "south")
    ev += tap(4940, 0, "south")
    ev += tap(5460, 0, "dpad-up")
    ev += tap(5500, 0, "dpad-up")
    ev += tap(5540, 0, "dpad-up")
    ev += tap(5600, 0, "dpad-right")
    ev += tap(5680, 0, "south")
    ev += tap(5860, 0, "dpad-down")
    ev += tap(5900, 0, "dpad-down")
    ev += tap(5960, 0, "south")
    ev += tap(6160, 0, "south")
    # P2 creates BBB in Slot 1
    ev += tap(6860, 1, "south")
    ev += tap(6960, 1, "dpad-up")
    ev += tap(7060, 1, "south")
    ev += tap(7560, 1, "south")
    ev += tap(7620, 1, "dpad-down")
    ev += tap(7660, 1, "dpad-down")
    ev += tap(7700, 1, "dpad-down")
    ev += tap(7760, 1, "south")
    ev += tap(7960, 1, "south")
    ev += tap(8100, 1, "dpad-right")
    ev += tap(8130, 1, "dpad-right")
    ev += tap(8260, 1, "south")
    ev += tap(8460, 1, "dpad-down")
    ev += tap(8500, 1, "dpad-down")
    ev += tap(8540, 1, "dpad-down")
    ev += tap(8760, 1, "south")
    ev += tap(8960, 1, "dpad-down")
    ev += tap(9000, 1, "dpad-right")
    ev += tap(9120, 1, "south")
    ev += tap(9180, 1, "south")
    ev += tap(9240, 1, "south")
    ev += tap(9760, 1, "dpad-up")
    ev += tap(9800, 1, "dpad-up")
    ev += tap(9840, 1, "dpad-up")
    ev += tap(9900, 1, "dpad-right")
    ev += tap(9980, 1, "south")
    ev += tap(10160, 1, "dpad-down")
    ev += tap(10200, 1, "dpad-down")
    ev += tap(10260, 1, "south")
    ev += tap(10460, 1, "south")
    # TAdMultiConfirmGC -> TAdLicAgreementGC -> Server list -> Go to lobby
    ev += tap(11460, 0, "south")
    ev += tap(11460, 1, "south")
    ev += tap(12100, 0, "dpad-up")
    ev += tap(12200, 0, "south")
    ev += tap(12700, 0, "south")
    ev += tap(13500, 0, "south")
    return ev


def events_2p_saved_to_lobby():
    """Existing 2-char Slot A card -> ONLINE GAME -> MULTI MODE -> pick AAA & BBB -> connect 2P -> Lobby 1 (by ~5800)."""
    ev = [(0, "0 0 add gamepad"), (0, "0 1 add gamepad")]
    ev += tap(20, 0, "start", 10)
    ev += tap(40, 1, "start", 10)
    ev += tap(1200, 0, "dpad-up", 10)
    ev += tap(1240, 0, "south", 10)
    ev += tap(1600, 0, "start")
    ev += tap(1760, 0, "south")      # ONLINE GAME
    ev += tap(2260, 0, "dpad-down")
    ev += tap(2320, 0, "south")      # MULTI MODE
    ev += tap(2560, 0, "south")      # P1 picks AAA
    ev += tap(2860, 1, "south")      # P2 picks BBB
    ev += tap(3500, 0, "south")      # Confirm
    ev += tap(3500, 1, "south")
    ev += tap(4100, 0, "dpad-up")    # LicAgreement
    ev += tap(4200, 0, "south")
    ev += tap(4650, 0, "south")      # Connect 2P
    ev += tap(5450, 0, "south")      # Go to lobby
    return ev


def events_lobby_create_room_a(start):
    """Walk from Lobby 1 spawn to counter and create Episode 1 room 'A' (completes by start + 2150)."""
    ev = []
    ev += axis(start, start + 150, 0, "left-y", -32767)
    ev += tap(start + 220, 0, "south")      # Counter
    ev += tap(start + 380, 0, "south")      # Organize Team
    ev += tap(start + 500, 0, "dpad-down")
    ev += tap(start + 580, 0, "south")      # Create a Team
    ev += tap(start + 700, 0, "south")      # Episode 1
    ev += tap(start + 860, 0, "south")      # Team Name -> soft keyboard
    ev += tap(start + 1020, 0, "dpad-down")
    ev += tap(start + 1100, 0, "south")     # 'A'
    ev += tap(start + 1180, 0, "dpad-up")
    ev += tap(start + 1220, 0, "dpad-up")
    ev += tap(start + 1260, 0, "dpad-up")
    ev += tap(start + 1320, 0, "dpad-right")
    ev += tap(start + 1400, 0, "south")     # OK
    ev += tap(start + 1560, 0, "dpad-up")   # Wrap to Registration
    ev += tap(start + 1660, 0, "south")     # Create room
    return ev


def events_lobby_join_room_a(start):
    """Walk from Lobby 1 spawn to counter and select room 'A' (index 0) from Join a Team."""
    ev = []
    ev += axis(start, start + 150, 0, "left-y", -32767)
    ev += tap(start + 220, 0, "south")      # Counter
    ev += tap(start + 380, 0, "south")      # Organize Team
    ev += tap(start + 520, 0, "south")      # Join a Team (0x08)
    ev += tap(start + 760, 0, "south")      # Select room "A"
    return ev


def events_pioneer2_to_forest1_and_play(start):
    """Guaranteed >=27u NPC-free route around Pioneer 2's wandering citizens ((-2, 35) r=26 and (168, 84) r=24) via the
    open plaza lane at x=110 and z=26 through Guild Door (185, 173) and Warp Door (254, 25) onto Ragol Teleporter
    (360, 1, 26), confirm Forest 1, then move, swing equipped Sabers, and open/close online main menus on both pads."""
    ev = []
    # Leg 0 (-X): to x=200 (Guild Door doorway).
    # Note: Pioneer 2's native slot-1 arrival point spawns P2 at (231, 267) angled +8.44 deg (0xC600 vs P1's 0xC000);
    # steer P2 8.44 deg right and L-snap so P2's camera aligns cleanly to -X (270 deg) just like P1.
    ev += axis(start + 0, start + 40, 0, "left-y", -32767)
    ev += axis(start + 0, start + 15, 1, "left-x", 4810)
    ev += axis(start + 0, start + 15, 1, "left-y", -32410)
    ev += axis(start + 18, start + 38, 1, "left-trigger", 32767)
    ev += axis(start + 40, start + 66, 1, "left-y", -32767)
    # Turn right (-Z) + L-snap
    ev += axis(start + 60, start + 80, 0, "left-x", 32767)
    ev += axis(start + 100, start + 120, 0, "left-trigger", 32767)
    ev += axis(start + 83, start + 103, 1, "left-x", 32767)
    ev += axis(start + 123, start + 143, 1, "left-trigger", 32767)
    # Leg 1a (-Z): through Guild Door to z=135 (27u clear south of Citizen 2)
    ev += axis(start + 140, start + 288, 0, "left-y", -32767)
    ev += axis(start + 163, start + 329, 1, "left-y", -32767)
    # Turn left (-X) + L-snap
    ev += axis(start + 308, start + 328, 0, "left-x", -32767)
    ev += axis(start + 348, start + 368, 0, "left-trigger", 32767)
    ev += axis(start + 349, start + 369, 1, "left-x", -32767)
    ev += axis(start + 389, start + 409, 1, "left-trigger", 32767)
    # Leg 1b (-X): west into open plaza to x=110 (34u clear west of Citizen 2, 86u east of Citizen 1)
    ev += axis(start + 388, start + 498, 0, "left-y", -32767)
    ev += axis(start + 429, start + 539, 1, "left-y", -32767)
    # Turn right (-Z) + L-snap
    ev += axis(start + 518, start + 538, 0, "left-x", 32767)
    ev += axis(start + 558, start + 578, 0, "left-trigger", 32767)
    ev += axis(start + 559, start + 579, 1, "left-x", 32767)
    ev += axis(start + 599, start + 619, 1, "left-trigger", 32767)
    # Leg 1c (-Z): north along x=110 to z=26 (34u clear of Citizen 2)
    ev += axis(start + 598, start + 751, 0, "left-y", -32767)
    ev += axis(start + 639, start + 792, 1, "left-y", -32767)
    # Turn right (+X) + L-snap
    ev += axis(start + 771, start + 791, 0, "left-x", 32767)
    ev += axis(start + 811, start + 831, 0, "left-trigger", 32767)
    ev += axis(start + 812, start + 832, 1, "left-x", 32767)
    ev += axis(start + 852, start + 872, 1, "left-trigger", 32767)
    # Leg 2 (+X): straight east along z=26 through Warp Door (254, 25) onto Ragol Teleporter (360, 1, 26)
    ev += axis(start + 851, start + 1175, 0, "left-y", -32767)
    ev += axis(start + 892, start + 1216, 1, "left-y", -32767)
    # Confirm Forest 1 (whichever local player arrived last owns the confirm window)
    ev += tap(start + 1310, 1, "south")
    ev += tap(start + 1370, 0, "south")
    # Forest 1: both players walk, swing equipped Sabers, and open/close online main menus
    ev += axis(start + 2100, start + 2180, 0, "left-y", -32767)
    ev += axis(start + 2100, start + 2180, 1, "left-y", -32767)
    ev += tap(start + 2240, 0, "south")
    ev += tap(start + 2240, 1, "south")
    ev += tap(start + 2320, 0, "start")
    ev += tap(start + 2420, 0, "dpad-down")
    ev += tap(start + 2500, 0, "east")
    ev += tap(start + 2560, 1, "start")
    ev += tap(start + 2660, 1, "east")
    return ev


def events_pioneer2_lobby_return_and_quit(start):
    """Walk P1 onto Pioneer 2 Lobby Teleporter (308, 0, 211), return all 2 seats to Lobby (1P full-screen restored),
    then Start -> Quit Game -> Yes -> TAdMultiSaveGC saves both characters cleanly."""
    ev = []
    ev += axis(start + 0, start + 20, 0, "left-x", 15500)
    ev += axis(start + 0, start + 20, 0, "left-y", 28800)
    ev += axis(start + 40, start + 60, 0, "left-trigger", 32767)
    ev += axis(start + 100, start + 215, 0, "left-y", -32767)
    ev += tap(start + 300, 0, "south")      # Activate Lobby Teleporter
    # Back in Lobby 1: Quit Game -> Yes -> 0x05 logout + TAdMultiSaveGC
    ev += tap(start + 1200, 0, "start")
    ev += tap(start + 1300, 0, "dpad-up")
    ev += tap(start + 1400, 0, "south")
    ev += tap(start + 1520, 0, "dpad-up")
    ev += tap(start + 1620, 0, "south")
    return ev


# --- Telemetry parsers ------------------------------------------------------------------------------------------------

def parse_run_metrics(output, label, expect_split=True):
    run_m = re.search(
        r"^preburst: ticks (\d+) frames (\d+) .*? dropped (\d+) refused (\d+) untextured (\d+) stale (\d+) "
        r"unbound (\d+) phases ([0-9 ]+) hash ([0-9a-f]+)",
        output,
        re.M,
    )
    if not run_m:
        raise AssertionError(f"{label}: missing preburst run line")
    dropped, refused, untex, stale, unbound = (int(run_m.group(i)) for i in range(3, 8))
    if (dropped, refused, untex, stale, unbound) != (0, 0, 0, 0, 0):
        raise AssertionError(f"{label}: nonzero render errors: {run_m.group(0)}")
    phases = [int(x) for x in run_m.group(8).split()]

    view_m = re.search(r"^preburst_view: scenes (\d+) after_screen (\d+) tiles (\d+) refused (\d+)", output, re.M)
    if not view_m:
        raise AssertionError(f"{label}: missing preburst_view line")
    tiles, view_refused = int(view_m.group(3)), int(view_m.group(4))
    if view_refused != 0:
        raise AssertionError(f"{label}: preburst_view refused={view_refused}")

    online_m = re.search(
        r"^preburst_online: connects (\d+) refused (\d+) connected (\d+) made (\d+) given (\d+) "
        r"result (-?\d+) lobby (-?\d+) (-?\d+) block (-?\d+)",
        output,
        re.M,
    )
    if not online_m:
        raise AssertionError(f"{label}: missing preburst_online line")
    online = {
        "connects": int(online_m.group(1)),
        "refused": int(online_m.group(2)),
        "connected": int(online_m.group(3)),
        "made": int(online_m.group(4)),
        "given": int(online_m.group(5)),
        "result": int(online_m.group(6)),
        "in_lobby": int(online_m.group(7)),
        "lobby": int(online_m.group(8)),
        "block": int(online_m.group(9)),
    }

    split_m = re.search(
        r"^preburst_online_split: active (\d+) in_game (\d+) seats (\d+) views (\d+) "
        r"comp_conn (\d+) comp_lobby (\d+) comp_game (\d+) games (\d+) refusals (\d+) "
        r"echoes (\d+) dups (\d+) cids (-?\d+),(-?\d+),(-?\d+),(-?\d+) "
        r"floors (-?\d+),(-?\d+),(-?\d+),(-?\d+) out6x (\d+),(\d+),(\d+),(\d+)",
        output,
        re.M,
    )
    split = None
    if split_m:
        split = {
            "active": int(split_m.group(1)),
            "in_game": int(split_m.group(2)),
            "seats": int(split_m.group(3)),
            "views": int(split_m.group(4)),
            "comp_conn": int(split_m.group(5)),
            "comp_lobby": int(split_m.group(6)),
            "comp_game": int(split_m.group(7)),
            "games": int(split_m.group(8)),
            "refusals": int(split_m.group(9)),
            "echoes": int(split_m.group(10)),
            "dups": int(split_m.group(11)),
            "cids": tuple(int(split_m.group(i)) for i in range(12, 16)),
            "floors": tuple(int(split_m.group(i)) for i in range(16, 20)),
            "out6x": tuple(int(split_m.group(i)) for i in range(20, 24)),
        }
    elif expect_split:
        raise AssertionError(f"{label}: missing preburst_online_split line")

    players = {}
    players_m = re.search(r"^preburst_players: (\d+)(.*)", output, re.M)
    if players_m:
        for slot_s, x_s, y_s, z_s in re.findall(r"(\d+):(-?[0-9.]+),(-?[0-9.]+),(-?[0-9.]+)", players_m.group(2)):
            players[int(slot_s)] = (float(x_s), float(y_s), float(z_s))
    else:
        player_m = re.search(r"^preburst_player: (-?[0-9.]+) (-?[0-9.]+) (-?[0-9.]+)", output, re.M)
        if player_m:
            players[0] = (float(player_m.group(1)), float(player_m.group(2)), float(player_m.group(3)))

    floor_m = re.search(r"^preburst_floor: (\d+):(\d+) area (\d+)", output, re.M)
    floor_info = (int(floor_m.group(1)), int(floor_m.group(2)), int(floor_m.group(3))) if floor_m else None

    strip_m = re.search(r"^preburst_strip: particle (\d+) trail (\d+)", output, re.M)
    trail = int(strip_m.group(2)) if strip_m else 0

    items_m = re.search(r"^preburst_items: (.*)", output, re.M)
    items_line = items_m.group(1) if items_m else ""

    card_m = re.search(r"PSO_CHARACTER (\d+) (\d+) ([0-9a-f]+)", output)
    char_hash = card_m.group(3) if card_m else ""

    return {
        "phases": phases,
        "tiles": tiles,
        "online": online,
        "split": split,
        "players": players,
        "floor": floor_info,
        "trail": trail,
        "items_line": items_line,
        "char_hash": char_hash,
        "raw": output,
    }


def spawn_port(port_bin, pkg, user_dir, ticks, script_path, srv_port, log_path):
    env = dict(os.environ, SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy")
    lf = open(log_path, "w", encoding="utf-8")
    proc = subprocess.Popen(
        [
            port_bin,
            "--package",
            pkg,
            "--headless",
            "--network",
            "--user-dir",
            user_dir,
            "--ticks",
            str(ticks),
            "--input-script",
            script_path,
            "--set",
            f"port.online.server=127.0.0.1:{srv_port}",
        ],
        env=env,
        stdin=subprocess.DEVNULL,
        stdout=lf,
        stderr=subprocess.STDOUT,
    )
    return proc, lf


def finish_port(proc, lf, log_path, label):
    try:
        rc = proc.wait(timeout=PORT_SECONDS)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()
        lf.close()
        raise AssertionError(f"{label}: timed out after {PORT_SECONDS}s")
    lf.close()
    with open(log_path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    if rc != 0:
        raise AssertionError(f"{label}: preburst_port exited {rc}\n{text[-4000:]}")
    return text


def verify_license_toml(user_dir, srv_port):
    srv_dir = os.path.join(user_dir, "servers", f"127.0.0.1_{srv_port}")
    if not os.path.isdir(srv_dir):
        raise AssertionError(f"Scenario 1A: missing server license directory {srv_dir}")
    files = [f for f in os.listdir(srv_dir) if os.path.isfile(os.path.join(srv_dir, f))]
    if files != ["license.toml"]:
        raise AssertionError(f"Scenario 1A: expected single license.toml in {srv_dir}, got {files}")
    text = open(os.path.join(srv_dir, "license.toml"), encoding="utf-8").read()
    if "[seat.2]" not in text:
        raise AssertionError(f"Scenario 1A: license.toml missing [seat.2]:\n{text}")
    serials = re.findall(r'^serial\s*=\s*"([0-9A-Fa-f]{8})"', text, re.M)
    if len(serials) != 2 or serials[0].upper() == serials[1].upper():
        raise AssertionError(f"Scenario 1A: expected 2 distinct serials in license.toml, got {serials}")
    return serials


# --- Scenarios --------------------------------------------------------------------------------------------------------

def run_scenario_1(args):
    """Scenario 1: 2P Host Room (Stage 1A Forest 1 + Combat/Menus/Equip, Stage 1B Lobby Return + Quit/Multi-Save)."""
    work = os.path.join(args.work, "s1")
    srv = NewservInstance(args.newserv, args.system, work, "preburst split s1")
    srv.start()
    try:
        user_dir = os.path.join(work, "user")
        os.makedirs(user_dir, exist_ok=True)

        # Stage 1A: Fresh card -> 2P create -> Lobby -> Room "A" -> Pioneer 2 -> Forest 1 -> Combat/Menus
        s1a_script = os.path.join(work, "s1a.txt")
        ev1a = events_2p_create_to_lobby()
        ev1a += events_lobby_create_room_a(14200)
        ev1a += events_pioneer2_to_forest1_and_play(16800)
        open(s1a_script, "w", encoding="utf-8").write(render_script(["seats press"], ev1a))

        s1a_log = os.path.join(work, "s1a.log")
        p1a, f1a = spawn_port(args.port, args.package, user_dir, 9950, s1a_script, srv.port, s1a_log)
        out1a = finish_port(p1a, f1a, s1a_log, "scenario 1A")
        m1a = parse_run_metrics(out1a, "scenario 1A")

        sp = m1a["split"]
        on = m1a["online"]
        if on["refused"] != 0 or on["made"] != 2 or on["given"] < 2 or on["result"] != 0:
            raise AssertionError(f"scenario 1A: unexpected online counts: {on}")
        if (sp["active"], sp["in_game"], sp["seats"], sp["views"], sp["comp_conn"], sp["comp_game"], sp["games"],
                sp["refusals"]) != (1, 1, 2, 2, 1, 1, 1, 0):
            raise AssertionError(f"scenario 1A: unexpected split state: {sp}")
        if sp["cids"] != (0, 1, -1, -1):
            raise AssertionError(f"scenario 1A: expected cids=(0,1,-1,-1), got {sp['cids']}")
        if sp["floors"] != (1, 1, -1, -1) or m1a["floor"] != (1, 1, 1):
            raise AssertionError(f"scenario 1A: both local seats did not warp to Forest 1: floors={sp['floors']} floor={m1a['floor']}")
        if sp["out6x"][0] <= 0 or sp["out6x"][1] <= 0 or sp["echoes"] <= 0 or sp["dups"] <= 0:
            raise AssertionError(f"scenario 1A: expected active 6x routing/dedup on both seats: {sp}")
        if m1a["tiles"] <= 0 or len(m1a["players"]) != 2:
            raise AssertionError(f"scenario 1A: expected 2 players and split tiles>0: tiles={m1a['tiles']} players={m1a['players']}")
        if m1a["trail"] <= 0:
            raise AssertionError(f"scenario 1A: expected equipped weapon swing trails in Forest 1 (trail={m1a['trail']})")
        equipped_count = m1a["items_line"].count("*")
        if "floor 1 " not in m1a["items_line"] or "items 5 " not in m1a["items_line"] or equipped_count < 3:
            raise AssertionError(f"scenario 1A: expected floor 1 with 5 items and >=3 equipped (*), got: {m1a['items_line']}")
        serials = verify_license_toml(user_dir, srv.port)

        # Stage 1B: Reuse saved card + license.toml on same newserv -> Pioneer 2 -> Lobby Teleporter -> Return to Lobby -> Quit & Multi-Save
        s1b_script = os.path.join(work, "s1b.txt")
        ev1b = events_2p_saved_to_lobby()
        ev1b += events_lobby_create_room_a(6200)
        ev1b += events_pioneer2_lobby_return_and_quit(8600)
        open(s1b_script, "w", encoding="utf-8").write(render_script(["seats press"], ev1b))

        s1b_log = os.path.join(work, "s1b.log")
        p1b, f1b = spawn_port(args.port, args.package, user_dir, 5700, s1b_script, srv.port, s1b_log)
        out1b = finish_port(p1b, f1b, s1b_log, "scenario 1B")
        m1b = parse_run_metrics(out1b, "scenario 1B")

        if m1b["online"]["made"] != 0 or m1b["online"]["given"] < 2 or m1b["online"]["refused"] != 0:
            raise AssertionError(f"scenario 1B: expected persisted licenses reused (made=0, given>=2): {m1b['online']}")
        if "returning all 2 seats to Lobby (restoring 1P full-screen)" not in out1b:
            raise AssertionError("scenario 1B: missing Lobby Teleporter return-to-lobby transition")
        if out1b.count("P2 entered lobby 0 block 1") < 2:
            raise AssertionError("scenario 1B: P2 did not rejoin Lobby 1 after returning from Pioneer 2")
        if 15 not in m1b["phases"] or 7 not in m1b["phases"] or 9 not in m1b["phases"]:
            raise AssertionError(f"scenario 1B: expected phases 15 -> 7 (TAdMultiSaveGC) -> 9, got {m1b['phases']}")
        if m1b["split"]["views"] != 1 or m1b["split"]["active"] != 0 or m1b["split"]["games"] != 1:
            raise AssertionError(f"scenario 1B: expected clean full-screen teardown after quit: {m1b['split']}")
        if not m1b["char_hash"] or m1b["char_hash"] == m1a["char_hash"]:
            raise AssertionError(f"scenario 1B: PSO_CHARACTER was not updated on TAdMultiSaveGC ({m1a['char_hash']} -> {m1b['char_hash']})")

        srv_log = srv.read_log()
        if srv_log.count("command=98") < 2 or srv_log.count("command=05") < 2:
            raise AssertionError("scenario 1B: newserv log did not show 0x98 save-sync and 0x05 logout for both seats")

        return (f"s1 ok: 2P Forest 1 (floors={sp['floors']}, trail={m1a['trail']}, eq={equipped_count}, "
                f"serials={serials[0]}/{serials[1]}), Lobby return + TAdMultiSaveGC ({m1a['char_hash']}->{m1b['char_hash']})")
    finally:
        srv.stop()


def run_scenario_2(args):
    """Scenario 2: Mixed Party (Remote 1P Host in slot 0 + Local 2P Split-Screen Guest in slots 1 & 2)."""
    work = os.path.join(args.work, "s2")
    srv = NewservInstance(args.newserv, args.system, work, "preburst split s2")
    srv.start()
    try:
        u_host = os.path.join(work, "u_host")
        u_guest = os.path.join(work, "u_guest")
        os.makedirs(u_host, exist_ok=True)
        os.makedirs(u_guest, exist_ok=True)

        # Remote 1P Host: creates AAA -> Lobby (by 8500) -> creates Room "A" (at 9000, in Pioneer 2 slot 0 by 11200)
        # -> after 2P guest joins (~15600), walks forward at 16800..16900 so guest observes remote movement.
        host_script = os.path.join(work, "host.txt")
        ev_h = events_1p_create_to_lobby()
        ev_h += events_lobby_create_room_a(9000)
        ev_h += axis(16800, 16900, 0, "left-y", -32767)
        open(host_script, "w", encoding="utf-8").write(render_script([], ev_h))

        # Local 2P Guest: creates AAA & BBB -> Lobby (by 13800) -> joins Room "A" (at 14400, slots 1 & 2 by 15600)
        # -> moves pad 0 (-X) and pad 1 (-Z) independently at 16600..16700 + attacks at 16760.
        guest_script = os.path.join(work, "guest.txt")
        ev_g = events_2p_create_to_lobby()
        ev_g += events_lobby_join_room_a(14400)
        ev_g += axis(16600, 16700, 0, "left-y", -32767)
        ev_g += axis(16600, 16700, 1, "left-x", 32767)
        ev_g += tap(16760, 0, "south")
        ev_g += tap(16760, 1, "south")
        open(guest_script, "w", encoding="utf-8").write(render_script(["seats press"], ev_g))

        host_log = os.path.join(work, "host.log")
        guest_log = os.path.join(work, "guest.log")
        # Keep 1P host alive 200 ticks past 2P guest's exit so guest always observes all 3 slots (0, 1, 2)
        # deterministically before anyone disconnects.
        ph, fh = spawn_port(args.port, args.package, u_host, 8900, host_script, srv.port, host_log)
        pg, fg = spawn_port(args.port, args.package, u_guest, 8700, guest_script, srv.port, guest_log)
        out_g = finish_port(pg, fg, guest_log, "scenario 2 guest")
        out_h = finish_port(ph, fh, host_log, "scenario 2 host")

        mh = parse_run_metrics(out_h, "scenario 2 host", expect_split=False)
        mg = parse_run_metrics(out_g, "scenario 2 guest", expect_split=True)
        sp = mg["split"]
        if (sp["active"], sp["in_game"], sp["seats"], sp["views"], sp["comp_conn"], sp["comp_game"], sp["games"],
                sp["refusals"]) != (1, 1, 2, 2, 1, 1, 1, 0):
            raise AssertionError(f"scenario 2 guest: unexpected split state: {sp}")
        if sp["cids"] != (1, 2, -1, -1):
            raise AssertionError(f"scenario 2 guest: expected non-zero local cids=(1,2,-1,-1), got {sp['cids']}")
        if sp["out6x"][0] <= 0 or sp["out6x"][1] <= 0 or sp["echoes"] <= 0 or sp["dups"] <= 0:
            raise AssertionError(f"scenario 2 guest: expected active 6x routing/dedup on both seats: {sp}")
        if mg["tiles"] <= 0:
            raise AssertionError(f"scenario 2 guest: expected split tiles > 0, got {mg['tiles']}")
        if set(mg["players"].keys()) != {0, 1, 2}:
            raise AssertionError(f"scenario 2 guest: expected all 3 players {{0,1,2}}, got {mg['players']}")
        if 0 not in mh["players"]:
            raise AssertionError(f"scenario 2 host: missing host player slot 0: {mh['players']}")
        # Verify remote slot 0 matches host's position and all 3 players moved meaningfully from Pioneer 2 spawns.
        spawns = {0: (229.0, 254.0), 1: (231.0, 267.0), 2: (230.0, 241.0)}
        hx, _, hz = mh["players"][0]
        gx0, _, gz0 = mg["players"][0]
        if math.hypot(hx - gx0, hz - gz0) > 15.0:
            raise AssertionError(f"scenario 2: remote slot 0 desynced host=({hx:.1f},{hz:.1f}) guest=({gx0:.1f},{gz0:.1f})")
        for slot in (0, 1, 2):
            gx, _, gz = mg["players"][slot]
            moved = math.hypot(gx - spawns[slot][0], gz - spawns[slot][1])
            if moved < 10.0:
                raise AssertionError(f"scenario 2: slot {slot} did not move from spawn ({moved:.1f} units)")

        return (f"s2 ok: mixed party cids={sp['cids']}, views={sp['views']}, tiles={mg['tiles']}, "
                f"out6x={sp['out6x'][:2]}, echoes={sp['echoes']}, dups={sp['dups']}")
    finally:
        srv.stop()


def run_scenario_3(args):
    """Scenario 3: Room-Capacity Guard (2P host + 1P filler = 3/4 room -> 2P guest cleanly refused)."""
    work = os.path.join(args.work, "s3")
    srv = NewservInstance(args.newserv, args.system, work, "preburst split s3")
    srv.start()
    try:
        u_host = os.path.join(work, "u_host")
        u_fill = os.path.join(work, "u_fill")
        u_guest = os.path.join(work, "u_guest")
        for d in (u_host, u_fill, u_guest):
            os.makedirs(d, exist_ok=True)

        # 2P Host creates room "A" at 14000 -> 2/4 by ~16100.
        host_script = os.path.join(work, "host.txt")
        ev_h = events_2p_create_to_lobby() + events_lobby_create_room_a(14000)
        open(host_script, "w", encoding="utf-8").write(render_script(["seats press"], ev_h))

        # 1P Filler waits in Lobby until 16800 -> joins room "A" -> 3/4 by ~17800.
        fill_script = os.path.join(work, "fill.txt")
        ev_f = events_1p_create_to_lobby() + events_lobby_join_room_a(16800)
        open(fill_script, "w", encoding="utf-8").write(render_script([], ev_f))

        # 2P Guest waits in Lobby until 18300 -> tries to join 3/4 room "A" -> cleanly refused -> dismisses dialog.
        guest_script = os.path.join(work, "guest.txt")
        ev_g = events_2p_create_to_lobby() + events_lobby_join_room_a(18300) + tap(19300, 0, "south")
        open(guest_script, "w", encoding="utf-8").write(render_script(["seats press"], ev_g))

        host_log = os.path.join(work, "host.log")
        fill_log = os.path.join(work, "fill.log")
        guest_log = os.path.join(work, "guest.log")
        # Keep 1P filler alive 150 ticks past 2P host's exit so host sees all 3 players before filler disconnects,
        # while guest attempts join at retrace 18300 (tick 9150, well before host exits at tick 9750).
        ph, fh = spawn_port(args.port, args.package, u_host, 9750, host_script, srv.port, host_log)
        pf, ff = spawn_port(args.port, args.package, u_fill, 9900, fill_script, srv.port, fill_log)
        pg, fg = spawn_port(args.port, args.package, u_guest, 9800, guest_script, srv.port, guest_log)
        out_h = finish_port(ph, fh, host_log, "scenario 3 host")
        out_g = finish_port(pg, fg, guest_log, "scenario 3 guest")
        out_f = finish_port(pf, ff, fill_log, "scenario 3 filler")

        mh = parse_run_metrics(out_h, "scenario 3 host", expect_split=True)
        mf = parse_run_metrics(out_f, "scenario 3 filler", expect_split=False)
        mg = parse_run_metrics(out_g, "scenario 3 guest", expect_split=True)
        if len(mh["players"]) != 3:
            raise AssertionError(f"scenario 3: room did not reach 3/4 players on host ({mh['players']})")
        if mf["online"]["in_lobby"] != 1:
            raise AssertionError(f"scenario 3 filler: unexpected online state: {mf['online']}")
        sp = mg["split"]
        if (sp["active"], sp["in_game"], sp["seats"], sp["views"], sp["comp_conn"], sp["comp_lobby"], sp["comp_game"],
                sp["games"]) != (1, 0, 2, 1, 1, 1, 0, 0):
            raise AssertionError(f"scenario 3 guest: party did not remain cleanly in Lobby 1: {sp}")
        if sp["refusals"] < 1 or "refused room" not in out_g:
            raise AssertionError(f"scenario 3 guest: expected room-capacity refusal, got refusals={sp['refusals']}")
        if mg["online"]["in_lobby"] != 1:
            raise AssertionError(f"scenario 3 guest: expected in_lobby=1 after refusal: {mg['online']}")

        return f"s3 ok: 3/4 room cleanly refused 2P party (refusals={sp['refusals']}, views={sp['views']}, comp_lobby=1)"
    finally:
        srv.stop()


def main():
    parser = argparse.ArgumentParser()
    for name in ("--port", "--package", "--newserv", "--system", "--work"):
        parser.add_argument(name, required=True)
    args = parser.parse_args()

    if not os.path.exists(args.package):
        print(f"preburst_online_split: skipped, no package at {args.package}: ./preburst import writes it")
        return 0

    shutil.rmtree(args.work, ignore_errors=True)
    os.makedirs(args.work, exist_ok=True)

    started = time.monotonic()
    scenarios = (
        ("scenario 1 (2P host -> Forest 1 -> Lobby return -> save)", run_scenario_1),
        ("scenario 2 (mixed party remote slot 0 + local slots 1 & 2)", run_scenario_2),
        ("scenario 3 (room-capacity guard on 3/4 room)", run_scenario_3),
    )
    failures = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        futs = {pool.submit(fn, args): label for label, fn in scenarios}
        for fut in concurrent.futures.as_completed(futs):
            label = futs[fut]
            try:
                summary = fut.result()
                print(f"preburst_online_split: {summary}", flush=True)
            except Exception as exc:
                print(f"preburst_online_split: FAILED {label}: {exc}", flush=True)
                failures.append((label, exc))

    elapsed = time.monotonic() - started
    if failures:
        print(f"preburst_online_split: {len(failures)} scenario(s) failed in {elapsed:.0f}s")
        return 1
    print(f"preburst_online_split: all 3 scenarios ok in {elapsed:.0f}s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
