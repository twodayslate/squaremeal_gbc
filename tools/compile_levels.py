"""Compile the editable dungeon grids into the cartridge's banked room data."""
import json
from compile_terrain_cache import pack
from compile_torches import pack_torches
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENEMIES = {21, 24, 25, 44}

def c_array(values):
    return "".join(
        "  " + ",".join(map(str, values[i:i + 24])) + ",\n"
        for i in range(0, len(values), 24)
    )

def main():
    levels = json.loads((ROOT / "data/levels.json").read_text())
    if len(levels) != 50:
        raise ValueError("The cartridge expects fifty levels.")
    offsets, data = [], []
    for number, rows in enumerate(levels, 1):
        width, height = len(rows[0]), len(rows)
        if not width or width * height > 464 or any(len(row) != width for row in rows):
            raise ValueError(f"Level {number} exceeds the room buffer or has uneven rows.")
        cells = [tile for row in rows for tile in row]
        if any(not 0 <= tile <= 56 for tile in cells):
            raise ValueError(f"Level {number} has an unknown tile.")
        foes = sum(tile in ENEMIES for tile in cells)
        if cells.count(19) != 1 or cells.count(20) != 1 or not 1 <= foes <= 11:
            raise ValueError(f"Check the player and monster spawns in level {number}.")
        offsets.append(len(data))
        data.extend([width, height, *cells])
    if len(data) + 2 * len(offsets) > 16384:
        raise ValueError("The campaign exceeds one ROM bank.")
    output = ROOT / "plugins/squaremeal/engine/src/meal_levels.c"
    output.write_text(
        "#pragma bank 255\n#include <gbdk/platform.h>\nBANKREF(meal_levels)\n"
        "const uint16_t level_offsets[] = {\n" + c_array(offsets) + "};\n"
        "const unsigned char level_bytes[] = {\n" + c_array(data) + "};\n"
    )

    pack(levels, c_array)
    pack_torches(levels, c_array)

if __name__ == "__main__":
    main()
