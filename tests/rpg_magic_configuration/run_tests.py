#!/usr/bin/env python3
"""Compile the real seed capacity policy and validate the pinned source wiring."""
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[2]
test = pathlib.Path(__file__).with_name("native_test.cpp")
with tempfile.TemporaryDirectory() as tmp:
    binary = pathlib.Path(tmp) / "magic_config"
    subprocess.run(["c++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", str(test), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)

rando = root / "soh/soh/Enhancements/randomizer"
settings = (rando / "settings.cpp").read_text()
enums = (rando / "randomizerEnums/RandomizerSettingKey.h").read_text()
pool = (rando / "3drando/item_pool.cpp").read_text()
logic = (rando / "logic.cpp").read_text()
item = (rando / "item.cpp").read_text()
dump = (root / "soh/soh/OTRGlobals.cpp").read_text()
assert "RANDO_ENUM_ITEM(RSK_MAGIC_STAT_MAX_CAPACITY)" in enums
assert "RANDO_ENUM_ITEM(RSK_MAGIC_STAT_INCLUDE_NATIVE)" in enums
assert 'output["Magic Total"] = RSK_MAGIC_STAT_UPGRADE_TOTAL' in settings
assert "mContext->GetOption(RSK_MAGIC_STAT_MAX_CAPACITY).Set(0)" in settings
assert "mContext->GetOption(RSK_MAGIC_STAT_INCLUDE_NATIVE).Set(RO_GENERIC_OFF)" in settings
assert "NumOpts(72, 240)" in settings
assert "AddItemToPool(RG_MAGIC_SINGLE, 1, 1, 1, 1)" in pool
assert "nativeTier = std::clamp<int>(nativeTier + (state ? 1 : -1), 0, 2)" in logic
assert "comboNativeMagicLevel == 0" in item
assert '{ "required", MagicStatRequired() }' in dump
assert '{ "total", MagicStatTotalCapacity() }' in dump
assert '{ "includeNative", static_cast<bool>(ctx->GetOption(RSK_MAGIC_STAT_INCLUDE_NATIVE)) }' in dump
print("Pinned seed source wiring checks passed.")
