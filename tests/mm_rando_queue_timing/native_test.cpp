#include <nlohmann/json_fwd.hpp>
#include "global.h"
#include "audio/PickupSfx.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/Enhancements/Gameplay/SceneEntry.h"
#include "2s2h/CustomItem/CustomItem.h"
#include "2s2h/CustomMessage/CustomMessage.h"
#include "2s2h/Rando/MiscBehavior/MiscBehavior.h"
#include "2s2h/Rando/ItemReceiptText.h"
#include "hud/PickupCounter.h"
#include "hud/NotificationBannerState.h"
#include "hud/WorldCardRange.h"
#include "rando/SoloEntranceMmOverworld.h"
#include "mods/items/logic/adult_link_render.h"
#include "sword_element_message.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "combo/actors/DinPickup.h"
#include "mods/pak_loader/pak_loader.h"

SaveContext gSaveContext{};
PlayState* gPlayState;
s32 gTransitionTileState;
static RegEditor fadeRegEditor{};
RegEditor* gRegEditor = &fadeRegEditor;
GameInteractor* GameInteractor::Instance;
static PlayState play;
static Player player;
static int skipLevel=0;
static int frame, offers, grantCount, grantFrame, receiptMessages, notifications, firstVisible=-1;
static std::vector<std::unique_ptr<EnItem00>> actors;
static std::vector<RandoCheckId> granted;
static unsigned sStockPickupCalls, sStockHealCalls, sFanfareCalls, sPlayingCues;
static GetItemId sOfferedItem;
static bool sDenySpawn;
static u16 sLastFanfare;
static RandoItemId sLastGrantedItem;
#ifdef COMBO_BUILD
static PlayState* sCustomHeartPickup;
static PickupSfxCue sLastCue;
static bool sCueAvailable;
#endif
static constexpr auto firstCheck=RC_CLOCK_TOWN_SOUTH_CHEST_LOWER;
static constexpr auto secondCheck=RC_CLOCK_TOWN_SOUTH_CHEST_UPPER;
static constexpr auto dekuCheck=RC_STARTING_ITEM_DEKU_MASK;
static constexpr auto songCheck=RC_STARTING_ITEM_SONG_OF_HEALING;
void CustomItem00_Init(Actor*,PlayState*);
void CustomItem00_Update(Actor*,PlayState*);

