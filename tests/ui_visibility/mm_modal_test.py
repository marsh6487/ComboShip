#!/usr/bin/env python3
"""Execute native pause and notebook draw boundaries without a game/device."""
from pathlib import Path
import os
import subprocess
import tempfile
from mm_draw_test import function

ROOT = Path(__file__).resolve().parents[2]
prelude = r'''
#include "global.h"
#include "overlays/kaleido_scope/ovl_kaleido_scope/z_kaleido_scope.h"
#include "z64bombers_notebook.h"
#include "interface/schedule_static/schedule_static.h"
#include "ui_visibility.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int hidden, pages, infoPanels, warpMaps, warpPanels, cursors, sizes, edits;
static int gameovers, headers, columns, rows, times, notebookCursors, arrows;
static int clears, markerDepth;
static Gfx work[128], opa[2048], xlu[128], overlay[128], debug[128];
int UiVisibility_IsHidden(void) { return hidden; }
void FrameInterpolation_RecordOpenChild(const void* ptr, int line) { ++markerDepth; }
void FrameInterpolation_RecordCloseChild(void) { assert(markerDepth > 0); --markerDepth; }
void Graph_OpenDisps(Gfx** refs,Gfx* values,GraphicsContext* gfx,const char* file,s32 line) {}
void Graph_CloseDisps(Gfx** refs,Gfx* values,GraphicsContext* gfx,const char* file,s32 line) {}
void gSPSegment(void* p,int segment,uintptr_t value) {}
void gSPDisplayList(Gfx* p,Gfx* list) {}
void Gfx_SetupDL42_Opa(GraphicsContext* gfx) {}
Gfx* Gfx_SetupDL39(Gfx* p) { return p; }
f32 OTRGetRectDimensionFromLeftEdge(f32 v) { return v; }
f32 OTRGetRectDimensionFromRightEdge(f32 v) { return v; }
void func_8012CF0C(GraphicsContext* gfx,s32 clearFb,s32 clearZb,u8 r,u8 g,u8 b) {
    assert(!clearZb);
    ++clears;
    if (clearFb) ++gfx->work.p;
}
void KaleidoScope_SetView(PauseContext* pause,f32 x,f32 y,f32 z) {}
void KaleidoScope_SetVertices(PlayState* play, GraphicsContext* gfx) {}
void KaleidoScope_DrawPages(PlayState* play, GraphicsContext* gfx) { ++pages; ++gfx->polyOpa.p; }
void KaleidoScope_DrawInfoPanel(PlayState* play) { ++infoPanels; ++play->state.gfxCtx->overlay.p; }
void KaleidoScope_DrawOotQuestName(PlayState* play) {}
void KaleidoScope_UpdateCursorSize(PlayState* play) { ++sizes; }
void KaleidoScope_DrawCursor(PlayState* play) { ++cursors; ++play->state.gfxCtx->overlay.p; }
void KaleidoScope_DrawGameOver(PlayState* play) { ++gameovers; ++play->state.gfxCtx->overlay.p; }
void KaleidoScope_DrawOwlWarpMapPage(PlayState* play) { ++warpMaps; ++play->state.gfxCtx->polyOpa.p; }
void KaleidoScope_DrawOwlWarpInfoPanel(PlayState* play) { ++warpPanels; ++play->state.gfxCtx->overlay.p; }
void KaleidoScope_DrawInventoryEditor(PlayState* play) { ++edits; ++play->state.gfxCtx->overlay.p; }
void BombersNotebook_DrawHeaders(Gfx** p) { ++headers; ++*p; }
void BombersNotebook_DrawColumns(Gfx** p) { ++columns; ++*p; }
void BombersNotebook_DrawRows(BombersNotebook* this, Gfx** p) { ++rows; ++*p; }
void BombersNotebook_DrawTimeOfDay(Gfx** p) { ++times; ++*p; }
void BombersNotebook_DrawCursor(BombersNotebook* this, Gfx** p) { ++notebookCursors; ++*p; }
void BombersNotebook_DrawArrows(BombersNotebook* this, Gfx** p) { ++arrows; ++*p; }
static void reset(GraphicsContext* gfx) {
    assert(markerDepth == 0);
    gfx->work.p = work; gfx->polyOpa.p = opa; gfx->polyXlu.p = xlu;
    gfx->overlay.p = overlay; gfx->debug.p = debug;
}
'''
test = r'''
int main(void) {
    static PlayState play;
    GraphicsContext gfx = {0};
    BombersNotebook notebook = {0};
    play.state.gfxCtx = &gfx;
    for (int phase = 0; phase < 3; ++phase) {
        hidden = phase == 1;
        play.pauseCtx.debugEditor = DEBUG_EDITOR_NONE;
        play.pauseCtx.state = PAUSE_STATE_MAIN;
        reset(&gfx);
        KaleidoScope_Draw(&play);
        assert(gfx.polyOpa.p > opa && gfx.overlay.p > overlay);
        play.pauseCtx.state = PAUSE_STATE_SAVEPROMPT;
        reset(&gfx);
        KaleidoScope_Draw(&play);
        assert(gfx.polyOpa.p > opa && gfx.overlay.p > overlay);
        play.pauseCtx.state = PAUSE_STATE_OWL_WARP_SELECT;
        reset(&gfx);
        KaleidoScope_Draw(&play);
        assert(gfx.polyOpa.p > opa && gfx.overlay.p > overlay);
        play.pauseCtx.state = PAUSE_STATE_GAMEOVER_CONTINUE_PROMPT;
        play.gameOverCtx.state = GAMEOVER_DEATH_START;
        reset(&gfx);
        KaleidoScope_Draw(&play);
        assert(gfx.polyOpa.p > opa && gfx.overlay.p > overlay);
        play.pauseCtx.debugEditor = DEBUG_EDITOR_INVENTORY;
        reset(&gfx);
        KaleidoScope_Draw(&play);
        assert(gfx.overlay.p > overlay);
        notebook.loadState = BOMBERS_NOTEBOOK_LOAD_STATE_NONE;
        reset(&gfx);
        BombersNotebook_Draw(&notebook, &gfx);
        assert(gfx.work.p > work && gfx.polyOpa.p == opa);
        notebook.loadState = BOMBERS_NOTEBOOK_LOAD_STATE_DONE;
        notebook.scrollAmount = 0;
        reset(&gfx);
        BombersNotebook_Draw(&notebook, &gfx);
        assert(gfx.polyOpa.p > opa);
        notebook.scrollAmount = 1;
        reset(&gfx);
        BombersNotebook_Draw(&notebook, &gfx);
        assert(gfx.polyOpa.p > opa);
        assert(hidden == (phase == 1));
    }
    assert(pages == 12 && infoPanels == 6 && warpMaps == 3 && warpPanels == 3);
    assert(cursors == 6 && gameovers == 3 && sizes == 12 && edits == 3);
    assert(clears == 9 && headers == 6 && columns == 6 && rows == 6 && times == 6);
    assert(notebookCursors == 3 && arrows == 6 && markerDepth == 0);
    puts("PASS MM pause/save/warp/continue/debug menu and active Bombers Notebook commands remain visible; hidden preference unchanged");
}
'''
source = prelude
for path, name in [
    ('mm/src/overlays/kaleido_scope/ovl_kaleido_scope/z_kaleido_scope_NES.c', 'KaleidoScope_Draw'),
    ('mm/src/code/z_play_hireso.c', 'BombersNotebook_Draw'),
]:
    source += function((ROOT / path).read_text(), name)
source += test
with tempfile.TemporaryDirectory(prefix='mm-ui-modal-') as directory:
    path = Path(directory) / 'test.c'
    path.write_text(source)
    binary = Path(directory) / 'test'
    for combo in (False, True):
        command = ['cc', '-std=gnu11', '-g', '-w', '-DF3DEX_GBI_2', '-DCONTROLLERBUTTONS_T=uint32_t',
                   '-DLOG_LEVEL_GAME_PRINTS=0', '-Wno-int-conversion', '-Wno-incompatible-pointer-types',
                   '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-no-pie',
                   *(['-DCOMBO_BUILD'] if combo else []),
                   *['-I' + str(ROOT / p) for p in ['mm/include', 'mm/include/PR', 'mm/src', 'mm/assets',
                                                  'mm', 'mm/2s2h', 'libultraship/include', 'combo']],
                   str(path), '-lm', '-o', str(binary)]
        result = subprocess.run(command, capture_output=True, text=True)
        if result.returncode:
            print(result.stderr)
            result.check_returncode()
        subprocess.run([str(binary)], check=True, env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'})
