#include <assert.h>
#include <math.h>
#include <stdio.h>

#include <libultraship/bridge/consolevariablebridge.h>
#include <libultraship/log/luslog.h>

#include "global.h"
#include "z64malloc.h"
#include "mods/forms/custom_forms.h"
#include "mods/nei_save.h"
#include "expansions/ssbb/actors/ssbb_thunder_jolt.c"

static s32 SSBBSkin_ArenaHasSpace(const TwoHeadGfxArena* arena, size_t bytes) { return false; }
#include "expansions/ssbb/ssbb_spawn.c"

static PlayState sPlay;
static Player sPlayer;
static NeiSaveData sNei;
static RegEditor sRegisters;
static const char* sClipPath;
static SSBBCharacterDef* sRegistered;
static bool sPikachuMode = true;
static bool sTargeting;
static s32 sHits;
static s32 sProjectiles;

SaveContext gSaveContext;
RegEditor* gRegEditor = &sRegisters;
AnimationHeader pikachu_ssbb_Wait1_anim;
AnimationHeader pikachu_ssbb_Wait3_anim;
FlexSkeletonHeader pikachu_ssbb_skeleton;
SSBBSkinMesh pikachu_ssbb_skin_mesh;

NeiSaveData* Nei_Save(void) { return &sNei; }
s32 CVarGetInteger(const char* name, s32 defaultValue) {
    if (strcmp(name, "gBrokenItems.Enabled") == 0) return true;
    if (strcmp(name, "gPikachuMode") == 0) return sPikachuMode;
    return defaultValue;
}
u8 Message_GetState(MessageContext* context) { return TEXT_STATE_NONE; }
bool Player_InCsMode(PlayState* play) { return false; }
bool Player_InBlockingCsMode(PlayState* play, Player* player) { return false; }
bool Player_IsZTargeting(Player* player) { return sTargeting; }
s32 CustomForms_ActiveForm(void) { return CUSTOM_FORM_NONE; }
void lusprintf(const char* file, int32_t line, int32_t level, const char* format, ...) {}

const char* Nei_FindCrossoverAsset(const char* name) {
    assert(strcmp(name, "pikachu_anims.bin") == 0);
    return sClipPath;
}

s32 SSBBChar_Register(SSBBCharacterDef* definition) {
    sRegistered = definition;
    return 0;
}
void SSBBChar_Init(SSBBCharacterInstance* instance, s32 id, PlayState* play) {
    assert(id == 0);
    instance->def = sRegistered;
    instance->initialized = true;
}
void SSBBChar_Update(SSBBCharacterInstance* instance) {
    instance->curFrame = fmodf(instance->curFrame + instance->playSpeed * (R_UPDATE_RATE / 3.0f),
                               instance->animLength);
}
void SSBBSkin_Destroy(SSBBSkinMesh* skin) {}
void ZeldaArena_Free(void* memory) { assert(memory == NULL); }

s32 Collider_InitCylinder(PlayState* play, ColliderCylinder* cylinder) {
    memset(cylinder, 0, sizeof(*cylinder));
    return 1;
}
s32 Collider_SetCylinder(PlayState* play, ColliderCylinder* cylinder, Actor* actor, ColliderCylinderInit* init) {
    assert(actor == &sPlayer.actor);
    assert(init->elem.atDmgInfo.dmgFlags == DMG_SWORD);
    return 1;
}
s32 Collider_DestroyCylinder(PlayState* play, ColliderCylinder* cylinder) { return 1; }
void Collider_UpdateCylinder(Actor* actor, ColliderCylinder* cylinder) {
    cylinder->dim.pos = (Vec3s){ actor->world.pos.x, actor->world.pos.y, actor->world.pos.z };
}
s32 CollisionCheck_SetAT(PlayState* play, CollisionCheckContext* context, Collider* collider) {
    assert(collider == &sPikachuStrike.base);
    assert(sPikachuStrike.dim.pos.z == 17);
    sHits++;
    return 0;
}
f32 Math_SinS(s16 yaw) { return sinf(yaw * (M_PIf / 32768.0f)); }
f32 Math_CosS(s16 yaw) { return cosf(yaw * (M_PIf / 32768.0f)); }
Actor* Actor_Spawn(ActorContext* context, PlayState* play, s16 id, f32 x, f32 y, f32 z,
                   s16 pitch, s16 yaw, s16 roll, s32 params) {
    assert(id == ACTOR_SSBB_THUNDER_JOLT);
    assert(z == 25.0f && yaw == 0 && y == 18.0f);
    sProjectiles++;
    return NULL;
}

static void WriteAnimationFixture(bool legacy) {
    enum { ENTRY_SIZE = 20, HEADER_SIZE = 32, BONES = 47, FRAMES = 24 };
    static const PikachuAnimId clips[] = {
        PIKA_ANIM_WAIT1, PIKA_ANIM_WALKMIDDLE, PIKA_ANIM_RUN, PIKA_ANIM_JUMPF, PIKA_ANIM_FALL, PIKA_ANIM_SWIMF,
        PIKA_ANIM_WAIT2, PIKA_ANIM_WAIT3, PIKA_ANIM_ATTACK11, PIKA_ANIM_ATTACKAIRN, PIKA_ANIM_SPECIALN,
        PIKA_ANIM_SPECIALAIRN,
    };
    uint8_t table[PIKA_ANIM_MAX][ENTRY_SIZE] = { 0 };
    static SSBBBoneFrame transforms[FRAMES][BONES];
    const uint32_t header[] = { 1, PIKA_ANIM_MAX, HEADER_SIZE, 0, HEADER_SIZE + sizeof(table), 0 };
    const u16 frames = FRAMES;
    const u16 bones = BONES;
    const f32 rate = 60.0f;
    for (size_t i = 0; i < (legacy ? 6 : ARRAY_COUNT(clips)); ++i) {
        memcpy(&table[clips[i]][4], &frames, sizeof(frames));
        memcpy(&table[clips[i]][6], &bones, sizeof(bones));
        memcpy(&table[clips[i]][8], &rate, sizeof(rate));
    }
    FILE* file = fopen(sClipPath, "wb");
    assert(file != NULL);
    assert(fwrite("NEIPKANM", 8, 1, file) == 1);
    assert(fwrite(header, sizeof(header), 1, file) == 1);
    assert(fwrite(table, sizeof(table), 1, file) == 1);
    assert(fwrite(transforms, sizeof(transforms), 1, file) == 1);
    assert(fclose(file) == 0);
}