// Notification is an external UI boundary; native queue/events/save/actor types
// remain the real production types. This minimal Options mirrors used fields.
namespace Notification {
struct Options {const char* itemIcon=nullptr; std::string message,suffix; ComboNotification::Kind kind = ComboNotification::Kind::Generic; ComboNotification::Icon icon;};
ComboNotification::Icon IconForItem(int id) { return {std::to_string(id),1}; }
void Emit(Options) { ++notifications; }
}
extern "C" {
// Queue timing has no mounted seasonal avatar archive. The real fit helper
// still compiles here; the seasonal pose is covered in the receipt fixture.
const char *PakLoader_GetSeasonalSkeletonPath(void) { return nullptr; }
u16 gEquipNegMasks[]={0xFFF0,0xFF0F,0xF0FF,0x0FFF};
u8 gEquipShifts[]={0,4,8,12};
void Flags_SetWeekEventReg(s32 flag) {gSaveContext.save.saveInfo.weekEventReg[flag >> 8] |= flag & 0xFF;}
int32_t CVarGetInteger(const char* name,int32_t fallback) {return std::string(name)=="gEnhancements.Cutscenes.SkipGetItemCutscenes" ? skipLevel : fallback;}
void Actor_SetScale(Actor* a,f32 value) {a->scale={value,value,value};}
void Actor_Kill(Actor* a) {a->update=nullptr;}
void Math_Vec3f_Copy(Vec3f* to,Vec3f* from) {*to=*from;}
f32 Math_SinS(s16 x) {return std::sin(x*3.141592653589793/32768);}
f32 Math_CosS(s16 x) {return std::cos(x*3.141592653589793/32768);}
f32 Rand_ZeroOne() {return 0.5f;}
void Audio_PlaySfx(u16 id) {
    if (id == NA_SE_SY_GET_ITEM) {
        ++sStockPickupCalls;
    } else if (id == NA_SE_SY_HP_RECOVER) {
        ++sStockHealCalls;
    }
}
void Audio_PlayFanfare(u16 id) {
    sLastFanfare = id;
    ++sFanfareCalls;
}
void Message_StartTextbox(PlayState*, u16, Actor*) {}
u8 Message_GetState(MessageContext*) { return TEXT_STATE_NONE; }
u8 Item_Give(PlayState*, u8 item) { return item; }
bool GameInteractor_Should(GIVanillaBehavior, uint32_t value, ...) { return value; }
#ifdef COMBO_BUILD
bool PickupSfx_TryPlay(PickupSfxCue cue) {
    if (sCueAvailable) {
        sLastCue = cue;
        ++sPlayingCues;
    }
    return sCueAvailable;
}
bool PickupSfx_UsingMagicRefill(const PlayState*) { return false; }
#endif
void Actor_ProcessInitChain(Actor*,InitChainEntry*) {}
s32 Collider_InitAndSetCylinder(PlayState*,ColliderCylinder*,Actor*,ColliderCylinderInit*) {return 1;}
void Collider_UpdateCylinder(Actor*,ColliderCylinder*) {}
s32 CollisionCheck_SetAC(PlayState*,CollisionCheckContext*,Collider*) {return 1;}
void Actor_MoveWithGravity(Actor*) {}
void Actor_UpdateBgCheckInfo(PlayState*,Actor*,f32,f32,f32,u32) {}
s32 Actor_HasParent(Actor* a,PlayState*) {return a->parent!=nullptr;}
s32 Actor_OfferGetItem(Actor*,PlayState*,GetItemId id,f32,f32) {++offers;sOfferedItem=id;return 1;}
PlayerExplosive Player_GetExplosiveHeld(Player*) {return PLAYER_EXPLOSIVE_NONE;}
void Matrix_Scale(f32,f32,f32,MatrixMode) {}
Actor* Actor_Spawn(ActorContext*,PlayState* p,s16 id,f32 x,f32 y,f32 z,s16 rx,s16 ry,s16 rz,s32 params) {
    if (sDenySpawn) {
        return nullptr;
    }
    auto item=std::make_unique<EnItem00>(); auto* actor=&item->actor;
    actor->id=id; actor->world.pos={x,y,z}; actor->home.rot={rx,ry,rz}; actor->params=params;
    actor->update=CustomItem00_Update;
    auto& list = p->actorCtx.actorLists[ACTORCAT_MISC];
    actor->next = list.first;
    list.first = actor;
    CustomItem00_Init(actor,p);
    actors.push_back(std::move(item));
    return actor;
}
s32 Player_TryCsAction(PlayState*, Player*, PlayerCsAction) { return false; }
s32 AdultLink_UsesAdultItemPresentation(const Player*) {return 0;}
f32 AdultLink_GetItemPresentationHeight() {return 68;}
f32 AdultLink_GetItemPresentationYOffset() {return 0;}
}
namespace CustomMessage {
void SetActiveCustomMessage(std::string,Entry) {++receiptMessages;}
void StartTextbox(std::string,Entry) {++receiptMessages;}
std::string RemoveColorCodes(const std::string& text) {return text;}
}
namespace Rando {
RandoItemId ConvertItem(RandoItemId id,RandoCheckId) {return id;}
RandoItemId CurrentJunkItem(RandoCheckId) {return RI_RUPEE_GREEN;}
void DrawResolvedItem(RandoItemId,RandoCheckId,Actor*) {}
bool ApplyItemReceiptText(RandoItemId,CustomMessage::Entry&) {return false;}
void AppendReceiptSource(CustomMessage::Entry&,const std::string&) {}
void GiveItem(RandoItemId item, RandoCheckId check) {
    ++grantCount;
    grantFrame = frame;
    granted.push_back(check);
    sLastGrantedItem = item;
#ifdef COMBO_BUILD
    if (item == RI_RECOVERY_HEART) {
        if (sCustomHeartPickup == gPlayState) {
            sCustomHeartPickup = nullptr;
        } else {
            Audio_PlaySfx(NA_SE_SY_HP_RECOVER);
        }
    }
#endif
}
namespace StaticData {
std::map<RandoCheckId,RandoStaticCheck> Checks;
std::map<RandoItemId,RandoStaticItem> Items;
u8 GetIconForZMessage(RandoItemId) {return 0;}
const char* GetIconTexturePath(RandoItemId) {return "fixture";}
#ifdef COMBO_BUILD
std::string GetItemName(RandoItemId,bool,RandoCheckId,bool) {return "fixture item";}
#else
std::string GetItemName(RandoItemId,bool,RandoCheckId) {return "fixture item";}
#endif
}
}
std::string GetTrapMessage() {return "fixture trap";}

#ifdef COMBO_BUILD
extern "C" {
int gComboGameMode=COMBO_GAME_BOTH;
int gMMComboGoalRequired=0;
int (*gMMComboOtherTriforceCount)(void)=nullptr;
bool MagicMirror_CommitStumpRewardToken() {return true;}
void MMAnchor_BroadcastCrossItem(int,const char*,const char*) {abort();}
}
void SaveManager_SaveCurrentForCombo() {abort();}
namespace Rando {
void LatchComboForeign(RandoCheckId check) { assert(check == songCheck); }
const char* ComboForeignLatchedName(RandoCheckId) {return nullptr;}
uint8_t ComboForeignMessageIcon(RandoCheckId) {return 0;}
bool ApplyForeignItemReceiptText(const char*,CustomMessage::Entry&,RandoCheckId) {return false;}
namespace StaticData {
const std::string& GetCheckDisplayName(RandoCheckId) {static std::string name="fixture check";return name;}
}
namespace MiscBehavior {
void OfferTrapItem() {abort();}
const ComboRando::ForeignItem* MM_LookupForeign(RandoCheckId check) {
    static const ComboRando::ForeignItem item = {
        .itemGame = ComboRando::GAME_OOT, .itemName = "Hookshot", .displayName = "Hookshot (OOT)", .advancement = true,
    };
    return check == songCheck ? &item : nullptr;
}
bool SendForeignCheck(RandoCheckId check, bool playPickup, bool) {
    assert(check == songCheck && RANDO_SAVE_CHECKS[check].obtained);
    assert(!playPickup);
    ++notifications; // Production sends its own receipt once it persists the check.
    GiveItem(RI_COMBO_FOREIGN, check);
    return false;
}
bool ShouldShowForeignCutscene(RandoCheckId) {return true;}
void BroadcastCheckObtainedIfFirst(RandoCheckId,RandoItemId,bool) {}
}
}
#endif

