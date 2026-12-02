# SPDX-License-Identifier: GPL-3.0-or-later
"""The driver that plays preburst_forest's fight, sourced in gdb by tests/record_forest.py (`./preburst record-forest`).

It runs inside gdb, on a headless preburst_port whose device script is tests/forest_input.txt's presses to Forest 1.
At each of pad 0's reads (a breakpoint at clamp_pad_axes) from retrace START on, it reads the game's state, chooses
the stick and the buttons for that read from PLAN's tasks, writes them into the pad's status, and writes them down as
device script lines (sonar/dev/input_script.h) at the latest retrace the read's pad view holds. The view takes the
script's events up to the latest deadline that sonarlib's input was given (Input::begin_retrace and begin_tick, a
breakpoint at each), so the prefix and the lines, replayed with no driver, give the game the same reads. A read with no
new retrace since the read before repeats that read's pad, as a replay cannot change it there.

It reads the game's own names through the build's debug information, so a rename in the decompilation breaks it where
it names the field, and the log says so. It reads the deadline from rsi at the two functions' entries: x86-64 hosts.

Environment: RECORD_OUT, the lines' file (its log is RECORD_OUT + ".log")."""

import math
import os

import gdb

# The first retrace the driver plays: Forest 1 is loading there, after the prefix's last press. A plan other than the
# forest's names its own (RECORD_START).
START = int(os.environ.get("RECORD_START", "18400"))
# The video rate the script's retraces count, NTSC's, as sl_rate_count_at_ns counts them.
RATE_NUM, RATE_DEN = 60000, 1001
# What the game's pad reads for each of the stick's 64 directions, clockwise from forward, when a device script sets the
# gamepad's left stick to that direction at full deflection: sonarlib's GameCube pad conversion, measured by replaying
# each direction's axis lines and reading pad_status[0] back at clamp_pad_axes. The driver writes these into the pad as
# it records, so the game reads while recording what a replay of the lines gives it.
STICK = [
    (0, 101), (10, 100), (20, 99), (29, 96), (39, 93), (48, 89), (56, 84), (64, 78), (71, 71), (78, 64), (84, 56),
    (89, 48), (93, 39), (96, 29), (99, 20), (100, 10), (101, 0), (100, -10), (99, -20), (96, -29), (93, -39),
    (89, -48), (84, -56), (78, -64), (71, -71), (64, -78), (56, -84), (48, -89), (39, -93), (29, -96), (20, -99),
    (10, -100), (0, -101), (-10, -100), (-20, -99), (-29, -96), (-39, -93), (-48, -89), (-56, -84), (-64, -78),
    (-71, -71), (-78, -64), (-84, -56), (-89, -48), (-93, -39), (-96, -29), (-99, -20), (-100, -10), (-101, 0),
    (-100, 10), (-99, 20), (-96, 29), (-93, 39), (-89, 48), (-84, 56), (-78, 64), (-71, 71), (-64, 78), (-56, 84),
    (-48, 89), (-39, 93), (-29, 96), (-20, 99), (-10, 100),
]
# The pad's bits of the script's buttons, by sonarlib's GameCube profile: A is south, B west, X east, Y north.
BUTTONS = {"south": 0x100, "west": 0x200, "east": 0x400, "north": 0x800, "start": 0x1000, "dpad-left": 0x1,
           "dpad-right": 0x2, "dpad-down": 0x4, "dpad-up": 0x8}

deadline = [0]  # the latest deadline input's partitions were given, in nanoseconds of script time


def retrace_now():
    """The latest retrace whose script time is at or before the deadline."""
    return (deadline[0] * RATE_NUM + RATE_NUM - 1) // (RATE_DEN * 10**9)


def ev(expression):
    return gdb.parse_and_eval(expression)


def degrees_of(bams):
    return (int(bams) & 0xFFFF) * 360.0 / 65536.0


def turn(a, b):
    """a - b in degrees, in (-180, 180]."""
    d = (a - b) % 360.0
    return d - 360.0 if d > 180.0 else d


def heading(p, x, z):
    """The world heading from the player to (x, z), in degrees; forward is (sin, cos)."""
    return math.degrees(math.atan2(x - p.x, z - p.z))


def far(p, x, z):
    return math.hypot(x - p.x, z - p.z)


class Player:
    pass


def player():
    """The local player's position, facing, motion mode and HP, or None while the game has none."""
    slot = ev("player_slot_table[0]")
    if int(slot) == 0:
        return None
    p = Player()
    p.x, p.y, p.z = (float(slot["position"][axis]) for axis in "xyz")
    p.facing = degrees_of(slot["rotation"]["y"])
    p.mode = int(slot["mode"])
    p.hp = int(slot["hp"])
    p.hpmax = int(slot["hpmax"])
    return p


def stick_toward(theta):
    """The stick direction that walks toward the world heading theta: the game steers by the camera."""
    camera = math.degrees(math.atan2(float(ev("ninja_camera.vx")), float(ev("ninja_camera.vz"))))
    return int(round(turn(camera, theta) / 5.625)) % 64


_names = {}


def enemy_name(index):
    entity = ev("(TObject*)entity_table[%d]" % index)
    # By address and entity id: a freed enemy's block is handed to the next object made.
    key = (int(entity), int(ev("((TObjChara*)entity_table[%d])->entity_id" % index)))
    if key not in _names:
        try:
            _names[key] = entity["m_name"].string()
        except gdb.error:
            _names[key] = "?"
    return _names[key]


def live_enemies(skip=()):
    """The enemies alive: (entity table index, entity id, x, z, HP) each, but those whose class skip names."""
    out = []
    players, count = int(ev("registered_player_count")), int(ev("registered_enemy_count"))
    for index in range(players, players + count):
        enemy = ev("(TObjChara*)entity_table[%d]" % index)
        if int(enemy) == 0:
            continue
        entity_id, hp = int(enemy["entity_id"]), int(enemy["hp"])
        if hp > 0 and entity_id != 0x8000 and enemy_name(index) not in skip:
            out.append((index, entity_id, float(enemy["position"]["x"]), float(enemy["position"]["z"]), hp))
    return out


def floor_items():
    """The current floor's item records: (item id, x, z, the item's first twelve bytes in hex) each."""
    out = []
    floor = int(ev("current_floor_index"))
    table = ev("floor_item_row_table")
    if floor < 0 or floor >= 0x12 or int(table) == 0 or int(table[floor]) == 0:
        return out
    for i in range(int(ev("floor_item_counts_by_floor")[floor])):
        row = table[floor][i]
        data = row["item"]["data1"]["data_u8"]
        text = "".join("%02x" % (int(data[j]) & 0xFF) for j in range(12))
        out.append((int(row["item"]["id"]), float(row["x"]), float(row["z"]), text))
    return out


