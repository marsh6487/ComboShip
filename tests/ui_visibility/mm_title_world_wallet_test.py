#!/usr/bin/env python3
"""Compile the actual entry/marker gates and wallet retention boundaries.
Engine state and graphics commands are boundary doubles, not gameplay.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def source(path):
    return (ROOT / path).read_text()


def block(text, signature, start=0):
    begin = text.index(signature, start)
    brace = text.index('{', begin)
    depth = 1
    end = brace + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[begin:end]


def compile_and_run(code):
    with tempfile.TemporaryDirectory(prefix='title-wallet-') as tmp:
        path = Path(tmp)
        (path / 'z64.h').write_text('// Native types supplied by the fixture.\n')
        (path / 'test.cpp').write_text(code)
        env = {**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'}
        subprocess.run(['c++', '-std=c++20', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', '-fno-pie', '-no-pie',
                        '-I' + tmp, '-I' + str(ROOT), str(path / 'test.cpp'),
                        '-o', str(path / 'test')], check=True, env=env)
        subprocess.run([str(path / 'test')], check=True, env=env)


message = source('mm/include/z64message.h')
modes = re.findall(r'/\*\s*(0x[0-9A-Fa-f]+)\s*\*/\s*(MSGMODE_[A-Z0-9_]+)', message)
assert len(modes) > 5
enum = 'enum { ' + ', '.join(f'{name}={value}' for value, name in modes) + ' };\n'
mm_host = source('mm/2s2h/Rando/SongEventMarkers.cpp')
oot_host = source('soh/soh/Enhancements/randomizer/SongEventMarkers.cpp')
marker = block(source('combo/hud/SongEventMarkerWindow.inc'), 'bool CanDrawWorldMarkers(')
events = source('mm/2s2h/GameInteractor/GameInteractor.cpp')
gate_start = events.index('void ProcessEvents(Actor* actor) {')
gate_end = events.index('    GameInteractor::Instance->currentEvent = GameInteractor::Instance->events.front();', gate_start)
gate = events[gate_start:gate_end] + '\n++deliveries;\n}\n'
native_cs = block(source('mm/src/code/z_player_lib.c'), 'bool Player_InBlockingCsMode(')

compile_and_run('''
#include <cassert>
#include <cstdint>
#include <variant>
#include <vector>
#include <cstdio>
using u32 = uint32_t;
''' + enum + '''
enum { PLAYER_STATE1_DEAD=1, PLAYER_STATE1_200=2, PLAYER_STATE1_1=4,
       PLAYER_STATE1_20000000=8, PLAYER_STATE3_FLYING_WITH_HOOKSHOT=1,
       ACTORCTX_FLAG_TELESCOPE_ON=2, PLAYER_CSACTION_NONE=0,
       PLAYER_UNKAA5_5=5, TRANS_TRIGGER_OFF=0, TRANS_TRIGGER_START=1,
       TRANS_TRIGGER_END=2, TRANS_MODE_OFF=0, TRANS_MODE_INSTANCE_RUNNING=1,
       TRANS_MODE_FILL_OUT=2, TRANS_TILE_OFF=0, FBDEMO_FADE=0,
       CS_STATE_IDLE=0, GAMEOVER_INACTIVE=0, GAMEMODE_NORMAL=0, SCENE_CLOCKTOWER=42 };
struct Actor {};
struct PlayState;
struct Player {
    u32 stateFlags1=0, stateFlags3=0;
    int csAction=0, unk_397=0, unk_AA5=0;
    void (*actionFunc)(Player*,PlayState*)=nullptr;
    struct { int actionVar2=0; } av2;
};
struct PlayState {
    struct { bool running=true; } state;
    struct { int status=0; struct { int num=0; void* segment=(void*)1; } curRoom; } roomCtx;
    struct { bool isOverrideInputOn=false; int flags=0; } actorCtx;
    struct { int msgMode=0, currentTextId=0x100; } msgCtx;
    struct { int state=0; } csCtx, pauseCtx, gameOverCtx;
    struct { int fbdemoType=0; struct { struct { struct { int a=0; } color; } fade; } instanceData; } transitionCtx;
    struct { bool fillScreen=false; int screenFillColor[4]={}; } envCtx;
    int transitionTrigger=0, transitionMode=0, sceneId=SCENE_CLOCKTOWER;
    bool soaringCsOrSoTCsPlaying=false;
};
int gTransitionTileState=0;
struct { int gameMode=0; } gSaveContext;
#include "mm/2s2h/Enhancements/Gameplay/SceneEntry.h"
extern "C" void Player_Action_35(Player*, PlayState*) {}
static Player player;
static PlayState state;
static PlayState* gPlayState=&state;
#define GET_PLAYER(p) (&::player)
struct GIEventGiveItem { bool allowEntranceWalk, showGetItemCutscene; };
struct GIEventNone {};
struct OtherEvent {};
using Event = std::variant<GIEventNone, GIEventGiveItem, OtherEvent>;
struct GameInteractor {
    static GameInteractor* Instance;
    Event currentEvent=GIEventNone{};
    std::vector<Event> events;
};
GameInteractor gi;
GameInteractor* GameInteractor::Instance=&gi;
int deliveries=0;
bool hidden=false;
bool UiVisibility_IsHidden() { return hidden; }
''' + native_cs + '''
namespace MM {
namespace SongMarkerHost {
''' + block(mm_host, 'bool RoomReady(') + '\n' + block(mm_host, 'bool AllowsWorldMarkerMessage(') + '''
}
''' + marker + '''
}
namespace OOT {
namespace SongMarkerHost {
''' + block(oot_host, 'bool RoomReady(') + '\n' + block(oot_host, 'bool AllowsWorldMarkerMessage(') + '''
}
''' + marker + '''
}
''' + gate + '''
bool allowed(Event item) {
    gi.events={item}; int before=deliveries; ProcessEvents(nullptr);
    return deliveries==before+1;
}
int main() {
    const Event startup=GIEventGiveItem{true,false};
    const Event regular=GIEventGiveItem{false,false};
    const Event modal=GIEventGiveItem{true,true};
    assert(MM::CanDrawWorldMarkers(&state) && OOT::CanDrawWorldMarkers(&state));
    hidden=true;
    assert(MM::CanDrawWorldMarkers(&state) && OOT::CanDrawWorldMarkers(&state));
    for (int mode=MSGMODE_SCENE_TITLE_CARD_FADE_IN_BACKGROUND;
         mode<=MSGMODE_SCENE_TITLE_CARD_FADE_OUT_BACKGROUND; ++mode) {
        state.msgCtx.msgMode=mode;
        assert(MM::CanDrawWorldMarkers(&state));
        assert(!OOT::CanDrawWorldMarkers(&state));
        assert(allowed(startup));
        assert(!allowed(regular) && !allowed(modal) && !allowed(OtherEvent{}));
        for (int id=0x1BB2; id<=0x1BB6; ++id) {
            state.msgCtx.currentTextId=id;
            assert(!MM::CanDrawWorldMarkers(&state) && !allowed(startup));
        }
        state.msgCtx.currentTextId=0x100;
        state.actorCtx.flags=ACTORCTX_FLAG_TELESCOPE_ON;
        assert(!MM::CanDrawWorldMarkers(&state) && !allowed(startup));
        state.actorCtx.flags=0;
        state.pauseCtx.state=1;
        assert(!MM::CanDrawWorldMarkers(&state) && !allowed(startup));
        state.pauseCtx.state=0;
        state.csCtx.state=1;
        assert(!MM::CanDrawWorldMarkers(&state) && !allowed(startup));
        state.csCtx.state=0;
        state.gameOverCtx.state=1;
        assert(!MM::CanDrawWorldMarkers(&state) && !allowed(startup));
        state.gameOverCtx.state=0;
        state.roomCtx.status=1;
        assert(!MM::CanDrawWorldMarkers(&state) && !allowed(startup));
        state.roomCtx.status=0;
        state.transitionMode=1;
        assert(!allowed(startup));
        state.transitionMode=0;
        player.stateFlags1=PLAYER_STATE1_DEAD;
        assert(!allowed(startup));
        player.stateFlags1=PLAYER_STATE1_20000000;
        assert(!allowed(startup));
        player.actionFunc=Player_Action_35;
        player.av2.actionVar2=-1;
        assert(allowed(startup));
        player.unk_397=4;
        assert(!allowed(startup));
        player=Player{};
        gi.currentEvent=OtherEvent{};
        assert(!allowed(startup));
        gi.currentEvent=GIEventNone{};
    }
    state.msgCtx.msgMode=MSGMODE_SCENE_TITLE_CARD_FADE_IN_BACKGROUND;
    state.sceneId=99;
    assert(allowed(startup));
    state.msgCtx.msgMode=MSGMODE_NONE;
    assert(allowed(regular) && allowed(modal) && allowed(OtherEvent{}));
    player.actionFunc=Player_Action_35;
    player.av2.actionVar2=-1;
    player.stateFlags1=PLAYER_STATE1_20000000;
    assert(!allowed(startup));
    state.sceneId=SCENE_CLOCKTOWER;
    assert(allowed(startup));
    state.msgCtx.msgMode=MSGMODE_NONE+1;
    assert(!MM::CanDrawWorldMarkers(&state) && !allowed(startup));
    puts("PASS actual MM message/starting-reward/marker gates across five location-title phases, real messages, danger, transitions and entry walk");
}
''')

wallet = source('combo/hud/PickupCounterWallet.h')
for game, shop, merchant in [('mm', 'SCENE_8ITEMSHOP', 'ACTOR_EN_GINKO_MAN'),
                             ('soh', 'SCENE_BAZAAR', 'ACTOR_EN_MS')]:
    native = block(source(f'{game}/src/code/z_parameter.c'), 'void Interface_Draw(PlayState* play)')
    scope = source(f'{game}/include/ui_visibility.h')
    scope = scope[scope.index('typedef struct'):scope.rindex('#endif')]
    # Exact retention islands, including native setup and scope snapshot calls.
    islands = []
    cursor = 0
    while 'if (showShoppingWallet)' in native[cursor:]:
        island = block(native, 'if (showShoppingWallet)', cursor)
        islands.append(island)
        cursor = native.index(island, cursor) + len(island)
    assert len(islands) == 4
    initial = next(line.strip() for line in native.splitlines() if 'const bool showShoppingWallet =' in line)
    policy = wallet[wallet.index('static inline bool PickupCounter_IsShopping'):]
    names = sorted(set(re.findall(r'\b(?:SCENE|ACTOR)_\w+', policy)))
    scene_enum = 'enum { ' + ', '.join(names) + ' };\n'
    is_mm = game == 'mm'
    begin = ('MmUiDrawState uiDraw = MmUiDraw_Begin(play->state.gfxCtx, hidePassiveUi);' if is_mm
             else 'OotUiDrawScope uiScope = OotUi_BeginDraw(play->state.gfxCtx);')
    end = ('MmUiDraw_End(play->state.gfxCtx, uiDraw);' if is_mm else 'OotUi_EndDraw(play->state.gfxCtx, uiScope);')
    declaration = ('const bool hidePassiveUi = UiVisibility_IsHidden();\n' if is_mm else '')
    compile_and_run('''
#include <cassert>
#include <cstdio>
#include <cstddef>
#include <cstring>
struct Gfx { int op=0; };
struct Buffer { Gfx* p; };
struct GraphicsContext { Buffer work, polyOpa, polyXlu, overlay, debug; };
struct Actor { int id; };
struct PlayState {
    struct { bool running=true; GraphicsContext* gfxCtx; } state;
    struct { int parameterSegment=0; } interfaceCtx;
    struct { int msgMode=0; Actor* talkActor=nullptr; } msgCtx;
    struct { int state=0; } gameOverCtx;
    int sceneId=-1, sceneNum=-1, transitionTrigger=0, transitionMode=0;
};
enum { GAMEMODE_NORMAL=0, TRANS_TRIGGER_OFF=0, TRANS_MODE_OFF=0, GAMEOVER_INACTIVE=0, MSGMODE_NONE=0 };
struct { int gameMode=0; } gSaveContext;
bool hidden=true;
bool UiVisibility_IsHidden() { return hidden; }
#define CVAR_ENHANCEMENT(s) s
int CVarGetInteger(const char*,int) { return 1; }
''' + scene_enum + ('#define PICKUP_COUNTER_WALLET_MM\n' if is_mm else '') + policy + scope + '''
#define OVERLAY_DISP (play->state.gfxCtx->overlay.p)
void gSPSegment(Gfx* p,int,int) { p->op=10; }
void Gfx_SetupDL39_Overlay(GraphicsContext* g) { (g->overlay.p++)->op=11; }
void Gfx_SetupDL_39Overlay(GraphicsContext* g) { Gfx_SetupDL39_Overlay(g); }
void Interface_SetOrthoView(void*) {}
void func_8008A994(void*) {}
void Passive(GraphicsContext* g) { (g->overlay.p++)->op=99; (g->polyOpa.p++)->op=99; }
void Draw(PlayState* play) {
    auto* interfaceCtx=&play->interfaceCtx;
''' + declaration + begin + initial + '''
    Passive(play->state.gfxCtx);
''' + islands[0] + '''
    if (PickupCounter_ShouldDrawWallet(play)) (OVERLAY_DISP++)->op=20;
''' + islands[1] + '''
    Passive(play->state.gfxCtx);
''' + islands[2] + '''
    if (PickupCounter_ShouldDrawWallet(play)) (OVERLAY_DISP++)->op=21;
''' + islands[3] + '''
    Passive(play->state.gfxCtx);
''' + end + '''
}
int main() {
    Gfx o[64],p[64],x[64],w[64],d[64];
    GraphicsContext gfx{{w},{p},{x},{o},{d}};
    PlayState play; play.state.gfxCtx=&gfx;
    auto test=[&](bool shopping) {
        gfx.overlay.p=o; gfx.polyOpa.p=p;
        assert(PickupCounter_IsShopping(&play)==shopping);
        Draw(&play);
        int icon=0,digits=0;
        for (Gfx* k=o;k<gfx.overlay.p;++k) {
            assert(k->op!=99);
            icon+=k->op==20; digits+=k->op==21;
        }
        assert(gfx.polyOpa.p==p && gfx.polyXlu.p==x && gfx.work.p==w);
        assert(icon==int(shopping) && digits==int(shopping));
        assert(shopping || gfx.overlay.p==o);
        assert(hidden);
    };
    test(false);
''' + f'''
    play.sceneId=play.sceneNum={shop};
    test(true);
    play.transitionMode=1; test(false);
    play.transitionMode=0;
    play.sceneId=play.sceneNum=-1;
    Actor merchant{{{merchant}}};
    play.msgCtx.talkActor=&merchant; test(false);
    play.msgCtx.msgMode=1; test(true);
    play.msgCtx.talkActor=nullptr; test(false);
    puts("PASS {game} actual native wallet policy and scope boundaries: icon/digits survive only shopping, passive heads discarded");
}}
''')