// Arrival pose/movement setup is an engine boundary here. The real start-mode
// helper still chooses counter and PLAYER_STATE1_20000000 readiness state.
extern "C" void Player_Action_35(Player*, PlayState*) {}
static void func_80835324(PlayState*, Player* player, f32, s16) {
    player->actionFunc = Player_Action_35;
}
static void Player_Anim_PlayLoopSlowMorph(PlayState*,Player*,const void*) {}
extern "C" void func_80123140(PlayState*,Player*) {}
static void Player_Action_55(Player*,PlayState*) {}
static s32 Player_SetAction(PlayState*,Player*,PlayerActionFunc,s32) {return 1;}
extern "C" s32 WaterBox_GetSurface1(PlayState*,CollisionContext*,f32,f32,f32*,WaterBox**) {return false;}
// South Clock Town arrival is dry. Entering either water-only branch would invalidate the timing fixture.
static const PlayerAgeProperties* Player_GetWaterAgeProperties(const Player*) { std::abort(); }
extern "C" f32 BgCheck_EntityRaycastFloor5(CollisionContext*, CollisionPoly**, s32*, Actor*, Vec3f*) { std::abort(); }
#include "objects/gameplay_keep/gameplay_keep.h"

namespace SongMarkerHost {
using MmSceneEntry::RoomReady;
using MmSceneEntry::IsWalkingIn;
bool AllowsWorldMarkerMessage(const PlayState* play) {
    return play->msgCtx.msgMode == MSGMODE_NONE || MmSceneEntry::IsPassiveLocationTitle(play);
}
bool IsEntranceWalk(const PlayState* state, const Player* link) { return IsWalkingIn(state, link); }
bool IsEnabled() { return false; }
bool IsForeground() { return true; }
bool IsMirrored() { return false; }
constexpr int kActorCategories[] = {ACTORCAT_NPC};
Actor* FirstActor(PlayState*, int) { return nullptr; }
int MarkerSong(Actor*, Player*, PlayState*, Vec3f&) { return -1; }
}
static bool UiVisibility_IsHidden() { return false; }

#include "production.inc"

// Capture the marker draw submissions. The real room and player flags, route
// classification, projection math and distance fade run in this fixture.
using ImTextureID = unsigned;
struct ImVec2 { float x, y; };
struct ImDrawList {
    void PushClipRect(ImVec2, ImVec2, bool) {}
    void PopClipRect() {}
};
namespace ImGui {
double GetTime() { return 0; }
ImDrawList* GetForegroundDrawList(void*) { static ImDrawList draw; return &draw; }
}
#ifdef COMBO_BUILD
namespace ComboMenuContext {
void UseSharedImGuiContext() {}
}
#endif

namespace WorldHud {
struct Viewport {
    int renderContext = 0;
    int* gui = &renderContext;
    int* interpreter = &renderContext;
    void* imguiViewport = nullptr;
    PickupCounter::Rect image{0, 0, 1280, 720};
    PickupCounter::Rect clip = image;

    bool Project(const MtxF&, const Vec3f& position, bool mirrored, PickupCounter::Point& point) const {
        return PickupCounter::Project(position.x / 100.f, 0.f, 1.f, image, mirrored, point);
    }
};
bool GetViewport(Viewport&) { return true; }
}
static bool tradingPostOccluded;
static float doorwayWallZ;
extern "C" s32 BgCheck_CameraLineTest2(CollisionContext*, Vec3f*, Vec3f* position, Vec3f* hit, CollisionPoly**, s32,
                                      s32, s32, s32, s32*) {
    if (doorwayWallZ != 0.f && doorwayWallZ > position->z) {
        *hit = *position;
        hit->z = doorwayWallZ;
        return true;
    }
    if (!tradingPostOccluded || position->x >= 0.f) {
        return false;
    }
    *hit = *position;
    hit->z -= 25.f;
    return true;
}
namespace EntranceMarkerHost {
using MmSceneEntry::IsShopSceneRevealing;
bool IsEnabled() { return true; }
std::string DestinationLabel(int32_t source) {
    switch (source) {
        case ENTRANCE(TRADING_POST, 0): return "Trading Post fixture destination";
        case ENTRANCE(BOMB_SHOP, 0): return "Bomb Shop fixture destination";
        case ENTRANCE(SWORDMANS_SCHOOL, 0): return "Swordsman's School fixture destination";
        default: return {};
    }
}
template<typename Emit> void VisitAnchors(PlayState*, Player*, Emit&& emit) {
    emit(ENTRANCE(TRADING_POST, 0), Vec3f{-30.f, 42.f, 430.f});
    emit(ENTRANCE(BOMB_SHOP, 0), Vec3f{30.f, 42.f, 430.f});
    emit(ENTRANCE(CURIOSITY_SHOP, 0), Vec3f{20.f, 42.f, 400.f});
    emit(ENTRANCE(SWORDMANS_SCHOOL, 0), Vec3f{10.f, 42.f, 400.f});
}
}
namespace Songs {
bool ShowSongEventName() { return false; }
}
namespace Atlas {
constexpr int kIconRegions[] = {0};
ImTextureID GetTexture(int, int) { return 0; }
}
namespace EntranceAtlas {
ImTextureID GetTexture(int, int) { return 1; }
}
static constexpr double kBobSeconds = 4.0;
static std::vector<std::pair<std::string, float>> submittedCards;
void DrawSongMarker(ImDrawList*, ImTextureID, PickupCounter::Point, int, float, float, float, bool) {}
void DrawEntranceMarker(ImDrawList*, ImTextureID, PickupCounter::Point, std::string_view label, float, float alpha,
                        float) {
    submittedCards.emplace_back(label, alpha);
}
#include "marker_draw.inc"

