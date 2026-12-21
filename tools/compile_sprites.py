"""Pack editable 64 × 64 artwork into Game Boy Color 8 × 16 objects."""

import json
from pathlib import Path
from PIL import Image

PROJECT = Path(__file__).resolve().parents[1]
ART = PROJECT / "data/sprites"
ENGINE = PROJECT / "plugins/squaremeal/engine"
FAMILIES = (
    "green_player",
    "blue_player",
    "mud_monster",
    "skull",
    "helmet",
    "leaper",
    "objects",
)
COUNTS = (88, 88, 40, 40, 40, 48, 12)
PALETTES = json.loads((ART / "palettes.json").read_text())
OBJECT_PALETTES = (6, 3, 2, 5, 6, 7, 7, 7, 7, 7, 7, 7)
ORIGIN = (32, 44)
FALLBACK = (
    1,
    2,
    3,
)  # Mouth, horn and iris when a crowded scanline omits the detail layer.


def make_strips(pixels):
    if not pixels:
        return []
    left = min(x for x, y in pixels)
    right = max(x for x, y in pixels)
    best = None
    for shift in range(8):
        parts = []
        for x in range(left - shift, right + 1, 8):
            column = {(px, py): c for (px, py), c in pixels.items() if x <= px < x + 8}
            while column:
                y = min(py for px, py in column)
                bitmap = bytearray(32)
                for (px, py), color in list(column.items()):
                    if py >= y + 16:
                        continue
                    mask = 0x80 >> (px - x)
                    if color & 1:
                        bitmap[(py - y) * 2] |= mask
                    if color & 2:
                        bitmap[(py - y) * 2 + 1] |= mask
                    del column[px, py]
                parts.append((x - ORIGIN[0], y - ORIGIN[1], bytes(bitmap)))
        if best is None or len(parts) < len(best):
            best = parts
    return best


def indices(image, palette):
    colors = {tuple(c): n + 1 for n, c in enumerate(PALETTES[palette])}
    warm = {tuple(c): n + 1 for n, c in enumerate(PALETTES[7])}
    base, detail = {}, {}
    for y in range(64):
        for x in range(64):
            red, green, blue, alpha = image.getpixel((x, y))
            if not alpha:
                continue
            if alpha != 255:
                raise ValueError("Use either opaque or transparent pixels")
            c = (red, green, blue)
            if c in colors:
                base[x, y] = colors[c]
            elif c in warm:
                detail[x, y] = warm[c]
                base[x, y] = FALLBACK[warm[c] - 1]
            else:
                raise ValueError(
                    f"Unexpected color {c} at {x},{y} in palette {palette}"
                )
    return make_strips(base), make_strips(detail)


def write_family(family, name, count):
    image = Image.open(ART / (name + ".png")).convert("RGBA")
    assert image.size == (512, 64 * ((count + 7) // 8))
    tiles = {}
    descriptors = []
    frames = []
    maximum = 0
    for n in range(count):
        x = n % 8 * 64
        y = n // 8 * 64
        palette = family if family < 6 else OBJECT_PALETTES[n]
        base, extra = indices(image.crop((x, y, x + 64, y + 64)), palette)
        if family < 2:
            # The local player must fit in the hardware's first ten objects
            # on each scanline, including the face and tongue overlays.
            starts = [dy for _, dy, _ in base + extra]
            if any(sum(y <= line < y + 16 for y in starts) > 10 for line in starts):
                raise ValueError(f"{name} pose {n} exceeds the scanline object limit")
        maximum = max(maximum, len(base) + len(extra))
        frames.append((len(descriptors), len(base), len(extra)))
        for pieces, pal in ((base, palette), (extra, 7)):
            for dx, dy, tile in pieces:
                index = tiles.setdefault(tile, len(tiles))
                descriptors.append((dx, dy, pal, index))
    budget = 12 if family < 2 else 7 if family < 6 else 2
    if maximum > budget:
        raise ValueError(f"{name} requires {maximum} strips; budget is {budget}")
    prefix = "art_" + name
    tile_rows = ["    " + ",".join(map(str, t)) + "," for t in tiles]
    parts = [
        f"    {{{dx}, {dy}, {pal}, tiles + {32 * t}}},"
        for dx, dy, pal, t in descriptors
    ]
    defs = [f"    {{parts + {i}, {base}, {extra}}}," for i, base, extra in frames]
    text = (
        '#pragma bank 255\n#include "meal_sprite_art.h"\n'
        f"BANKREF({prefix})\nstatic const uint8_t tiles[] = {{\n"
        + "\n".join(tile_rows)
        + "\n};\nstatic const ArtPart parts[] = {\n"
        + "\n".join(parts)
        + f"\n}};\nconst ArtFrame {prefix}[] = {{\n"
        + "\n".join(defs)
        + "\n};\n"
    )
    (ENGINE / "src" / (prefix + ".c")).write_text(text)
    print(f"{name}: {count} frames, {len(tiles)} unique strips, peak {maximum} objects")
    return f"BANKREF_EXTERN({prefix})\nextern const ArtFrame {prefix}[];"


def main():
    declarations = [write_family(i, name, COUNTS[i]) for i, name in enumerate(FAMILIES)]
    (ENGINE / "include/meal_sprite_art.h").write_text(
        "#ifndef MEAL_SPRITE_ART_H\n#define MEAL_SPRITE_ART_H\n#include <gbdk/platform.h>\n"
        "typedef struct { int8_t x,y; uint8_t palette; const uint8_t *pixels; } ArtPart;\n"
        "typedef struct { const ArtPart *parts; uint8_t base, detail; } ArtFrame;\n"
        + "\n".join(declarations)
        + "\n#endif\n"
    )
    packed = [
        (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)
        for pal in PALETTES
        for r, g, b in [[0, 0, 0]] + pal
    ]
    text = (
        "const uint16_t object_colors[] = {\n    "
        + ", ".join(map(str, packed))
        + "\n};\n"
    )
    (ENGINE / "include/meal_object_colors.h").write_text(text)


if __name__ == "__main__":
    main()
