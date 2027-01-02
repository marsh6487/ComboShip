#!/usr/bin/env python3
"""Exercise production weather eligibility and wetness accumulation with a stub scene."""
import os
import subprocess
import tempfile
from pathlib import Path

from run_gfx_triangle_run_tests import function

ROOT = Path(__file__).resolve().parents[2]
play = (ROOT / "soh/src/code/z_play.c").read_text()
rain_file = ROOT / "soh/soh/Enhancements/audio/GlobalOutdoorRain.cpp"
rain = rain_file.read_text()
fixture = r'''
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include "mods/surface_wetness_state.h"
#include "fast/FieldSurfaceMaterial.h"
#include "render/FieldWetContactHost.h"
#include "soh/Enhancements/audio/GlobalOutdoorRain.h"
using s32=int;
using u8=uint8_t;
enum {
    SCENE_MARKET_ENTRANCE_DAY, SCENE_MARKET_ENTRANCE_NIGHT,
    SCENE_MARKET_DAY, SCENE_MARKET_NIGHT, SCENE_BACK_ALLEY_DAY, SCENE_BACK_ALLEY_NIGHT,
    SCENE_MARKET_ENTRANCE_RUINS, SCENE_MARKET_RUINS, SCENE_ZORAS_DOMAIN, SHOP,
    SCENE_GERUDO_FORTRESS, SCENE_DEATH_MOUNTAIN_TRAIL, SCENE_DESERT_COLOSSUS,
    GAMEMODE_NORMAL
};
struct PlayState {
    int sceneNum;
    struct { int indoors=1; u8 unk_EE[4]{}; } envCtx;
    struct { unsigned frames=0; } state;
    struct { int state=0,debugState=0; } pauseCtx;
    struct { struct { int num=0; } curRoom; } roomCtx;
};
#include "mods/market_weather.h"
struct { int gameMode=GAMEMODE_NORMAL; } gSaveContext;
struct { int unk_14C=0; } cam;
#define GET_ACTIVE_CAM(p) (&cam)
#define GET_PLAYER(p) (p)
#define CVAR_AUDIO(n) n
#define CVAR_ENHANCEMENT(n) n
bool wetness=true, buildings=false, persistent=true, frozen=false;
int CVarGetInteger(const char* name,int fallback) {
    if (!strcmp(name,"GlobalOutdoorRain")) return persistent;
    if (!strcmp(name,"DynamicSurfaceWetness")) return wetness;
    if (!strcmp(name,FIELD_WET_BUILDINGS_CVAR)) return buildings;
    return fallback;
}
bool FieldGrass_InScene(int) { return false; }
int SeasonWeather_SeasonForPlay(PlayState*) { return -1; }
bool SeasonScene_IsWaterScrollFrozen(PlayState*) { return frozen; }
static OotSurfaceWetnessState sSurfaceWetness{};
static FieldWetContactState sWetContact{};
static bool sScriptedRain=false,sOwnsDensity=false;
static GlobalOutdoorRainSource sRainSource=GlobalOutdoorRainSource::None;
static GlobalOutdoorRainCycle sCycle{};
static int sLastMode=-1;
constexpr int kFramesPerSecond=20,kRainDensity=25;
constexpr float kFadeStep=1.f/kFramesPerSecond;
int RandomInitialDryFrames(){return 20;}
int RandomDryFrames(){return 20;}
int RandomSustainFrames(){return 20;}
void GlobalOutdoorRain_Reset(){
    sRainSource=GlobalOutdoorRainSource::None; sLastMode=-1;
    sCycle={GlobalOutdoorRainPhase::Dry,0,0.f};
    OotSurfaceWetness_Reset(&sSurfaceWetness);
    FieldWetContact_Reset(&sWetContact);
}
void GlobalOutdoorRain_Resolve(PlayState*) {}
void UpdateLightning(PlayState*,bool,bool) {}
void UpdateOvercast(PlayState*,bool,bool outdoor) { assert(!outdoor); }
void PlayRainLoop(float) {}
'''
for name in ("SurfaceWetness_Urban", "SurfaceWetness_Damp", "BuildingWetness_Enabled", "SurfaceWetness_Enabled", "SurfaceWetness_Update"):
    fixture += function(play, name)
