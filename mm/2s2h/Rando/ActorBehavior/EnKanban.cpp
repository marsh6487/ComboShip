#include "ActorBehavior.h"
#include "Rando/MMEnvironmentCSMC.h"
#include "Rando/MMSignShuffle.h"

extern "C" {
#include "overlays/actors/ovl_En_Kanban/z_en_kanban.h"
}

namespace {

void SpawnSignSparkle(const Actor& actor, RandoItemType itemType) {
    using ComboRando::ContainerCategoryColors::Get;
    const auto category = Rando::MMEnvironmentCSMC::CategoryForType(itemType);
    const auto primary = Get(category);
    const auto environment = Get(category, 1);
    Color_RGBA8 primaryColor = { primary.r, primary.g, primary.b, primary.a };
    Color_RGBA8 environmentColor = { environment.r, environment.g, environment.b, environment.a };
    Vec3f position = { actor.world.pos.x + Rand_CenteredFloat(40.0f), actor.world.pos.y + 20.0f + Rand_ZeroFloat(40.0f),
                       actor.world.pos.z + Rand_CenteredFloat(40.0f) };
    Vec3f velocity = { 0.0f, 0.4f, 0.0f };
    Vec3f acceleration = {};
    EffectSsKirakira_SpawnFocused(gPlayState, &position, &velocity, &acceleration, &primaryColor, &environmentColor,
                                  2000, 16);
}

void UpdateSign(Actor* actor) {
    const auto* sign = reinterpret_cast<EnKanban*>(actor);
    if (!gPlayState || actor->params == ENKANBAN_PIECE || sign->actionState != ENKANBAN_SIGN) {
        return;
    }

    const auto check = Rando::MMSignShuffle::Identify(gPlayState->sceneId, actor->home.pos);
    if (check == RC_UNKNOWN) {
        return;
    }

    auto& saved = RANDO_SAVE_CHECKS[check];
    if (!Rando::MMEnvironment::CanDrop(saved)) {
        return;
    }

    // The native actor sets msgFlag on an accepted read. The reward queue waits for the textbox to close.
    if (sign->msgFlag) {
        saved.eligible = true;
    } else if (!saved.skipped && gPlayState->gameplayFrames % 4 == 0) {
        SpawnSignSparkle(*actor, Rando::GetItemTypeForCheck(saved.randoItemId, check));
    }
}

} // namespace

void Rando::ActorBehavior::InitEnKanbanBehavior() {
    COND_ID_HOOK(OnActorUpdate, ACTOR_EN_KANBAN, IS_RANDO && RANDO_SAVE_OPTIONS[RO_SHUFFLE_SIGNS], UpdateSign);
}
