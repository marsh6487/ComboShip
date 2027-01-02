#!/usr/bin/env python3
"""Keep the living menu and thumbnail capture opt-in in both hosts."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
oot = (ROOT / "soh/src/overlays/gamestates/ovl_file_choose/z_file_choose.c").read_text()
mm = (ROOT / "mm/2s2h/Enhancements/Saving/LivingFileSelect.cpp").read_text()
oot_gate = re.search(r"bool FileChoose_IsLivingMenu\([^\n]+\) \{[^}]+\}", oot).group(0)
# The native OoT function is C; make its parameter legal in the C++ fixture.
oot_gate = re.sub(r"\bthis\b", "file", oot_gate)
mm_gate = re.search(r'extern "C" s32 MM_LivingFileSelect_Enabled\(void\) \{[^}]+\}', mm).group(0)
key = re.search(r'constexpr char kEnabled\[\] = "[^"]+";', mm).group(0)
fixture = r'''
#include <cassert>
#include <cstring>
using s32 = int;
#define CVAR_ENHANCEMENT(name) "gEnhancements." name
enum { FS_MENU_MODE_CONFIG, FS_MENU_MODE_OTHER };
enum { CM_MAIN_MENU, CM_SETTINGS_MENU, CM_OTHER };
struct FileChooseContext { int menuMode; int configMode; };
static int saved = -1;
int CVarGetInteger(const char* name, int fallback) {
    assert(std::strcmp(name, "gEnhancements.FileSelect.LivingMenus") == 0);
    return saved < 0 ? fallback : saved;
}
''' + key + '\n' + oot_gate + '\n' + mm_gate + r'''
int main() {
    FileChooseContext file{FS_MENU_MODE_CONFIG, CM_MAIN_MENU};
    for (int setting = -1; setting <= 1; ++setting) {
        saved = setting;
        for (int mode = CM_MAIN_MENU; mode <= CM_OTHER; ++mode) {
            file.configMode = mode;
            assert(FileChoose_IsLivingMenu(&file) == (setting == 1 && mode != CM_OTHER));
        }
        assert(bool(MM_LivingFileSelect_Enabled()) == (setting == 1));
        file.menuMode = FS_MENU_MODE_OTHER;
        file.configMode = CM_MAIN_MENU;
        assert(!FileChoose_IsLivingMenu(&file));
        file.menuMode = FS_MENU_MODE_CONFIG;
    }
}
'''

with tempfile.TemporaryDirectory(prefix="living-opt-in-") as directory:
    source = Path(directory) / "test.cpp"
    source.write_text(fixture)
    binary = source.with_suffix("")
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", "-Werror",
                    str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)

for menu, thumbnail, argument in (
    ("soh/soh/SohGui/SohMenuEnhancements.cpp", "soh/soh/Enhancements/cosmetics/LivingFileSelectThumbnail.cpp",
     'CVAR_ENHANCEMENT("FileSelect.LivingMenus")'),
    ("mm/2s2h/BenGui/BenMenu.cpp", "mm/2s2h/Enhancements/Saving/LivingFileSelectThumbnail.cpp",
     '"gEnhancements.FileSelect.LivingMenus"'),
):
    widget = re.search(r'AddWidget\(path, "Living File Select", WIDGET_CVAR_CHECKBOX\).*?;\s*\n',
                       (ROOT / menu).read_text(), re.S).group(0)
    assert argument in widget and ".DefaultValue(false)" in widget, menu
    capture = (ROOT / thumbnail).read_text()
    assert f'!CVarGetInteger({argument}, 0)' in capture, thumbnail
print("PASS living file select opt-in defaults, native draw gates, and thumbnail gates")
