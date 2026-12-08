"""Run the production editor controls with a scripted checkbox and bulk button."""

import re


def banjo_editor_fixture(editor, bulk_label):
    def block(statement):
        match = re.search(r"^( +)" + re.escape(statement) + r" \{\n.*?^\1\}", editor, re.M | re.S)
        if not match:
            raise RuntimeError(f"Missing Banjo save editor control: {statement}")
        return match[0]

    checkbox = block('if (ImGui::Checkbox("Banjo Mask", &banjoMask))')
    owned = re.search(r"^ +bool banjoMask = [^;]+;", editor, re.M)
    if not owned:
        raise RuntimeError("Missing Banjo save editor ownership read")
    bulk = block(f'if (ImGui::Button("{bulk_label}"))')

    return r'''
#define BANJO_SAVE_EDITOR_FIXTURE
#include <cassert>
namespace BanjoEditorFixture {
static int input = -1;
static bool shownOwned;
static bool grantAll;
}
namespace ImGui {
static bool Checkbox(const char*, bool* owned) {
    BanjoEditorFixture::shownOwned = *owned;
    if (BanjoEditorFixture::input < 0)
        return false;
    *owned = BanjoEditorFixture::input != 0;
    return true;
}
static bool Button(const char*) { return BanjoEditorFixture::grantAll; }
}
static void DrawBanjoCheckbox() {
''' + owned[0] + '\n' + checkbox + r'''
}
static void DrawBanjoBulkGrant() {
''' + bulk + r'''
}
template <typename Owned, typename Reload>
static void CheckBanjoSaveEditor(Owned owned, Reload reload) {
    using namespace BanjoEditorFixture;
    DrawBanjoCheckbox();
    assert(!shownOwned && !owned());
    input = 1;
    DrawBanjoCheckbox();
    assert(owned());
    reload(true);
    input = -1;
    DrawBanjoCheckbox();
    assert(shownOwned && owned());
    input = 0;
    DrawBanjoCheckbox();
    assert(!owned());
    reload(false);
    input = -1;
    DrawBanjoCheckbox();
    assert(!shownOwned && !owned());
    DrawBanjoBulkGrant();
    assert(!owned());
    grantAll = true;
    DrawBanjoBulkGrant();
    assert(owned());
    puts("PASS Banjo Mask editor checkbox, stored ownership round-trip and bulk grant");
}
'''
