#!/usr/bin/env python3
"""Run the native OoT search over a small live tracker graph."""

import argparse
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts/diagnostics"))
from run_time_pedestal_tests import block_from


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true")
    options = parser.parse_args()
    fill = ROOT / "soh/soh/Enhancements/randomizer/3drando/fill"
    source = fill.with_suffix(".cpp").read_text()
    header = fill.with_suffix(".hpp").read_text()
    definitions = ""
    for prefix in ("struct AvailableCheckEntrance", "struct AvailableCheckRoute", "struct AvailableCheckForeignExit",
                   "struct GetAccessibleLocationsStruct"):
        definitions += block_from(header, header.index(prefix)) + ";\n"
    for prefix in ("struct TrackerAgeTimeAccess", "static constexpr TrackerAgeTimeAccess TrackerAgeTimes[]"):
        definitions += block_from(source, source.index(prefix)) + ";\n"
    for prefix in (
        "static void TrackRouteStep(", "static void TrackWaiting(", "static bool UpdateToDAccess(",
        "static RandomizerRegion TrackerExitDestination(", "void ProcessExits(",
        "void ResetLogic(", "void ApplyOrStoreItem(", "static bool TrackerKnowsStock(",
        "static void TrackAvailableCheckRoute(", "bool AddCheckToLogic(",
        "static void SeedRegionAgeTime(", "static std::vector<RandomizerCheck> RunReachabilitySearch(",
        "std::vector<RandomizerCheck> FindAvailableChecks(",
    ):
        signature = r"\s+".join(re.escape(part) for part in prefix.split())
        match = re.search(signature, source)
        if match is None:
            raise ValueError(f"Missing tracker function: {prefix}")
        definitions += block_from(source, match.start()) + "\n"
    logic = (fill.parent.parent / "logic.cpp").read_text()
    definitions += block_from(logic, logic.index("bool Logic::ScarecrowsSong(")) + "\n"
    entrances = (fill.parent.parent / "randomizer_entrance_tracker.cpp").read_text()
    definitions += "namespace EntranceTracker {\n" + block_from(
        entrances, entrances.index("bool IsEntranceDiscovered(")
    ) + "\n}\n"

    fixture = Path(__file__).with_name("native_test.cpp")
    with tempfile.TemporaryDirectory(prefix="oot-available-checks-") as directory:
        build = Path(directory)
        (build / "production.inc").write_text(definitions)
        flags = ["-std=c++20", "-g", "-I" + str(build)]
        if options.sanitize:
            flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-no-pie"]
        for port in ("original", "combo"):
            binary = build / port
            port_flags = ["-DCOMBO_BUILD"] if port == "combo" else []
            subprocess.run([os.environ.get("CXX", "c++"), *flags, *port_flags, str(fixture), "-o", str(binary)],
                           check=True)
            subprocess.run([str(binary)], env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0"), check=True)


if __name__ == "__main__":
    main()