def item_entities():
    """Item id to entity id, of the TItem objects the item registry holds."""
    out = {}
    entries = ev("item_registry_sorted_entries")
    for i in range(int(ev("item_registry_count"))):
        if int(entries[i]) != 0:
            out[int(entries[i]["item_id"])] = int(entries[i]["entity_id"])
    return out


def cursor_target():
    """The entity id of the lock-on cursor's target (0xFFFF for none), or None without a cursor."""
    cursor = ev("player_slot_table[0]")["lock_on_cursor"]
    if int(cursor) == 0:
        return None
    return int(cursor["selection"]["target"]["entity_id"]) & 0xFFFF


def phase():
    return int(ev("main_phase_state.cur"))


def main_menu():
    return ev("(TWindowMainMenu*)TWindowCtrl::instance->players[0]->main_menu")


def submenu(type_name):
    return ev("(%s*)((TWindowMainMenu*)TWindowCtrl::instance->players[0]->main_menu)->submenu" % type_name)


def list_rows(rows):
    """An item list's rows: (row, item id, label) each."""
    out = []
    for i in range(int(rows["entry_list"]["count"])):
        row = ev("(ItemListRow*)%d" % int(rows["entry_list"]["items"][i]))
        try:
            label = row["label"].string() if int(row["label"]) else ""
        except gdb.error:
            label = "?"
        out.append((i, int(row["item"]), label))
    return out


class Driver:
    """The plan's run: the pad it holds, the lines it writes and its log."""

    def __init__(self, plan, out):
        self.plan = plan
        self.out = open(out, "w")
        self.log = open(out + ".log", "w")
        self.read = 0  # pad 0's reads so far: a read a tick
        self.retrace = -1  # the retrace of the read the pad was last chosen at
        self.stick = None  # the stick's direction, or None at rest
        self.buttons = set()
        self.task = 0
        self.state = {}  # the current task's own state
        self.done = False

    def say(self, text):
        self.log.write(text + "\n")
        self.log.flush()

    def emit(self, text):
        self.out.write("%d 0 %s\n" % (self.retrace, text))
        self.out.flush()

    def comment(self, text):
        self.out.write(text)
        self.out.flush()

    @staticmethod
    def axes(direction):
        if direction is None:
            return 0, 0
        phi = math.radians(direction * 5.625)
        return int(round(32767 * math.sin(phi))), int(round(-32767 * math.cos(phi)))

    def set_stick(self, direction):
        if direction == self.stick:
            return
        x, y = self.axes(direction)
        old_x, old_y = self.axes(self.stick)
        if x != old_x or self.stick is None or direction is None:
            self.emit("axis left-x %d" % x)
        if y != old_y or self.stick is None or direction is None:
            self.emit("axis left-y %d" % y)
        self.stick = direction

    def set_buttons(self, buttons):
        for button in sorted(buttons - self.buttons):
            self.emit("press %s" % button)
        for button in sorted(self.buttons - buttons):
            self.emit("release %s" % button)
        self.buttons = set(buttons)

    def inject(self):
        x, y = (0, 0) if self.stick is None else STICK[self.stick]
        bits = 0
        for button in self.buttons:
            bits |= BUTTONS[button]
        gdb.execute("set var pad->stickX = %d" % x)
        gdb.execute("set var pad->stickY = %d" % y)
        gdb.execute("set var pad->button = %d" % bits)

    def step(self):
        self.read += 1
        retrace = retrace_now()
        if retrace < START:
            return
        if retrace == self.retrace:
            self.inject()
            return
        self.retrace = retrace
        p = player()
        direction, buttons = None, set()
        while self.task < len(self.plan):
            chosen = self.plan[self.task](self, self.read, p)
            if chosen is None:  # the task is done: the next one chooses this read's pad
                self.task += 1
                self.state = {}
                continue
            direction, buttons = chosen
            break
        self.set_stick(direction)
        self.set_buttons(buttons)
        self.inject()
        if self.read % 10 == 0 and p is not None:
            self.say("read %d retrace %d task %d at %.1f %.1f %.1f facing %.0f mode %d hp %d stick %s buttons %s" %
                     (self.read, retrace, self.task, p.x, p.y, p.z, p.facing, p.mode, p.hp, self.stick,
                      ",".join(sorted(self.buttons))))
        if self.task >= len(self.plan) and not self.done:
            self.done = True
            self.say("DONE read %d retrace %d" % (self.read, retrace))


class DeadlineBreakpoint(gdb.Breakpoint):
    """At the entry of Input::begin_retrace or begin_tick: the deadline is its first argument after this, in rsi."""

    def __init__(self, spec):
        super().__init__(spec, internal=True)
        self.silent = True

    def stop(self):
        value = int(ev("$rsi")) & 0xFFFFFFFFFFFFFFFF
        if value > deadline[0]:
            deadline[0] = value
        return False


class ReadBreakpoint(gdb.Breakpoint):
    """At clamp_pad_axes, which read_pads calls for each pad it read: pad 0's is a step of the driver."""

    def __init__(self, driver):
        super().__init__("clamp_pad_axes")
        self.silent = True
        self.driver = driver

    def stop(self):
        if int(ev("pad")) != int(ev("&pad_status[0]")):
            return False
        try:
            self.driver.step()
        except Exception as error:  # the log names it, and record_forest.py fails on the line
            self.driver.say("FAILED read %d: %r" % (self.driver.read, error))
        return False


class AwardBreakpoint(gdb.Breakpoint):
    """Logs each enemy's award of EXP (TObjEnemy::award_enemy_experience): the enemy, its battle-parameter row and EXP,
    and the player's EXP and level before it."""

    def __init__(self, driver):
        super().__init__("TObjEnemy::award_enemy_experience", internal=True)
        self.silent = True
        self.driver = driver

    def stop(self):
        try:
            self.log()
        except gdb.error as error:
            self.driver.say("AWARD retrace %d FAILED %s" % (retrace_now(), error))
        return False

    def log(self):
        enemy = ev("this")
        block, bank = int(enemy["stat_block"]), int(ev("battle_param_stats"))
        row = (block - bank) // 0x24 if bank != 0 and 0 <= block - bank < 96 * 0x24 else -1
        stats = ev("player_slot_table[0]->stat_block")
        self.driver.say("AWARD retrace %d %s bp %d exp %d attacker %#x client %#x player level %d exp %d" %
                        (retrace_now(), enemy["m_name"].string(), row, stat_exp(enemy["stat_block"]),
                         int(enemy["attacker_id"]), int(ev("client")), int(stats["level"]), stat_exp(stats)))


