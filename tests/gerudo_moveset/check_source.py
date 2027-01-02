"""Source contract regression checks. These do not execute the native game."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
def read(path):return (root/path).read_text()
forms=read("mm/mods/forms/custom_forms.cpp")
blade=read("mm/mods/forms/form_gerudo.cpp")
lookup=read("mm/src/code/z_player_lib.c")
player=read("mm/src/overlays/actors/ovl_player_actor/z_player.c")
oot=read("soh/mods/transformation_masks/custom_forms.cpp")
ootmask=read("soh/mods/transformation_masks/transformation_masks.c")
ootform=read("soh/mods/transformation_masks/gerudo_form.cpp")
assert 'CustomForms_GameplayForm(void)' in forms
assert 'CVarGetInteger("gForms.GerudoMoveset", 1)' in forms
assert 's32 form = CustomForms_ActiveForm();\n    return (form != CUSTOM_FORM_NONE) ? sForms[form].basePath' in forms
assert 's32 form = CustomForms_GameplayForm();\n    return (form != CUSTOM_FORM_NONE) ? &sForms[form].props' in forms
assert 'GerudoForm_ReleaseVirtualBlade(player, play);' in forms
assert 'GerudoForm_Enter();' in forms
assert 'sGerudoNeedsDraw = 1;' in blade
assert 'Player_GetHeldBButtonSword(player) != PLAYER_B_SWORD_NONE' in blade
assert 'Player_GetItemOnButton(play, player, EQUIP_SLOT_B)' in blade
assert 'Player_UseItem(play, player, blade)' in blade
assert 'Player_UseItem(play, player, ITEM_NONE)' in blade
assert 'BUTTON_ITEM_EQUIP(' not in blade
assert 'Inventory_GetBtnBItem(play)' in lookup
assert 'CustomForms_GerudoMovesetActive(player)' in lookup
assert 'return ITEM_SWORD_KOKIRI;' in lookup
assert 'CustomForms_GerudoMovesetActive(this)' in player
assert 'sGerudoSkin' in oot and 'CUSTOM_FORM_SKIN' in oot
assert 'CVarGetInteger("gMods.GerudoMoveset", 1)' in oot
assert 'CustomForms_TrySkinItem(play, player, item)' in ootmask
assert 'CustomForms_ActiveSkin()' in ootform
print("PASS source contract: Gerudo appearance/moveset routing, empty-B proxy, native held-item draw and release; no saved-inventory grant")

# The private combat clip may not be selected through ZeldaRun's free-run route.
for hostpath, guard in (("soh/soh/Enhancements/cosmetics/ZeldaRun.cpp", "GerudoMhr_ForcesFighter(player)"),
                        ("mm/2s2h/Enhancements/Graphics/ZeldaRun.cpp", "CustomForms_GerudoMovesetActive(player)")):
    source=read(hostpath).split("static bool ZeldaRun_Eligible", 1)[0]
    assert guard in source
    assert "POC14/CombatRun" not in source and "POC14/CombatSprint" not in source
for hostpath in ("mm/mods/forms/form_gerudo.cpp", "soh/mods/transformation_masks/gerudo_mhr_combat.inc.c"):
    source=read(hostpath)
    assert "POC14/CombatRun" in source and "POC14/CombatSprint" in source
    assert "armedData" in source and "GerudoPoc14_ComposeRun" in source
print("PASS separate native dual-sword carry and free-run routing")

pak=read("soh/mods/pak_loader/pak_loader.cpp")
assert 'forced && std::strcmp(forced, "gerudo") == 0' in pak
for signature in ('static inline s32 sGetActiveIndex(void) {',
                  'extern "C" u8 PakLoader_HasActiveModel(void) {',
                  'extern "C" Gfx* PakLoader_GetEquipDL(Player* player, s32 limbIndex) {',
                  'extern "C" void* PakLoader_GetEyeTexture(s32 eyeIndex) {',
                  'extern "C" void* PakLoader_GetMouthTexture(s32 mouthIndex) {'):
    start=pak.index(signature)
    assert "GerudoOwnsLocalBody()" in pak[start:pak.index("}",start)]
assert "GerudoPoc14Priority::Preserve" in read("libultraship/src/ship/resource/archive/ArchiveManager.cpp")
assert 'GerudoPoc14Constrained(spring)' in read("combo/actors/PlayerFlexSkinBridge.inc")
print("PASS connected Gerudo resource precedence and exclusive local body/face/hand selection")
