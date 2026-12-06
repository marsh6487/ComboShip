// The native camera can already be in Beetle aim mode by the time we launch.
typedef struct {
    Camera* camera;
    s16 uid;
    s16 setting;
    s16 mode;
    Vec3f at;
    Vec3f eye;
    Vec3f up;
    Vec3s inputDir;
    Vec3s camDir;
    f32 fov;
    s16 roll;
} BeetleCameraView;

static BeetleCameraView sBeetleView;

static bool Beetle_HasFlightCamera(PlayState* play) {
    return beetleActive && beetleState == BEETLE_STATE_FLYING && !sBeetleAutonomous && Beetle_OwnsSubCam(play) &&
           Play_GetActiveCamId(play) == beetleSubCamId;
}

static void Beetle_CaptureCameraView(PlayState* play) {
    s16 camId = Play_GetActiveCamId(play);
    Camera* camera = camId >= CAM_ID_MAIN && camId < NUM_CAMS ? play->cameraPtrs[camId] : NULL;
    sBeetleView.camera = camera;
    if (camera != NULL) {
        sBeetleView = (BeetleCameraView){
            .camera = camera,
            .uid = camera->uid,
            .setting = camera->setting,
            .mode = camera->mode,
            .at = camera->at,
            .eye = camera->eye,
            .up = camera->up,
            .inputDir = camera->inputDir,
            .camDir = camera->camDir,
            .fov = camera->fov,
            .roll = camera->roll,
        };
    }
}

static bool Beetle_MatchesCameraView(const Camera* camera) {
    return camera != NULL && camera == sBeetleView.camera && camera->uid == sBeetleView.uid &&
           camera->setting == sBeetleView.setting;
}

static void Beetle_ResumeNativeView(PlayState* play, s16 camId) {
    Camera* camera = play->cameraPtrs[camId];
    if (Beetle_MatchesCameraView(camera)) {
        // Parallel/recenter uses eyeNext, and free look can read the last rendered view.
        // Restore both from Link's camera before either camera path runs again.
        if (camera->mode != sBeetleView.mode) {
            BEETLE_CHANGE_CAMERA_MODE(camera, CAM_MODE_NORMAL, true, false);
        }
        BEETLE_SET_CAMERA_POSE(play, camId, &sBeetleView.at, &sBeetleView.eye, &sBeetleView.up);
        camera->inputDir = sBeetleView.inputDir;
        camera->camDir = sBeetleView.camDir;
        camera->fov = sBeetleView.fov;
        camera->roll = sBeetleView.roll;
        camera->animState = 0;
    }
    play->nextCamera = camId;
    Vec3f eye = camera->eye;
    Vec3f at = camera->at;
    Vec3f up = camera->up;
    BEETLE_SET_VIEW(&play->view, &eye, &at, &up);
    play->view.fovy = camera->fov;
    FrameInterpolation_DontInterpolateCamera();
}

static void Beetle_ReleaseFlightTarget(Player* player, PlayState* play) {
    if (sBeetleTarget != NULL && player->focusActor == sBeetleTarget) {
        Player_ReleaseLockOn(player);
        player->zTargetActiveTimer = 0;
    }
    Camera* camera = play->cameraPtrs[CAM_ID_MAIN];
    if (camera != NULL && sBeetleTarget != NULL && camera->target == sBeetleTarget) {
        camera->target = NULL;
    }
}