static void require(bool condition,const char* label) {
    if(!condition) {std::fprintf(stderr,"FAIL frame%d: %s\n",frame,label); abort();}
}
static void reset() {
    play={};player={};gSaveContext={};actors.clear();granted.clear();
    frame=offers=grantCount=receiptMessages=notifications=0;grantFrame=firstVisible=-1;skipLevel=0;
    sStockPickupCalls = sStockHealCalls = sFanfareCalls = sPlayingCues = 0;
    sOfferedItem = GI_NONE;
    sDenySpawn = false;
#ifdef COMBO_BUILD
    sCueAvailable = false;
    sCustomHeartPickup = nullptr;
#endif
    gPlayState=&play;play.actorCtx.actorLists[ACTORCAT_PLAYER].first=&player.actor;
    play.state.running = true; // Actual Play state is running during the simulated arrival.
    gSaveContext.save.playerForm=PLAYER_FORM_HUMAN;
    Rando::MiscBehavior::CheckQueueReset();
    Rando::StaticData::Checks={{firstCheck,{}},{secondCheck,{}}};
    Rando::StaticData::Items[RI_JUNK].randoItemType = RITYPE_JUNK;
    Rando::StaticData::Items[RI_RUPEE_GREEN].randoItemType=RITYPE_JUNK;
    Rando::StaticData::Items[RI_RUPEE_GREEN].itemId = ITEM_RUPEE_GREEN;
    RANDO_SAVE_CHECKS[firstCheck].randoItemId=RI_RUPEE_GREEN;
    RANDO_SAVE_CHECKS[secondCheck].randoItemId=RI_RUPEE_GREEN;
    RANDO_SAVE_CHECKS[firstCheck].eligible=true;
}
static void queueAndProcess() {Rando::MiscBehavior::CheckQueue();ProcessEvents(&player.actor);}

static void TestWorldMarkerRanges() {
    using namespace WorldHud;
    require(kShuffledCardRange.Contains(400.f * 400.f) && kShuffledCardRange.Opacity(400.f * 400.f) > 0.f &&
                !kShuffledCardRange.Contains(450.f * 450.f) && kShuffledCardRange.Opacity(277.5f * 277.5f) == 1.f,
            "entrance and song card detection reaches 450 units, including its outer fade");
    require(kGibdoRequestCardRange.Contains(320.f * 320.f) && kGibdoRequestCardRange.Opacity(320.f * 320.f) > 0.f &&
                !kGibdoRequestCardRange.Contains(360.f * 360.f) && kGibdoRequestCardRange.Opacity(225.f * 225.f) == 1.f,
            "Gibdo card detection reaches 360 units, including its outer fade");
    std::puts("PASS: extended world-card ranges");
}

static void TestShopMarkerReturnFade() {
    reset();
    play.sceneId = SCENE_ICHIBA;
    play.roomCtx.curRoom.num = 0;
    play.roomCtx.curRoom.segment = &play;
    gSaveContext.save.entrance = ENTRANCE(WEST_CLOCK_TOWN, 5);
    Player_StartMode_D(&play, &player);

    // The trading post exit lands at West Clock Town 5. Use the shipped
    // entrance flags and the real fade state machine at its native divisor.
    const s16 type = (sWestClockTownEntrance5[0].flags >> 7) & 0x7f;
    require(type == TRANS_TYPE_FADE_BLACK, "West Clock Town shop returns select a black fade");
    gSaveContext.transFadeDuration = NativeFadeDuration(type);
    play.transitionTrigger = TRANS_TRIGGER_END;

    const auto arrivalShop = [] {
        return CanDrawWorldMarkers(&play) ? EntranceMarkerHost::ArrivalShopDoorway(&play, &player) : -1;
    };
    const int32_t tradingPost = ENTRANCE(TRADING_POST, 0);
    require(arrivalShop() == tradingPost, "the return spawn resolves the shop before fade setup");

    play.transitionMode = TRANS_MODE_INSTANCE_RUNNING;
    play.transitionCtx.fbdemoType = FBDEMO_FADE;
    auto& fade = play.transitionCtx.instanceData.fade;
    TransitionFade_SetType(&fade, TRANS_INSTANCE_TYPE_FILL_OUT);
    TransitionFade_Start(&fade);

    require(fade.color.a == 255 && arrivalShop() == tradingPost,
            "the first rendered frame admits the shop card even when the street is fully covered");
    for (frame = 1; !TransitionFade_IsDone(&fade); ++frame) {
        TransitionFade_Update(&fade, 3);
        require(arrivalShop() == tradingPost, "the same shop stays eligible throughout the arrival fade");
    }
    require(Player_InCsMode(&play), "the entire reveal test runs during the entry walk");

    play.roomCtx.status = 1;
    require(arrivalShop() == -1, "the shop card waits for the return room to load");
    play.roomCtx.status = 0;
    player.csAction = PLAYER_CSACTION_1;
    require(arrivalShop() == -1, "scripted actions still suppress the card");
    player.csAction = PLAYER_CSACTION_NONE;
    play.transitionTrigger = TRANS_TRIGGER_START;
    require(arrivalShop() == -1, "outgoing fades still suppress the card");
    play.transitionTrigger = TRANS_TRIGGER_END;
    gTransitionTileState = TRANS_TILE_READY;
    require(arrivalShop() == -1, "a tile transition capture suppresses the card");
    gTransitionTileState = TRANS_TILE_OFF;

    gSaveContext.save.entrance = ENTRANCE(WEST_CLOCK_TOWN, 6);
    require(arrivalShop() == ENTRANCE(BOMB_SHOP, 0), "the spawn selects the specific shop just exited");
    gSaveContext.save.entrance = ENTRANCE(WEST_CLOCK_TOWN, 3);
    require(arrivalShop() == -1, "an unrelated entrance gets no arrival shop card");
    gSaveContext.save.entrance = ENTRANCE(SOUTHERN_SWAMP_CLEARED, 5);
    require(arrivalShop() == ENTRANCE(MAGIC_HAGS_POTION_SHOP, 0), "the cleared swamp uses its paired shop return");
    std::puts("PASS: the returning shop card is eligible on the first loaded frame, including a fully covered fade");
}

