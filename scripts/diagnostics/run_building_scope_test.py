#!/usr/bin/env python3
"""Compile exact MM rain-exposure and independent building/ground predicates."""
import os
from pathlib import Path
import subprocess
import tempfile
from run_gfx_triangle_run_tests import function

ROOT = Path(__file__).resolve().parents[2]
weather = (ROOT / "mm/2s2h/Enhancements/Audio/MMWeather.cpp").read_text().replace('extern "C" ', "")
host = (ROOT / "mm/2s2h/Enhancements/Graphics/MMWetSurface.c").read_text()
fixture = r'''
#include <cassert>
#include <cstring>
#include <cstdio>
#include "fast/FieldSurfaceMaterial.h"
#define MM_WET_SURFACE_CVAR "ground"
enum { SKYBOX_NONE, SKYBOX_NORMAL_SKY, SKYBOX_2, SKYBOX_3, SCENE_SONCHONOIE, SCENE_TOWN,
       SCENE_33ZORACITY, SCENE_31MISAKI, SCENE_35TAKI, SCENE_CASTLE, SCENE_KAIZOKU, SCENE_OKUJOU,
       SCENE_INSIDETOWER, SCENE_FOREST, CAM_STATE_UNDERWATER=1, NUM_CAMS=4,
       GAMEMODE_NORMAL=0, GAMEOVER_INACTIVE=0, TRANS_TRIGGER_OFF=0, TRANS_MODE_OFF=0, CS_STATE_IDLE=0 };
struct Camera { int stateFlags=0; } camera;
struct PlayState {
    int sceneId=SCENE_TOWN, skyboxId=SKYBOX_NORMAL_SKY, activeCamId=0;
    Camera* cam=&camera;
    struct Room { int num=0; };
    struct { Room curRoom; } roomCtx;
    struct { bool skyboxDisabled=false; } envCtx;
    struct { int state=0; } gameOverCtx,csCtx;
    int transitionTrigger=0, transitionMode=0, soaringCsOrSoTCsPlaying=0;
};
struct { int gameMode=0,fileNum=0,sceneLayer=0; struct { int cutsceneIndex=0; } save; } gSaveContext;
#define GET_ACTIVE_CAM(p) ((p)->cam)
bool ComboOpeningForest_IsExploration(const PlayState* p) { return p->sceneId==SCENE_FOREST; }
bool ComboSoloForest_IsMmVisit(int,int,int,int,int,int) { return false; }
bool MMFieldEffects_IsOutdoorScene(int s){return s==SCENE_TOWN||s==SCENE_31MISAKI||s==SCENE_35TAKI;}
bool buildings=true,ground=false;
int CVarGetInteger(const char* name,int fallback){
    if (!strcmp(name,FIELD_WET_BUILDINGS_CVAR)) return buildings;
    if (!strcmp(name,MM_WET_SURFACE_CVAR)) return ground;
    return fallback;
}
'''
for name in ("OutdoorEligible", "MMWeather_IsRainExposed"):
    fixture += function(weather, name)
for name in ("NaturallyDamp", "EligibleForContext", "Eligible", "BuildingEligible"):
    fixture += function(host, name)
fixture += r'''
int main(){
    PlayState p{};
    for (int scene : {SCENE_TOWN, SCENE_CASTLE, SCENE_KAIZOKU, SCENE_OKUJOU, SCENE_31MISAKI, SCENE_35TAKI}) {
        p.sceneId=scene; assert(BuildingEligible(&p)&&!Eligible(&p));
        ground=true; assert(Eligible(&p) && EligibleForContext(&p,0)); ground=false;
        p.envCtx.skyboxDisabled=true; assert(!BuildingEligible(&p)); p.envCtx.skyboxDisabled=false;
        buildings=false; assert(!BuildingEligible(&p)); buildings=true;
        p.transitionMode=1; assert(!BuildingEligible(&p)); p.transitionMode=0;
        camera.stateFlags=CAM_STATE_UNDERWATER; assert(!BuildingEligible(&p)); camera.stateFlags=0;
        p.roomCtx.curRoom.num=-1; assert(!BuildingEligible(&p)); p.roomCtx.curRoom.num=0;
    }
    p.sceneId=SCENE_SONCHONOIE; assert(!BuildingEligible(&p)); // exceptional indoor sky
    p.sceneId=SCENE_INSIDETOWER; p.skyboxId=SKYBOX_NONE; assert(!BuildingEligible(&p));
    p.sceneId=SCENE_33ZORACITY; ground=true; assert(Eligible(&p)&&!BuildingEligible(&p));
    ground=false;
    p.sceneId=SCENE_FOREST; p.skyboxId=SKYBOX_2; assert(BuildingEligible(&p) && EligibleForContext(&p,0));
    p.roomCtx.curRoom.num=2; assert(!BuildingEligible(&p) && !EligibleForContext(&p,0));
    p.roomCtx.curRoom.num=0; p.sceneId=SCENE_INSIDETOWER; assert(!BuildingEligible(&p));
    assert(!BuildingEligible(nullptr));
    puts("PASS exact MM weather/building eligibility: expanded exterior, special outdoor sky, interiors, transition, camera, independent option");
}
'''
fixture = "#include <initializer_list>\n" + fixture
with tempfile.TemporaryDirectory(prefix="building-scope-") as temp:
    src=Path(temp)/"scope.cpp"
    src.write_text(fixture)
    out=Path(temp)/"scope"
    subprocess.run([os.environ.get("CXX","c++"),"-std=c++20","-DCOMBO_BUILD","-O1",
                    "-fsanitize=address,undefined","-fno-sanitize-recover=all","-fno-pie","-no-pie",
                    "-I"+str(ROOT/"libultraship/include"),str(src),"-o",str(out)],check=True)
    subprocess.run([str(out)],check=True,env={**os.environ,"ASAN_OPTIONS":"detect_leaks=0"})
