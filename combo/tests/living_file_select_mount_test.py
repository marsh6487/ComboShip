#!/usr/bin/env python3
"""Exercise each real host's exact private seasonal preview mount selector."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
FUNCTION = 'extern "C" u8 PakLoader_MountSeasonalPreview('

def extract(text):
    start = text.index(FUNCTION)
    brace = text.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[start:end]

fixture = r'''
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>
#include "combo/actors/SeasonalOutfits.h"

using u8 = uint8_t;
constexpr int PAK_SOURCE_O2R = 1;
struct PakModel {
    int source;
    bool isEquipmentOnly;
    std::string pakPath;
    const char* o2rAdultSkelOtr;
    bool mounted = false;
};
static std::vector<PakModel> sModels;
static bool sInitialized = false;
static int scanCount = 0, mountCount = 0;
void PakLoader_Init() { sInitialized = true; ++scanCount; }
bool MountO2rArchive(PakModel& model) {
    if (!model.mounted) { model.mounted = true; ++mountCount; }
    return true;
}
#include "mount.inc"

int main() {
    const auto spring = SeasonalOutfits::Skeleton("din", true, 0);
    const auto summer = SeasonalOutfits::Skeleton("din", true, 1);
    const auto winter = SeasonalOutfits::Skeleton("din", true, 3);
    const auto child = SeasonalOutfits::Skeleton("din", false, 3);
    const auto other = SeasonalOutfits::Skeleton("other", true, 3);
    sModels = {
        { PAK_SOURCE_O2R, false, "spring.private.o2r", spring.c_str() },
        { PAK_SOURCE_O2R, false, "summer.private.o2r", summer.c_str() },
        { PAK_SOURCE_O2R, true, "equipment.private.o2r", winter.c_str() },
        { PAK_SOURCE_O2R, false, "public.o2r", winter.c_str() },
        { 2, false, "raw.private.o2r", winter.c_str() },
        { PAK_SOURCE_O2R, false, "other.private.o2r", other.c_str() },
        { PAK_SOURCE_O2R, false, "winter.private.o2r", winter.c_str() },
    };
    assert(!PakLoader_MountSeasonalPreview(nullptr));
    assert(!PakLoader_MountSeasonalPreview(child.c_str()));
    assert(!PakLoader_MountSeasonalPreview("objects/seasonal_outfits/din/adult/winter/gLinkAdultSkel"));
    assert(scanCount == 0 && mountCount == 0);
    assert(PakLoader_MountSeasonalPreview(winter.c_str()));
    assert(scanCount == 1 && mountCount == 1);
    for (int i = 0; i < 6; ++i) assert(!sModels[i].mounted);
    assert(sModels[6].mounted);
    assert(PakLoader_MountSeasonalPreview(winter.c_str()));
    assert(scanCount == 1 && mountCount == 1);
    assert(!PakLoader_MountSeasonalPreview(
        SeasonalOutfits::Skeleton("din", true, 2).c_str()));
    assert(mountCount == 1);
    assert(PakLoader_MountSeasonalPreview(summer.c_str()));
    assert(mountCount == 2 && sModels[1].mounted && !sModels[0].mounted);
}
'''

with tempfile.TemporaryDirectory(prefix="living-mount-") as tmp:
    temporary = Path(tmp)
    (temporary / 'fixture.cpp').write_text(fixture)
    for game in ('soh', 'mm'):
        source = ROOT / game / 'mods/pak_loader/pak_loader.cpp'
        (temporary / 'mount.inc').write_text(extract(source.read_text()))
        binary = temporary / game
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(ROOT), str(temporary / 'fixture.cpp'), '-o', str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
        print('PASS', game, 'exact seasonal preview mount')
