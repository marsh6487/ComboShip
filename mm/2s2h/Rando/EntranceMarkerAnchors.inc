#include "2s2h/FleetShipCombo/FleetSync.h"
#include "2s2h/resource/type/scenecommand/SetAlternateHeaders.h"
#include "2s2h/resource/type/scenecommand/SetExitList.h"
#include "Rando/Logic/Logic.h"
#include "hud/WorldCardRange.h"
#include "rando/CrossEntranceBoss.h"
#include "rando/CrossEntranceMmGrottos.inc.h"
#include "rando/SoloEntranceMmOverworld.h"
#include <algorithm>
#include <array>
#include <span>
#include <vector>

#ifdef COMBO_BUILD
#include "2s2h/Enhancements/Gameplay/BlackMarket.h"
#include "entrances/BlackMarketEntrance.h"
#endif

extern "C" {
#include "overlays/actors/ovl_Door_Ana/z_door_ana.h"
#include "overlays/actors/ovl_Door_Warp1/z_door_warp1.h"
#include "overlays/actors/ovl_En_Door/z_en_door.h"
#include "overlays/actors/ovl_En_Holl/z_en_holl.h"
#include "overlays/actors/ovl_Obj_Lightswitch/z_obj_lightswitch.h"
#include "overlays/actors/ovl_Obj_Wturn/z_obj_wturn.h"
}

