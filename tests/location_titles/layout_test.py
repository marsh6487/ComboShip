"""Headless native MM title rectangle and text positioning regression."""
from pathlib import Path
import subprocess
import tempfile
import os

ROOT=Path(__file__).resolve().parents[2]

def function(source,name):
    start=source.index("void "+name+"(")
    brace=source.index("{",start)
    level=1
    end=brace+1
    while level:
        level+=(source[end]=="{")-(source[end]=="}")
        end+=1
    return source[start:end]

STUB=r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef int32_t s32;
typedef int16_t s16;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef float f32;
typedef struct {int unused;} Gfx;
typedef struct {int unused;} GameState;
typedef struct {s16 x,y; u8 width,height; s16 alpha,intensity; const void* texture;} TitleCardContext;
typedef struct {s16 unk11FF8,unk11FFA; u16 currentTextId; u8 textboxColorAlphaCurrent;} MessageContext;
typedef struct {MessageContext msgCtx;} PlayState;
#include "hud/MMTitleCardLayout.h"
static Gfx buf[128],*overlay=buf;
static int coords[4],wide[4],textX,textY,recordId=-1;
static float recorded[4];
static int mapX,mapY,bossX,bossY,regs[100];
int CVarGetInteger(const char* key,int fallback) {
 if(!strcmp(key,MM_MAP_TITLE_X))return mapX;
 if(!strcmp(key,MM_MAP_TITLE_Y))return mapY;
 if(!strcmp(key,MM_BOSS_TITLE_X))return bossX;
 if(!strcmp(key,MM_BOSS_TITLE_Y))return bossY;
 return fallback;
}
void MmHudLayout_Record(HudLayoutId id,float x,float y,float w,float h){
 recordId=id;recorded[0]=x;recorded[1]=y;recorded[2]=w;recorded[3]=h;
}
#define OPEN_DISPS(...) do {} while(0)
#define CLOSE_DISPS(...) do {} while(0)
#define OVERLAY_DISP overlay
#define TMEM_SIZE 4096
#define XREG(i) regs[i]
#define gDPSetPrimColor(p,...) (void)(p)
#define gDPSetEnvColor(p,...) (void)(p)
#define gDPSetEnvColorOverride(p,...) (void)(p)
#define gDPSetCombineLERP(p,...) (void)(p)
#define gDPSetTextureFilter(p,...) (void)(p)
#define gDPSetAlphaDither(p,...) (void)(p)
#define gDPLoadTextureBlock(p,...) (void)(p)
#define gDPPipeSync(p,...) (void)(p)
#define gSPTextureRectangle(p,x,y,r,b,...) do { (void)(p); coords[0]=(x);coords[1]=(y);coords[2]=(r);coords[3]=(b); } while(0)
#define gSPWideTextureRectangle(p,x,y,r,b,...) do { (void)(p);wide[0]=(x);wide[1]=(y);wide[2]=(r);wide[3]=(b); } while(0)
static Gfx* Gfx_SetupDL52_NoCD(Gfx* p){return p;}
static void Gfx_SetupDL39_Ptr(Gfx** p){(void)p;}
static s16 OTRGetRectDimensionFromRightEdge(float x){return (s16)x+53;}
static s16 OTRGetRectDimensionFromLeftEdge(float x){return (s16)x-53;}
static float OTRGetDimensionFromRightEdge(float x){return x+53;}
static int OotLocationTitle_Draw(PlayState* play,Gfx** p){(void)play;(void)p;return 0;}
static void Message_DrawTextNES(PlayState* play,Gfx** p,int a){(void)p;(void)a;
 textX=play->msgCtx.unk11FF8;textY=play->msgCtx.unk11FFA;
}
'''
TEST=r'''
int main(void) {
 PlayState play={0};GameState state={0};Gfx* p=buf;
 regs[74]=120;regs[75]=44;regs[76]=24;regs[77]=108;
 TitleCardContext card={160,120,32,16,255,255,NULL};
 TitleCard_Draw(&state,&card);
 assert(coords[0]==144*4&&coords[1]==112*4&&recordId==HUD_LAYOUT_BOSS_TITLE);
 mapX=12;mapY=-20;bossX=18;bossY=11;
 overlay=buf;
 TitleCard_Draw(&state,&card);
 assert(coords[0]==162*4&&coords[1]==123*4&&coords[2]==194*4-4&&coords[3]==139*4-1);
 assert(recorded[0]==162&&recorded[1]==123&&recorded[2]==32&&recorded[3]==16);
 assert(card.x==160&&card.y==120&&card.alpha==255);
 for(int i=0;i<2;i++){
  Message_DrawSceneTitleCard(&play,&p);
  assert(wide[0]==-53*4&&wide[2]==373*4);
  assert(wide[1]==88*4&&wide[3]==112*4);
  assert(textX==56&&textY==100&&recordId==HUD_LAYOUT_MAP_TITLE);
  assert(play.msgCtx.unk11FF8==44&&play.msgCtx.unk11FFA==120);
 }
 assert(MmTitleCard_ClampOffset(10000,320)==320&&MmTitleCard_ClampOffset(-10000,240)==-240);
 puts("PASS native MM area and boss offset independence, rectangles, text, repeated draw and clamping");
}
'''
with tempfile.TemporaryDirectory(prefix="mm-title-layout-") as d:
    tmp=Path(d)
    bridge=tmp/"libultraship/bridge/consolevariablebridge.h"
    bridge.parent.mkdir(parents=True);bridge.write_text("int CVarGetInteger(const char*,int);\n")
    actor=(ROOT/"mm/src/code/z_actor.c").read_text()
    message=(ROOT/"mm/src/code/z_message.c").read_text()
    # The native wide rectangle uses a signed coordinate supplied to the GBI.
    # Do not simulate the SDK's packed command macros here.
    source=STUB+function(actor,"TitleCard_Draw")+"\n"+function(message,"Message_DrawSceneTitleCard")+TEST
    (tmp/"test.c").write_text(source)
    subprocess.run(["cc","-std=c11","-O1","-g","-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all","-fno-pie","-no-pie","-I",str(tmp),"-I",str(ROOT/"combo"),
                    str(tmp/"test.c"),"-o",str(tmp/"test")],check=True)
    subprocess.run([str(tmp/"test")],check=True,env={**os.environ,"ASAN_OPTIONS":"detect_leaks=0"})
