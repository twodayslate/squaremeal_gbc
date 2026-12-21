"""Compare every local player pose with its PNG in a crowded, rendered dungeon."""
import argparse
import io
import json
import re
from pathlib import Path

import numpy as np
from PIL import Image
from pyboy import PyBoy


def check(rom, symbols):
    assets = Path(__file__).resolve().parents[1] / "data/sprites"
    palettes = json.loads((assets / "palettes.json").read_text())
    addresses = {k: int(v, 16) for k, v in re.findall(
        r"^DEF _(\w+) 0x([0-9A-Fa-f]+)$", symbols.read_text(), re.M)}
    gb = PyBoy(str(rom), window="null", ram_file=io.BytesIO(bytes(32768)),
               sound_emulated=True)
    gb.set_emulation_speed(0)
    mem = gb.memory
    draws = 0
    ages = (0, 2, 5, 7)

    def put(name, value):
        mem[addresses[name]] = value

    def actor(address, x, y, direction, duration):
        mem[address:address + 7] = [x, y, x, y, direction, 0, duration]
        mem[address + 7:address + 11] = list(
            (x * 16).to_bytes(2, "little") + (y * 12).to_bytes(2, "little"))

    def stage(_):
        # Only prepare the simulation state. The installed renderer still
        # selects the pose, clips the strips, uploads VRAM and publishes OAM.
        nonlocal draws
        draws += 1
        put("local_player", player)
        put("duo", player)
        put("link_lost", 1)  # Exercise the guest view without a serial peer.
        put("hidden_bulls", 0)
        put("remaining", 0 if 80 <= pose < 84 else 6)
        put("finish_ticks", 35 - ages[pose - 80] if 80 <= pose < 84 else 0)
        put("spitting_players", (1 << player) if 60 <= pose < 80 else 0)
        walking = 4 <= pose < 20 or 24 <= pose < 40
        put("frame_count", ((pose % 20 - 4) // 4) * 5 if walking else 0)
        bull = addresses["bulls"]
        if player:
            actor(bull, 4, 4, 3, 0)
            mem[bull + 11:bull + 19] = [1, 0, 0, 0, 0, 0, 0, 0]
        local = bull + 19 * player
        actor(local, 6, 4, pose % 4, int(walking))
        mem[local + 11:local + 19] = [
            int(pose < 84), int(20 <= pose < 40),
            10 - (pose % 20 // 4) * 2 if 40 <= pose < 80 else 0, 0, 0, 0, 0, 0]
        mem[addresses["death_frames"] + player] = 10 - ages[pose - 84] if pose >= 84 else 0
        for i, x in enumerate((2, 3, 4, 8, 9, 10)):
            foe = addresses["foes"] + 17 * i
            actor(foe, x, 4, 3, 0)
            mem[foe + 11:foe + 17] = [21, 220, 0, 0, 0, 0]
        put("foe_count", 6)

    try:
        gb.tick(200, False)
        for button, delay in (("start", 85), ("a", 170)):
            gb.button_press(button)
            gb.tick(8, False)
            gb.button_release(button)
            gb.tick(delay, True)
        assert mem[addresses["screen_mode"]] == 2, "Dungeon did not open"
        hook = addresses["draw_world"]
        gb.hook_register(hook >> 16, hook & 65535, stage, None)
        for player, name in enumerate(("green_player", "blue_player")):
            sheet = Image.open(assets / (name + ".png")).convert("RGBA")
            for pose in range(88):
                target = draws + 3
                for _ in range(240):
                    gb.tick(1, True)
                    if draws == target:
                        break
                assert draws == target, (name, pose, "renderer stopped")
                left = 6 * 16 + 8 - mem[0xff43] - 32
                top = 4 * 12 + 11 - mem[0xff42] - 44
                actual = np.asarray(gb.screen.image.convert("RGB").crop(
                    (left, top, left + 64, top + 64)))
                x, y = (pose % 8) * 64, (pose // 8) * 64
                ref = np.asarray(sheet.crop((x, y, x + 64, y + 64)))
                inside = ref[:, :, 3] != 0
                wrong = inside & (actual != (ref[:, :, :3] & 248)).any(axis=2)
                for color in palettes[player][1:]:
                    wrong |= ~inside & (actual == (np.array(color) & 248)).all(axis=2)
                assert not wrong.any(), (name, pose, int(wrong.sum()), "incorrect pixels")
        print("All 176 player poses passed in the crowded dungeon.")
    finally:
        gb.stop(save=False)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("symbols", type=Path)
    args = parser.parse_args()
    check(args.rom, args.symbols)