namespace EntranceMarkerHost {
static bool IsShop(ComboCrossMmCatalogue::InteriorKind kind) {
    using ComboCrossMmCatalogue::InteriorKind;
    return kind == InteriorKind::ShopDoor || kind == InteriorKind::ShopPassage;
}

static bool IsShopDoorway(int32_t source) {
    const auto& interiors = ComboCrossMmCatalogue::Interiors();
    return std::any_of(interiors.begin(), interiors.end(), [source](const auto& interior) {
        return interior.entrance == source && IsShop(interior.kind);
    });
}

static int32_t ArrivalShopDoorway(const PlayState* play, const Player* player) {
    if (!MmSceneEntry::CanShowShopArrival(play, player)) {
        return -1;
    }
    const int32_t arrival = ComboSoloMmOverworld::Canonicalize(gSaveContext.save.entrance);
    const auto& interiors = ComboCrossMmCatalogue::Interiors();
    const auto shop = std::find_if(interiors.begin(), interiors.end(), [arrival](const auto& interior) {
        return interior.exit == arrival && IsShop(interior.kind);
    });
    return shop != interiors.end() ? shop->entrance : -1;
}

namespace {
constexpr float kMarkerHeight = 42.0f;
constexpr size_t kFloorExitCount = 31; // SurfaceType_GetSceneExitIndex is a one-based, five-bit field.

std::span<const u16> FindExitTable(const SOH::Scene* scene, const u16* active, int layer, int depth = 0) {
    if (!scene || !active || depth >= 8)
        return {};

    for (const auto& command : scene->commands) {
        if (!command || command->cmdId == SOH::SceneCommandID::EndMarker)
            break;
        if (command->cmdId == SOH::SceneCommandID::SetExitList) {
            const auto& exits = static_cast<const SOH::SetExitList&>(*command).exits;
            if (exits.data() == active)
                return exits;
        }
        if (command->cmdId == SOH::SceneCommandID::SetAlternateHeaders && layer > 0) {
            const auto& headers = static_cast<const SOH::SetAlternateHeaders&>(*command).headers;
            const size_t index = layer - 1;
            if (index < headers.size() && headers[index])
                return FindExitTable(headers[index].get(), active, layer, depth + 1);
        }
    }
    return {};
}

std::span<const u16> ActiveExitTable(const PlayState* play) {
    // Scene and room headers can both supply the active exit table. Find the
    // resource that owns its live pointer so actor parameters cannot index past it.
    const void* headers[] = { play->roomCtx.curRoom.segment, play->roomCtx.prevRoom.segment, play->sceneSegment };
    for (const void* header : headers) {
        const auto exits =
            FindExitTable(static_cast<const SOH::Scene*>(header), play->setupExitList, gSaveContext.sceneLayer);
        if (!exits.empty())
            return exits;
    }
    return {};
}

int32_t ExitSource(const PlayState* play, std::span<const u16> exits, size_t exitIndex) {
    if (exitIndex >= exits.size())
        return -1;

    const u16 native = exits[exitIndex];
    if (play->sceneId == SCENE_KAKUSIANA) {
        using namespace ComboCrossMmCatalogue;
        const auto& respawn = gSaveContext.respawn[RESPAWN_MODE_UNK_3];
        const auto* grotto = FindGrottoByEntry(LogicalGrottoForRoom(play->roomCtx.curRoom.num, respawn.data));
        // The transition sets respawnFlag only once Link touches the exit. Use
        // the actual exit kind here to derive the same logical return ahead of time.
        if (grotto && (grotto->holeReturn
                           ? native == 0xFFFF
                           : native == grotto->nativeReturn || native == GrottoSeasonEntrance(grotto->nativeReturn))) {
            return grotto->Exit();
        }
    }
    if (native == 0xFE00 && play->curSpawn == 0)
        return 0x1000; // The one return-group entry cited by Player_HandleExitsAndVoids.
    return native < 0xFE00 ? native : -1;
}

bool AllowsFloorExit(const PlayState* play, u32 index) {
    // The player exit handler excludes map data used as unrelated flags in these scenes.
    return index != 0 && ((play->sceneId != SCENE_GORONRACE && play->sceneId != SCENE_DEKU_KING) || index < 3) &&
           ((play->sceneId != SCENE_20SICHITAI && play->sceneId != SCENE_20SICHITAI2) || index < 0x15) &&
           (play->sceneId != SCENE_11GORONNOSATO || index < 6);
}

float DistanceSq(const Vec3f& a, const Vec3f& b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return x * x + y * y + z * z;
}

void OffsetShopDoorwayAnchor(const Actor& door, const Vec3f& playerPosition, Vec3f& marker) {
    const float nx = Math_SinS(door.shape.rot.y), nz = Math_CosS(door.shape.rot.y);
    const float side = (playerPosition.x - marker.x) * nx + (playerPosition.z - marker.z) * nz >= 0.f ? 8.f : -8.f;
    marker.x += side * nx;
    marker.z += side * nz;
}

int32_t DoorSource(PlayState* play, Player* player, Actor* actor, std::span<const u16> exits) {
#ifdef COMBO_BUILD
    if (actor->id == ACTOR_EN_DOOR &&
        (play->sceneId == COMBO_BLACK_MARKET_SCENE || ComboBlackMarket_IsAuthoredDoor(play, actor)))
        return -1; // The fixed market door bypasses the normal floor-exit path.
#endif
    Vec3f local{};
    Actor_WorldToActorCoords(actor, &local, &player->actor.world.pos);
    const bool positiveSide = local.z >= 0.0f;
    const bool knob = actor->id == ACTOR_EN_DOOR;
    if (play->colCtx.lookupTbl && play->colCtx.subdivLength.y > 0.0f) {
        // Knob doors probe the floor 22 units beyond the door when opened.
        // Sliding doors walk through the floor-exit strip instead.
        const float offset = (positiveSide ? -1.0f : 1.0f) * (knob ? 22.0f : 50.0f);
        const Vec3f& p = actor->world.pos;
        Vec3f probe{ p.x + Math_SinS(actor->shape.rot.y) * offset, p.y + 10.0f,
                     p.z + Math_CosS(actor->shape.rot.y) * offset };
        CollisionPoly* floor = nullptr;
        s32 bgId = BGCHECK_SCENE;
        BgCheck_EntityRaycastFloor5(&play->colCtx, &floor, &bgId, &player->actor, &probe);
        if (floor && bgId == BGCHECK_SCENE) {
            const u32 index = SurfaceType_GetSceneExitIndex(&play->colCtx, floor, bgId);
            if (AllowsFloorExit(play, index))
                return ExitSource(play, exits, index - 1);
        }
    }
    if (knob && ENDOOR_GET_TYPE(actor) == ENDOOR_TYPE_FRAMED) {
        // Player_Action_36 uses separate exit-list indices for each side.
        const s16 index = positiveSide ? actor->world.rot.z : actor->world.rot.x;
        if (index > 0)
            return ExitSource(play, exits, index - 1);
    }
    return -1;
}

int32_t GrottoSource(const PlayState* play, const Actor* actor, std::span<const u16> exits) {
    if (actor->params & FLEET_HOLE_PARAM)
        return -1;
    if (DOORANA_GET_TYPE(actor) == DOORANA_TYPE_VISIBLE_SCENE_EXIT)
        return ExitSource(play, exits, DOORANA_GET_EXIT_INDEX(actor));
    int index = DOORANA_GET_ENTRANCE(actor);
    if (index < 0)
        index = DOORANA_GET_EX_ENTRANCE(actor);
    // Door_Ana's table has a placeholder at zero and physical grotto spawns 0..13.
    if (index < 1 || index > 14)
        return -1;
    return ComboCrossMmCatalogue::CanonicalGrottoLoad(ENTRANCE(GROTTOS, index - 1), DOORANA_GET_ITEMFLAGS(actor));
}

int32_t WarpSource(const PlayState* play, const Actor* actor, std::span<const u16> exits) {
    const int type = DOORWARP1_GET_FF(actor);
    if (type == ENDOORWARP1_FF_1 || type == ENDOORWARP1_FF_6) {
        // Boss reward cutscenes queue the same destination as repeat warps,
        // with two native repeat branches depending on the cycle clear flags.
        switch (play->sceneId) {
            case SCENE_MITURIN_BS:
                return Combo_MM_CrossBossEnabled() || !RANDO_SAVE_CHECKS[RC_WOODFALL_TEMPLE_BOSS_WARP].cycleObtained ||
                               CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_WOODFALL_TEMPLE)
                           ? ENTRANCE(WOODFALL_TEMPLE, 1)
                           : ENTRANCE(WOODFALL, 0);
            case SCENE_HAKUGIN_BS:
                return ENTRANCE(MOUNTAIN_VILLAGE_SPRING, 7);
            case SCENE_SEA_BS:
                return Combo_MM_CrossBossEnabled() || !RANDO_SAVE_CHECKS[RC_GREAT_BAY_TEMPLE_BOSS_WARP].cycleObtained ||
                               CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_GREAT_BAY_TEMPLE)
                           ? ENTRANCE(ZORA_CAPE, 9)
                           : ENTRANCE(ZORA_CAPE, 8);
            case SCENE_INISIE_BS:
                return ENTRANCE(IKANA_CANYON, 15);
            case SCENE_INISIE_N:
                if (type == ENDOORWARP1_FF_6)
                    return -1;
                break;
        }
    } else if (type != ENDOORWARP1_FF_0) {
        return -1; // The platform actors spawn the usable warp as a separate actor.
    }
    const int index = DOORWARP1_GET_FF00_3(actor);
    return index < 0 ? -1 : ExitSource(play, exits, index);
}

