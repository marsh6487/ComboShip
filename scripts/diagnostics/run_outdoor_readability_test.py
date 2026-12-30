"""Compile the exact native lighting adjustment loop with minimal ABI-free state."""
from pathlib import Path
import tempfile
import subprocess

root = Path(__file__).resolve().parents[2]
source = (root / "soh/src/code/z_kankyo.c").read_text()
start = source.index("        for (i = 0; i < 3; i++) {", source.index("// Apply lighting adjustments"))
end = source.index("        // Set both directional light directions", start)
prefix = r"""
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
typedef int16_t s16;
typedef int32_t s32;
typedef float f32;
typedef uint8_t u8;
enum { SCENE_LAKE_HYLIA=1, SCENE_GERUDO_VALLEY=2, CS_STATE_IDLE=0, GAMEMODE_NORMAL=0 };
static struct { int dayTime, gameMode; } gSaveContext;
static int rain;
static int GlobalOutdoorRain_HasRainIntent(void) {return rain;}
typedef struct { u8 ambientColor[3], light1Color[3], light2Color[3], fogColor[3]; } Settings;
typedef struct { struct {struct {u8 color[3];} dir;} params; } Dir;
typedef struct {
    Settings lightSettings;
    s16 adjAmbientColor[3],adjLight1Color[3],adjFogColor[3];
    int indoors,unk_BF;
    Dir dirLight1,dirLight2;
} EnvironmentContext;
typedef struct {u8 ambientColor[3],fogColor[3];} LightContext;
typedef struct {int sceneNum; struct {int state;} csCtx; EnvironmentContext envCtx; LightContext lightCtx;} PlayState;
static s16 SeasonWeather_LightOffset(PlayState* play,int i,int ambient) {(void)play;(void)i;(void)ambient;return 0;}
static void adjust(PlayState* play) {
    EnvironmentContext* envCtx=&play->envCtx; LightContext* lightCtx=&play->lightCtx; int i;
"""
suffix = r"""
}
int main(void) {
    PlayState p={0};p.envCtx.unk_BF=255;
    p.sceneNum=SCENE_LAKE_HYLIA;gSaveContext.dayTime=0;
    adjust(&p);
    assert(p.lightCtx.ambientColor[0]==35 && p.lightCtx.ambientColor[2]==51);
    assert(p.lightCtx.fogColor[2]==36 && p.envCtx.dirLight2.params.dir.color[2]==28);
    assert(p.envCtx.lightSettings.ambientColor[2]==0);
    p.envCtx.adjAmbientColor[2]=50;adjust(&p);assert(p.lightCtx.ambientColor[2]==101);
    p.envCtx.adjAmbientColor[2]=0;
    gSaveContext.dayTime=0xB800;adjust(&p);assert(p.lightCtx.ambientColor[2]>=24 && p.lightCtx.ambientColor[2]<=26);
    gSaveContext.dayTime=0x8000;adjust(&p);assert(p.lightCtx.ambientColor[2]==0 && p.lightCtx.fogColor[2]==0);
    rain=1;adjust(&p);assert(p.lightCtx.ambientColor[2]==51 && p.envCtx.dirLight2.params.dir.color[2]==0);
    p.sceneNum=SCENE_GERUDO_VALLEY;adjust(&p);assert(p.lightCtx.ambientColor[2]==51);
    p.envCtx.indoors=1;adjust(&p);assert(p.lightCtx.ambientColor[2]==0);
    p.envCtx.indoors=0;p.csCtx.state=1;adjust(&p);assert(p.lightCtx.ambientColor[2]==0);
    p.csCtx.state=0;p.sceneNum=99;adjust(&p);assert(p.lightCtx.ambientColor[2]==0);
    p.sceneNum=SCENE_LAKE_HYLIA;p.envCtx.lightSettings.ambientColor[2]=100;
    adjust(&p);assert(p.lightCtx.ambientColor[2]==100);
    puts("PASS lake/valley night and storm floor, twilight, native adjustment, indoor/cutscene and unrelated-scene isolation");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    test = Path(tmp) / "lighting.c"
    test.write_text(prefix + source[start:end] + suffix)
    binary = test.with_suffix("")
    subprocess.run(["cc", "-std=c17", "-Wall", "-Wextra", "-Werror", str(test), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