static void TestShopDoorwayAnchor() {
    reset();
    Actor door{};
    WorldHud::Viewport viewport;
    PickupCounter::Point point;
    float alpha;
    const Vec3f origin{0.f, 42.f, 100.f};
    player.actor.world.pos.z = 150.f;
    doorwayWallZ = 114.f;
    require(!PlaceWorldMarker(&play, &player, viewport, origin, false, 12.f, point, alpha),
            "a wall can hide a nearby marker at the door origin");

    Vec3f outside = origin;
    EntranceMarkerHost::OffsetShopDoorwayAnchor(door, player.actor.world.pos, outside);
    require(outside.z == 108.f && PlaceWorldMarker(&play, &player, viewport, outside, false, 12.f, point, alpha),
            "the arrival camera can project the shop marker from the approach side");

    doorwayWallZ = 130.f;
    require(!PlaceWorldMarker(&play, &player, viewport, outside, false, 12.f, point, alpha),
            "a separate wall still hides the approach marker");
    doorwayWallZ = 0.f;

    Vec3f inside = origin;
    player.actor.world.pos.z = 50.f;
    EntranceMarkerHost::OffsetShopDoorwayAnchor(door, player.actor.world.pos, inside);
    require(inside.z == 92.f, "the marker uses the opposite approach from the other side");
    std::puts("PASS: shop anchors clear the doorway surface while retaining separate-wall occlusion");
}

static void TestNearbyShopCardsDuringArrival() {
    reset();
    play.state.running = true;
    play.sceneId = SCENE_ICHIBA;
    play.roomCtx.curRoom.num = 0;
    play.roomCtx.curRoom.segment = &play;
    gSaveContext.save.entrance = ENTRANCE(WEST_CLOCK_TOWN, 2);
    Player_StartMode_D(&play, &player);
    play.transitionTrigger = TRANS_TRIGGER_END;
    play.transitionMode = TRANS_MODE_INSTANCE_RUNNING;
    play.transitionCtx.fbdemoType = FBDEMO_FADE;
    auto& fade = play.transitionCtx.instanceData.fade;
    const s16 type = (sWestClockTownEntrance2[0].flags >> 7) & 0x7f;
    require(type == TRANS_TYPE_FADE_DYNAMIC, "the West Clock Town passage chooses its fade by time of day");
    gSaveContext.save.isNight = true;
    require(Play_ChooseDynamicTransition(&play, type) == TRANS_TYPE_FADE_BLACK, "the passage uses a black fade at night");
    gSaveContext.save.isNight = false;
    const s32 dayFade = Play_ChooseDynamicTransition(&play, type);
    require(dayFade == TRANS_TYPE_FADE_WHITE, "the passage uses a white fade by day");
    gSaveContext.transFadeDuration = NativeFadeDuration(dayFade);
    TransitionFade_SetType(&fade, TRANS_INSTANCE_TYPE_FILL_OUT);
    TransitionFade_Start(&fade);

    const auto render = [] {
        submittedCards.clear();
        DrawMarkerFrame();
    };
    const std::vector<std::pair<std::string, float>> shops = {
        {"Trading Post fixture destination", 1.f}, {"Bomb Shop fixture destination", 1.f},
    };
    render();
    require(submittedCards.empty(), "nearby doors wait for the fully covered scene to begin revealing");

    TransitionFade_Update(&fade, 3);
    frame = 1;
    render();
    require(submittedCards == shops, "both discovered shop doors draw on the first visible arrival update");
    tradingPostOccluded = true;
    render();
    require(submittedCards.size() == 1 && submittedCards.front() == shops[1],
            "an occluded shop stays hidden while a visible neighbor draws");
    gSaveContext.save.entrance = ENTRANCE(WEST_CLOCK_TOWN, 5);
    render();
    require(submittedCards.size() == 2 && submittedCards[0] == shops[1] && submittedCards[1] == shops[0],
            "a visible neighbor does not suppress the offscreen returning shop card");
    gSaveContext.save.entrance = ENTRANCE(WEST_CLOCK_TOWN, 2);
    tradingPostOccluded = false;
    play.msgCtx.msgMode = MSGMODE_TEXT_START;
    render();
    require(submittedCards.empty(), "an active textbox still hides the shop cards");
    play.msgCtx.msgMode = MSGMODE_NONE;
    play.transitionTrigger = TRANS_TRIGGER_START;
    render();
    require(submittedCards.empty(), "the cards stay hidden during an outgoing transition");

    play.transitionTrigger = TRANS_TRIGGER_END;
    play.transitionMode = TRANS_MODE_FILL_OUT;
    play.envCtx.fillScreen = true;
    play.envCtx.screenFillColor[3] = 255;
    render();
    require(submittedCards.empty(), "a full-screen fill still covers all nearby doors");
    play.envCtx.screenFillColor[3] = 254;
    render();
    require(submittedCards == shops, "nearby shop cards also appear as a fill transition uncovers the room");
    play.envCtx.fillScreen = false;
    play.transitionTrigger = TRANS_TRIGGER_OFF;
    play.transitionMode = TRANS_MODE_OFF;
    player.stateFlags1 = 0;
    render();
    require(submittedCards.size() == 3 && submittedCards[0] == shops[0] && submittedCards[1] == shops[1] &&
                submittedCards[2].first == "Swordsman's School fixture destination" && submittedCards[2].second < 0.5f,
            "nearby shops stay readable while walking and other entrances retain their distance fade");
    player.actor.world.pos.z = -100.f;
    render();
    require(submittedCards.empty(), "shop markers outside the detection range remain hidden");
    std::puts("PASS: known West Clock Town shop doors draw on the first visible frame and are readable in range");
}

