#!/usr/bin/env python3
"""Build ComboShip's optional pickup SFX O2R from supplied WAVs."""

import argparse
from array import array
from io import BytesIO
from pathlib import Path
import subprocess
import sys
import wave
import zipfile


RATE = 32000
PEAK = round(32767 * 10 ** (-10.5 / 20))
# Leave a short attack lead-in and the audible decay of each recording.
CUES = (
    ("heart", "ZSS_Heart.wav", 0.028, 0.80),
    ("rupee_green", "ZSS_Rupee.wav", 0.010, 0.78),
    ("rupee_blue", "ZSS_Rupee_Blue.wav", 0.028, 0.92),
    ("rupee_red", "ZSS_Rupee_Red.wav", 0.028, 1.15),
    ("magic_refill", "ZSS_StaminaFruit.wav", 0.010, 1.27),
)


def prepare_clip(path, start, end):
    with wave.open(str(path), "rb") as source:
        stereo = source.getnchannels() == 2
        end = min(end, source.getnframes() / source.getframerate())

    if end <= start:
        raise ValueError(f"{path.name} is shorter than its pickup window")
    fade_length = min(0.06, (end - start) * 0.25)
    trim = f"atrim=start={start}:end={end},asetpts=PTS-STARTPTS"
    fade = f"afade=t=in:d=0.004,afade=t=out:st={end - start - fade_length:.5f}:d={fade_length:.5f}"
    mono = "pan=mono|c0=0.5*c0+0.5*c1," if stereo else ""
    raw = subprocess.check_output(
        [
            "ffmpeg", "-nostdin", "-v", "error", "-i", str(path), "-vn",
            "-af", mono + trim + "," + fade, "-ac", "1", "-ar", str(RATE),
            "-f", "s16le", "pipe:1",
        ]
    )
    samples = array("h", raw)
    if sys.byteorder == "big":
        samples.byteswap()
    peak = max(map(abs, samples), default=0)
    if peak == 0:
        raise ValueError(f"{path.name} has no audible samples in its pickup window")
    adjusted = array("h", (round(sample * PEAK / peak) for sample in samples))
    if sys.byteorder == "big":
        adjusted.byteswap()

    output = BytesIO()
    with wave.open(output, "wb") as wav:
        wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        wav.writeframes(adjusted.tobytes())
    return output.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_dir", type=Path, help="directory with the supplied ZSS heart, rupee and stamina fruit WAVs")
    parser.add_argument("output", type=Path, help="destination .o2r")
    parser.add_argument("--silver", type=Path, help="silver rupee pickup WAV")
    parser.add_argument("--ammo", type=Path, help="consumable pickup WAV for arrows, sticks and nuts")
    args = parser.parse_args()
    if args.output.suffix.lower() != ".o2r":
        parser.error("output must be an .o2r file")
    try:
        payloads = [
            (cue, prepare_clip(args.input_dir / filename, start, end))
            for cue, filename, start, end in CUES
        ]
        for cue, path, end in (("rupee_silver", args.silver, 1.03), ("ammo", args.ammo, 0.75)):
            if path is not None:
                payloads.append((cue, prepare_clip(path, 0.0, end)))
    except (OSError, ValueError, wave.Error, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(args.output, "w") as archive:
        for cue, payload in payloads:
            entry = zipfile.ZipInfo(f"audio/comboship/pickups/{cue}.wav")
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            entry.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(entry, payload)


if __name__ == "__main__":
    main()
