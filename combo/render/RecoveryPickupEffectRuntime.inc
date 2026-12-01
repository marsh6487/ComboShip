#include "RecoveryPickupEffectPolicy.h"
#include "RecoveryPickupEffectSettings.h"
#include "../../soh/soh/Enhancements/randomizer/NeiGiRender.h"
#include <libultraship/bridge/consolevariablebridge.h>

// The enclosing engine supplies the local cosmetic entries and player fit.
namespace RecoveryPickupEffect {
static struct {
    PlayState* play;
    uint32_t frame;
    Kind kind;
} sPulse{};

static void Reset() {
    sPulse = {};
}

static bool InPlay(PlayState* play) {
    return play && play->state.running && play->gameOverCtx.state == GAMEOVER_INACTIVE &&
           play->transitionTrigger == TRANS_TRIGGER_OFF && play->transitionMode == TRANS_MODE_OFF;
}

static bool Enabled() {
    return CVarGetInteger(kEnabledCvar, kEnabledByDefault) != 0;
}

static void Start(PlayState* play, Kind kind) {
    if (!InPlay(play) || !RecoveryPickupHost::IsForeground() || !Enabled())
        return;

    const uint32_t now = play->gameplayFrames;
    const uint32_t age = now - sPulse.frame;
    // Several hearts picked up in a row sustain one pulse at most.
    const uint32_t keepAge =
        sPulse.play == play && sPulse.kind == kind && age < kDuration ? std::min(age, kPeakFrame) : 0u;
    sPulse = { play, now - keepAge, kind };
}

static void Draw(PlayState* play) {
    if (!play || play != sPulse.play)
        return;

    const uint32_t age = play->gameplayFrames - sPulse.frame;
    if (!InPlay(play) || age >= kDuration || !Enabled()) {
        Reset();
        return;
    }
    Player* player = GET_PLAYER(play);
    if (!play->state.gfxCtx || play->pauseCtx.state != 0 || !player || !player->actor.draw)
        return;

    float yOffset = 0.f;
    const float height = RecoveryPickupHost::Height(player, yOffset);
    if (!(height > 0.f && height <= 200.f))
        return;
    const auto& pos = player->actor.world.pos;
    const auto& eye = play->view.eye;
    const float x = eye.x - pos.x, y = eye.y - (pos.y + yOffset + .5f * height), z = eye.z - pos.z;
    if (x * x + y * y + z * z < .30f * height * height)
        return; // Skip cameras inside Link's glow.

    const auto color = RecoveryPickupHost::Color(sPulse.kind);
    const uint32_t rgb = uint32_t(color.r) << 16 | uint32_t(color.g) << 8 | color.b;
    FrameInterpolation_RecordOpenChild(&sPulse, static_cast<int>(sPulse.kind));
    Matrix_Push();
    Matrix_Translate(pos.x, pos.y + yOffset, pos.z, MTXMODE_NEW);
    NeiGi_DrawWorldParticles(play, Sample(age, height, rgb, NeiGi_CameraBasis(play)));
    Matrix_Pop();
    FrameInterpolation_RecordCloseChild();
}
} // namespace RecoveryPickupEffect