int32_t TowerSwitchSource(const PlayState* play, const Actor* actor) {
    if ((play->sceneId != SCENE_F40 && play->sceneId != SCENE_F41) ||
        LIGHTSWITCH_GET_TYPE(actor) != LIGHTSWITCH_TYPE_FLIP || LIGHTSWITCH_GET_INVISIBLE(actor)) {
        return -1;
    }
    // Only the visible light switch paired with the inversion actor is a portal.
    for (const Actor* watcher = play->actorCtx.actorLists[ACTORCAT_ITEMACTION].first; watcher;
         watcher = watcher->next) {
        if (watcher->id == ACTOR_OBJ_WTURN && watcher->update &&
            OBJWTURN_GET_SWITCH_FLAG(watcher) == LIGHTSWITCH_GET_SWITCH_FLAG(actor)) {
            return play->sceneId == SCENE_F40 ? ENTRANCE(STONE_TOWER_INVERTED, 0) : ENTRANCE(STONE_TOWER, 1);
        }
    }
    return -1;
}

int32_t ActorSource(PlayState* play, Player* player, Actor* actor, std::span<const u16> exits) {
    switch (actor->id) {
        case ACTOR_EN_HOLL:
            return EN_HOLL_GET_TYPE(actor) == EN_HOLL_TYPE_SCENE_CHANGER
                       ? ExitSource(play, exits, EN_HOLL_GET_EXIT_LIST_INDEX(actor))
                       : -1;
        case ACTOR_EN_DOOR:
        case ACTOR_DOOR_SHUTTER:
        case ACTOR_BG_OPEN_SHUTTER:
            return DoorSource(play, player, actor, exits);
        case ACTOR_DOOR_ANA:
            return GrottoSource(play, actor, exits);
        case ACTOR_DOOR_WARP1:
            return WarpSource(play, actor, exits);
        case ACTOR_OBJ_LIGHTSWITCH:
            return TowerSwitchSource(play, actor);
        case ACTOR_DM_CHAR08:
            // The Great Bay Turtle departs by cutscene in Zora Cape and by
            // proximity at the temple. Neither passage uses an exit polygon.
            if (play->sceneId == SCENE_31MISAKI && CHECK_WEEKEVENTREG(WEEKEVENTREG_53_20))
                return ENTRANCE(GREAT_BAY_TEMPLE, 0);
            return play->sceneId == SCENE_SEA ? ENTRANCE(ZORA_CAPE, 7) : -1;
        default:
            return -1;
    }
}

struct FloorAnchor {
    u32 exitIndex;
    Vec3f position;
};

