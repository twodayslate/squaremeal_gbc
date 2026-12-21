"""Compile the twelve Square Meal SWF sounds from FFDec's raw MP3 exports."""
import argparse
import subprocess
from pathlib import Path

import numpy as np

ENGINE = Path(__file__).resolve().parents[1] / "plugins/squaremeal/engine"
RATE = 16384
PAGE = 16256
# DefineSound ID, sample count, MP3 seek offset, skipped Xing frame length.
TRACKS = (
    (1284, 5051520, 0, 1152), (1282, 2033280, 1669, 0),
    (1250, 34560, 0, 0), (1252, 25344, 0, 0), (1254, 34560, 0, 0),
    (1256, 41472, 0, 0), (1258, 38016, 0, 0), (1260, 44928, 0, 0),
    (1262, 29952, 0, 0), (1264, 28800, 0, 0), (1266, 14976, 0, 0),
    (1310, 15616, 1661, 0),
)


def music_pairs(audio):
    """Render two 16,384 Hz wave samples and one fractional pulse level."""
    target = np.clip(audio * 7.5 + 8, 0, 15)
    if len(target) % 2:
        target = np.append(target, 8)
    left, right = target[::2], target[1::2]
    # Center the fine channel in its range. A quiet note can then cross
    # zero without the coarse DAC repeatedly jumping a whole step.
    first = np.rint(left - 1).clip(0, 15).astype(np.uint8)
    second = np.rint(right - 1).clip(0, 15).astype(np.uint8)
    fine = np.clip(4 * ((left - first) + (right - second)), 0, 15)
    flat = (left == right) & (left == np.roll(right, 1))
    steady = flat & np.roll(flat, 1) & np.roll(flat, -1)
    first[steady] = second[steady] = np.rint(left[steady]).astype(np.uint8)
    fine[steady] = 0
    # The running wave channel latches each pair before its RAM is
    # rewritten. The measured delay to the pulse DAC is 15.36 pairs.
    delayed = 0.64 * np.roll(fine, 15) + 0.36 * np.roll(fine, 16)
    envelope = (np.rint(delayed).astype(np.uint8) << 4) | 8
    return ((first << 4) | second).tobytes(), envelope.tobytes()


def samples(path, count, seek, xing, *, packed, detail=False):
    filters = []
    if xing:
        filters.append(f"adelay={xing}S:all=1")
    filters.append(f"atrim=start_sample={seek}:end_sample={seek + count}")
    raw = subprocess.check_output([
        "ffmpeg", "-v", "error", "-flags2", "+skip_manual", "-i", str(path),
        "-af", ",".join(filters), "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-",
    ])
    audio = np.frombuffer(raw, dtype="<f4").astype(float)
    if packed:
        coarse, fine = music_pairs(audio)
        return fine if detail else coarse
    target = np.clip(audio * 7.5, -8, 7)
    signed = np.diff(np.rint(np.cumsum(target)), prepend=0).clip(-8, 7).astype(np.int8)
    return signed.tobytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sound_dir", type=Path)
    args = parser.parse_args()
    pages, starts = [], []
    for index, (tag, count, seek, xing) in enumerate(TRACKS + TRACKS[:2]):
        path, = args.sound_dir.glob(f"{tag}*.mp3")
        track = samples(path, count, seek, xing, packed=tag in (1282, 1284), detail=index >= len(TRACKS))
        starts.append(len(pages))
        for offset in range(0, len(track), PAGE):
            block = track[offset:offset + PAGE]
            name = f"pcm_{len(pages):02d}"
            pages.append((name, len(block)))
            rows = [".db " + ",".join(map(str, block[i:i + 48])) for i in range(0, len(block), 48)]
            header = [f".module {name}", ".area _CODE_255", f".globl ___bank_{name}",
                      f"___bank_{name} = 255", f"_{name}::"]
            (ENGINE / "src" / f"{name}.s").write_text("\n".join(header + rows) + "\n")
    declarations = [f"BANKREF_EXTERN({name})\nextern const int8_t {name}[];" for name, _ in pages]
    descriptors = [f"    {{BANK({name}), {name}, {size}}}," for name, size in pages]
    indices = ", ".join(map(str, starts + [len(pages)]))
    (ENGINE / "include/pcm_index.h").write_text("\n".join(
        declarations + ["static const PcmPage pages[] = {"] + descriptors +
        ["};", "static const uint8_t first_page[] = {" + indices + "};", ""]
    ))
    print(len(pages), "ROM pages,", sum(size for _, size in pages), "audio bytes")


if __name__ == "__main__":
    main()
