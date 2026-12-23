#ifndef COMBO_MEDALLION_FRAME_H
#define COMBO_MEDALLION_FRAME_H

#include <string.h>

// A temporary matrix shares the limbs' interpolation path. The marker samples
// the frame without changing the modelview used to draw the actual skeleton.
static inline void MedallionFrame_Emit(PlayState* play, Player* player, f32 height) {
    if (!player || height < 1.0f) {
        return;
    }
    MtxF frame;
    memset(&frame, 0, sizeof(frame));
    const f32 c = Math_CosS(player->actor.shape.rot.y) * height;
    const f32 s = Math_SinS(player->actor.shape.rot.y) * height;
    frame.xx = frame.zz = c;
    frame.zx = -s;
    frame.xz = s;
    frame.yy = height;
    frame.xw = player->actor.world.pos.x;
    frame.yw = player->actor.world.pos.y;
    frame.zw = player->actor.world.pos.z;
    frame.ww = 1.0f;
    Mtx* root = SkinMatrix_MtxFToNewMtx(play->state.gfxCtx, &frame);
    if (!root) {
        return;
    }
    OPEN_DISPS(play->state.gfxCtx);
    gSPMatrix(POLY_OPA_DISP++, root, G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPHydromancerMaterial(POLY_OPA_DISP++, 0x800u);
    gSPPopMatrix(POLY_OPA_DISP++, G_MTX_MODELVIEW);
    gSPMatrix(POLY_XLU_DISP++, root, G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPHydromancerMaterial(POLY_XLU_DISP++, 0x800u);
    gSPPopMatrix(POLY_XLU_DISP++, G_MTX_MODELVIEW);
    CLOSE_DISPS(play->state.gfxCtx);
}
#endif