class LevelBreakpoint(gdb.Breakpoint):
    """Logs each level up (TObjPlayer::send_6x30_change_player_level): the level, EXP and the stats after it."""

    def __init__(self, driver):
        super().__init__("TObjPlayer::send_6x30_change_player_level", internal=True)
        self.silent = True
        self.driver = driver

    def stop(self):
        try:
            self.log()
        except gdb.error as error:
            self.driver.say("LEVEL retrace %d FAILED %s" % (retrace_now(), error))
        return False

    def log(self):
        player = ev("this")
        stats = player["stat_block"]
        base = stats["stats"]
        self.driver.say("LEVEL retrace %d level %d exp %d atp %d mst %d evp %d hp %d dfp %d ata %d lck %d hpmax %d" %
                        (retrace_now(), int(stats["level"]), stat_exp(stats), int(base["atp"]), int(base["mst"]),
                         int(base["evp"]), int(base["hp"]), int(base["dfp"]), int(base["ata"]), int(base["lck"]),
                         int(player["hpmax"])))


class TechLevelsBreakpoint(gdb.Breakpoint):
    """With RECORD_CASTS: at TObjPlayer::init_saved_technique_caps, before the player reads the saved character's
    technique levels, sets each to RECORD_TECH_LEVEL (the class's caps then clamp them, as for a saved character)."""

    def __init__(self, driver):
        super().__init__("TObjPlayer::init_saved_technique_caps", internal=True)
        self.silent = True
        self.driver = driver

    def stop(self):
        try:
            for i in range(len(TECHS)):
                gdb.execute("set var record->m_tech_levels[%d] = %d" % (i, TECH_LEVEL))
            self.driver.say("TECHS retrace %d class %d levels set to %d" %
                            (retrace_now(), int(ev("record->m_disp_part2.char_class")), TECH_LEVEL))
        except gdb.error as error:
            self.driver.say("TECHS retrace %d FAILED %s" % (retrace_now(), error))
        return False


class DirectBreakpoint(gdb.Breakpoint):
    """With RECORD_CASTS: logs each direct attack a chara receives (TObjChara::receive_direct_attack, a technique's
    hit among them): the receiver, the payload's kind and power, the technique, its HP and element resistances, and
    the caster's MST, for the formula (power + MST) x (1 + boost) x 0.002 x (100 - resistance)."""

    def __init__(self, driver):
        super().__init__("TObjChara::receive_direct_attack", internal=True)
        self.silent = True
        self.driver = driver

    def stop(self):
        try:
            me = ev("this")
            payload = ev("payload")
            att = ev("att")
            caster = int(att["entity_id"]) if int(att) != 0 else -1
            mst = int(ev("player_slot_table[0]->stat_block->stats.mst"))
            self.driver.say("DIRECT retrace %d to %s id %#x hp %d kind %d power %.3f tech %d anti %d from %#x mst %d "
                            "res %s" % (retrace_now(), me["m_name"].string(), int(me["entity_id"]), int(me["hp"]),
                                        int(payload["kind"]), float(payload["power"]), int(ev("tech")),
                                        int(ev("anti_level")), caster, mst,
                                        ",".join(str(int(me["element_resist"][i])) for i in range(5))))
        except gdb.error as error:
            self.driver.say("DIRECT retrace %d FAILED %s" % (retrace_now(), error))
        return False


class ShownBreakpoint(gdb.Breakpoint):
    """With RECORD_CASTS: logs the damage a hit shows (TObjChara::try_apply_damage's amount, the hit's damage
    truncated as receive_direct_attack and receive_physical_attack pass it)."""

    def __init__(self, driver):
        super().__init__("TObjChara::try_apply_damage", internal=True)
        self.silent = True
        self.driver = driver

    def stop(self):
        try:
            me = ev("this")
            self.driver.say("SHOWN retrace %d to %s id %#x damage %d" %
                            (retrace_now(), me["m_name"].string(), int(me["entity_id"]), int(ev("damage"))))
        except gdb.error as error:
            self.driver.say("SHOWN retrace %d FAILED %s" % (retrace_now(), error))
        return False


class LabelBreakpoint(gdb.Breakpoint):
    """With RECORD_CASTS: logs each small number drawn over a chara, where the game makes it
    (create_font_small_task_default_color, which draw_hp_label and show_tp_font call for a chara that is not the local
    player; the port inlines both, so a breakpoint on them never stops): its text ("HP", "TP"), value and colour. Read
    at the function's first instruction from the x86-64 argument registers (color esi, str r8, value r9d): past the
    prologue the optimised build no longer names them."""

    def __init__(self, driver):
        super().__init__("*create_font_small_task_default_color", internal=True)
        self.silent = True
        self.driver = driver

    def stop(self):
        try:
            self.driver.say("LABEL retrace %d text %s value %d color %#x" %
                            (retrace_now(), ev("(const char*)$r8").string(), int(ev("(int)$r9d")),
                             int(ev("$esi")) & 0xFFFFFFFF))
        except gdb.error as error:
            self.driver.say("LABEL retrace %d FAILED %s" % (retrace_now(), error))
        return False


class DropBreakpoint(gdb.Breakpoint):
    """Logs the drop object's making and each roll of an enemy's or a box's drop, which decide what the floor holds."""

    def __init__(self, spec, what, driver):
        super().__init__(spec, internal=True)
        self.silent = True
        self.what = what
        self.driver = driver

    def stop(self):
        self.driver.say("DROP %s retrace %d" % (self.what, retrace_now()))
        return False


# The tasks. Each is called at a read with the driver, the read's number and the player, and returns None when it is
# done, else the stick's direction (or None) and the set of buttons held for this read.


def mark(label, text=""):
    """Logs where the run is, for record_forest.py, and writes text, a comment, before the lines that follow."""

    def task(c, n, p):
        where = "no player" if p is None else "at %.1f %.1f %.1f hp %d" % (p.x, p.y, p.z, p.hp)
        c.say("MARK %s read %d retrace %d %s" % (label, n, c.retrace, where))
        if text:
            c.comment("#\n# Retrace %d, read %d, %s. %s" % (c.retrace, n, where, text))
        return None

    return task


def settle(x, z, near=10.0, reads=40, limit=3000):
    """Waits until the player has stood within near of (x, z) for some reads: the floor's start."""

    def task(c, n, p):
        st = c.state
        st.setdefault("start", n)
        if n - st["start"] > limit:
            c.say("settle GAVE UP read %d" % n)
            return None
        if p is not None and far(p, x, z) < near:
            st["in"] = st.get("in", 0) + 1
            if st["in"] >= reads:
                return None
        else:
            st["in"] = 0
        return None, set()

    return task


def wait(reads):
    def task(c, n, p):
        c.state.setdefault("start", n)
        return None if n - c.state["start"] >= reads else (None, set())

    return task