static void tickItem(EnItem00* item) {
    ++frame; item->actor.xzDistToPlayer=0;item->actor.playerHeightRel=0;
    const bool frozenDuringWalk = (player.stateFlags1 & PLAYER_STATE1_20000000) &&
                                  !(item->actor.flags & ACTOR_FLAG_FREEZE_EXCEPTION) &&
                                  item->actor.parent != &player.actor;
    if (item->actor.update && !frozenDuringWalk) item->actor.update(&item->actor, &play);
    if(firstVisible<0 && item->actor.scale.x>0) firstVisible=frame;
}
#ifdef COMBO_BUILD
static void TestPickupSound(RandoItemId placed, RandoItemId resolved, ItemId nativeItem, PickupSfxCue cue,
                            bool available, bool overhead) {
    reset();
    sCueAvailable = available;
    skipLevel = overhead ? 1 : 0;
    auto& receipt = Rando::StaticData::Items[resolved];
    const bool major = resolved == RI_BOMB_BAG_20;
    const bool customSound = available && !major;
    receipt.randoItemType = major ? RITYPE_MAJOR : RITYPE_JUNK;
    receipt.itemId = nativeItem;
    RANDO_SAVE_CHECKS[firstCheck].randoItemId = placed;
    queueAndProcess();
    auto* item = actors.back().get();
    if (overhead) {
        tickItem(item);
    } else {
        tickItem(item);
        require(sOfferedItem == GI_SHIP && grantCount == 0, "the held check offers the real GI_SHIP receipt");
        item->actor.parent = &player.actor;
        player.stateFlags1 |= PLAYER_STATE1_400;
        for (int tick = 0; tick < 21; ++tick) {
            tickItem(item);
        }
        player.getItemId = sOfferedItem;
        sGetItemTable[GI_SHIP - 1].itemId = ITEM_SHIP;
        func_808482E0(&play, &player);
    }
    require(grantCount == 1 && sLastGrantedItem == resolved, "the queued randomized check grants its resolved item");
    require(sPlayingCues == (customSound ? 1u : 0u) && (!customSound || sLastCue == cue),
            "the resolved item plays exactly one matching authored cue when available");
    require(sStockHealCalls == (resolved == RI_RECOVERY_HEART && !available ? 1u : 0u) && !sCustomHeartPickup,
            "the scoped heart grant suppresses only the matching native heal sound");
    require(sStockPickupCalls == (overhead && !customSound ? 1u : 0u) &&
                sFanfareCalls == (!overhead && !customSound ? 1u : 0u),
            "only the correct stock receipt sound plays on fallback");
    require(!sFanfareCalls || sLastFanfare == NA_BGM_GET_ITEM, "held fallback and major items retain their fanfare");
}
#endif

