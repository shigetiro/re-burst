#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Online play end to end on a server of the test's own: newserv on 127.0.0.1, and preburst_port into its lobby.

    python3 tests/online_test.py --port <preburst_port> --package <preburst.pkg> --script <online_input.txt>
                                 --ticks <n> --newserv <newserv> --system <newserv's system folder> --work <folder>

preburst_online's run (CMakeLists.txt, registered only when PREBURST_NEWSERV names a newserv at configure time). In
<work>, emptied first, it writes newserv's config from the checkout's system/config.example.json with every listener on
127.0.0.1 alone: the GameCube's game server on a free port, and no DNS, IP stack, PPP or HTTP listener; the rest of the
checkout's system folder is linked, and the players', licenses' and teams' folders are new. It starts newserv there,
waits for its port, and runs preburst_port --headless --network with --set port.online.server=127.0.0.1:<port> and the
script's presses (tests/online_input.txt): the boot, a character made, ONLINE GAME, the license agreement, the server
list (seam/online_scenes.cpp), the connect with a Hunter's License the port made for the server, kept in memory, and the
server's menu to its lobby. The port must exit 0 with its run line, and its online line (adapter/preburst_port.c,
--network) must show one license made and given, a connect answered (result 0), none refused, and the game in a lobby;
its log, the server chosen in the list. newserv's log must show the login. Nothing leaves the host: the server and the
port's connect are on 127.0.0.1, and with port.online.server set no name of Sega's is looked up.

It prints the port's lines and, on a failure, the end of both logs, which stay in <work> (newserv.log and
preburst_port.log). No package: it says it is skipped and returns 0.
"""
import argparse
import os
import re
import shutil
import socket
import subprocess
import sys
import time

# newserv's folders a run writes, made new in <work>; the rest of its system folder is linked.
WRITTEN = ("players", "licenses", "teams")
# newserv's start, which loads its game data, and the port's run, within the test's timeout (CMakeLists.txt) with time
# to stop the server and report. A loaded host is slow to do either.
SERVER_SECONDS = 600
PORT_SECONDS = 2600


def fail(text, port_output="", server_log=""):
    print(f"preburst_online: {text}")
    if port_output:
        print("--- preburst_port (end) ---")
        print(port_output[-6000:])
    if server_log:
        print("--- newserv (end) ---")
        print(server_log[-6000:])
    sys.exit(1)


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def write_config(example, path, port):
    """newserv's example config with every listener on 127.0.0.1 alone. The example is JSON with comments, which
    newserv reads; its top-level keys sit at two spaces, one to a line, so each is replaced by its line."""
    with open(example, encoding="utf-8") as source:
        lines = source.read().split("\n")
    values = {
        "ServerName": '"preburst test"',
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
        fail(f"newserv's example config has no line for {', '.join(sorted(missing))}: {example}")
    with open(path, "w", encoding="utf-8") as config:
        config.write("\n".join(out))


def main():
    parser = argparse.ArgumentParser()
    for name in ("--port", "--package", "--script", "--newserv", "--system", "--work"):
        parser.add_argument(name, required=True)
    parser.add_argument("--ticks", type=int, required=True)
    args = parser.parse_args()

    if not os.path.exists(args.package):
        print(f"preburst_online: skipped, no package at {args.package}: ./preburst import writes it")
        return 0

    shutil.rmtree(args.work, ignore_errors=True)
    system = os.path.join(args.work, "system")
    os.makedirs(system)
    for entry in os.listdir(args.system):
        if entry in WRITTEN or entry.startswith("config"):
            continue
        os.symlink(os.path.join(os.path.abspath(args.system), entry), os.path.join(system, entry))
    for entry in WRITTEN:
        os.makedirs(os.path.join(system, entry))
    port = free_port()
    config = os.path.join(system, "config.json")
    write_config(os.path.join(args.system, "config.example.json"), config, port)

    server_log_path = os.path.join(args.work, "newserv.log")
    port_log_path = os.path.join(args.work, "preburst_port.log")
    with open(server_log_path, "w", encoding="utf-8") as server_log:
        server = subprocess.Popen([os.path.abspath(args.newserv), f"--config={config}"], cwd=args.work,
                                  stdin=subprocess.DEVNULL, stdout=server_log, stderr=subprocess.STDOUT)

    def read_log():
        with open(server_log_path, encoding="utf-8", errors="replace") as log:
            return log.read()

    try:
        deadline = time.monotonic() + SERVER_SECONDS
        while True:
            if server.poll() is not None:
                fail(f"newserv exited {server.returncode} before it listened", server_log=read_log())
            try:
                with socket.create_connection(("127.0.0.1", port), timeout=1):
                    break
            except OSError:
                pass
            if time.monotonic() > deadline:
                fail(f"newserv did not listen on 127.0.0.1:{port} in {SERVER_SECONDS} s", server_log=read_log())
            time.sleep(0.5)
        print(f"preburst_online: newserv on 127.0.0.1:{port}")

        environment = dict(os.environ, SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy")
        started = time.monotonic()
        with open(port_log_path, "w", encoding="utf-8") as port_log:
            try:
                run = subprocess.run([args.port, "--package", args.package, "--headless", "--network", "--ticks",
                                      str(args.ticks), "--input-script", args.script, "--set",
                                      f"port.online.server=127.0.0.1:{port}"],
                                     env=environment, stdin=subprocess.DEVNULL, stdout=port_log,
                                     stderr=subprocess.STDOUT, timeout=PORT_SECONDS)
                returncode = run.returncode
            except subprocess.TimeoutExpired:
                returncode = None
        seconds = time.monotonic() - started
    finally:
        server.terminate()
        try:
            server.wait(timeout=20)
        except subprocess.TimeoutExpired:
            server.kill()
            server.wait()

    with open(port_log_path, encoding="utf-8", errors="replace") as port_log:
        output = port_log.read()
    if returncode is None:
        fail(f"the port did not finish its {args.ticks} ticks in {PORT_SECONDS} s", output, read_log())
    line = re.search(r"^preburst: ticks [^\n]*", output, re.M)
    online = re.search(r"^preburst_online: [^\n]*", output, re.M)
    print(f"preburst_port: exit {returncode}, {seconds:.0f} s")
    for found in (line, online):
        if found:
            print(found.group(0))
    server_log = read_log()
    if returncode != 0 or not line or not online:
        fail("the port did not exit 0 with its run line and its online line", output, server_log)
    counts = re.fullmatch(r"preburst_online: connects (\d+) refused (\d+) connected (\d+) made (\d+) given (\d+) "
                          r"result (-?\d+) lobby (-?\d+) (-?\d+) block (-?\d+)", online.group(0))
    if not counts:
        fail("the online line is not the one adapter/preburst_port.c writes", output, server_log)
    connects, refused, connected, made, given, result, in_lobby, lobby, block = (int(v) for v in counts.groups())
    if refused != 0:
        fail(f"{refused} connects were refused, with a server chosen", output, server_log)
    if made != 1 or given < 1:
        fail(f"the port made {made} licenses and gave {given}, not one made and given", output, server_log)
    if connects < 1 or connected < 1 or result != 0:
        fail(f"no connect was answered: {connects} connects, {connected} answered, the last's result {result}",
             output, server_log)
    if in_lobby != 1:
        fail("the game is not in a lobby at the run's end", output, server_log)
    if f'the server "127.0.0.1:{port}" is chosen' not in output:
        fail("the server was not chosen in the game's server list", output, server_log)
    if not re.search(r"login", server_log, re.I):
        fail("newserv's log shows no login", output, server_log)
    print(f"preburst_online: ok, lobby {lobby} block {block}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
