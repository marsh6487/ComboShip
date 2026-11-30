"""Run the production Shuffles renderer against a recording ImGui fixture."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
menu = (ROOT / "combo/gui/ComboMenu.cpp").read_text()
layout = menu[menu.index("enum class ShuffleGroup"):menu.index("// Render one game's tracker sidebar")]
fixture = r"""
#include <algorithm>
#include <array>
#include <cassert>
#include <string_view>
#include <vector>

using Labels = std::vector<std::string_view>;
static std::array<Labels, 3> columns;
static int column = -1, sameLines = 0;
struct ImVec2 { float x, y; };
constexpr int ImGuiWindowFlags_NoTitleBar = 1;
namespace ImGui {
ImVec2 GetContentRegionAvail() { return {900, 600}; }
struct Style { ImVec2 ItemSpacing; };
Style GetStyle() { return {{9, 6}}; }
void PushID(int value) { column = value; }
void PopID() { column = -1; }
void BeginChild(const char*, ImVec2 size, int, int) { assert(size.x == 294 && size.y == 600); }
void EndChild() {}
void SeparatorText(const char* label) { columns.at(column).push_back(label); }
void SameLine() { ++sameLines; }
}
constexpr int CW_SEPARATOR_TEXT = 1;
struct CwWidget { const char* name; const char* cvar; int column; int kind = 0; };
struct CwSidebar { const CwWidget* widgets; int widgetCount; };
namespace ComboRando {
struct GameMenu {};
void RenderWidget(const CwWidget& widget, const GameMenu&, int width) {
    assert(width == 30);
    columns.at(column).push_back(widget.name);
}
}
""" + layout + r"""
int main() {
    constexpr CwWidget widgets[] = {
        {"Shuffle Items", nullptr, 0, CW_SEPARATOR_TEXT},
        {"Songs", "gRandoSettings.ShuffleSongs", 0},
        {"Sword", "gRandoSettings.ShuffleKokiriSword", 0},
        {"Tokens", "gRandoSettings.ShuffleTokens", 0},
        {"Fishing Pole", "gRandoSettings.ShuffleFishingPole", 2},
        {"Fountain Fairies", "gRandoSettings.ShuffleFountainFairies", 0},
        {"Shuffle Shops & Merchants", nullptr, 1, CW_SEPARATOR_TEXT},
        {"Shopsanity", "gRandoSettings.Shopsanity", 1},
        {"Shop Prices", "gRandoSettings.ShopsanityPrices", 1},
        {"Souls", nullptr, 2, CW_SEPARATOR_TEXT},
        {"Boss Souls", "gRandoSettings.ShuffleBossSouls", 2},
        {"Additional Items", nullptr, 2, CW_SEPARATOR_TEXT},
        {"Include ZFG Wallet", "gRandoSettings.IncludeZfgWallet", 2},
        {"ZFG Wallet Mode", "gRandoSettings.ZfgWalletMode", 2},
        {"Swim", "gRandoSettings.ShuffleSwim", 2},
    };
    DrawOotShuffles({widgets, int(std::size(widgets))}, {});
    assert(sameLines == 2);
    assert(columns[0] == Labels({"Songs & Time", "Songs", "Gear & Quest Items", "Sword", "World Checks", "Tokens",
                                "Fishing", "Fishing Pole", "Fairy Checks", "Fountain Fairies"}));
    assert(columns[1] == Labels({"Shops & Merchants", "Shopsanity", "Shop Prices"}));
    assert(columns[2] == Labels({"Souls", "Boss Souls", "Wallets & Upgrades", "Include ZFG Wallet", "ZFG Wallet Mode",
                                "Abilities", "Swim"}));
}
"""

with tempfile.TemporaryDirectory(prefix="oot-shuffles-") as directory:
    build = Path(directory)
    source, binary = build / "layout.cpp", build / "layout"
    source.write_text(fixture)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("PASS Shuffles categories are always open, with Shops at the top of the middle column")