int main() {
    GameInteractor interactor;GameInteractor::Instance=&interactor;
    TestWorldMarkerRanges();
    TestShopMarkerReturnFade();
    TestShopDoorwayAnchor();
    TestNearbyShopCardsDuringArrival();
    reset();
    Rando::PrepareNewRandomizedSave(); NativeStartingChecksEligible();
    require(gSaveContext.save.entrance==ENTRANCE(SOUTH_CLOCK_TOWN,0) &&
            gSaveContext.save.playerForm==PLAYER_FORM_HUMAN && gSaveContext.save.cutsceneIndex==0 &&
            gSaveContext.save.saveInfo.playerData.threeDayResetCount==1 &&
            CHECK_WEEKEVENTREG(WEEKEVENTREG_59_04) && CHECK_WEEKEVENTREG(WEEKEVENTREG_31_04),
            "actual randomizer initialization skips first-cycle arrival dialogue and starts human in South Clock Town");
    require(RANDO_SAVE_CHECKS[dekuCheck].eligible && RANDO_SAVE_CHECKS[songCheck].eligible,
            "actual producer makes both starting checks immediately eligible");
    Rando::StaticData::Checks = {{dekuCheck, {}}, {songCheck, {}}};
    RANDO_SAVE_CHECKS[dekuCheck].randoItemId = RI_MASK_DEKU;
    Rando::StaticData::Items[RI_MASK_DEKU].randoItemType = RITYPE_MAJOR;
#ifdef COMBO_BUILD
    RANDO_SAVE_CHECKS[songCheck].randoItemId = RI_COMBO_FOREIGN;
#else
    RANDO_SAVE_CHECKS[songCheck].randoItemId = RI_RUPEE_GREEN;
#endif
    PlayerAgeProperties properties{};properties.unk_24=10;player.ageProperties=&properties;
    Player_StartMode_D(&play,&player);
    require(player.av2.actionVar2==-20 && (player.stateFlags1 & PLAYER_STATE1_20000000),
            "real stationary arrival mode sets negative20 counter and blocking cutscene flag");
    play.transitionTrigger=TRANS_TRIGGER_END;play.transitionMode=TRANS_MODE_SETUP;
    queueAndProcess();
    require(actors.empty() && interactor.events.size()==1 && queuedCheck==dekuCheck,
            "authentic incoming-transition/arrival state blocks already-eligible starting check");
    require(!std::get<GIEventGiveItem>(interactor.events.front()).showGetItemCutscene,
            "a major starter uses overhead even when full item cutscenes are enabled");
    play.transitionTrigger = TRANS_TRIGGER_OFF;
    play.transitionMode = TRANS_MODE_OFF;
    play.sceneId = SCENE_CLOCKTOWER;
    play.roomCtx.curRoom.num = 0;
    play.roomCtx.status = 1;
    queueAndProcess();
    require(actors.empty(), "the actual arrival action cannot deliver until the room is loaded");
    play.roomCtx.status = 0;
    play.roomCtx.curRoom.segment = &play;
    play.msgCtx.msgMode = MSGMODE_TEXT_DISPLAYING;
    queueAndProcess();
    require(actors.empty(), "an active message still blocks the early starter");
    play.msgCtx.msgMode = MSGMODE_NONE;
    player.csAction = PLAYER_CSACTION_1;
    queueAndProcess();
    require(actors.empty(), "a separate scripted player action still blocks the early starter");
    player.csAction = PLAYER_CSACTION_NONE;
    sDenySpawn = true;
    queueAndProcess();
    require(actors.empty() && interactor.events.size() == 1 &&
                std::holds_alternative<GIEventNone>(interactor.currentEvent),
            "the early starter stays queued if native actor allocation fails");
    sDenySpawn = false;
    gSaveContext.screenScaleFlag = true;
    gSaveContext.screenScale = 800.0f;
    player.speedXZ = 4.0f;
    queueAndProcess();
    require(actors.size() == 1 && grantCount == 0 &&
                (actors.back()->actor.flags & ACTOR_FLAG_FREEZE_EXCEPTION),
            "starting check spawns during the safe walk-in and can update before the walk ends");
    tickItem(actors.back().get());
    require(grantCount==1 && grantFrame==1 && granted[0]==dekuCheck && firstVisible==1,
            "first startup check grants and appears on its first item update");
    queueAndProcess();
    require(actors.size()==2,"the second startup check can spawn while the first receipt is still visible");
    tickItem(actors.back().get());
    require(grantCount==2 && grantFrame==2 && granted[1]==songCheck,"the second starter grants on its first update");
    require(receiptMessages==0 && offers==0 && player.actor.freezeTimer==0 && player.speedXZ==4.0f && notifications==2,
            "starting awards retain feedback without a textbox, animated handoff, freeze, or change in movement");
    require(gSaveContext.screenScaleFlag && gSaveContext.screenScale==800.0f,
            "startup delivery leaves native viewport state unchanged");
    require(RANDO_SAVE_CHECKS[dekuCheck].obtained && RANDO_SAVE_CHECKS[songCheck].obtained,
            "both starting checks are recorded");
    queueAndProcess();
    require(actors.size()==2 && interactor.events.empty() && grantCount==2,
            "neither startup check queues again");
    std::puts("PASS: starter checks grant during Clock Town's walk-in while messages and actual cutscenes block");

    reset();
    play.sceneId = SCENE_CLOCKTOWER;
    play.roomCtx.curRoom.num = 0;
    play.roomCtx.curRoom.segment = &play;
    Player_StartMode_D(&play, &player);
    queueAndProcess();
    require(actors.empty() && interactor.events.size() == 1, "normal checks still wait for the arrival walk to finish");

    reset();play.msgCtx.msgMode=MSGMODE_TEXT_DISPLAYING;
    for(frame=1;frame<=9;++frame) queueAndProcess();
    require(actors.empty() && interactor.events.size()==1 && grantCount==0,"message blocks processing, not eligibility/one-event enqueue");
    play.msgCtx.msgMode=MSGMODE_NONE;player.csAction=PLAYER_CSACTION_1;
    for(;frame<=14;++frame) queueAndProcess();
    require(actors.empty() && interactor.events.size()==1,"blocking native cutscene retains queued event");
    player.csAction=PLAYER_CSACTION_NONE;play.transitionMode=TRANS_MODE_SETUP;
    queueAndProcess();require(actors.empty(),"native transition retains event");
    play.transitionMode=TRANS_MODE_OFF;queueAndProcess();
    require(actors.size()==1 && interactor.events.empty() && grantCount==0,"first unblocked processing spawns immediately");
    auto* item=actors.back().get();int parentStart=frame;
    for(int i=0;i<7;++i) tickItem(item);
    require(offers==7 && item->unk152==-1 && grantCount==0 && firstVisible==-1,"no parent: no countdown advance or visible/granted item");
    item->actor.parent=&player.actor;player.stateFlags1|=PLAYER_STATE1_400;
    tickItem(item);require(item->unk152==0 && grantCount==0,"first parent update initializes counter zero");
    int zeroFrame=frame;
    for(int i=0;i<19;++i) tickItem(item);
    require(item->unk152==19 && grantCount==0 && firstVisible==-1,"counter19 remains hidden and ungranted");
    tickItem(item);
    require(item->unk152==20 && grantCount==1 && firstVisible==frame && grantFrame==frame,"counter20 grants exactly once and shows item together");
    require(RANDO_SAVE_CHECKS[firstCheck].obtained && !RANDO_SAVE_CHECKS[firstCheck].eligible,"actual queue callback consumes eligible check");
    require(frame-zeroFrame==20,"post-zero counter delay is twenty item updates");
    for(int i=0;i<5;++i) tickItem(item);
    require(grantCount==1,"continued receipt animation cannot repeat grant");
    std::printf("TIMING: blocked message9 + cutscene5; first eligible event spawned immediately on unblock; parent wait7 offer updates; parent counter0 at%d; grant+visible at%d (+20); before-parent span%d\n",zeroFrame,grantFrame,zeroFrame-parentStart);

    reset();RANDO_SAVE_CHECKS[secondCheck].eligible=true;queueAndProcess();
    item=actors.back().get();
    for(int i=0;i<6;++i) {queueAndProcess();tickItem(item);}
    require(actors.size()==1 && interactor.events.empty() && queuedCheck==firstCheck,"second eligible check waits behind first ungranted check");
    item->actor.parent=&player.actor;player.stateFlags1|=PLAYER_STATE1_400;
    for(int i=0;i<21;++i) tickItem(item);
    require(grantCount==1 && granted[0]==firstCheck,"first grant consumes first check only");
    play.msgCtx.msgMode=MSGMODE_TEXT_DISPLAYING;queueAndProcess();
    require(interactor.events.size()==1 && actors.size()==1,"second check enqueues but active receipt message blocks spawn");
    play.msgCtx.msgMode=MSGMODE_NONE;queueAndProcess();
    require(actors.size()==2,"second check spawns when receipt/message gate clears");
    auto* second=actors.back().get();second->actor.parent=&player.actor;
    for(int i=0;i<21;++i) tickItem(second);
    require(grantCount==2 && granted[1]==secondCheck,"two serialized checks grant once each in order");
    queueAndProcess();require(actors.size()==2 && interactor.events.empty(),"obtained checks do not requeue");
    std::puts("PASS: two checks serialized; first check/receipt gate delays second; exactly one grant per check");

    reset();queueAndProcess();item=actors.back().get();
    item->actor.destroy(&item->actor,&play);
    require(interactor.events.size()==1 && std::holds_alternative<GIEventNone>(interactor.currentEvent),"ungranted destroyed actor requeues its event");
    queueAndProcess();require(actors.size()==2,"requeued event spawns replacement");
    second=actors.back().get();second->actor.parent=&player.actor;player.stateFlags1|=PLAYER_STATE1_400;
    for(int i=0;i<21;++i) tickItem(second);
    second->actor.destroy(&second->actor,&play);queueAndProcess();
    require(grantCount==1 && interactor.events.empty() && actors.size()==2,"granted destroyed actor cannot requeue duplicate");
    std::puts("PASS: interrupted pre-grant actor requeues; granted actor destruction does not duplicate");

    reset();skipLevel=1;queueAndProcess();item=actors.back().get();tickItem(item);
    require(grantCount==1 && firstVisible==1 && item->unk152==14,"overhead path grants+shows on first in-range update, then14 counter remains");
    std::puts("PASS: overhead control has no cutscene20 hold; production pacing unchanged");
#ifdef COMBO_BUILD
    for (bool overhead : { false, true }) {
        for (bool available : { false, true }) {
            TestPickupSound(RI_RUPEE_RED, RI_RUPEE_RED, ITEM_RUPEE_RED, PICKUP_SFX_RUPEE_RED, available, overhead);
            TestPickupSound(RI_JUNK, RI_RUPEE_GREEN, ITEM_RUPEE_GREEN, PICKUP_SFX_RUPEE_GREEN, available, overhead);
            TestPickupSound(RI_RECOVERY_HEART, RI_RECOVERY_HEART, ITEM_RECOVERY_HEART, PICKUP_SFX_HEART, available,
                            overhead);
            TestPickupSound(RI_DEKU_SEEDS, RI_DEKU_SEEDS, ITEM_NONE, PICKUP_SFX_AMMO, available, overhead);
        }
    }
    TestPickupSound(RI_BOMB_BAG_20, RI_BOMB_BAG_20, ITEM_BOMB_BAG_20, PICKUP_SFX_COUNT, true, false);
    std::puts("PASS: randomized overhead and held receipts use one authored sound, with stock and major-item fallback");
#endif
}