def press(button, reads=3):
    def task(c, n, p):
        c.state.setdefault("start", n)
        return None if n - c.state["start"] >= reads else (None, {button})

    return task


def goto(x, z, tol=3.0, limit=600):
    def task(c, n, p):
        c.state.setdefault("start", n)
        if far(p, x, z) < tol:
            return None
        if n - c.state["start"] > limit:
            c.say("goto %.1f %.1f GAVE UP read %d at %.1f %.1f" % (x, z, n, p.x, p.z))
            return None
        return stick_toward(heading(p, x, z)), set()

    return task


def route(points, tol=4.0, limit_each=500):
    """goto through a list of (x, z) points."""

    def task(c, n, p):
        st = c.state
        st.setdefault("i", 0)
        st.setdefault("since", n)
        while st["i"] < len(points):
            x, z = points[st["i"]]
            if far(p, x, z) < tol:
                st["i"] += 1
                st["since"] = n
                continue
            if n - st["since"] > limit_each:
                c.say("route point %d (%.0f, %.0f) GAVE UP read %d at %.1f %.1f" % (st["i"], x, z, n, p.x, p.z))
                st["i"] += 1
                st["since"] = n
                continue
            return stick_toward(heading(p, x, z)), set()
        return None

    return task


def fight(leash, heal_below, skip, reach=14.0, period=10, hold=2, quiet=200, limit=6000, face_tol=25.0, turn_tries=2,
          heal_cooldown=90):
    """Attacks the nearest live enemy within leash, (x, z, radius): walks to it; within reach, turns toward it with
    short taps of the stick (at most turn_tries in a row, as a touching enemy can block the turn) and presses A for
    hold reads every period reads. Under heal_below HP it presses B, the action palette's Monomate. Done when none is
    alive for quiet reads."""

    def task(c, n, p):
        st = c.state
        st.setdefault("start", n)
        st.setdefault("last_seen", n)
        if n - st["start"] > limit:
            c.say("fight GAVE UP read %d" % n)
            return None
        if st.get("heal", 0) > 0:
            st["heal"] -= 1
            return None, ({"west"} if st["heal"] >= 1 else set())
        walking = p.mode in (1, 2, 4)
        if 0 < p.hp < heal_below and walking and n - st.get("healed", -10**6) > heal_cooldown:
            st["healed"] = n
            st["heal"] = 3
            c.say("heal read %d hp %d" % (n, p.hp))
            return None, set()
        enemies = [e for e in live_enemies(skip) if math.hypot(e[2] - leash[0], e[3] - leash[1]) < leash[2]]
        if not enemies:
            return None if n - st["last_seen"] > quiet else (None, set())
        st["last_seen"] = n
        _, _, x, z, _ = min(enemies, key=lambda e: far(p, e[2], e[3]))
        theta = heading(p, x, z)
        beat = st.get("beat", 0)
        if far(p, x, z) > reach:
            st["beat"] = 0
            st["tries"] = 0
            return stick_toward(theta), set()
        if beat == 0 and abs(turn(p.facing, theta)) > face_tol and walking and st.get("tries", 0) < turn_tries:
            st["tries"] = st.get("tries", 0) + 1
            st["turn"] = 3
        if st.get("turn", 0) > 0:
            st["turn"] -= 1
            return stick_toward(theta), set()
        if beat == 0:
            st["tries"] = 0
        st["beat"] = (beat + 1) % period
        return None, ({"south"} if beat < hold else set())

    return task


def pick_up(leash, stand=6.0, limit=1500, quiet=40, settle_reads=4, hold=2, after=20):
    """For each floor item within leash, nearest first: walks to within stand of it, stops, taps the stick toward it
    until the lock-on cursor's target is the item's TItem, then presses A for hold reads and waits after reads."""

    def task(c, n, p):
        st = c.state
        st.setdefault("start", n)
        if n - st["start"] > limit:
            c.say("pick_up GAVE UP read %d items %s" % (n, floor_items()))
            return None
        items = [i for i in floor_items() if math.hypot(i[1] - leash[0], i[2] - leash[1]) < leash[2]]
        if not items:
            st.setdefault("empty", n)
            return None if n - st["empty"] > quiet else (None, set())
        st.pop("empty", None)
        if st.get("busy", 0) > 0:
            st["busy"] -= 1
            return None, ({"south"} if st["busy"] >= after else set())
        item_id, x, z, data = min(items, key=lambda i: far(p, i[1], i[2]))
        entity = item_entities().get(item_id)
        if entity is not None and cursor_target() == entity:
            c.say("pick_up item %x %s read %d" % (item_id, data, n))
            st["busy"] = hold + after
            st["tap"] = 0
            return None, {"south"}
        if far(p, x, z) > stand:
            st["tap"] = 0
            return stick_toward(heading(p, x, z)), set()
        # Close: the cursor settles, then a tap toward the item.
        tap_at = st.get("tap", 0)
        st["tap"] = (tap_at + 1) % (settle_reads + 1)
        return (stick_toward(heading(p, x, z)) if tap_at == settle_reads else None), set()

    return task


def attack_at(x, z, reach=8.0, presses=12, period=10, hold=2, limit=600):
    """Walks to within reach of (x, z), faces it and presses A some times: a box."""

    def task(c, n, p):
        st = c.state
        st.setdefault("start", n)
        if n - st["start"] > limit:
            c.say("attack_at GAVE UP read %d" % n)
            return None
        theta = heading(p, x, z)
        if st.get("count", 0) == 0 and far(p, x, z) > reach:
            return stick_toward(theta), set()
        if st.get("count", 0) == 0 and abs(turn(p.facing, theta)) > 20 and st.get("turn", 0) < 3:
            st["turn"] = st.get("turn", 0) + 1
            return stick_toward(theta), set()
        beat = st.get("beat", 0)
        st["beat"] = (beat + 1) % period
        if beat == 0:
            st["count"] = st.get("count", 0) + 1
            if st["count"] > presses:
                return None
        return None, ({"south"} if beat < hold else set())

    return task


# The menus' tasks tap: a button held for some reads, then a gap, before the task looks at the menu again.


def tapping(c):
    st = c.state
    if st.get("hold", 0) > 0:
        st["hold"] -= 1
        return None, {st["button"]}
    if st.get("gap", 0) > 0:
        st["gap"] -= 1
        return None, set()
    return None


def tap(c, button, hold=3, gap=8):
    st = c.state
    st["hold"], st["gap"], st["button"] = hold - 1, gap, button
    st["taps"] = st.get("taps", 0) + 1
    return None, {button}


def finish(c, after):
    c.state["after"] = c.state.get("after", 0) + 1
    return None if c.state["after"] >= after else (None, set())


