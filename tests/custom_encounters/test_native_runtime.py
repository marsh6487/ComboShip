"""Execute the shared native adapter at stubbed engine boundaries, in both ABI variants."""
from pathlib import Path
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[2]

STUB=r'''
#include <cstdint>
#include <cstring>
#include <string>
#include <map>
#include <cassert>
using s16=int16_t;
struct Vec3f{float x,y,z;};
struct Actor {int id=0,category=0,room=0;void(*update)()=nullptr;Actor*next=nullptr;struct{Vec3f pos{};}world,home;};
struct ActorListEntry{Actor*head=nullptr;Actor*first=nullptr;};
struct Player{Actor actor;};
struct PlayState{int sceneNum=81,sceneId=45;struct{ActorListEntry actorLists[12];}actorCtx;
 struct{struct{int num=0;}curRoom;}roomCtx;struct{int state=0;}pauseCtx,csCtx;
 struct{int msgMode=0;}msgCtx;int transitionTrigger=0,transitionMode=0,colCtx=0;};
struct CollisionPoly{struct{int y=32767;}normal;};struct WaterBox{};
constexpr int ACTOR_EN_TITE=1,ACTOR_EN_DEKUBABA=2,ACTOR_EN_ENCOUNT1=3,ACTOR_EN_OKUTA=4;
constexpr int ACTOR_EN_MINIBLIN=101,ACTOR_EN_HAMMERGEIST=102,ACTOR_EN_SBEETLE=103,ACTOR_EN_NEI_LYNEL=104;
constexpr int ACTORCAT_NPC=4,ACTORCAT_DOOR=5,ACTORCAT_ENEMY=6,BGCHECK_SCENE=50;
constexpr int MSGMODE_NONE=0,CS_STATE_IDLE=0,TRANS_TRIGGER_OFF=0,TRANS_MODE_OFF=0;
PlayState state;PlayState*gPlayState=&state;Player testPlayer;
#define GET_PLAYER(play) (&testPlayer)
#define LINK_IS_ADULT adult
#define CHECK_OWNED_EQUIP(type, value) ironBoots
#define INV_CONTENT(item) items[item]
constexpr int ITEM_NONE=0,ITEM_HOOKSHOT=1,ITEM_BOMB=2,ITEM_BOMBCHU=3,ITEM_HAMMER=4;
int items[5]{};
bool adult=true,ironBoots=false;
std::map<std::string,int>cv;bool assets=true,ground=true,wall=false,active=true,badBatAssets=true,boeAssets=true;
int CVarGetInteger(const char*key,int fallback){auto i=cv.find(key);return i==cv.end()?fallback:i->second;}
bool Partners_IsActive(){return active;}
extern "C" void CustomEnemies_ReportSkipped(int,int,int,int){}
extern "C" uint8_t ResourceMgr_FileExists(const char*){return assets;}
extern "C" int NativeLynel_Register(){return assets?104:-1;}
extern "C" int NativeLynel_Id(){return assets?104:-1;}
#include "combo/encounters/NativeCustomEnemies.h"
bool available[CUSTOM_ENEMY_COUNT+1]{};
bool waterPresent=false;
int registrationAttempts=0;
#define TERMINA_ENEMY(key, stem, text, name, habitat, params, height, radius, clearance, hint) \
 extern "C" int NativeMm##stem##_Register() { \
   ++registrationAttempts; return available[CUSTOM_ENEMY_##key] ? 100 + CUSTOM_ENEMY_##key : -1; \
 } \
 extern "C" int NativeMm##stem##_Id() { \
   return available[CUSTOM_ENEMY_##key] ? 100 + CUSTOM_ENEMY_##key : -1; \
 }
#include "combo/encounters/TerminaEnemyList.inc.h"
#undef TERMINA_ENEMY
extern "C" {s16 gEnMiniblinId=101,gEnHammergeistId=102,gEnSbeetleId=103;void Trutefel_EnsureActorsRegistered(){}}
CollisionPoly poly;
float floorStub(CollisionPoly**p,int*bg){*p=ground?&poly:nullptr;*bg=BGCHECK_SCENE;return 0;}
float BgCheck_EntityRaycastFloor5(int*,CollisionPoly**p,int*bg,Actor*,Vec3f*){return floorStub(p,bg);}
float BgCheck_EntityRaycastFloor5(PlayState*,int*,CollisionPoly**p,int*bg,Actor*,Vec3f*){return floorStub(p,bg);}
bool BgCheck_EntityCheckCeiling(int*,float*,Vec3f*,float,CollisionPoly**,int*,Actor*){return false;}
bool WaterBox_GetSurface1(PlayState*,int*,float,float,float*y,WaterBox**box){
 static WaterBox fixtureBox;*y=220;*box=&fixtureBox;return waterPresent;
}
bool BgCheck_EntityLineTest1(int*,Vec3f*,Vec3f*,Vec3f*,CollisionPoly**,bool,bool,bool,bool,int*){return wall;}
void update(){}
Actor pool[32];int spawned=0,killed=0;
Actor*Actor_Spawn(decltype(state.actorCtx)*ctx,PlayState*,int id,float x,float y,float z,int,int,int,int){
 Actor*a=&pool[spawned++];*a={};a->id=id;a->world.pos={x,y,z};a->update=update;
 a->next=ctx->actorLists[6].head;ctx->actorLists[6].head=ctx->actorLists[6].first=a;return a;}
void Actor_Kill(Actor*a){a->update=nullptr;++killed;}
#include "combo/encounters/NativeCustomEnemies.inc.h"
int main(){
 const char* names[] = {"Miniblin", "Molmauk", "Scissors Beetle", "Lynel"};
 uint8_t seenHints[256]{};
 for (int kind = 1; kind <= 4; ++kind) {
     const auto* hint = FindEnemyHint(CustomEnemies_Id(kind));
     assert(hint && std::strcmp(hint->name, names[kind - 1]) == 0 && *hint->advice);
     const uint8_t hintId = NEI_MM ? hint->mmId : hint->ootId;
     assert(hintId != 0xFF && !seenHints[hintId]++);
 }
 assert(FindEnemyHint(ACTOR_EN_TITE) == nullptr && FindEnemyHint(-1) == nullptr);
 assert(FindEnemyHint(ACTOR_EN_SBEETLE)->ootId == 0x5D);
 testPlayer.actor.world.pos=testPlayer.actor.home.pos={-1000,0,-1000};
 cv["gEnhancements.CustomEnemies.Molmauk"]=0;cv["gEnhancements.CustomEnemies.Beetle"]=0;cv["gEnhancements.CustomEnemies.Lynel"]=0;
 CustomEnemies_RecordEntry(&state,ACTOR_EN_TITE,0,0,0,-1);
 CustomEnemies_RecordEntry(&state,ACTOR_EN_TITE,0,0,0,-1);
 CustomEnemies_Tick();assert(spawned==0); // default off
 cv["gEnhancements.CustomEnemies.NaturalEncounters"]=1;assets=false;
 CustomEnemies_Tick();assert(spawned==0);assets=true;
 CustomEnemies_Tick();assert(spawned==1);CustomEnemies_Tick();assert(spawned==1);
 pool[0].update=nullptr;CustomEnemies_Tick();CustomEnemies_Tick();assert(spawned==1); // no repeat defeat
 cv["gEnhancements.CustomEnemies.NaturalEncounters"]=0;CustomEnemies_Tick();
 cv["gEnhancements.CustomEnemies.NaturalEncounters"]=1;CustomEnemies_Tick();assert(spawned==1);
 CustomEnemies_Reset();CustomEnemies_RecordEntry(&state,ACTOR_EN_TITE,0,0,0,-1);
 ground=false;CustomEnemies_Tick();assert(spawned==1);ground=true;CustomEnemies_Tick();assert(spawned==1); // invalid skipped
 CustomEnemies_Reset();CustomEnemies_RecordEntry(&state,ACTOR_EN_TITE,0,0,0,-1);
 wall=true;CustomEnemies_Tick();assert(spawned==1);wall=false;
 CustomEnemies_Reset();CustomEnemies_RecordEntry(&state,ACTOR_EN_TITE,0,0,0,-1);
 CustomEnemies_Tick();assert(spawned==2);
 Actor vanilla;vanilla.id=1;vanilla.update=update;pool[1].next=&vanilla;
 cv["gEnhancements.CustomEnemies.NaturalEncounters"]=0;CustomEnemies_Tick();assert(killed==1&&vanilla.update==update);
 cv["gEnhancements.CustomEnemies.Randomizer"]=1;
 int16_t id=ACTOR_EN_TITE,params=-1;CustomEnemies_ReplaceEntry(&state,&id,&params,0,0,0);
#if NEI_MM
 assert(id==101&&params==0);
#else
 assert(id==ACTOR_EN_TITE&&params==-1); // OoT selection lives in existing randomizer
#endif
 assets=false;id=ACTOR_EN_TITE;params=-1;CustomEnemies_ReplaceEntry(&state,&id,&params,0,0,0);assert(id==ACTOR_EN_TITE&&params==-1);
 assets=true;
 CustomEnemies_Reset();CustomEnemies_RecordEntry(&state,ACTOR_EN_TITE,0,0,0,-1);
 cv["gEnhancements.CustomEnemies.NaturalEncounters"]=1;CustomEnemies_Tick();int before=spawned;
 CustomEnemies_ActorDestroyed(&pool[spawned-1]);pool[spawned-1].update=update;
 CustomEnemies_Tick();assert(spawned==before); // destroyed identity cannot alias a reused allocation
 id=999;CustomEnemies_ReplaceEntry(&state,&id,&params,0,0,0);assert(id==999);
#if !NEI_MM
 assert(registrationAttempts==0);
 for (int kind=CUSTOM_ENEMY_BAD_BAT;kind<=CUSTOM_ENEMY_COUNT;++kind) {
     available[kind]=true;
     const auto* hint=FindEnemyHint(CustomEnemies_Id(kind));
     assert(hint && *hint->name && *hint->advice && !seenHints[hint->ootId]++);
     available[kind]=false;
 }
 assert(!(Selected() & CustomEncounters::TerminaMask));
 CustomEnemies_Reset();CustomEnemies_RecordEntry(&state,ACTOR_EN_TITE,0,0,0,-1);
 cv["gEnhancements.CustomEnemies.Miniblin"]=0;cv[CUSTOM_ENEMIES_TERMINA_CVAR]=1;
 CustomEnemies_Tick();assert(spawned==before);
 available[CUSTOM_ENEMY_BAD_BAT]=true;
 CustomEnemies_Tick();assert(spawned==before+1);
 assert(pool[before].id==105 && pool[before].world.pos.y==80);
 cv[CUSTOM_ENEMIES_TERMINA_CVAR]=0;
 CustomEnemies_Tick();assert(!pool[before].update);

 cv[CUSTOM_ENEMIES_TERMINA_CVAR]=1;
 available[CUSTOM_ENEMY_BIO_BABA]=available[CUSTOM_ENEMY_WART]=true;
 assert(!CustomEnemies_CanSpawn(&state,CUSTOM_ENEMY_BIO_BABA,0,0,0));
 assert(!CustomEnemies_CanSpawn(&state,CUSTOM_ENEMY_WART,0,0,0));
 assert(!CustomEnemies_CanSpawn(&state,CUSTOM_ENEMY_SNAPPER,0,0,0));
 assert(CustomEnemies_SpawnParams(CUSTOM_ENEMY_REAL_BOMBCHU)==255);
 CustomEnemies_Reset();CustomEnemies_RecordEntry(&state,ACTOR_EN_OKUTA,0,150,0,0);
 waterPresent=true;
 CustomEnemies_Tick();assert(spawned==before+1); // Gear guard for aquatic encounters
 ironBoots=true;items[ITEM_HOOKSHOT]=ITEM_HOOKSHOT;
 CustomEnemies_Tick();assert(spawned==before+2);
 assert(pool[before+1].id==100+CUSTOM_ENEMY_BIO_BABA && pool[before+1].world.pos.y==220);

#else
 assert(CustomEnemies_Id(CUSTOM_ENEMY_BAD_BAT)==-1 && CustomEnemies_Id(CUSTOM_ENEMY_BOE)==-1);
#endif
}
'''

class NativeRuntime(unittest.TestCase):
    def test_spawn_lifecycle_and_replacement_fallback(self):
        for mm in (0,1):
            with self.subTest(mm=mm),tempfile.TemporaryDirectory() as tmp:
                p=Path(tmp)/'t.cpp';p.write_text(STUB);exe=Path(tmp)/'t'
                subprocess.run(['c++','-std=c++17','-DNEI_MM='+str(mm),'-I'+str(ROOT),str(p),'-o',str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
if __name__=='__main__':unittest.main()
