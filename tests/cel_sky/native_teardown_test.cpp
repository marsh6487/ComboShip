// Execute Play_Destroy with real environmental state resets and Wolf/SSBB cleanup at the arena boundary.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "combo/audio/DinsFireSfx.h"
// These production C headers use {0} for aggregate reset. Suppress the C++
// missing-field warning locally, while keeping strict warnings in the fixture.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "soh/mods/surface_wetness_state.h"
#include "combo/render/FieldWetContactHost.h"
#if __has_include("combo/render/FieldFogHost.h")
#include "combo/render/FieldFogHost.h"
#define TEST_FIELD_FOG_HOST 1
#endif
#pragma GCC diagnostic pop
#define COMBO_BUILD
struct GameState {};
struct Actor {
    struct { void (*shadowDraw)(); } shape;
};
struct Player { Actor actor; };
struct PlayState : GameState { Player* player; };
#define GET_PLAYER(p) ((p)->player)
static PlayState* gPlayState;
static bool actorsLive = true;
static std::vector<std::string> events;
static int wolfFrees;
static OotSurfaceWetnessState sSurfaceWetness;
static FieldWetContactState sWetContact;
#ifdef TEST_FIELD_FOG_HOST
static FieldFogHostState sFieldFog;
#endif
static void ActorShadow_DrawFeet() {}
static void WolfLinkForm_DrawShadow() {}
static void StopChainSfx() {}
static void WolfAudio_Stop() {}
struct SSBBSkinMesh { void* vtxBuf[2]; };
struct WolfDefinition { SSBBSkinMesh* skinMesh; };
static struct {
    struct {
        WolfDefinition* def;
        void* jointTable;
    } character;
    int initialized, procOwnsPlayer, atActive;
} sWolf;
static void ZELDA_ARENA_FREE_DEBUG(void* pointer) {
    assert(actorsLive && "Wolf buffer free reached a retired scene arena");
    ++wolfFrees;
    std::free(pointer);
}
/* NATIVE_WOLF_CLEANUP */

void DinsFireSfx_UpdateContext(PlayState* play){if(play||!actorsLive)std::abort();events.push_back("audio");}
void ComboEmotes_Reset(){}void Combo_SOH_CancelCrossDungeonTransition(){}
void MmForm_OnPlayDestroy(PlayState*,Player*){events.push_back("forms");}
void GameInteractor_ExecuteOnPlayDestroy(){events.push_back("hooks");}
void TimeCtl_Reset(PlayState*){if(!actorsLive)std::abort();events.push_back("time");}
void Sm64Surfaces_RefreshActorColliders(PlayState* p){if(p||!actorsLive)std::abort();events.push_back("surfaces");}
void DestroyPrelude(GameState* thisx){/* NATIVE_TEARDOWN_PHASE */actorsLive=false;}
int main() {
    for (auto shadow : { WolfLinkForm_DrawShadow, ActorShadow_DrawFeet }) {
        // After detransforming, the human shadow is restored but Wolf's scene buffers still exist.
        Player player{};
        PlayState play{ {}, &player };
        player.actor.shape.shadowDraw = shadow;
        gPlayState = &play;
        actorsLive = true;
        wolfFrees = 0;
        events.clear();
        SSBBSkinMesh skin{ { std::malloc(64), std::malloc(64) } };
        WolfDefinition wolfDefinition{ &skin };
        sWolf.character = { &wolfDefinition, std::malloc(16) };
        sWolf.initialized = 1;
        // Use the same updates as the live game so a missing reset cannot pass
        // by merely observing zero-initialized static fixture state.
        OotSurfaceWetness_Update(&sSurfaceWetness, 10, true, false, 255);
        assert(sSurfaceWetness.initialized && sSurfaceWetness.lastFrame == 10 &&
               sSurfaceWetness.tick && sSurfaceWetness.film && sSurfaceWetness.rain);
#ifdef TEST_FIELD_FOG_HOST
        FieldFogHost_Update(&sFieldFog, &play, 5, 1, 9, 3, false, false, true);
        FieldFogHost_Update(&sFieldFog, &play, 5, 1, 10, 3, false, true, false);
        assert(sFieldFog.owner == &play && sFieldFog.valid && sFieldFog.melee &&
               sFieldFog.pulseStrength == 255 && sFieldFog.ticks60 && sFieldFog.pulseTick);
#endif

        FieldWetContact_Scope(&sWetContact, &play, 5, 1);
        // Plant a real puddle impact, not merely a zero-initialized test state.
        constexpr float impactHeight = -45.f;
        bool recorded = false;
        for (int x = -400; x <= 400 && !recorded; x += 10) {
            for (int z = -400; z <= 400 && !recorded; z += 10) {
                recorded = FieldWetContact_Record(&sWetContact, 10, 12, x, z, impactHeight, 255, false);
            }
        }
        assert(recorded && sWetContact.owner == &play && sWetContact.frameValid && sWetContact.impact[0].active &&
               sWetContact.impact[0].y == impactHeight && sWetContact.next == 1);
        DestroyPrelude(&play);
        assert(events == (std::vector<std::string>{ "audio", "forms", "hooks", "time", "surfaces" }));
        assert(wolfFrees == 3 && "Wolf buffers and joints must be released before the scene arena retires");
        assert(!skin.vtxBuf[0] && !skin.vtxBuf[1] && !sWolf.character.jointTable && !sWolf.initialized);
        assert(player.actor.shape.shadowDraw == ActorShadow_DrawFeet);
        assert(!sSurfaceWetness.initialized && !sSurfaceWetness.lastFrame && !sSurfaceWetness.tick &&
               !sSurfaceWetness.film && !sSurfaceWetness.rain && OotSurfaceWetness_Packet(&sSurfaceWetness) == 0);
        assert(!sWetContact.owner && !sWetContact.scene && !sWetContact.room &&
               !sWetContact.frameValid && !sWetContact.lastFrame && !sWetContact.next);
        for (const auto& impact : sWetContact.impact) {
            assert(!impact.active && !impact.tick && !impact.x && !impact.z && !impact.y);
        }
#ifdef TEST_FIELD_FOG_HOST
        assert(!sFieldFog.owner && !sFieldFog.scene && !sFieldFog.room && !sFieldFog.lastFrame &&
               !sFieldFog.ticks60 && !sFieldFog.pulseTick && !sFieldFog.pulseStrength &&
               !sFieldFog.valid && !sFieldFog.melee && !sFieldFog.charging);
#endif
    }
    std::puts("PASS native teardown resets environmental state and releases Wolf buffers while the old scene arena is live");
}
