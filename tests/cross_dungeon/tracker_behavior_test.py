#!/usr/bin/env python3
"""Compile the real read-only host bridge and tracker metadata/sort adapters, without ROM/UI runtime."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
ROOT = Path(__file__).resolve().parents[2]
p = argparse.ArgumentParser()
p.add_argument('--source-root', type=Path, default=ROOT)
p.add_argument('--sanitize', action='store_true')
a = p.parse_args()
ui = (a.source_root/'soh/soh/Enhancements/randomizer/randomizer_entrance_tracker.cpp').read_text()
header = (ROOT/'soh/soh/Enhancements/randomizer/randomizer_entrance_tracker.h').read_text()
mm_ui = (a.source_root/'mm/2s2h/Rando/EntranceTracker.cpp').read_text()
mm_names = mm_ui[mm_ui.index('std::string MmArrivalName(' if 'std::string MmArrivalName(' in mm_ui
                            else 'std::string ArrivalName('):mm_ui.index('std::vector<Row> BuildRows(')]
has_markers = 'std::string DiscoveredShuffledEntranceDestination(' in ui
mm_markers = (mm_ui[mm_ui.index('bool HasShuffledEntranceRoutes()'):mm_ui.index('void Window::DrawElement()')]
              if has_markers else '')
mm_bridge = mm_ui[mm_ui.index('extern "C" COMBO_EXPORT const char* MM_GetEntranceTrackerDestinationLabel'):mm_ui.rindex('#endif')]
assert ui.count('IsEntranceDiscovered(entrance.index)') == 2
assert 'IsEntranceDiscovered(entrance.override)' not in ui
if 'trackerSeedRevision != Combo_SOH_TrackerSeedRevision()' in ui:
    draw = ui[ui.index('void EntranceTrackerWindow::DrawElement()'):]
    assert draw.index('InitEntranceTrackingData();') < draw.index('GroupEntranceCounts')
host = (ROOT/'combo/rando/CrossDungeonOotRuntime.inc.h').read_text()
types = header[header.index('typedef enum {'):header.index('static std::map<int32_t, const char*> windowType')]
bridge = host[host.index('// Read-only tracker bridge.'):host.index('extern "C" int Combo_SOH_CrossBossEnabled')]
has_category_filter = 'static Category ClassifyEntrance(' in ui
category_helpers = (ui[ui.index('static Category ClassifyEntrance('):ui.index('// Every destination consumer')]
                    if has_category_filter else '')
if 'static const EntranceData* GetDestinationData' in ui:
    metadata = ui[ui.index('// Every destination consumer'):ui.index('void LoadFromPreset(')]
    sorting = ui[ui.index('static void SortNativeEntranceListByType('):ui.index('s16 GetLastEntranceOverride()')]
    initialization = ui[ui.index('void InitEntranceTrackingData()'):ui.index('void EntranceTrackerSettingsWindow::DrawElement()')]
else:
    # Execute the old raw-metadata behavior against the exact failing scenario.
    metadata = 'const EntranceData* GetDestinationData(const EntranceOverride& e) { return GetEntranceData(e.override); }'
    sorting = ''
    initialization = ''
source = r'''
#include "combo/rando/CrossDungeonTracker.h"
#include "combo/rando/EntranceTrackerFilter.h"
#include "mm/2s2h/Rando/EntranceTrackerNames.h"
#include "mm/2s2h/Rando/EntranceTrackerDiscovery.h"
#include <array>
#include <cassert>
#include <cctype>
#include <iostream>
#include <cstring>
enum {
#define DEFINE_ENTRANCE(name, ...) name,
#include "soh/include/tables/entrance_table.h"
#undef DEFINE_ENTRANCE
};
#include "combo/rando/CrossEntranceOotShops.h"
using namespace ComboRando::CrossDungeon;
using ComboRando::EntranceTrackerFilter::Category;
using s16 = int16_t; using u8 = uint8_t; using u16 = uint16_t;
constexpr int ENTRANCE_OVERRIDES_MAX_COUNT = 1024;
struct EntranceOverride { int16_t type, index, destination, override, overrideDestination; };
static bool combined = true, randoActive = true;
#define IS_RANDO randoActive
bool Combo_IsCombinedGame() { return combined; }
struct FixtureMmRandoSave {
 uint16_t discoveredEntrances[32]{};
 uint16_t discoveredEntranceCount = 0;
};
static struct { struct { struct { FixtureMmRandoSave rando; } shipSaveInfo; } save; } gSaveContext;
namespace ComboSoloMmOverworld {
int32_t Canonicalize(int32_t index) { return index == 0x406 ? 0x405 : index; }
}
namespace ComboCrossOotRuntime {
RuntimeState state(0);
std::vector<Dungeon> trackerCatalogue;
uint64_t trackerRevision = 0;
std::optional<RuntimeState::Transition> pending;
CheckpointState checkpoint;
}
''' + bridge + types + r'''
static const EntranceData data[] = {
 {0x88,-1,{},"Zoras Fountain","Ice Cavern",ENTRANCE_GROUP_ZORAS_FOUNTAIN,ENTRANCE_GROUP_ZORAS_FOUNTAIN,ENTRANCE_TYPE_DUNGEON,"ice",1},
 {0x8,-1,{},"Gerudo Fortress","Gerudo Training Ground",ENTRANCE_GROUP_GERUDO_FORTRESS,ENTRANCE_GROUP_GERUDO_FORTRESS,ENTRANCE_TYPE_DUNGEON,"gtg",1},
 {0x165,0x24a,{},"Death Mountain Crater","Fire Temple",ENTRANCE_GROUP_DEATH_MOUNTAIN_CRATER,ENTRANCE_GROUP_DEATH_MOUNTAIN_CRATER,ENTRANCE_TYPE_DUNGEON,"fire",1},
 {0x3d4,0x88,{},"Ice Cavern","Zoras Fountain",ENTRANCE_GROUP_ZORAS_FOUNTAIN,ENTRANCE_GROUP_ZORAS_FOUNTAIN,ENTRANCE_TYPE_DUNGEON,"ice exit",0},
 {ENTR_POTION_SHOP_MARKET_0,ENTR_MARKET_DAY_OUTSIDE_POTION_SHOP,{},"Market","Potion Shop",ENTRANCE_GROUP_MARKET,ENTRANCE_GROUP_MARKET,ENTRANCE_TYPE_INTERIOR,"",1},
 {ENTR_MARKET_DAY_OUTSIDE_POTION_SHOP,ENTR_POTION_SHOP_MARKET_0,{},"Potion Shop","Market",ENTRANCE_GROUP_MARKET,ENTRANCE_GROUP_MARKET,ENTRANCE_TYPE_INTERIOR,"",0},
 {ENTR_TREASURE_BOX_SHOP_0,ENTR_MARKET_DAY_OUTSIDE_TREASURE_BOX_SHOP,{},"Market","Treasure Box Shop",ENTRANCE_GROUP_MARKET,ENTRANCE_GROUP_MARKET,ENTRANCE_TYPE_INTERIOR,"",1},
 {ENTR_ZORA_SHOP_0,-1,{},"Zora's Domain","Zora Shop",ENTRANCE_GROUP_ZORAS_DOMAIN,ENTRANCE_GROUP_ZORAS_DOMAIN,ENTRANCE_TYPE_INTERIOR,"",1},
 {0x701,-1,{},"Hyrule Field","Hyrule Field Grotto",ENTRANCE_GROUP_HYRULE_FIELD,ENTRANCE_GROUP_HYRULE_FIELD,ENTRANCE_TYPE_GROTTO,"",1}};
const EntranceData* GetEntranceData(s16 index) { for(const auto& d:data) if(d.index==index) return &d; return nullptr; }
bool Entrance_EntranceIsNull(const EntranceOverride* e) {return e->index==0 && e->override==0 && e->destination==0;}
constexpr int MAX_ENTRANCE_RANDO_USED_INDEX = 0x0820;
constexpr int ENTRANCE_GROTTO_LOAD_START = 0x0700;
static std::set<s16> discoveredOot;
static std::map<s16,s16> nativeOverrides, grottoOverrides;
EntranceOverride* Randomizer_GetEntranceOverrides();
extern "C" int Combo_SOH_CrossDungeonRuntimeEnabled() { return combined && ComboCrossOotRuntime::state.Enabled(); }
bool IsEntranceDiscovered(s16 index) { return discoveredOot.contains(index); }
s16 Entrance_GetOverride(s16 index) { return nativeOverrides.contains(index) ? nativeOverrides.at(index) : index; }
s16 Grotto_GetLogicalOverride(s16 index) { return grottoOverrides.contains(index) ? grottoOverrides.at(index) : index; }
extern "C" const char* MM_GetEntranceTrackerDestinationLabel(int32_t entrance);
#ifdef FIXTURE_TRACKER_CATEGORIES
extern "C" const char* SOH_GetEntranceTrackerDestinationLabel(int32_t entrance);
extern "C" int MM_IsEntranceTrackerShop(int32_t entrance);
extern "C" int SOH_GetEntranceTrackerCategory(int32_t entrance);
#endif
#define COMBO_EXPORT
void* Combo_ResolveSym(const char* owner, const char* symbol) {
#ifdef FIXTURE_TRACKER_CATEGORIES
 if (std::strcmp(symbol, "SOH_GetEntranceTrackerDestinationLabel") == 0) {
     assert(std::strcmp(owner, "soh") == 0);
     return reinterpret_cast<void*>(&SOH_GetEntranceTrackerDestinationLabel);
 }
 if (std::strcmp(symbol, "MM_IsEntranceTrackerShop") == 0) {
     assert(std::strcmp(owner, "2ship") == 0);
     return reinterpret_cast<void*>(&MM_IsEntranceTrackerShop);
 }
 if (std::strcmp(symbol, "SOH_GetEntranceTrackerCategory") == 0) {
     assert(std::strcmp(owner, "soh") == 0);
     return reinterpret_cast<void*>(&SOH_GetEntranceTrackerCategory);
 }
#endif
 assert(std::strcmp(owner, "2ship") == 0);
 assert(std::strcmp(symbol, "MM_GetEntranceTrackerDestinationLabel") == 0);
 return reinterpret_cast<void*>(&MM_GetEntranceTrackerDestinationLabel);
}
namespace fmt {
std::string format(const char*, int32_t) { return "Entrance 0x0000"; }
}
namespace Rando::Logic {
struct Region { const char* name; int sceneId; };
std::map<int32_t, Region> Regions;
int32_t GetRegionIdFromEntrance(int32_t entrance) { return entrance; }
}
const char* Ship_GetSceneName(int scene) {
 if (scene == 1) return "Swamp Spider House";
 if (scene == 2) return "Pirates' Fortress Moat";
 if (scene == 3) return "Secret Shrine";
 return "Unknown";
}
namespace ComboCrossMmCatalogue {
struct Interior { int32_t entrance, exit; InteriorKind kind; };
const std::array<Interior, 1>& Interiors() {
 static constexpr std::array<Interior, 1> entries = {{ {0x405, 0x202, InteriorKind::ShopDoor} }};
 return entries;
}
}
namespace Rando::EntranceTracker {
RuntimeState mmState(1);
const RuntimeState& GetRuntime(uint64_t& revision) { revision = 0; return mmState; }
std::string PortalSourceName(const Dungeon& portal) {
 return portal.id == "mm:interior:zora_hall_rooms:5" ? "Zora Hall Shop" : "";
}
''' + mm_names + mm_markers + '\n}\n' + mm_bridge + r'''
''' + category_helpers + metadata + r'''
constexpr int RSK_SHUFFLE_ENTRANCES=0;
struct FixtureShuffler { std::array<EntranceOverride,ENTRANCE_OVERRIDES_MAX_COUNT> entranceOverrides{}; };
FixtureShuffler fixture;
EntranceOverride* Randomizer_GetEntranceOverrides() { return fixture.entranceOverrides.data(); }
namespace Rando { struct Context { static Context* GetInstance() {static Context c;return &c;} FixtureShuffler* GetEntranceShuffler() {return &fixture;} }; }
struct Randomizer { bool enabled=true; int GetRandoSettingValue(int) {return enabled;} };
Randomizer randomizer;
struct Globals { Randomizer* gRandomizer=&randomizer; };
namespace OTRGlobals { Globals globals; Globals* Instance=&globals; }
EntranceTrackingData gEntranceTrackingData{};
EntranceOverride srcListSortedByArea[ENTRANCE_OVERRIDES_MAX_COUNT]{}, destListSortedByArea[ENTRANCE_OVERRIDES_MAX_COUNT]{}, srcListSortedByType[ENTRANCE_OVERRIDES_MAX_COUNT]{}, destListSortedByType[ENTRANCE_OVERRIDES_MAX_COUNT]{};
#define ARRAY_COUNT(x) (sizeof(x)/sizeof((x)[0]))
const auto& entranceData=data;
static const EntranceOverride emptyOverride{};
''' + sorting + initialization + r'''
int main() {
 using namespace ComboCrossOotRuntime;
 trackerCatalogue = {{"oot:gtg",{0,8},{0,0x3a8},{0,0x3d4}},
 {"oot:fire",{0,0x165},{0,0x24a},{0,0x3d4}},
 {"mm:pirates-fortress",{1,0x165},{1,0x200},{1,0x201}}};
 using Rando::EntranceTracker::mmState;
 mmState.Install(Encode(trackerCatalogue,{1,2,0}));
 Rando::Logic::Regions[0x165] = {"Pirates' Fortress Moat",2};
 state.Install(Encode(trackerCatalogue,{1,2,0}));
 EntranceOverride ice{0,0x88,0,8,0}, fire{0,0x165,0,0x165,0}, exit{0,0x24a,0,8,0};
 const auto iceNative = ice;
 checkpoint.Load(0x88);
 pending = state.Lookup(Phase::AfterNative,0x165);
 const auto pendingTo = pending->to;
 assert(state.QueueArrival(8));
 auto* shown = GetDestinationData(ice);
 assert(shown && shown->destination == "Fire Temple");
 assert(shown->dstGroup == ENTRANCE_GROUP_DEATH_MOUNTAIN_CRATER);
 assert(shown->metaTag.find("fire") != std::string::npos);
 assert(GetDestinationData(exit)->destination == "Zoras Fountain");
 assert(GetDestinationData(fire)->destination == "MM Pirates' Fortress Moat");
 assert(GetDestinationData(fire)->reverseIndex == -1);
 assert(GetDestinationData(fire)->dstGroup == ENTRANCE_GROUP_MM);
 for (int i=0;i<100;++i) { GetDestinationData(ice); GetDestinationData(fire); }
 assert(checkpoint.Saved()==0x88 && pending->to==pendingTo);
 assert(state.ConsumeArrival()==8);
 assert(std::memcmp(&ice,&iceNative,sizeof(ice))==0);
 combined=false;
 assert(GetDestinationData(ice)->destination=="Gerudo Training Ground");
 combined=true;
 state.Install(nullptr);trackerCatalogue.clear();++trackerRevision;
 assert(GetDestinationData(ice)->destination=="Gerudo Training Ground");
 state.Install(Encode({{"oot:gtg",{0,8},{0,0x3a8},{0,0x3d4}},
 {"mm:pirates-fortress",{1,0x165},{1,0x200},{1,0x201}}},{1,0}));
 trackerCatalogue={{"oot:gtg",{0,8},{0,0x3a8},{0,0x3d4}},
 {"mm:pirates-fortress",{1,0x165},{1,0x200},{1,0x201}}};++trackerRevision;
 assert(GetDestinationData(ice)->destination=="MM Pirates' Fortress Moat");
 EntranceOverride unknown{0,0x555,0,0x703,0};
 assert(GetDestinationData(unknown));
 assert(GetDestinationData(unknown)->destination.find("unknown")!=std::string::npos);
 Dungeon ootShop{"oot:potion",{0,0x87},{0,0x120},{0,0x120}};
 Dungeon mmShop{"mm:interior:zora_hall_rooms:5",{1,0x405},{1,0x202},{1,0x202}};
 ootShop.pool = mmShop.pool = Pool::Shop;
 trackerCatalogue = {ootShop,mmShop};
 state.Install(Encode(trackerCatalogue,{1,0}));
 mmState.Install(Encode(trackerCatalogue,{1,0}));
 assert(GetDestinationData({0,0x87,0,0x87,0})->destination=="MM Zora Hall Shop");
#ifdef FIXTURE_TRACKER_CATEGORIES
 using ComboRando::EntranceTrackerFilter::Matches;
 assert(ClassifyEntrance(*GetEntranceData(ENTR_POTION_SHOP_MARKET_0)) == Category::Shop);
 assert(ClassifyEntrance(*GetEntranceData(ENTR_MARKET_DAY_OUTSIDE_POTION_SHOP)) == Category::Shop);
 assert(ClassifyEntrance(*GetEntranceData(ENTR_TREASURE_BOX_SHOP_0)) == Category::None);
 assert(ClassifyEntrance(*shown) == Category::Dungeon);
 const auto* shop = GetDestinationData({0,0x87,0,0x87,0});
 assert(ClassifyEntrance(*shop) == Category::Shop);
 trackerCatalogue[0].pool = trackerCatalogue[1].pool = Pool::Interior;
 state.Install(Encode(trackerCatalogue,{1,0}));
 assert(ClassifyEntrance(*GetDestinationData({0,0x87,0,0x87,0})) == Category::Shop);
 assert(Rando::EntranceTracker::ArrivalCategory({0,ENTR_POTION_SHOP_MARKET_0},trackerCatalogue) == Category::Shop);
 assert(Matches(Category::None, Category::None, Category::None));
 assert(Matches(Category::Dungeon, Category::Dungeon, Category::None));
 assert(Matches(Category::Shop, Category::Dungeon, Category::Shop));
 assert(!Matches(Category::Shop, Category::Dungeon, Category::None));
 assert(!Matches(Category::Dungeon, Category::None, Category::None));
#endif

 trackerCatalogue = {
  {"oot:0",{0,0},{0,0x209},{0,0x209}},
  {"oot:40",{0,0x28},{0,0x221},{0,0x221}},
  {"mm:swamp-spider-house",{1,0x4800},{1,0x8480},{1,0x8480}},
  {"mm:secret-shrine",{1,0xba00},{1,0x20c0},{1,0x20c0}},
  {"mm:pirates-fortress",{1,0x165},{1,0x200},{1,0x201}}};
 auto crossSeed = Encode(trackerCatalogue,{2,3,4,0,1});
 state.Install(crossSeed);
 mmState.Install(crossSeed);
 Rando::Logic::Regions = {{0x4800,{"Entrance",1}}, {0xba00,{"Entrance",3}}, {0x165,{"Lower",2}}};
 assert(GetDestinationData({0,0,0x209,0x28,0x221})->destination=="MM Secret Shrine");
 assert(GetDestinationData({0,0,0x209,0,0x209})->destination=="MM Swamp Spider House");
 assert(Rando::EntranceTracker::ArrivalName({1,0x165},trackerCatalogue)=="Pirates' Fortress Moat");
 assert(Rando::EntranceTracker::ArrivalName({1,0x4800},trackerCatalogue)=="Swamp Spider House");
 Rando::Logic::Regions.clear();
 assert(!MM_GetEntranceTrackerDestinationLabel(0xba00));
 assert(GetDestinationData({0,0,0x209,0x28,0x221})->destination=="MM Secret Shrine");
#ifdef FIXTURE_ENTRANCE_MARKERS
 Dungeon zoraShop{"oot:zora-shop",{0,ENTR_ZORA_SHOP_0},{0,0x120},{0,0x120}};
 Dungeon tradingPost{"mm:interior:trading_post:0",{1,0x405},{1,0x202},{1,0x202}};
 zoraShop.pool = tradingPost.pool = Pool::Shop;
 mmState.Install(Encode({zoraShop,tradingPost},{1,0}));
 const auto mmMarker = Rando::EntranceTracker::DiscoveredShuffledEntranceDestination;
 assert(mmMarker(0x405).empty());
 Rando::EntranceTracker::Discover(gSaveContext.save.shipSaveInfo.rando,0x405);
 assert(mmMarker(0x405)=="Zora Shop");
 assert(mmMarker(0x406).empty()); // Alias is only active in solo MM.
 Dungeon localZoraShop{"mm:interior:zora_hall_rooms:5",{1,0x420},{1,0x480},{1,0x480}};
 localZoraShop.pool = Pool::Shop;
 mmState.Install(Encode({localZoraShop,tradingPost},{1,0}));
 combined = false;
 assert(mmMarker(0x406)=="Zora Hall Shop");
 combined = true;
 mmState.Install(Encode({zoraShop,tradingPost},{0,1}));
 assert(mmMarker(0x405).empty()); // A visible doorway must actually be remapped.

 trackerCatalogue = {ootShop,mmShop};
 auto shopSeed = Encode(trackerCatalogue,{1,0});
 state.Install(shopSeed);
 mmState.Install(shopSeed);
 assert(DiscoveredShuffledEntranceDestination(0x87).empty());
 discoveredOot.insert(0x87);
 assert(DiscoveredShuffledEntranceDestination(0x87)=="Zora Hall Shop");

 state.Install(nullptr);
 discoveredOot.insert(0x88);
 nativeOverrides[0x88]=0x701;
 grottoOverrides[0x701]=ENTR_ZORA_SHOP_0;
 assert(DiscoveredShuffledEntranceDestination(0x88)=="Hyrule Field Grotto");
 assert(DiscoveredShuffledEntranceDestination(0x701).empty());
 discoveredOot.insert(0x701);
 assert(DiscoveredShuffledEntranceDestination(0x701)=="Zora Shop");
 assert(DiscoveredShuffledEntranceDestination(0xFFFF).empty());
 randoActive = false;
 assert(!HasShuffledEntranceRoutes() && !Rando::EntranceTracker::HasShuffledEntranceRoutes());
#endif
 std::cout << "tracker host/UI metadata and world markers passed\n";
}
'''
# Sorting coverage uses the exact production adapter; baseline has no adapter and
# the failing destination assertion above is the red regression.
if sorting:
    source = source.replace(' assert(GetDestinationData(ice)->destination=="Gerudo Training Ground");\n state.Install', ' InitEntranceTrackingData(); assert(gEntranceTrackingData.EntranceCount==1);\n assert(GetDestinationData(ice)->destination=="Gerudo Training Ground");\n state.Install')
    source = source.replace(' combined=false;', '''

 fixture.entranceOverrides[0]=ice;
 const auto nativeRows=fixture.entranceOverrides;
 InitEntranceTrackingData();
 assert(gEntranceTrackingData.GroupEntranceCounts[ENTRANCE_DESTINATION_AREA][ENTRANCE_GROUP_DEATH_MOUNTAIN_CRATER]>=1);
 assert(gEntranceTrackingData.GroupEntranceCounts[ENTRANCE_DESTINATION_AREA][ENTRANCE_GROUP_MM]>=1);
 assert(gEntranceTrackingData.EntranceCount>1); // Cross-only identity rows.
 assert(std::memcmp(fixture.entranceOverrides.data(),nativeRows.data(),sizeof(nativeRows))==0);
 assert(trackerSeedRevision==Combo_SOH_TrackerSeedRevision());
 for(int i=0;i<ENTRANCE_OVERRIDES_MAX_COUNT;++i)
     fixture.entranceOverrides[i]={0,static_cast<int16_t>(2000+i),-1,static_cast<int16_t>(2000+i),-1};
 InitEntranceTrackingData();
 assert(gEntranceTrackingData.EntranceCount==ENTRANCE_OVERRIDES_MAX_COUNT);
 size_t total=0;
 for(auto count:gEntranceTrackingData.GroupEntranceCounts[ENTRANCE_DESTINATION_AREA]) total+=count;
 assert(total==ENTRANCE_OVERRIDES_MAX_COUNT);
 fixture.entranceOverrides=nativeRows;
 EntranceOverride rows[ENTRANCE_OVERRIDES_MAX_COUNT]{};
 rows[0]=fire;rows[1]=ice;
 SortEntranceListByArea(rows,1);
 assert(rows[0].index==ice.index && rows[1].index==fire.index);
 SortEntranceListByType(rows,1);
 assert(rows[0].index==ice.index && rows[1].index==fire.index);
 assert(checkpoint.Saved()==0x88 && pending->to==pendingTo);
 assert(std::memcmp(&ice,&iceNative,sizeof(ice))==0);
 combined=false;''')
with tempfile.TemporaryDirectory() as tmp:
    cpp = Path(tmp)/'tracker.cpp'; exe = Path(tmp)/'tracker'
    cpp.write_text(source)
    includes = [ROOT, ROOT.parent/'build-deps/usr/include']
    flags = ['-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie'] if a.sanitize else []
    if has_category_filter:
        flags.append('-DFIXTURE_TRACKER_CATEGORIES')
    if has_markers:
        flags.append('-DFIXTURE_ENTRANCE_MARKERS')
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++20','-DCOMBO_BUILD',*flags,*[f'-I{x}' for x in includes],str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
