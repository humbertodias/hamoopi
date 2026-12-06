#!/usr/bin/env python3
"""Pack shared sound cues into the YM2610 sample ROM and Z80 command table."""

from pathlib import Path
import re
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
BLOCK = 256


def main(work):
    res = work / "res"
    sounds = {}
    for resource in ("stage", "select_mini"):
        for line in (res / f"{resource}.res").read_text().splitlines():
            fields = shlex.split(line)
            if fields and fields[0] == "WAV":
                sounds[fields[1]] = res / fields[2]
    assets = re.findall(r"SOUND_ASSET\(\w+,\s*(\w+)\)", (ROOT / "platforms/rom/sound_assets.inc").read_text())
    commands = ['.include "helpers.inc"', ".area CODE", "cmd_jmptable::",
                "    jp snd_command_unused", "    jp snd_command_01_prepare_for_rom_switch",
                "    jp snd_command_unused", "    jp snd_command_03_reset_driver"]
    commands.extend(f"    jp play_{name}" for name in assets)
    commands.append("    init_unused_cmd_jmptable")
    samples = bytearray()
    for index, name in enumerate(assets):
        wav = work / "cue.wav"
        encoded = work / "cue.adpcm"
        subprocess.run(["sox", "-G", sounds[name], "-c", "1", "-r", "18500", "-b", "16", wav], check=True)
        subprocess.run(["adpcmtool.py", "--adpcma", "-e", wav, "-o", encoded], check=True)
        data = encoded.read_bytes()
        if not data or len(data) % BLOCK:
            raise ValueError(f"{name}: invalid ADPCM-A sample size")
        start = len(samples) // BLOCK
        samples.extend(data)
        end = len(samples) // BLOCK - 1
        if end > 0xFFFF:
            raise ValueError("ADPCM-A samples exceed the YM2610 address range")
        channel = index % 6
        commands.extend((
            f"play_{name}:",
            f"    ld ix, #sample_{name}",
            "    jp snd_adpcm_a_play",
            f"sample_{name}:",
            f"    .db {start & 255}, {start >> 8}, {end & 255}, {end >> 8}, {channel}, 0xdf, {1 << channel}",
        ))
    (work / "sound.s").write_text("\n".join(commands) + "\n")
    capacity = 1 << (len(samples) - 1).bit_length()
    samples.extend(bytes(capacity - len(samples)))
    (work / "hamoopi-v1.v1").write_bytes(samples)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