def main_open(after=40):
    """Start, until the main menu is open."""

    def task(c, n, p):
        held = tapping(c)
        if held:
            return held
        if int(main_menu()["menu_flags"]) & 1:
            return finish(c, after)
        if c.state.get("taps", 0) >= 4:
            c.say("main_open FAILED read %d" % n)
            return None
        return tap(c, "start", gap=20)

    return task


def main_pick(icon, after=40, limit=12):
    """Down the main menu's entries to the one with the icon, and A."""

    def task(c, n, p):
        held = tapping(c)
        if held:
            return held
        st = c.state
        if st.get("ok"):
            return finish(c, after)
        window = main_menu()["menu_window"]
        if int(window) == 0:
            return None, set()
        at = int(window["slots"][int(window["selected_slot"])]["icon"])
        if at == icon:
            st["ok"] = 1
            return tap(c, "south")
        if st.get("taps", 0) >= limit:
            c.say("main_pick %#x FAILED read %d at icon %#x" % (icon, n, at))
            return None
        return tap(c, "dpad-down")

    return task


def list_pick(get_list, match, after=30, limit=30):
    """Down an item list's rows (get_list() gives the TWindowMenuIconLine) to the first whose label holds match, and
    A."""

    def task(c, n, p):
        held = tapping(c)
        if held:
            return held
        st = c.state
        if st.get("ok"):
            return finish(c, after)
        rows_window = get_list()
        if int(rows_window) == 0:
            return None, set()
        cursor = int(rows_window["cursor"])
        rows = list_rows(rows_window)
        if "logged" not in st:
            st["logged"] = 1
            c.say("list_pick %s: cursor %d rows %s" % (match, cursor, rows))
        label = rows[cursor][2] if 0 <= cursor < len(rows) else ""
        hits = [i for i, _, text in rows if match in text]
        if match in label and hits and cursor == hits[0]:
            st["ok"] = 1
            return tap(c, "south")
        if st.get("taps", 0) >= limit:
            c.say("list_pick %s FAILED read %d at row %d %r" % (match, n, cursor, label))
            return None
        return tap(c, "dpad-down")

    return task


def menu_pick(get_menu, value, what, after=30, limit=10):
    """Down a menu's rows (get_menu() gives the TWindowMenu) to the one with the value, and A."""

    def task(c, n, p):
        held = tapping(c)
        if held:
            return held
        st = c.state
        if st.get("ok"):
            return finish(c, after)
        menu = get_menu()
        if int(menu) == 0:
            st["waited"] = st.get("waited", 0) + 1
            if st["waited"] > 200:
                c.say("menu_pick %s FAILED read %d: no menu" % (what, n))
                return None
            return None, set()
        selected = int(menu["selected_row"])
        values = [int(menu["rows"][i]["value"]) for i in range(int(menu["row_count"]))]
        if "logged" not in st:
            st["logged"] = 1
            c.say("menu_pick %s: row %d values %s" % (what, selected, values))
        if values and values[selected] == value:
            st["ok"] = 1
            return tap(c, "south")
        if st.get("taps", 0) >= limit:
            c.say("menu_pick %s FAILED read %d at row %d %s" % (what, n, selected, values))
            return None
        return tap(c, "dpad-down")

    return task


def yes_pick(after=30):
    """Up End game's question from NO to YES, and A."""

    def task(c, n, p):
        held = tapping(c)
        if held:
            return held
        st = c.state
        if st.get("ok"):
            return finish(c, after)
        try:
            menu = submenu("TWindowSubGameEnd")["yes_no_window"]["choice_menu"]
            there = int(menu) != 0
        except gdb.error:
            there = False
        if not there:
            st["waited"] = st.get("waited", 0) + 1
            if st["waited"] > 300:
                c.say("yes_pick FAILED read %d: no menu" % n)
                return None
            return None, set()
        selected = int(menu["selected_row"])
        values = [int(menu["rows"][i]["value"]) for i in range(int(menu["row_count"]))]
        if values and values[selected] == 0:
            st["ok"] = 1
            return tap(c, "south")
        if st.get("taps", 0) >= 6:
            c.say("yes_pick FAILED read %d at row %d %s" % (n, selected, values))
            return None
        return tap(c, "dpad-up")

    return task


def until_phase(target, limit=3000):
    """Waits for the game's main loop to enter a phase."""

    def task(c, n, p):
        c.state.setdefault("start", n)
        if phase() == target:
            c.say("PHASE %d read %d retrace %d" % (target, n, c.retrace))
            return None
        if n - c.state["start"] > limit:
            c.say("until_phase %d FAILED read %d" % (target, n))
            return None
        return None, set()

    return task


# The plan: Forest 1's first room and back, the item pack and End game. Positions are the floor's (x, z).

# The first room's enemies: within 160 of its middle.
ROOM = (-545, -120, 160)
# The way from the room's door back to the area's start; the way there is its reverse.
BACK = [
    (-540, 80), (-540, 120), (-539, 170), (-538, 190), (-530, 205), (-515, 222), (-490, 238), (-479, 250), (-476, 260),
    (-456, 283), (-436, 306), (-427, 318), (-425, 331), (-423, 362), (-422, 374), (-421, 382), (-396, 391),
    (-366, 401), (-359, 404), (-343, 365), (-328, 322), (-327, 280), (-317, 236), (-315, 192), (-310, 150),
    (-309, 144), (-246, 116), (-224, 107), (-217, 104), (-187, 114), (-181, 117), (-104, 110), (-95, 109), (-96, 85),
    (-110, 69), (-116, 60),
]
THERE = list(reversed(BACK))
GATE2 = THERE.index((-479, 250))
# The boxes at the area's start, and what they leave.
BOXES = (-114, 30, 30)
# The weapon the fight is to leave, equipped in the item pack: tests/forest_test.cmake wants a weapon picked up and
# equipped. tests/record_forest.py's SHIFT decides what the room drops.
WEAPON = "Handgun"


def item_list():
    return submenu("TWindowSubItem")["item_list"]


def item_menu():
    return submenu("TWindowSubItem")["purpose_menu"]


def mag_list():
    return submenu("TWindowSubMag")["list"]


def mag_menu():
    return submenu("TWindowSubMag")["card"]


def mag_feed_list():
    return submenu("TWindowSubMag")["list2"]