const std::vector<FloorAnchor>& FloorAnchors(PlayState* play) {
    static const PlayState* lastPlay = nullptr;
    static const CollisionHeader* lastHeader = nullptr;
    static const void* lastScene = nullptr;
    static s16 lastSceneId = -1;
    static std::vector<FloorAnchor> anchors;
    auto* header = play->colCtx.colHeader;
    if (lastPlay == play && lastHeader == header && lastScene == play->sceneSegment && lastSceneId == play->sceneId)
        return anchors;
    lastPlay = play;
    lastHeader = header;
    lastScene = play->sceneSegment;
    lastSceneId = play->sceneId;
    anchors.clear();
    if (!header || !header->polyList || !header->vtxList || !header->surfaceTypeList)
        return anchors;

    for (u32 i = 0; i < header->numPolygons; ++i) {
        auto& poly = header->polyList[i];
        if (poly.normal.y <= 0 || COLPOLY_VIA_FLAG_TEST(poly.flags_vIA, COLPOLY_IGNORE_ENTITY))
            continue;
        const u32 index = SurfaceType_GetSceneExitIndex(&play->colCtx, &poly, BGCHECK_SCENE);
        if (!AllowsFloorExit(play, index))
            continue;
        const u16 a = COLPOLY_VTX_INDEX(poly.vtxData[0]), b = COLPOLY_VTX_INDEX(poly.vtxData[1]),
                  c = COLPOLY_VTX_INDEX(poly.vtxData[2]);
        if (a >= header->numVertices || b >= header->numVertices || c >= header->numVertices)
            continue;
        const Vec3s& v0 = header->vtxList[a];
        const Vec3s& v1 = header->vtxList[b];
        const Vec3s& v2 = header->vtxList[c];
        anchors.push_back({ index - 1,
                            { (v0.x + v1.x + v2.x) / 3.0f, (v0.y + v1.y + v2.y) / 3.0f + kMarkerHeight,
                              (v0.z + v1.z + v2.z) / 3.0f } });
    }
    return anchors;
}
} // namespace

template <typename Emit> void VisitAnchors(PlayState* play, Player* player, Emit&& emit) {
    if (!play || !player || play->roomCtx.curRoom.num < 0)
        return;

    const auto exits = ActiveExitTable(play);
    const Vec3f& from = player->actor.world.pos;
    // The floor strip and the door can represent one transition. Prefer the
    // physical door when both are nearby and select one floor point per exit.
    std::vector<int32_t> actorSources;
    constexpr int categories[] = { ACTORCAT_DOOR, ACTORCAT_ITEMACTION, ACTORCAT_BG, ACTORCAT_SWITCH };
    for (const int category : categories) {
        if (category == ACTORCAT_BG && play->sceneId != SCENE_31MISAKI && play->sceneId != SCENE_SEA)
            continue;
        for (Actor* actor = play->actorCtx.actorLists[category].first; actor; actor = actor->next) {
            if (!actor->update || (actor->room >= 0 && actor->room != play->roomCtx.curRoom.num))
                continue;
            Vec3f marker = actor->world.pos;
            if (actor->id == ACTOR_DM_CHAR08)
                marker.y = std::max(marker.y, 0.0f); // The boarding trigger is above the waterline.
            marker.y += kMarkerHeight;
            if (!WorldHud::kShuffledCardRange.Contains(DistanceSq(from, marker)))
                continue;
            const int32_t source = ActorSource(play, player, actor, exits);
            if (source >= 0) {
                // Like OoT's shop markers, project from the approach side of
                // the doorway so the wall does not occlude its own card.
                if (actor->id == ACTOR_EN_DOOR && IsShopDoorway(source))
                    OffsetShopDoorwayAnchor(*actor, from, marker);
                actorSources.push_back(source);
                emit(source, marker);
            }
        }
    }
    if (exits.empty())
        return;

    std::array<const FloorAnchor*, kFloorExitCount> closest{};
    for (const auto& anchor : FloorAnchors(play)) {
        if (anchor.exitIndex >= exits.size())
            continue;
        auto& best = closest[anchor.exitIndex];
        const float distance = DistanceSq(from, anchor.position);
        if (WorldHud::kShuffledCardRange.Contains(distance) && (!best || distance < DistanceSq(from, best->position)))
            best = &anchor;
    }
    for (const auto* anchor : closest) {
        if (!anchor)
            continue;
        const int32_t source = ExitSource(play, exits, anchor->exitIndex);
        if (source >= 0 && std::find(actorSources.begin(), actorSources.end(), source) == actorSources.end())
            emit(source, anchor->position);
    }
}
} // namespace EntranceMarkerHost
