"""Run isolated cartridge regression checks. Requires PyBoy and a matching NOI symbol file."""

import argparse
import io
import json
import re
from pathlib import Path
from collections import deque
from pyboy import PyBoy

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("rom", type=Path)
parser.add_argument("symbols", type=Path)
args = parser.parse_args()
symbols = {
    n: int(a, 16)
    for n, a in re.findall(
        r"^DEF _(\w+) 0x([0-9a-fA-F]+)$", args.symbols.read_text(), re.M
    )
}
symbols["traps"] = symbols["script_memory"] + 2 * 464
gb = PyBoy(
    str(args.rom),
    window="null",
    sound_emulated=False,
    ram_file=io.BytesIO(bytes(32768)),
)
gb.set_emulation_speed(0)
mem = gb.memory
buttons = ("up", "down", "left", "right", "a", "start")


def keys(*held):
    for button in buttons:
        (gb.button_press if button in held else gb.button_release)(button)


def step(frames, *held):
    keys(*held)
    gb.tick(frames, False)


def get(name):
    return mem[symbols[name]]


def set_value(name, value):
    mem[symbols[name]] = value


step(180)
step(8, "start")
step(100)
step(8, "a")
step(250)
assert get("screen_mode") == 2
state = io.BytesIO()
gb.save_state(state)
# A video frame can end within a banked C call. Sample WRAM at the next
# logic-tick entry, after every part of the preceding tick has completed.
pending = deque()
hook = symbols["tick_game"]


class TickMemory:
    def __init__(self):
        self.refresh()

    def refresh(self):
        self.data = bytearray(gb.memory[0xC000:0xE000])

    def index(self, key):
        if isinstance(key, slice):
            return slice(key.start - 0xC000, key.stop - 0xC000)
        return key - 0xC000

    def __getitem__(self, key):
        return self.data[self.index(key)]

    def __setitem__(self, key, value):
        gb.memory[key] = value
        self.data[self.index(key)] = value


mem = TickMemory()


def capture(_):
    pending.append(bytearray(gb.memory[0xC000:0xE000]))


gb.hook_register(hook >> 16, hook & 0xFFFF, capture, None)


def advance():
    for _ in range(240):
        if pending:
            mem.data = pending.popleft()
            return
        gb.tick(1, False)
    raise AssertionError("Gameplay stopped advancing")


bull, foe, shot = (symbols[n] for n in ("bulls", "foes", "shots"))
room, width = symbols["script_memory"], get("mw")
clock = symbols["hazard_clock"]
results = {}


def tile(x, y):
    return room + width * y + x


def actor(addr, x, y, direction):
    mem[addr : addr + 7] = [x, y, x, y, direction, 0, 0]
    mem[addr + 7 : addr + 11] = (x * 16).to_bytes(2, "little") + (y * 12).to_bytes(
        2, "little"
    )


def fixture():
    state.seek(0)
    gb.load_state(state)
    pending.clear()
    mem.refresh()
    keys()
    for y in range(2, 12):
        for x in range(1, width - 1):
            mem[tile(x, y)] = mem[tile(x, y) + 464] = 0
    for name, size in (
        ("bulls", 2 * 19),
        ("foes", 11 * 17),
        ("shots", 12 * 16),
        ("traps", 75 * 3),
    ):
        addr = symbols[name]
        mem[addr : addr + size] = bytes(size)
    actor(bull, 6, 4, 3)
    actor(foe, 12, 10, 1)
    mem[bull + 11] = 1
    mem[foe + 11] = 21
    mem[foe + 12] = 235
    set_value("foe_count", 1)
    set_value("remaining", 1)
    set_value("finish_ticks", 0)
    set_value("hidden_bulls", 0)
    set_value("score", 0)
    mem[symbols["score"] + 1] = 0


def wait_for(test, limit=1000):
    for _ in range(limit):
        if test():
            return
        advance()
    raise AssertionError("Cartridge did not reach the expected state")


def elapsed(start, end):
    return (end - start) % 73


fixture()
mem[tile(5, 4)] = 1
keys("left", "a")
wait_for(lambda: mem[bull + 13] == 10)
assert (mem[bull + 4], mem[bull + 12], mem[tile(5, 4)]) == (3, 0, 1)
results["simultaneous_left_and_bite"] = "faces down, stone stays on the left"

