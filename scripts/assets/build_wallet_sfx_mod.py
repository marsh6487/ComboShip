#!/usr/bin/env python3
"""Package the user's five wallet recordings as a separate optional O2R.

Inputs are supplied by the user, not shipped in the source repository.
Keep the existing pickup SFX mod installed alongside this archive.
"""

import argparse
from io import BytesIO
from pathlib import Path
import subprocess
import wave
import zipfile

RATE = 32000
# These are the original recording filenames and the end of their audible tails.
# Remove long trailing silence so the count cue can repeat without a dead gap.
# Maintain original gain relationships; do not peak-normalize each recording.
CLIPS = (
    ("count_up", "Audio[198] - SE_S_RUPEE_COUNT_UP.wav", 0.48),
    ("count_up_end", "Audio[199] - SE_S_RUPEE_COUNT_UP_END.wav", 0.60),
    ("count_down", "Audio[200] - SE_S_RUPEE_COUNT_DOWN.wav", 0.41),
    ("count_down_end", "Audio[201] - SE_S_RUPEE_COUNT_DOWN_END.wav", 0.57),
    ("max", "Audio[202] - SE_S_RUPEE_MAX.wav", 0.64),
)


def convert(path, end):
    with wave.open(str(path), "rb") as source:
        end = min(end, source.getnframes() / source.getframerate())
        if end < 0.03:
            raise ValueError(f"{path.name}: recording is too short")
    raw = subprocess.check_output([
        "ffmpeg", "-nostdin", "-v", "error", "-i", str(path), "-vn",
        "-af", f"atrim=end={end:.5f},afade=t=out:st={end - 0.015:.5f}:d=0.015",
        "-ac", "1", "-ar", str(RATE), "-f", "s16le", "pipe:1",
    ])
    if not raw or not any(raw):
        raise ValueError(f"{path.name}: empty/silent PCM")
    stream = BytesIO()
    with wave.open(stream, "wb") as wav:
        wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        wav.writeframes(raw)
    return stream.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_dir", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.output.suffix.lower() != ".o2r":
        parser.error("output must be an .o2r file")
    # Validate and convert all inputs before writing any archive.
    payloads = [(cue, convert(args.input_dir / filename, end)) for cue, filename, end in CLIPS]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(args.output, "w") as archive:
        for cue, payload in payloads:
            entry = zipfile.ZipInfo(f"audio/comboship/wallet/{cue}.wav")
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            entry.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(entry, payload)


if __name__ == "__main__":
    main()
