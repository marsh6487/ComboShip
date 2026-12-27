#!/usr/bin/env python3
"""Rebuild R13/R14 waterfall add-ons from the three original author archives."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--perimeter", type=Path, required=True)
    p.add_argument("--kokiri", type=Path, required=True)
    p.add_argument("--bridge", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    output = args.output.resolve()
    inputs = [args.perimeter.resolve(), args.kokiri.resolve(), args.bridge.resolve()]
    with tempfile.TemporaryDirectory(prefix="waterfall-assets-") as tmp:
        work = Path(tmp)
        for script in ("mesh.py", "froth.cpp", "extend.py", "verify.py"):
            shutil.copyfile(HERE / script, work / script)
        shutil.copyfile(inputs[0], work / "base.o2r")
        (work / "inputs").mkdir()
        shutil.copyfile(inputs[1], work / "inputs/zzzzzzzz_Kokiri_Waterfall_Graveyard_Shortcut_Irene_R5.unbound.o2r")
        shutil.copyfile(inputs[2], work / "inputs/zzzzzzzzz_Lake_Hylia_Great_Bay_Curtain_Fixed.unbound.o2r")
        (work / "addons").mkdir()
        subprocess.run(["c++", "-std=c++17", "-O2", "froth.cpp", "-o", "froth"], cwd=work, check=True)
        with (work / "froth.rgba").open("wb") as f:
            subprocess.run([str(work / "froth")], cwd=work, stdout=f, check=True)
        for script in ("mesh.py", "verify.py", "extend.py"):
            subprocess.run([sys.executable, script], cwd=work, check=True)
        output.mkdir(parents=True, exist_ok=True)
        for f in [*work.glob("*.unbound.o2r"), *(work / "addons").glob("*.unbound.o2r")]:
            # Write a fresh file and replace only the named generated output.
            # Input paths must remain outside the output directory.
            dest = output / f.name
            if dest.exists() or dest.resolve() in inputs:
                raise FileExistsError(f"Refusing to overwrite {dest}")
        for f in [*work.glob("*.unbound.o2r"), *(work / "addons").glob("*.unbound.o2r")]:
            shutil.copyfile(f, output / f.name)

if __name__ == "__main__":
    main()