fixture()
mem[tile(5, 4)] = 1
mem[bull + 4] = 0
keys("a")
wait_for(lambda: mem[bull + 13] == 10)
start = mem[clock]
assert mem[bull + 12] == 0 and mem[tile(5, 4)] == 1
keys()
wait_for(lambda: mem[bull + 12] == 1)
swallowed = elapsed(start, mem[clock])
wait_for(lambda: mem[bull + 13] == 0)
recovered = elapsed(start, mem[clock])
assert (swallowed, recovered) == (9, 10), (swallowed, recovered)
results["swallow_and_recovery_movie_frames"] = [swallowed, recovered]

for direction in range(4):
    fixture()
    actor(bull, 6, 6, direction)
    mem[bull + 12] = 1
    keys("a")
    wait_for(lambda: mem[bull + 13] == 10)
    start = mem[clock]
    keys()
    wait_for(lambda: mem[shot + 11] == 1)
    delay = elapsed(start, mem[clock])
    assert delay == (4 if direction == 2 else 1), (direction, delay)
    results.setdefault("p1_spit_frames_left_right_up_down", []).append(delay)

fixture()
actor(bull, 2, 6, 1)
mem[bull + 12] = 2
keys("a")
wait_for(lambda: mem[bull + 13] == 10)
start = mem[clock]
keys()
last_clock, age = start, 0
crossings = []
for index in range(1200):
    advance()
    now = mem[clock]
    age += elapsed(last_clock, now)
    last_clock = now
    if mem[shot + 11] and mem[shot + 12] > len(crossings):
        crossings.append([age, mem[shot + 2], mem[shot + 13]])
    if mem[tile(7, 6)] == 2:
        crossings.append([age, 7, 0])
        break
assert crossings == [[5, 3, 4], [18, 4, 3], [35, 5, 2], [60, 6, 1], [110, 7, 0]], (
    crossings
)
results["metal_flight_frame_column_speed"] = crossings

for duck in (0, 90):
    fixture()
    actor(foe, 7, 4, 1)
    mem[foe + 11 : foe + 15] = [25, 100, duck, 3]
    mem[bull + 12] = 23
    mem[bull + 17] = 6
    wait_for(lambda: mem[bull + 11] == 0)
    remains = get("remaining")
    assert remains == int(bool(duck))
    results["helmet_ducking" if duck else "helmet_exposed"] = (
        "survives" if remains else "removed"
    )

fixture()
actor(bull, 10, 4, 1)
actor(bull + 19, 3, 6, 1)
mem[bull + 19 + 11] = 1
mem[bull + 12] = 1
set_value("duo", 1)
# Exercise local co-op rules in isolation. The serial connection is checked separately.
set_value("link_lost", 1)
mem[tile(10, 4) + 464] = 45
set_value("hazard_clock", 0)
wait_for(lambda: mem[bull + 11] == 0)
assert mem[tile(10, 4)] == 0 and mem[bull + 19 + 11] == 1
results["coop_death"] = (
    "the partner survives and the held tile does not appear on the floor"
)

for direction, key, destination, frames in (
    (1, "right", (7, 6), 10),
    (3, "down", (6, 7), 6),
):
    fixture()
    actor(bull, 6, 6, direction)
    keys(key)
    wait_for(lambda: mem[bull + 6] != 0)
    start = mem[clock]
    keys()
    wait_for(lambda: mem[bull + 6] == 0)
    assert tuple(mem[bull : bull + 2]) == destination
    took = elapsed(start, mem[clock]) + 1
    assert took == frames, took
    results.setdefault("walk_frames_horizontal_vertical", []).append(took)

