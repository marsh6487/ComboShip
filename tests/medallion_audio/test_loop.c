/* Exercise the actual shared native helper against a recorder for each audio API.
 * Real native declarations/ABI are additionally checked by full host TU syntax.
 */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
typedef float f32;
typedef uint16_t u16;
typedef uint8_t u8;
typedef int8_t s8;
typedef struct { f32 x,y,z; } Vec3f;
typedef struct { f32 viewProjectionMtxF; } PlayState;
#define SFX_FLAG 0x800
#define WATER_WALL 0x2828
#define FIRE_PILLAR 0x2833
static f32 gSfxDefaultFreqAndVolScale=1.0f;
static s8 gSfxDefaultReverb=0;
static unsigned starts, stops;
static Vec3f* lastPos;
static f32* lastVol;
static u16 lastId;
static void SkinMatrix_Vec3fMtxFMultXYZ(f32* m, Vec3f* p, Vec3f* out) {
    *out = *p; out->z += *m;
}
static void Record(u16 id, Vec3f* pos, u8 token, f32* freq, f32* volume, s8* reverb) {
    assert(!(id & SFX_FLAG) && token==4 && freq==&gSfxDefaultFreqAndVolScale && reverb==&gSfxDefaultReverb);
    ++starts; lastPos=pos; lastVol=volume; lastId=id;
}
static void Stop(Vec3f* pos) {assert(pos);++stops;}
#ifdef HYDRO_HOST_MM
#define Z64SOUND_SOURCE_H /* fixture provides only APIs used by the helper */
#define AudioSfx_PlaySfx Record
#define AudioSfx_StopByPos Stop
#else
#define Audio_PlaySfxGeneral Record
#define Audio_StopSfxByPos Stop
#endif
#include "combo/gameplay/medallion/MedallionAudio.inc"

int main(void) {
    PlayState play={-4}, second={10};
    MedallionLoop loop={0}, other={0};
    Vec3f p={3,5,19};
    MedallionLoop_Stop(&loop);
    assert(stops==0);
    MedallionLoop_Update(&play,&loop,&p,WATER_WALL,.35f);
    assert(starts==1 && stops==0 && lastId==WATER_WALL-SFX_FLAG);
    assert(lastPos==&loop.projected && lastVol==&loop.volume && *lastVol==.35f);
    assert(lastPos->z==15);
    p.z=30;
    for (int i=0;i<60;++i) MedallionLoop_Update(&play,&loop,&p,WATER_WALL,.5f);
    assert(starts==61 && stops==0 && lastPos==&loop.projected && lastPos->z==26);
    MedallionLoop_Update(&play,&other,&p,FIRE_PILLAR,.3f);
    assert(lastPos==&other.projected && lastPos!=&loop.projected);
    MedallionLoop_Update(&play,&loop,&p,FIRE_PILLAR,2.0f);
    assert(stops==1 && *lastVol==1.0f);
    MedallionLoop_Update(&second,&loop,&p,FIRE_PILLAR,.5f);
    assert(stops==2 && lastPos->z==40);
    MedallionLoop_Update(&second,&loop,NULL,FIRE_PILLAR,.5f);
    assert(stops==3 && loop.activeId==0 && loop.play==NULL);
    MedallionLoop_Stop(&loop);
    assert(stops==3);
    MedallionLoop_Stop(&other);
    assert(stops==4);
    unsigned last=starts;
    MedallionLoop_Update(&play,&loop,&p,FIRE_PILLAR-SFX_FLAG,1.0f);
    MedallionLoop_Update(&play,&loop,&p,FIRE_PILLAR,0);
    assert(starts==last && stops==4);
    return 0;
}
