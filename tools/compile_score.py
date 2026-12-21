"""Transcribe the two full Flash loops for the three GBC pitched channels.

Requires FFmpeg, NumPy, SciPy, ONNX Runtime and Spotify Basic Pitch's
icassp_2022/nmp.onnx model from github.com/spotify/basic-pitch.
Only the resulting note events are needed to build the cartridge.
"""
import argparse
import subprocess
from pathlib import Path

import numpy as np
import onnxruntime as ort
from scipy.ndimage import median_filter
from scipy.signal import butter, sosfilt

from compile_audio import ENGINE, TRACKS

SCORE_HZ = 4194304 / 70224 / 2
RATE = 22050
WINDOW = 43844
HOP = WINDOW - 30 * 256


def transcribe(model, source, count, seek, xing):
    filters = ([f"adelay={xing}S:all=1"] if xing else []) + [
        f"atrim=start_sample={seek}:end_sample={seek + count}"
    ]
    data = subprocess.check_output(["ffmpeg", "-v", "error", "-flags2", "+skip_manual",
                                    "-i", str(source), "-af", ",".join(filters), "-ac", "1",
                                    "-ar", str(RATE), "-f", "f32le", "-"])
    samples = np.frombuffer(data, "<f4")
    audio = np.pad(samples, (15 * 256, WINDOW))
    windows = []
    for offset in range(0, len(samples), HOP):
        window = audio[offset:offset + WINDOW].reshape(1, -1, 1)
        notes, = model.run(["StatefulPartitionedCall:1"], {"serving_default_input_2:0": window})
        windows.append(notes[0, 15:-15])
    salience = np.concatenate(windows)
    times = np.arange(round(len(samples) / RATE * SCORE_HZ)) / SCORE_HZ
    # Each inference window contributes 142 usable frames over one input hop.
    frames = np.minimum(np.rint(times * (142 * RATE / HOP)).astype(int), len(salience) - 1)
    strengths = median_filter(salience[frames], size=(3, 1))
    # The title opens with a slowly pulsing 55 Hz bass. Pitch alone would
    # turn those repeated swells into a continuous tone.
    bass = sosfilt(butter(3, 105, fs=RATE, output="sos"), samples)
    rms = np.array([np.sqrt(np.mean(bass[a:min(a + 1024, len(bass))] ** 2))
                    for a in (times * RATE).astype(int)])
    gains = np.clip(np.rint(rms / max(.01, np.percentile(rms, 96)) * 8), 1, 8).astype(int) - 1
    return strengths, median_filter(gains, size=3)


def voices(strengths):
    last = [0, 0, 0]
    result = []
    keys = np.arange(21, 109)
    for row in strengths:
        used = []
        # The wave channel carries the melody. Choose bass first, then fill
        # the inner part from notes left over after assigning both voices.
        for channel, lo, hi, threshold in [(1, 31, 62, .25), (0, 53, 96, .23), (2, 43, 87, .32)]:
            score = row.copy()
            score[(keys < lo) | (keys > hi)] = 0
            for note in used:
                score[keys == note] = 0
            if last[channel]:
                score[last[channel] - 21] *= 1.25
            idx = int(np.argmax(score))
            last[channel] = int(keys[idx]) if score[idx] >= threshold else 0
            if last[channel]:
                used.append(last[channel])
        result.append(last.copy())
    notes = np.array(result)
    # Isolated one-frame detections sound like clicks on a hardware voice.
    for channel in notes.T:
        edges = np.flatnonzero(np.diff(channel, prepend=-1, append=-1))
        for a, b in zip(edges, edges[1:]):
            if b == a + 1:
                channel[a] = channel[a-1] if a and b < len(channel) and channel[a-1] == channel[b] else 0
    return notes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sounds", type=Path)
    parser.add_argument("model", type=Path)
    args = parser.parse_args()
    model = ort.InferenceSession(str(args.model), providers=["CPUExecutionProvider"])
    for name, (tag, count, seek, xing) in zip(("title", "room"), TRACKS):
        source, = args.sounds.glob(f"{tag}*.mp3")
        strengths, gains = transcribe(model, source, count, seek, xing)
        notes = voices(strengths)
        events = []
        for pitches, gain in zip(notes.tolist(), gains):
            pitches.append(int(gain) if name == "title" else 7)
            if events and events[-1][0] < 255 and pitches == events[-1][1:]:
                events[-1][0] += 1
            else:
                events.append([1] + pitches)
        label = "score_" + name
        code = ["#pragma bank 255", '#include <gbdk/platform.h>', f"BANKREF({label})",
                f"const unsigned char {label}[] = {{"]
        code.extend("    " + ", ".join(map(str, event)) + "," for event in events)
        code.extend(["    0, 0, 0, 0, 0", "};", ""])
        (ENGINE / "src" / (label + ".c")).write_text("\n".join(code))
        print(name, len(notes), "score ticks,", len(events), "events",
              "voiced fractions", np.round((notes > 0).mean(axis=0), 2))


if __name__ == "__main__":
    main()
