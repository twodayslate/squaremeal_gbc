"""Check every rendered refresh during a room-one movement and menu sequence."""

import argparse
import io
import re
from pathlib import Path

from pyboy import PyBoy


def check_display(rom, symbols):
    addresses = {
        name: int(address, 16)
        for name, address in re.findall(
            r"^DEF _(\w+) 0x([a-fA-F0-9]+)$", symbols.read_text(), re.M
        )
    }
    gb = PyBoy(str(rom), window="null", ram_file=io.BytesIO(bytes(32768)),
               sound_emulated=True)
    gb.set_emulation_speed(0)
    mem = gb.memory
    samples = 0

    def sample():
        nonlocal samples
        gb.tick(1, True)
        samples += 1
        if not mem[0xff40] & 0x80:
            raise AssertionError(f"LCD disabled on refresh {samples}")
        rgb = gb.screen.ndarray[:, :, :3]
        bright = (rgb >= 224).all(axis=2).sum()
        if bright > 160 * 144 // 2:
            raise AssertionError(f"{bright} near-white pixels on refresh {samples}")

    def until(condition):
        for _ in range(900):
            if condition():
                return
            sample()
        raise AssertionError(f"Scene did not finish by refresh {samples}")

    def enter(button, mode, lcd):
        gb.button_press(button)
        until(lambda: mem[addresses["screen_mode"]] == mode)
        gb.button_release(button)
        for _ in range(4):
            sample()
        until(lambda: mem[0xff40] == lcd)
        for _ in range(12):
            sample()

    try:
        gb.tick(220, True)
        if mem[0xff40] != 0xc1:
            raise AssertionError("The title screen did not open")
        enter("start", 1, 0xc1)
        enter("a", 2, 0xe7)
        cameras = set()
        for direction in ("left", "right", "down", "up"):
            gb.button_press(direction)
            for frame in range(64):
                if frame == 10:
                    gb.button_press("a")
                if frame == 24:
                    gb.button_release("a")
                sample()
                cameras.add((mem[0xff43], mem[0xff42]))
            gb.button_release(direction)
        if len(cameras) < 2:
            raise AssertionError("Movement did not scroll the camera")
        enter("start", 3, 0xc1)
        enter("start", 2, 0xe7)
        print(f"Passed {samples} refreshes across {len(cameras)} camera positions")
    finally:
        gb.stop(save=False)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("symbols", type=Path)
    args = parser.parse_args()
    check_display(args.rom, args.symbols)
