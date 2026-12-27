"""Execute both production Beetle handler and IA initialization against native draw stubs."""
import os
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

def function(text, sig):
    start = text.index(sig)
    brace = text.index("{", start)
    depth = 1
    cursor = brace + 1
    while depth:
        depth += (text[cursor] == "{") - (text[cursor] == "}")
        cursor += 1
    return text[start:cursor]

BASE = r'''
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
typedef uint8_t u8;
typedef int8_t s8;
typedef int32_t s32;
typedef struct Player Player;
typedef struct PlayState PlayState;
struct Player {
    int heldItemAction, csAction, stateFlags1, stateFlags3;
    s32 (*upperActionFunc)(Player*,PlayState*);
};
struct PlayState {
    int transitionTrigger;
    struct {int state;} csCtx;
    struct {struct {struct {unsigned button;} press;} input[1];} state;
};
typedef struct {unsigned wasEquipped,isPressed,isHeld,isReleased,otherButtonPressed,equippedButton;} ItemInputState;
enum { BEETLE_STATE_IDLE,BEETLE_STATE_AIMING,BEETLE_STATE_FLYING,BEETLE_STATE_RETURNING };
enum {TRANS_TRIGGER_OFF=0,CS_STATE_IDLE=0,PLAYER_CSACTION_NONE=0,PLAYER_IA_BEETLE=99,ITEM_BEETLE=10,
PLAYER_STATE1_START_CHANGING_HELD_ITEM=1,PLAYER_STATE3_START_CHANGING_HELD_ITEM=1,
PLAYER_STATE1_ITEM_IN_HAND=2,SUBCAM_FREE=0,BEETLE_WING_SCALE_MAX=100,BTN_B=0x4000};
#define CHECK_BTN_ALL(x,y) (((x)&(y))==(y))
static PlayState* sBeetleOwner;
static Player* sBeetlePlayer;
static u8 sBeetleDrawPending, sBeetleColInitialized, sBeetleAutonomous;
static s8 sBeetlePrevInvinc;
static int beetleActive,beetleState,beetleFirstPerson,beetleWingScale,beetleWingDir,beetleTimer,beetleSubCamId;
static void* beetleGrabbed;
static int starts,stops,flights,returns,damage,blocked;
static ItemInputState input;
static s32 Player_UpperAction_Beetle(Player* p,PlayState* play) {(void)p;(void)play;return 0;}
static void Beetle_ResetTransient(Player* p,PlayState* play) {
    sBeetleOwner=play;sBeetlePlayer=p;beetleActive=beetleFirstPerson=0;beetleState=BEETLE_STATE_IDLE;
    sBeetleColInitialized=0;sBeetlePrevInvinc=0; RESET_PENDING
}
static void Beetle_InitCollider(PlayState* play,Player* p) {(void)p;(void)play;sBeetleColInitialized=1;}
static void ItemInput_Update(ItemInputState* out,int id,Player* p,PlayState* play) {(void)id;(void)p;(void)play;*out=input;}
static int ItemInput_IsBlocked(Player* p,PlayState* play) {(void)play;return blocked||(p->SWAP_FLAGS&1);}
static int ItemInput_CheckDamage(Player* p,s8* prev) {(void)p;(void)prev;return damage;}
static int Beetle_HasFlightCamera(PlayState* p) {(void)p;return 1;}
static void Beetle_Start(Player* p,PlayState* play) {(void)p;(void)play;++starts;beetleActive=beetleFirstPerson=1;beetleState=BEETLE_STATE_AIMING;}
static void Beetle_Stop(Player* p,PlayState* play) {(void)p;(void)play;++stops;beetleActive=beetleFirstPerson=0;beetleState=0;}
static void Beetle_StartReturn(Player* p,PlayState* play) {(void)p;(void)play;++returns;beetleState=BEETLE_STATE_RETURNING;}
static void Beetle_StateAiming(Player* p,PlayState* play,ItemInputState* in) {
    (void)p;(void)play;if(!in->isHeld&&!in->isPressed){beetleState=BEETLE_STATE_FLYING;beetleFirstPerson=0;}
}
static void Beetle_StateFlying(Player* p,PlayState* play) {(void)p;(void)play;++flights;}
static void Beetle_StateReturning(Player* p,PlayState* play) {(void)p;(void)play;++returns;}
'''
TEST = r'''
static void clear(Player* p,PlayState* play) {
    *p=(Player){0};*play=(PlayState){0};input=(ItemInputState){.wasEquipped=1,.equippedButton=1};
    Beetle_ResetTransient(p,play);starts=stops=flights=returns=damage=blocked=0;sBeetleDrawPending=0;
}
static void ready(Player* p) {p->SWAP_FLAGS=0;p->heldItemAction=PLAYER_IA_BEETLE;p->upperActionFunc=Player_UpperAction_Beetle;}
int main(void) {
    Player p={0};PlayState play={0};
    for (int initFirst=0;initFirst<2;++initFirst) for(int hold=0;hold<2;++hold){
        clear(&p,&play);
        input.isPressed=input.isHeld=1;
        if(initFirst) Player_InitBeetleIA(&play,&p);
        Handle_Beetle(&p,&play);
        assert(starts==0 && !beetleFirstPerson); // old implementation started immediately
        p.SWAP_FLAGS=1;
        input.isPressed=0;input.isHeld=hold;
        Handle_Beetle(&p,&play);
        if(!initFirst) Player_InitBeetleIA(&play,&p);
        Handle_Beetle(&p,&play);
        assert(starts==0 && stops==0);
        ready(&p);Handle_Beetle(&p,&play);
        assert(starts==1 && beetleState==BEETLE_STATE_AIMING);
        if(hold){Handle_Beetle(&p,&play);assert(beetleState==BEETLE_STATE_AIMING);}
        input.isHeld=0;Handle_Beetle(&p,&play);assert(beetleState==BEETLE_STATE_FLYING);
        Handle_Beetle(&p,&play);assert(flights==1 && starts==1);
        damage=1;Handle_Beetle(&p,&play);assert(beetleState==BEETLE_STATE_RETURNING);
    }
    for(int invalid=0;invalid<6;++invalid){
        clear(&p,&play);input.isPressed=1;Handle_Beetle(&p,&play);input.isPressed=0;
        if(invalid==0)input.wasEquipped=0;
        if(invalid==1)input.otherButtonPressed=1;
        if(invalid==2)play.transitionTrigger=1;
        if(invalid==3)damage=1;
        if(invalid==4)blocked=1;
        if(invalid==5)Beetle_ResetTransient(&p,&play);
        Handle_Beetle(&p,&play);
        play.transitionTrigger=0;input.wasEquipped=1;input.otherButtonPressed=0;damage=blocked=0;
        ready(&p);Handle_Beetle(&p,&play);assert(starts==0);
    }
    clear(&p,&play);Player_InitBeetleIA(&play,&p);ready(&p);Handle_Beetle(&p,&play);assert(starts==0);
    clear(&p,&play);ready(&p);input.equippedButton=BTN_B;input.isPressed=input.isHeld=1;
    play.state.input[0].press.button=BTN_B;Handle_Beetle(&p,&play);Handle_Beetle(&p,&play);
    assert(starts==1 && stops==0 && beetleState==BEETLE_STATE_AIMING);
    input.equippedButton=1;input.isPressed=0;Handle_Beetle(&p,&play);assert(stops==1);
    clear(&p,&play);input.isPressed=1;Handle_Beetle(&p,&play);input.isPressed=0;
    for(int n=0;n<46;++n)Handle_Beetle(&p,&play);
    ready(&p);Handle_Beetle(&p,&play);assert(starts==0);
    puts("PASS first-tap, held aim, release, restore, cancellation, B assignment, flight and timeout");
}
'''
def main():
    for game, flags in (("soh", "stateFlags1"), ("mm", "stateFlags3")):
        source = (ROOT / game / "mods/items/logic/item_beetle.c").read_text()
        reset = function(source, "static void Beetle_ResetTransient(" if game == "soh" else "void Beetle_ResetTransient(")
        setup = BASE.replace("RESET_PENDING", "sBeetleDrawPending=0;" if "sBeetleDrawPending = 0;" in reset else "")
        code = (setup + function(source, "void Handle_Beetle(") + "\n" +
                function(source, "void Player_InitBeetleIA(") + TEST).replace("SWAP_FLAGS", flags)
        with tempfile.TemporaryDirectory() as temp:
            cfile = Path(temp) / "beetle.c"
            binary = Path(temp) / "beetle"
            cfile.write_text(code)
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-O2", str(cfile), "-o", str(binary)], check=True)
            print(game, flush=True)
            subprocess.run([str(binary)], check=True)
if __name__ == "__main__":
    main()