fixture()
actor(bull, 2, 6, 1)
actor(foe, 9, 6, 0)
mem[foe + 12] = 0
mem[foe + 13] = 80
# Release the stationary foe when the stone approaches.
mem[bull + 12] = 1
keys("a")
wait_for(lambda: mem[shot + 11] == 1)
keys()
wait_for(lambda: mem[shot + 2] == 7)
mem[foe + 13] = 0
wait_for(lambda: mem[foe + 15] == 2)
assert tuple(mem[foe : foe + 2]) == (8, 6), list(mem[foe : foe + 17])
wait_for(lambda: mem[foe + 15] == 0)
landing = mem[clock]
assert mem[foe + 12] == 100
last_clock, stunned = landing, 0
while mem[foe + 12] and stunned < 120:
    advance()
    now = mem[clock]
    stunned += elapsed(last_clock, now)
    last_clock = now
assert stunned == 100, stunned
results["rightward_stone_knockback"] = {
    "origin": [9, 6],
    "landing": [8, 6],
    "stun_frames": stunned,
}

fixture()
actor(bull, 6, 5, 3)
mem[tile(6, 6) + 464] = 46
keys("down")
# Release during the first step so the player stays on the pressure tile.
wait_for(lambda: mem[bull + 6] > 0)
keys()
trigger = symbols["traps"]
wait_for(lambda: mem[trigger + 2] > 0)
start = mem[clock]
wait_for(lambda: mem[bull + 11] == 0)
pressure_delay = elapsed(start, mem[clock])
results["pressure_death_after_trigger_movie_frames"] = pressure_delay
assert pressure_delay == 22, pressure_delay

fixture()
mem[tile(6, 5)] = 23
keys("a")
wait_for(lambda: mem[bull + 12] == 23)
assert mem[bull + 17] == 98
keys()
last_clock, fuse_frames = mem[clock], 0
while not get("blast_ticks") and fuse_frames < 120:
    advance()
    now = mem[clock]
    fuse_frames += elapsed(last_clock, now)
    last_clock = now
assert fuse_frames == 98, fuse_frames
wait_for(lambda: mem[bull + 11] == 0)
death_delay = elapsed(last_clock, mem[clock])
assert death_delay == 20, death_delay
results["held_bomb"] = {
    "fuse_movie_frames": fuse_frames,
    "detonation_to_death_frames": death_delay,
}

fixture()
actor(bull, 2, 6, 1)
mem[bull + 12] = 1
mem[tile(7, 6)] = 22
keys("a")
wait_for(lambda: mem[shot + 11] == 1)
keys()
wait_for(lambda: mem[shot + 4] == 0)
assert mem[shot + 13] == 8
results["stone_hits_rubber"] = "reverses from speed 10 to 8"

fixture()
actor(bull, 6, 6, 1)
mem[tile(7, 6)] = 48
keys("a")
wait_for(lambda: get("score") == 50)
assert mem[bull + 12] == 0 and mem[tile(7, 6)] == 0
results["food"] = "50 points and an empty mouth"

fixture()
mem[bull + 19 + 11] = 1
set_value("duo", 1)
set_value("link_lost", 1)
actor(bull, 12, 5, 1)
actor(bull + 19, 1, 5, 1)
# Extend this cleared lane by a square so a wall cannot mask the tether.
mem[tile(13, 5)] = 0
keys("right")
for _ in range(75):
    advance()
assert mem[bull] == 12
actor(bull + 19, 2, 5, 1)
wait_for(lambda: mem[bull] == 13)
results["coop_horizontal_tether"] = "11 squares allowed, 12 blocked"

fixture()
actor(foe, 4, 6, 1)
mem[foe + 12] = 0
mem[tile(5, 6) + 464] = 45
wait_for(lambda: mem[foe + 6] != 0)
assert tuple(mem[foe : foe + 2]) == (5, 6)
results["enemy_on_spikes"] = "patrol enters the hazard square"

fixture()
actor(bull, 6, 6, 1)
actor(foe, 7, 6, 1)
set_value("level", 50)
mem[foe + 12] = 200
keys("a")
wait_for(lambda: get("remaining") == 0)
assert get("score") == 100
keys()
# Menu entry ends logic ticks. Read its persistent state from the live bus.
for i in range(900):
    gb.tick(1, False)
    if gb.memory[symbols["screen_mode"]] == 8:
        break
assert gb.memory[symbols["screen_mode"]] == 8
results["last_room_final_bite"] = "100 points and ending screen"

gb.stop(save=False)
print(json.dumps(results, indent=2))