WALK = [
    settle(-13.3, 24.6),
    mark("start", """The player stands where Forest 1 starts them.
# The walk to the first room, by the driver: the stick steered along a route's points, with A pressed at two of them,
# the switches of the way's two gates.
"""),
    goto(-116.15, 64.96, tol=1.5), wait(4), press("south", 3), wait(45),
    route(THERE[:GATE2 + 1]), goto(-479.5, 244.0, tol=1.5), wait(4), press("south", 3), wait(45),
    route(THERE[GATE2 + 1:]), wait(20),
]
FIGHT = [
    mark("before", """Short of the room's enemies: preburst_forest's run to BEFORE ends here.
# The fight, by the driver: the room's enemies of the Rappy kind (TObjEneLappy) and the Booma kind (TObjEneBeast)
# attacked with the starting saber's A, turning to each, and a Monomate, on the action palette's B, used when the HP
# falls under 24. Then what the fight left on the floor picked up: for each item, the stick tapped toward it until the
# lock-on cursor's target is the item, and A.
"""),
    fight(leash=ROOM, heal_below=24, skip=("TObjEneBm3FlyNest", "TObjEneBm3Fly")), pick_up(leash=ROOM),
    mark("fought", """The fight is over and the room's items are in the inventory.
# The way back, by the driver: the route's points in reverse to the area's start, A on the two boxes there, which
# break, and on what they leave, then to the warp where the area starts the player and A twice: Pioneer 2.
"""),
    route(BACK), route([(-100, 55), (-95, 38), (-104, 34)]),
    attack_at(-116.3, 35.6, reach=16), pick_up(leash=BOXES), attack_at(-111.8, 17.9, reach=16), pick_up(leash=BOXES),
    route([(-60, 40), (-9.7, 22.8), (12.1, -16.6)]), wait(60), press("south", 3), wait(60), press("south", 3),
    wait(300),
]
PACK = [
    mark("middle", """In Pioneer 2 after the warp: preburst_forest's run to MIDDLE ends here.
# The item pack, by the driver: Start opens the main menu, and A on two of its entries opens the item pack's list
# (TWindowSubItem). Down to the weapon the fight left, A, and A on the first entry of its menu, which equips it and
# takes the starting saber off; to the Frame, A, and A on its menu's unequip; to the Monofluid, A, and A on use, which
# the game refuses, as a HUcaseal has no TP. Then B twice back to the main menu, A on its mag entry (TWindowSubMag), A
# on the Mag, A on feed, the entry a build that read is_mag_full's bool as a word grayed out
# (override/TWindowSubMag_create_action_menu.cpp), and A on the Monofluid, which the mag takes; and B four times, which
# closes the menus.
"""),
    wait(60), main_open(), main_pick(2), main_pick(0xB),
    list_pick(item_list, WEAPON), menu_pick(item_menu, 1, "equip"), wait(60),
    list_pick(item_list, "Frame"), menu_pick(item_menu, 2, "unequip"), wait(60),
    list_pick(item_list, "Monofluid"), menu_pick(item_menu, 0, "use"), wait(60),
    press("west"), wait(40), press("west"), wait(40), main_pick(0x17),
    list_pick(mag_list, "Mag"), menu_pick(mag_menu, 1, "feed"), list_pick(mag_feed_list, "Monofluid"), wait(120),
    press("west"), wait(40), press("west"), wait(40), press("west"), wait(40), press("west"), wait(40), wait(100),
]
SAVE = [
    mark("after", """The menus are closed: preburst_forest's run to AFTER ends here.
# End game, by the driver: Start, down the main menu to End game and A, up from NO to YES and A. The game saves the
# character to PSO_CHARACTER on the card in slot A and goes to the character select (phase 18) and from it to the time
# set scene (TAdTimeSetGC, phase 9), which checks the card. No press follows: preburst_forest's runs to TICKS end in
# that scene, which the game later leaves by itself.
"""),
    wait(30), main_open(), main_pick(7), yes_pick(), until_phase(18), until_phase(9), wait(300), mark("end"),
]

# The fights' plan (RECORD_PLAN=fights): a run with --start-floor and --fights, whose pass puts the player at each room
# and wave of the floor's enemy rows in turn (seam/floor.cpp). The driver fights whatever lives near the player.


def fights_pass():
    """The --fights pass's state (preburst_fights_state)."""
    return ev("'(anonymous namespace)::fights'")


# The combos the fight presses in turn: A is the action palette's normal attack, X its heavy one, Y its special one.
COMBOS = (("south", "south", "south"), ("south", "south", "east"), ("east", "east", "east"),
          ("north", "north", "north"), ("south", "east", "north"))

# Techniques (RECORD_CASTS=1, a Force's run): the 19 technique levels a saved character holds are set to
# RECORD_TECH_LEVEL (the saved byte, level - 1) as the player reads them (TObjPlayer::init_saved_technique_caps), as if
# learned from disks, and the fight casts instead of swinging: the action palette's B entry (row 0, index 3, a Force's
# Foie at the start: TObjPlayer::setup_effect_slots) is set to each technique of CAST_CYCLE in turn before its press,
# Resta for the heal. The TP is restored under half its most as the restore_tp opcode restores it (set_tp(tpmax)).
CASTS = os.environ.get("RECORD_CASTS") == "1"
TECH_LEVEL = int(os.environ.get("RECORD_TECH_LEVEL", "4"))
TECHS = ("Foie", "Gifoie", "Rafoie", "Barta", "Gibarta", "Rabarta", "Zonde", "Gizonde", "Razonde", "Grants",
         "Deband", "Jellen", "Zalure", "Shifta", "Ryuker", "Resta", "Anti", "Reverser", "Megid")
# The attack techniques, with Shifta, Deband, Jellen, Zalure, Anti and Resta between them (Resta here too: the pass
# restores the player before its HP falls low enough for the heal's own cast); Ryuker (a telepipe home) and Reverser
# (another player's revival) have no use in a one-player fight.
CAST_CYCLE = (0, 13, 1, 2, 10, 3, 4, 11, 5, 6, 12, 7, 8, 16, 15, 9, 18)
RESTA = 15


def palette_b(tech):
    """Sets the action palette's B entry to the technique: mode 3, a technique by its id (mode 4 is a tool,
    TObjPlayer::can_use_palette_action)."""
    gdb.execute("set var player_slot_table[0]->action_palettes.m_smth.m_tags[3].tag0 = 3")
    gdb.execute("set var player_slot_table[0]->action_palettes.m_smth.m_tags[3].tag1 = %d" % tech)


def cast(c, n, tech, why=""):
    """Puts the technique on B and logs the cast's start: its level, the TP and MST before it."""
    palette_b(tech)
    me = ev("player_slot_table[0]")
    c.say("CAST read %d retrace %d tech %d %s level %d tp %d/%d mst %d%s" %
          (n, c.retrace, tech, TECHS[tech], int(me["technique_state"]["learned_levels"][tech]), int(me["tp"]),
           int(me["tpmax"]), int(me["stat_block"]["stats"]["mst"]), why))


