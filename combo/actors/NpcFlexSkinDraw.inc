// Optional sidecars for actors that explicitly draw a private Standard Flex rig.
const void* NpcFlexSkin_GetPlan(void** skeleton, s32 matrixCount, const char* skeletonPath);
bool NpcFlexSkin_PrepareSprings(const void* plan, PlayState* play, const Actor* actor, const MtxF* native,
                                Vec3f* offsets);
void FrameInterpolation_RecordOpenChild(const void* key, int id);
void FrameInterpolation_RecordCloseChild(void);

typedef struct {
    const void* plan;
    struct {
        Gfx* command;
        Gfx* weighted;
        Mtx* native;
    } draws[32];
    s32 count;
} NpcFlexSkinFrame;

static bool NpcFlexSkin_HasRoom(const GraphicsContext* gfxCtx, const void* plan, s32 nativeCount, Gfx* commands) {
    const uintptr_t head = (uintptr_t)gfxCtx->polyOpa.p;
    const uintptr_t tail = (uintptr_t)gfxCtx->polyOpa.d & ~(uintptr_t)15;
    const size_t matrixBytes = (nativeCount + PlayerFlexSkin_MatrixCount(plan)) * sizeof(Mtx);
    // Leave room for the native loads, replacements, and callback commands.
    const size_t commandBytes = (3 * nativeCount + 32) * sizeof(Gfx);
    if (!head || tail < head || matrixBytes > tail - head)
        return false;
    if (commands == gfxCtx->polyOpa.p)
        return commandBytes <= tail - head - matrixBytes;
    const uintptr_t xluHead = (uintptr_t)gfxCtx->polyXlu.p;
    const uintptr_t xluTail = (uintptr_t)gfxCtx->polyXlu.d;
    return commands == gfxCtx->polyXlu.p && xluHead && xluTail >= xluHead && commandBytes <= xluTail - xluHead;
}

static NpcFlexSkinFrame* NpcFlexSkin_Begin(NpcFlexSkinFrame* frame, PlayState* play, Actor* actor, void** skeleton,
                                         s32 nativeCount, Gfx* commands, const char* skeletonPath) {
    const void* plan = NpcFlexSkin_GetPlan(skeleton, nativeCount, skeletonPath);
    if (plan == NULL || !NpcFlexSkin_HasRoom(play->state.gfxCtx, plan, nativeCount, commands)) {
        NpcFlexSkin_PrepareSprings(NULL, play, actor, NULL, NULL);
        return NULL;
    }
    frame->plan = plan;
    frame->count = 0;
    return frame;
}

static inline void NpcFlexSkin_DrawLimb(Gfx** out, Gfx* selected, Gfx* original, s32 index, Mtx* native,
                                       NpcFlexSkinFrame* frame) {
    Gfx* command = (*out)++;
    gSPDisplayList(command, selected);
    if (frame == NULL || frame->count >= (s32)ARRAY_COUNT(frame->draws))
        return;
    Gfx* weighted = PlayerFlexSkin_SelectLimb(frame->plan, index, selected, original);
    if (weighted != selected) {
        s32 draw = frame->count++;
        frame->draws[draw].command = command;
        frame->draws[draw].weighted = weighted;
        frame->draws[draw].native = native;
        // The weighted list can end on any matrix. Reserve a slot to restore the
        // native RSP modelview before a post-limb callback's display lists run.
        gSPNoOp((*out)++);
    }
}

static void NpcFlexSkin_ApplyMatrices(const NpcFlexSkinFrame* frame, PlayState* play, const Actor* actor,
                                      Mtx* matrices, s32 nativeCount, s32 drawnCount) {
    if (frame->count == 0 || drawnCount != nativeCount) {
        NpcFlexSkin_PrepareSprings(NULL, play, actor, NULL, NULL);
        return;
    }

    MtxF native[32];
    Vec3f offsets[PLAYER_SKIN_MAX_SPRINGS] = { 0 };
    for (s32 i = 0; i < nativeCount; ++i)
        Matrix_MtxToMtxF(&matrices[i], &native[i]);
    const bool active = NpcFlexSkin_PrepareSprings(frame->plan, play, actor, native, offsets);

    FrameInterpolation_RecordOpenChild(frame->plan, 0);
    Matrix_Push();
    bool ready = true;
    for (s32 i = 0; i < PlayerFlexSkin_MatrixCount(frame->plan); ++i) {
        MtxF blended;
        PlayerFlexSkin_BlendMatrix(frame->plan, i, native, &blended, active ? offsets : NULL);
        if (!PlayerFlexSkin_MatrixFits(&blended)) {
            ready = false;
            break;
        }
        Matrix_Put(&blended);
        PLAYER_FLEX_SKIN_STORE(&matrices[nativeCount + i]);
    }
    Matrix_Pop();
    FrameInterpolation_RecordCloseChild();

    if (ready) {
        for (s32 i = 0; i < frame->count; ++i) {
            Gfx* command = frame->draws[i].command;
            gSPDisplayList(command, frame->draws[i].weighted);
            gSPMatrix(command + 1, frame->draws[i].native, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        }
    } else {
        NpcFlexSkin_PrepareSprings(NULL, play, actor, NULL, NULL);
    }
}