fixture += function(rain, "GlobalOutdoorRain_Update")
fixture += r'''
int main(){
    for (int scene=SCENE_MARKET_ENTRANCE_DAY;scene<=SCENE_BACK_ALLEY_NIGHT;scene++){
        GlobalOutdoorRain_Reset();
        PlayState p{scene};
        for(unsigned i=1;i<=180;i++){
            p.state.frames=i;
            GlobalOutdoorRain_Update(&p);
            p.envCtx.unk_EE[1]=p.envCtx.unk_EE[0]; // simulate density reaching target
            SurfaceWetness_Update(&p);
        }
        assert(p.envCtx.indoors==1 && p.envCtx.unk_EE[0]==25);
        assert((OotSurfaceWetness_Packet(&sSurfaceWetness)&255)==255);
    }
    for(int scene : {SCENE_MARKET_ENTRANCE_RUINS,SCENE_MARKET_RUINS,SHOP}){
        GlobalOutdoorRain_Reset();
        PlayState p{scene};
        assert(!SurfaceWetness_Enabled(&p));
        GlobalOutdoorRain_Update(&p);
        assert(p.envCtx.unk_EE[0]==0);
    }
    GlobalOutdoorRain_Reset();
    PlayState p{SCENE_ZORAS_DOMAIN};
    for(unsigned i=1;i<=1400;i++){
        p.state.frames=i;
        p.envCtx.unk_EE[1]=(i>=120 && i<301)?30:0;
        SurfaceWetness_Update(&p);
        const unsigned packet=OotSurfaceWetness_Packet(&sSurfaceWetness);
        assert((packet&255)==179 && (packet>>8)==(p.envCtx.unk_EE[1]?255:0));
    }
    wetness=false; p.state.frames++; SurfaceWetness_Update(&p);
    assert(OotSurfaceWetness_Packet(&sSurfaceWetness)==0);
    wetness=true; frozen=true; p.state.frames++; SurfaceWetness_Update(&p);
    assert(OotSurfaceWetness_Packet(&sSurfaceWetness)==0);
    frozen=false; wetness=false; buildings=true; GlobalOutdoorRain_Reset();
    PlayState city{SCENE_MARKET_DAY};
    for(unsigned i=1;i<=180;i++){ city.state.frames=i; city.envCtx.unk_EE[1]=25; SurfaceWetness_Update(&city); }
    assert(BuildingWetness_Enabled(&city) && !SurfaceWetness_Enabled(&city));
    assert((OotSurfaceWetness_Packet(&sSurfaceWetness)&255)>0);
    PlayState shop{SHOP}; assert(!BuildingWetness_Enabled(&shop));
    for (int scene : {SCENE_GERUDO_FORTRESS, SCENE_DEATH_MOUNTAIN_TRAIL, SCENE_DESERT_COLOSSUS}) {
        GlobalOutdoorRain_Reset();
        PlayState outdoor{scene};
        outdoor.envCtx.indoors=0;
        assert(BuildingWetness_Enabled(&outdoor) && !SurfaceWetness_Enabled(&outdoor));
        wetness=true; assert(SurfaceWetness_Enabled(&outdoor)); wetness=false;
        for(unsigned i=1;i<=180;i++){ outdoor.state.frames=i; outdoor.envCtx.unk_EE[1]=25; SurfaceWetness_Update(&outdoor); }
        assert((OotSurfaceWetness_Packet(&sSurfaceWetness)&255)>0);
        outdoor.envCtx.indoors=1; assert(!BuildingWetness_Enabled(&outdoor));
        outdoor.envCtx.indoors=0; buildings=false; assert(!BuildingWetness_Enabled(&outdoor)); buildings=true;
    }
    for(int scene=SCENE_MARKET_ENTRANCE_DAY;scene<=SCENE_BACK_ALLEY_NIGHT;scene++){
        PlayState market{scene}; assert(BuildingWetness_Enabled(&market));
    }
    puts("PASS building-only rain accumulation beyond grass list; six Market variants, indoor and toggle exclusion");
    puts("PASS six indoor-lit Market weather modes; shops and ruins excluded; constant Domain film, rain, freeze and off");
}
'''
fixture = "#include <initializer_list>\n" + fixture
with tempfile.TemporaryDirectory(prefix="market-domain-") as tmp:
    src = Path(tmp)/"test.cpp"
    src.write_text(fixture)
    out = Path(tmp)/"test"
    subprocess.run([os.environ.get("CXX","c++"),"-std=c++20","-O1","-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all","-fno-pie","-no-pie","-DGLOBAL_OUTDOOR_RAIN_TEST",
                    "-I"+str(ROOT/"soh"),"-I"+str(ROOT/"combo"),"-I"+str(ROOT/"libultraship/include"),str(src),str(rain_file),"-o",str(out)],check=True)
    subprocess.run([str(out)],check=True,env={**os.environ,"ASAN_OPTIONS":"detect_leaks=0"})