def stat_exp(stats):
    """A player_stats's EXP: sonarlib's libm.h names the math function exp sl_legacy_exp, the member with it."""
    try:
        return int(stats["sl_legacy_exp"])
    except gdb.error:
        return int(stats["exp"])


def track_hits(c, st, p):
    """Logs each loss of HP between two reads, of the player and of each enemy in the entity table (the killing blow
    too): who, its HP before and the amount. subtract_actor_hp is inlined at most of its callers, where its arguments
    are not readable, so the driver compares HP read to read."""
    seen = st.setdefault("hp", {})
    players, count = int(ev("registered_player_count")), int(ev("registered_enemy_count"))
    for index in range(players, players + count):
        enemy = ev("(TObjChara*)entity_table[%d]" % index)
        if int(enemy) == 0:
            continue
        key = (index, int(enemy), int(enemy["entity_id"]))
        hp = int(enemy["hp"])
        before = seen.get(key)
        if before is not None and hp < before:
            c.say("DAMAGE retrace %d %s id %#x hp %d amount %d" % (c.retrace, enemy_name(index), key[2], before,
                                                                   before - hp))
        seen[key] = hp
    if p is not None:
        before = seen.get("player")
        if before is not None and p.hp < before:
            c.say("DAMAGE retrace %d player id 0 hp %d amount %d" % (c.retrace, before, before - p.hp))
        if before is not None and p.hp > before and CASTS:
            c.say("HEALED retrace %d player hp %d amount %d" % (c.retrace, before, p.hp - before))
        seen["player"] = p.hp
        if CASTS:
            tp = int(ev("player_slot_table[0]->tp"))
            before = seen.get("tp")
            if before is not None and tp < before:
                c.say("TPLOSS retrace %d tp %d amount %d" % (c.retrace, before, before - tp))
            seen["tp"] = tp


