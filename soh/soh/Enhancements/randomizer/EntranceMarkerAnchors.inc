#include "functions.h"
#include "hud/WorldCardRange.h"
#include "overlays/actors/ovl_Door_Warp1/z_door_warp1.h"
#include "overlays/actors/ovl_En_Door/z_en_door.h"
#include "scene_exit.h"
#include "soh/Enhancements/randomizer/randomizer_entrance.h"
#include "soh/Enhancements/randomizer/randomizer_grotto.h"
#include "soh/FleetShipCombo/FleetSync.h"

#ifdef COMBO_BUILD
#include "ComboGameMode.h"
#include "entrances/LostWoodsEntrance.h"
#endif

#include <algorithm>
#include <vector>

namespace EntranceMarkerHost {
namespace {
constexpr float kAnchorHeight = 42.f;
constexpr u32 kIgnoreEntity = 1u << 1; // The floor ray's COLPOLY_IGNORE_ENTITY flag.

struct ExitFloor {
    s16 entrance;
    Vec3f center;
};

// Collision is scene-wide. Cache the eligible floors once per scene setup and
// let the HUD's visibility check handle floors behind the current room's walls.
struct ExitFloorCache {
    const void* sceneSegment = nullptr;
    const CollisionHeader* header = nullptr;
    const CollisionPoly* polys = nullptr;
    const s16* exits = nullptr;
    int scene = -1;
    int exitCount = 0;
    std::vector<ExitFloor> floors;
};

const std::vector<ExitFloor>& GetExitFloors(PlayState* play) {
    static ExitFloorCache cache;
    const auto* header = play->colCtx.colHeader;
    const auto* polys = header ? header->polyList : nullptr;
    if (cache.sceneSegment == play->sceneSegment && cache.header == header && cache.polys == polys &&
        cache.exits == play->setupExitList && cache.exitCount == play->setupExitListCount &&
        cache.scene == play->sceneNum) {
        return cache.floors;
    }

    cache.sceneSegment = play->sceneSegment;
    cache.header = header;
    cache.polys = polys;
    cache.exits = play->setupExitList;
    cache.exitCount = play->setupExitListCount;
    cache.scene = play->sceneNum;
    cache.floors.clear();
    // Archive scene commands give the exact count. Avoid scanning indirect
    // exits in count-less raw scene headers.
    if (!header || !polys || !header->vtxList || !header->surfaceTypeList || !cache.exits || cache.exitCount <= 0) {
        return cache.floors;
    }

    for (u32 i = 0; i < header->numPolygons; ++i) {
        auto* poly = &header->polyList[i];
        if (poly->normal.y <= 0 || COLPOLY_VIA_FLAG_TEST(poly->flags_vIA, kIgnoreEntity)) {
            continue;
        }
        const u32 exit = SurfaceType_GetSceneExitIndex(&play->colCtx, poly, BGCHECK_SCENE);
        if (!SceneExit_IsValid(cache.exits, cache.exitCount, exit) ||
            COLPOLY_VTX_INDEX(poly->flags_vIA) >= header->numVertices ||
            COLPOLY_VTX_INDEX(poly->flags_vIB) >= header->numVertices || poly->vIC >= header->numVertices) {
            continue;
        }
        Vec3f v[3];
        CollisionPoly_GetVerticesByBgId(poly, BGCHECK_SCENE, &play->colCtx, v);
        const Vec3f center{ (v[0].x + v[1].x + v[2].x) / 3.f, (v[0].y + v[1].y + v[2].y) / 3.f,
                            (v[0].z + v[1].z + v[2].z) / 3.f };
        cache.floors.push_back({ cache.exits[exit - 1], center });
    }
    return cache.floors;
}

s16 PhysicalSource(PlayState* play, s16 entrance, const Vec3f& pos) {
    // The courtyard crawlspace uses the same index as the castle bridge but
    // the native transition explicitly bypasses shuffle on this approach.
    if (entrance == ENTR_CASTLE_GROUNDS_RAINBOW_BRIDGE_EXIT &&
        (play->sceneNum == SCENE_CASTLE_COURTYARD_GUARDS_DAY ||
         play->sceneNum == SCENE_CASTLE_COURTYARD_GUARDS_NIGHT)) {
        return -1;
    }
#ifdef COMBO_BUILD
    if (play->sceneNum == SCENE_LOST_WOODS) {
        // The fixed north fountain and east Woodfall passages share a Kokiri
        // exit-list index with other Lost Woods tunnels.
        const int room = play->roomCtx.curRoom.num;
        const bool northFountain = room == 7 && entrance == ENTR_KOKIRI_FOREST_UPPER_EXIT && pos.x >= 1540.f &&
                                   pos.x <= 1660.f && pos.y > -30.f && pos.y < 120.f && pos.z <= -2800.f &&
                                   pos.z >= -3200.f;
        const bool fixedCrossing =
            Combo_IsCombinedGame() && (ComboLostWoods_InOotWoodfallTunnel(play->sceneNum, room, pos.x, pos.y, pos.z) ||
                                       ComboLostWoods_InOotFairyTunnel(play->sceneNum, room, pos.x, pos.y, pos.z) ||
                                       ComboLostWoods_InOotTunnel(play->sceneNum, room, pos.x, pos.y, pos.z));
        const int scene = entrance >= 0 && entrance < ENTR_MAX ? gEntranceTable[entrance].scene : -1;
        if (northFountain || fixedCrossing || scene == SCENE_GREAT_FAIRYS_FOUNTAIN_MAGIC ||
            scene == SCENE_GREAT_FAIRYS_FOUNTAIN_SPELLS) {
            return -1;
        }
    }
#else
    (void)pos;
#endif
    if (entrance == ENTR_RETURN_GROTTO) {
        const s8 grotto = Grotto_CurrentGrotto();
        return grotto >= 0 && grotto < NUM_GROTTOS ? ENTRANCE_GROTTO_EXIT_START + grotto : -1;
    }
    if (entrance >= ENTR_RETURN_YOUSEI_IZUMI_YOKO) {
        return Entrance_GetDynamicExitSource(Player_GetDynamicExitIndex(entrance, play->curSpawn));
    }
    return entrance;
}

s16 BlueWarpSource(s16 scene) {
    // SkipBlueWarp and Entrance_OverrideBlueWarp canonicalize first clears
    // and child warp-pad returns to these same tracker source indices.
    switch (scene) {
        case SCENE_DEKU_TREE_BOSS:
            return ENTR_KOKIRI_FOREST_DEKU_TREE_BLUE_WARP;
        case SCENE_DODONGOS_CAVERN_BOSS:
            return ENTR_DEATH_MOUNTAIN_TRAIL_DODONGO_BLUE_WARP;
        case SCENE_JABU_JABU_BOSS:
            return ENTR_ZORAS_FOUNTAIN_JABU_JABU_BLUE_WARP;
        case SCENE_FOREST_TEMPLE_BOSS:
            return ENTR_SACRED_FOREST_MEADOW_FOREST_TEMPLE_BLUE_WARP;
        case SCENE_FIRE_TEMPLE_BOSS:
            return ENTR_DEATH_MOUNTAIN_CRATER_FIRE_TEMPLE_BLUE_WARP;
        case SCENE_WATER_TEMPLE_BOSS:
            return ENTR_LAKE_HYLIA_WATER_TEMPLE_BLUE_WARP;
        case SCENE_SPIRIT_TEMPLE_BOSS:
            return ENTR_DESERT_COLOSSUS_SPIRIT_TEMPLE_BLUE_WARP;
        case SCENE_SHADOW_TEMPLE_BOSS:
            return ENTR_GRAVEYARD_SHADOW_TEMPLE_BLUE_WARP;
        default:
            return -1;
    }
}

bool IsClose(const Vec3f& a, const Vec3f& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return WorldHud::kShuffledCardRange.Contains(dx * dx + dy * dy + dz * dz);
}

bool IsLiveInRoom(const PlayState* play, const Actor* actor) {
    return actor->update && (actor->room < 0 || actor->room == play->roomCtx.curRoom.num);
}

Vec3f GraveApproachAnchor(const PlayState* play, const ExitFloor& floor) {
    Vec3f anchor = floor.center;
    if (play->sceneNum != SCENE_GRAVEYARD) {
        return anchor;
    }
    const bool royalTomb = floor.entrance == ENTR_ROYAL_FAMILYS_TOMB_0;
    const bool dampeGrave = floor.entrance == ENTR_WINDMILL_AND_DAMPES_GRAVE_GRAVE;
    if (!royalTomb && !dampeGrave && floor.entrance != ENTR_GRAVE_WITH_FAIRYS_FOUNTAIN_0 &&
        floor.entrance != ENTR_REDEAD_GRAVE_0) {
        return anchor;
    }

    // The static exit polygon gives the shaft's position and exact shuffled
    // source even while a lid covers it. Use the nearby lid's home elevation
    // so the camera ray can reach the card before the grave is pulled open.
    float bestDistance = 140.f * 140.f;
    for (const Actor* actor = play->actorCtx.actorLists[ACTORCAT_BG].head; actor; actor = actor->next) {
        const bool spot02 = actor->id == ACTOR_BG_SPOT02_OBJECTS;
        const bool lid = royalTomb ? spot02 && actor->params == 2
                                   : actor->id == ACTOR_BG_HAKA || (dampeGrave && spot02 && actor->params == 1);
        if (!lid || !IsLiveInRoom(play, actor)) {
            continue;
        }
        const auto& home = actor->home.pos;
        const float dx = home.x - anchor.x, dz = home.z - anchor.z;
        const float distance = dx * dx + dz * dz;
        if (distance < bestDistance) {
            bestDistance = distance;
            anchor.y = std::max(floor.center.y, home.y + (royalTomb ? 55.f : 14.f));
        }
    }
    return anchor;
}
} // namespace

template <typename Emit> void VisitAnchors(PlayState* play, Player* player, Emit&& emit) {
    struct Anchor {
        s16 source;
        Vec3f position;
        float distanceSq;
        bool actorAnchor;
    };
    static std::vector<Anchor> nearby;
    nearby.clear();
    const auto& playerPos = player->actor.world.pos;
    auto add = [&](s16 source, Vec3f position, bool actorAnchor) {
        if (source < 0) {
            return;
        }
        position.y += kAnchorHeight;
        const float dx = position.x - playerPos.x, dy = position.y - playerPos.y, dz = position.z - playerPos.z;
        const float distanceSq = dx * dx + dy * dy + dz * dz;
        if (!WorldHud::kShuffledCardRange.Contains(distanceSq)) {
            return;
        }
        const auto found = std::find_if(nearby.begin(), nearby.end(),
                                        [source](const Anchor& anchor) { return anchor.source == source; });
        if (found == nearby.end()) {
            nearby.push_back({ source, position, distanceSq, actorAnchor });
        } else if ((actorAnchor && !found->actorAnchor) ||
                   (actorAnchor == found->actorAnchor && distanceSq < found->distanceSq)) {
            *found = { source, position, distanceSq, actorAnchor };
        }
    };

    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_DOOR].head; actor; actor = actor->next) {
        if (actor->id != ACTOR_EN_DOOR || (actor->params >> 7 & 7) != DOOR_SCENEEXIT || !IsLiveInRoom(play, actor) ||
            !IsClose(actor->world.pos, playerPos)) {
            continue;
        }

        // Scene-exit knobs (including shops) read the floor behind the door.
        // Match the native player action's 22-unit probe on the opposite side.
        const float nx = Math_SinS(actor->shape.rot.y), nz = Math_CosS(actor->shape.rot.y);
        const auto& pos = actor->world.pos;
        const float side = ((playerPos.x - pos.x) * nx + (playerPos.z - pos.z) * nz) >= 0 ? 1.f : -1.f;
        Vec3f probe{ pos.x - 22.f * side * nx, pos.y + 10.f, pos.z - 22.f * side * nz };
        CollisionPoly* floor = nullptr;
        s32 bgId = BGCHECK_SCENE;
        BgCheck_EntityRaycastFloor3(&play->colCtx, &floor, &bgId, &probe);
        if (!floor || bgId != BGCHECK_SCENE) {
            continue;
        }
        const u32 exit = SurfaceType_GetSceneExitIndex(&play->colCtx, floor, bgId);
        if (SceneExit_IsValid(play->setupExitList, play->setupExitListCount, exit)) {
            const Vec3f approach{ pos.x + side * nx * 8.f, pos.y, pos.z + side * nz * 8.f };
            add(PhysicalSource(play, play->setupExitList[exit - 1], probe), approach, true);
        }
    }

    const s16 blueWarp = BlueWarpSource(play->sceneNum);
    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_ITEMACTION].head; actor; actor = actor->next) {
        if (!IsLiveInRoom(play, actor) || !IsClose(actor->world.pos, playerPos)) {
            continue;
        }
        if (actor->id == ACTOR_DOOR_ANA && !(actor->params & (0x0300 | FLEET_HOLE_PARAM))) {
            add(Grotto_FindLoadSource(static_cast<s8>(actor->params & 0xFF), play->sceneNum), actor->world.pos, true);
        } else if (actor->id == ACTOR_DOOR_WARP1 && blueWarp >= 0 &&
                   (actor->params == WARP_DUNGEON_ADULT || actor->params == WARP_DUNGEON_CHILD ||
                    actor->params == WARP_BLUE_RUTO) &&
                   reinterpret_cast<const DoorWarp1*>(actor)->warpAlpha > 0.f) {
            add(blueWarp, actor->world.pos, true);
        }
    }

    for (const auto& floor : GetExitFloors(play)) {
        const Vec3f position = GraveApproachAnchor(play, floor);
        if (IsClose(position, playerPos)) {
            add(PhysicalSource(play, floor.entrance, floor.center), position, false);
        }
    }
    for (const auto& anchor : nearby) {
        emit(anchor.source, anchor.position);
    }
}
} // namespace EntranceMarkerHost