static Input Press(u16 buttons) {
    Input input = { 0 };
    input.cur.button = buttons;
    input.press.button = buttons;
    return input;
}

int main(int argc, char** argv) {
    assert(argc == 3);
    sClipPath = argv[1];
    const bool legacy = strcmp(argv[2], "legacy") == 0;
    WriteAnimationFixture(legacy);
    R_UPDATE_RATE = 3;
    sPlay.actorCtx.actorLists[ACTORCAT_PLAYER].first = &sPlayer.actor;
    sPlay.interfaceCtx.aButtonDoAction = DO_ACTION_NONE;
    sPlayer.transformation = PLAYER_FORM_HUMAN;
    sPlayer.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    sNei.pokeballOwned = true;

    PikachuForm_Update(&sPlay, &sPlayer, 0);
    assert(sPikachu.ssbbAnim == PikachuForm_GetAnimation(legacy ? PIKA_ANIM_WAIT1 : PIKA_ANIM_WAIT2));
    if (legacy) {
        Input native = Press(BTN_A | BTN_B);
        assert(PikachuForm_FilterInput(&sPlay, &sPlayer, &native) == 0);
        assert(native.press.button == (BTN_A | BTN_B));
        return 0;
    }
    sPikachu.curFrame = 23;
    PikachuForm_Update(&sPlay, &sPlayer, 0);
    assert(sPikachu.ssbbAnim == PikachuForm_GetAnimation(PIKA_ANIM_WAIT3));
    sTargeting = true;
    PikachuForm_Update(&sPlay, &sPlayer, 0);
    assert(sPikachu.ssbbAnim == PikachuForm_GetAnimation(PIKA_ANIM_WAIT1));

    sPlay.interfaceCtx.aButtonDoAction = DO_ACTION_SPEAK;
    Input talk = Press(BTN_A | BTN_Z);
    assert(PikachuForm_FilterInput(&sPlay, &sPlayer, &talk) == 0);
    assert(talk.press.button == (BTN_A | BTN_Z));
    sPlay.interfaceCtx.aButtonDoAction = DO_ACTION_NONE;
    sPlayer.stateFlags2 |= PLAYER_STATE2_CAN_ACCEPT_TALK_OFFER;
    assert(PikachuForm_FilterInput(&sPlay, &sPlayer, &talk) == 0);
    assert(talk.press.button == (BTN_A | BTN_Z));
    sPlayer.stateFlags2 &= ~PLAYER_STATE2_CAN_ACCEPT_TALK_OFFER;
    sPlay.interfaceCtx.aButtonDoAction = DO_ACTION_ATTACK;
    Input jab = Press(BTN_A | BTN_Z);
    u16 input = PikachuForm_FilterInput(&sPlay, &sPlayer, &jab);
    assert(input == BTN_A && jab.press.button == BTN_Z);
    PikachuForm_Update(&sPlay, &sPlayer, input);
    assert(sPikachu.ssbbAnim == PikachuForm_GetAnimation(PIKA_ANIM_ATTACK11));
    assert(sHits == 1);
    sPikachuStrike.base.atFlags |= AT_HIT;
    PikachuForm_Update(&sPlay, &sPlayer, 0);
    assert(sHits == 1);

    // Damage or a native interaction interrupts the current attack.
    sPlayer.stateFlags1 |= PLAYER_STATE1_TALKING;
    Input inDialogue = Press(BTN_B);
    assert(PikachuForm_FilterInput(&sPlay, &sPlayer, &inDialogue) == 0 && inDialogue.press.button == BTN_B);
    PikachuForm_Update(&sPlay, &sPlayer, 0);
    assert(sPikachuAttack == SSBB_ACT_MAX);
    sPlayer.stateFlags1 &= ~PLAYER_STATE1_TALKING;
    sPlayer.actor.bgCheckFlags = 0;
    Input special = Press(BTN_B);
    input = PikachuForm_FilterInput(&sPlay, &sPlayer, &special);
    assert(input == BTN_B && special.press.button == 0);
    PikachuForm_Update(&sPlay, &sPlayer, input);
    assert(sPikachu.ssbbAnim == PikachuForm_GetAnimation(PIKA_ANIM_SPECIALAIRN));
    for (int i = 0; i < 20; ++i) PikachuForm_Update(&sPlay, &sPlayer, 0);
    assert(sProjectiles == 1 && sPikachuAttack == SSBB_ACT_MAX);
    assert(sPikachu.ssbbAnim == PikachuForm_GetAnimation(PIKA_ANIM_FALL));

    sPikachuMode = false;
    Input off = Press(BTN_A | BTN_B);
    assert(PikachuForm_FilterInput(&sPlay, &sPlayer, &off) == 0 && off.press.button == (BTN_A | BTN_B));
    PikachuForm_Destroy(&sPlay);
    assert(!sPikachu.initialized && !sPikachuStrikeReady);
    return 0;
}