def survey(c, n, p):
    """Logs the player and each live enemy near it: class, entity id, HP, action, frame and place."""
    if p is None:
        return
    stats = ev("player_slot_table[0]->stat_block")
    level = exp = -1
    if int(stats) != 0:
        level, exp = int(stats["level"]), stat_exp(stats)
    fs = fights_pass()
    me = ev("player_slot_table[0]")
    c.say("SURVEY read %d retrace %d group %d/%d defeated %d made %d player %.1f %.1f %.1f hp %d/%d mode %d level %d "
          "exp %d atp %d+%d dfp %d evp %d ata %d lck %d tp %d/%d" %
          (n, c.retrace, int(fs["group"]), int(fs["groups"]), int(fs["defeated"]), int(fs["made"]), p.x, p.y, p.z,
           p.hp, p.hpmax, p.mode, level, exp, int(me["atp"]), int(me["atp_range"]), int(me["dfp"]), int(me["evp"]),
           int(me["ata"]), int(me["lck"]), int(me["tp"]), int(me["tpmax"])) + resists(me))
    players, count = int(ev("registered_player_count")), int(ev("registered_enemy_count"))
    for index in range(players, players + count):
        enemy = ev("(TObjChara*)entity_table[%d]" % index)
        if int(enemy) == 0:
            continue
        x, y, z = (float(enemy["position"][axis]) for axis in "xyz")
        if math.hypot(x - p.x, z - p.z) > 400:
            continue
        # Its row of the battle parameters (BattleParamEntry*.dat) when its stat block is one, for the disc's figures.
        block, bank = int(enemy["stat_block"]), int(ev("battle_param_stats"))
        row = (block - bank) // 0x24 if bank != 0 and 0 <= block - bank < 96 * 0x24 else -1
        # Its attack and resistance rows: a class picks each by an index of its own (the Booma kin's resistances
        # are rows 74-76 beside stats rows 75-77, TObjEneBeast::load_resources), so each is checked against its own.
        rows = []
        for field, table, size in (("attack_params", "battle_param_attacks", 0x30),
                                   ("param_block", "battle_param_resistances", 0x20)):
            try:
                at, base = int(enemy[field]), int(ev("(char*)%s" % table))
                rows.append((at - base) // size if base != 0 and 0 <= at - base < 96 * size else -1)
            except gdb.error:
                rows.append(-2)
        c.say("  ENEMY %d %s id %#x hp %d/%d action %d frame %.1f/%.1f at %.1f %.1f %.1f bp %d mode %d atp %d+%d "
              "dfp %d evp %d ata %d speed %.2f play %d flags %#x requested %d rows %d,%d" %
              (index, enemy_name(index), int(enemy["entity_id"]), int(enemy["hp"]), int(enemy["hpmax"]),
               int(enemy["current_action"]), float(enemy["frame"]), float(enemy["frame_count"]), x, y, z, row,
               int(enemy["mode"]), int(enemy["atp"]), int(enemy["atp_range"]), int(enemy["dfp"]), int(enemy["evp"]),
               int(enemy["ata"]), float(enemy["play_speed"]), int(enemy["play_mode"]), int(enemy["motion_flags"]),
               int(enemy["requested_action"]), rows[0], rows[1]) + resists(enemy) + movement(index) +
              own_motion(index))


def movement(index):
    """An enemy's movement row when it is one of the battle parameters' (TObjEnemy::movementParameters into
    battle_param_movement): the row and its twelve words (six floats, six integers), for the disc's."""
    try:
        enemy = ev("(TObjEnemy*)entity_table[%d]" % index)
        row, bank = int(enemy["movementParameters"]), int(ev("battle_param_movement"))
        if bank == 0 or not 0 <= row - bank < 96 * 0x30 or (row - bank) % 0x30:
            return ""
        words = ev("(unsigned int*)%d" % row)
        return " mv %d %s" % ((row - bank) // 0x30, ",".join("%08x" % int(words[i]) for i in range(12)))
    except gdb.error as error:
        return " mv FAILED %s" % error


def resists(chara):
    """A chara's element resistances (fire, thunder, ice, dark, light: TObjEnemy::load_battle_params' order) and
    the status effects held (slot:type:amount:timer, slots 2 and 3 the attack's and defense's, Shifta and Jellen,
    Deband and Zalure)."""
    try:
        res = ",".join(str(int(chara["element_resist"][i])) for i in range(5))
        held = ",".join("%d:%d:%.3f:%d" % (i, int(e["type"]), float(e["amount"]), int(e["timer"]))
                        for i, e in ((i, chara["status_effects"][i]) for i in range(5)) if int(e["type"]) != 0)
        return " res %s status %s" % (res, held or "-")
    except gdb.error as error:
        return " res FAILED %s" % error


# Enemies that play their motion with a holder of their own rather than TObjMotion's frame: the class, its state's
# member and the holder's member (with speed, frame_count and frame).
OWN_MOTION = {"TObjEneSlimeOne": ("state", "animation")}


def own_motion(index):
    name = enemy_name(index)
    if name not in OWN_MOTION:
        return ""
    state, holder = OWN_MOTION[name]
    try:
        enemy = ev("(%s*)entity_table[%d]" % (name, index))
        anim = enemy[holder]
        if int(anim) == 0:
            return " own state %d" % int(enemy[state])
        return " own state %d speed %.2f frame %.1f/%.1f" % (int(enemy[state]), float(anim["speed"]),
                                                             float(anim["frame"]), float(anim["frame_count"]))
    except gdb.error as error:
        return " own FAILED %s" % error


def floor_fights(heal_below=0.4, reach=14.0, radius=300.0, period=10, hold=2, rest=18, face_tol=25.0, turn_tries=2,
                 heal_cooldown=90, survey_every=30, inside=6.0, step_out=8, cast_wait=60, skip=()):
    """Fights the live enemies near the player while the --fights pass runs: walks to the nearest, turns toward it
    with short taps of the stick and presses the combos in turn, a press every period reads and rest reads after the
    third (with RECORD_CASTS, casts the techniques in turn on B, a cast every cast_wait reads, and Resta for the
    heal). Under heal_below of its most HP it presses B, the palette's Monomate. An enemy nearer than inside (the
    pass puts the player on a row's spot, where its wave then appears) is first walked away from for step_out reads:
    an attack reaches in front of the player, not its own spot, and a step toward an enemy's body is refused
    (check_actor_blocking_move). A step out that left the player where it was turns a quarter for the next (a wall
    behind it, or the enemy on its very spot). Done when the pass is."""

    def task(c, n, p):
        st = c.state
        fs = fights_pass()
        state = int(fs["state"])
        if state in (3, 4):
            c.say("FIGHTS %s read %d retrace %d groups %d defeated %d of %d" %
                  ("done" if state == 3 else "left", n, c.retrace, int(fs["groups"]), int(fs["defeated"]),
                   int(fs["enemies"])))
            return None
        if n % survey_every == 0:
            survey(c, n, p)
        if state == 2:
            track_hits(c, st, p)
        if p is None or state != 2:
            return None, set()
        if st.get("heal", 0) > 0:
            st["heal"] -= 1
            return None, ({"west"} if st["heal"] >= 1 else set())
        if st.get("cast", 0) > 0:
            st["cast"] -= 1
            return None, ({"west"} if st["cast"] >= cast_wait - hold else set())
        walking = p.mode in (1, 2, 4)
        if CASTS:
            me = ev("player_slot_table[0]")
            if int(me["tp"]) < int(me["tpmax"]) // 2:
                c.say("TP restore read %d tp %d/%d" % (n, int(me["tp"]), int(me["tpmax"])))
                gdb.execute("set var player_slot_table[0]->tp = player_slot_table[0]->tpmax")
                st.setdefault("hp", {})["tp"] = int(me["tpmax"])
        if 0 < p.hp < heal_below * p.hpmax and walking and n - st.get("healed", -10**6) > heal_cooldown:
            st["healed"] = n
            if CASTS:
                cast(c, n, RESTA, " heal hp %d/%d" % (p.hp, p.hpmax))
                st["cast"] = cast_wait
                return None, set()
            st["heal"] = 3
            c.say("heal read %d hp %d/%d" % (n, p.hp, p.hpmax))
            return None, set()
        combo = st.get("combo")
        if combo is not None:
            buttons, beat = combo
            st["combo"] = (buttons, beat + 1)
            step, at = divmod(beat, period)
            if step < len(buttons):
                return None, ({buttons[step]} if at < hold else set())
            if beat < len(buttons) * period + rest:
                return None, set()
            st["combo"] = None
        enemies = [e for e in live_enemies(skip) if far(p, e[2], e[3]) < radius]
        if not enemies:
            st["tries"] = 0
            return None, set()
        _, _, x, z, _ = min(enemies, key=lambda e: far(p, e[2], e[3]))
        theta = heading(p, x, z)
        if st.get("out", 0) > 0:
            st["out"] -= 1
            return stick_toward(st["out_toward"]), set()
        if far(p, x, z) < inside and walking:
            stuck = "out_at" in st and far(p, *st["out_at"]) < 1.0
            st["outs"] = st.get("outs", 0) + 1 if stuck else 0
            away = (theta if far(p, x, z) > 0.5 else p.facing) + 180.0 + (0.0, 90.0, -90.0, 180.0)[st["outs"] % 4]
            st["out"] = step_out
            st["out_toward"] = away
            st["out_at"] = (p.x, p.z)
            c.say("step out read %d from %.1f toward %.0f" % (n, far(p, x, z), away % 360.0))
            return stick_toward(away), set()
        if far(p, x, z) > reach:
            st["tries"] = 0
            return stick_toward(theta), set()
        if abs(turn(p.facing, theta)) > face_tol and walking and st.get("tries", 0) < turn_tries:
            st["tries"] = st.get("tries", 0) + 1
            st["turn"] = 3
        if st.get("turn", 0) > 0:
            st["turn"] -= 1
            return stick_toward(theta), set()
        st["tries"] = 0
        if CASTS:
            tech = CAST_CYCLE[st.get("casts", 0) % len(CAST_CYCLE)]
            st["casts"] = st.get("casts", 0) + 1
            cast(c, n, tech, " at %.1f" % far(p, x, z))
            st["cast"] = cast_wait
            return None, set()
        buttons = COMBOS[st.get("combos", 0) % len(COMBOS)]
        st["combos"] = st.get("combos", 0) + 1
        st["combo"] = (buttons, 1)
        return None, {buttons[0]}

    return task


FIGHTS = [
    mark("start", "The floor is loading: the fights' pass takes the player to its enemies.\n"),
    floor_fights(),
    mark("end"),
]

PLAN = os.environ.get("RECORD_PLAN", "forest")
driver = Driver(FIGHTS if PLAN == "fights" else WALK + FIGHT + PACK + SAVE, os.environ["RECORD_OUT"])
DeadlineBreakpoint("*'sonar::input::Input::begin_retrace(unsigned long)'")
DeadlineBreakpoint("*'sonar::input::Input::begin_tick(unsigned long)'")
ReadBreakpoint(driver)
if PLAN == "fights":
    AwardBreakpoint(driver)
    LevelBreakpoint(driver)
    if CASTS:
        TechLevelsBreakpoint(driver)
        DirectBreakpoint(driver)
        ShownBreakpoint(driver)
        LabelBreakpoint(driver)
for name, what in (("select_enemy_drop", "enemy"), ("select_box_item", "box"), ("create_drop", "made")):
    DropBreakpoint("*'TItemDrop::%s'" % name, what, driver)
