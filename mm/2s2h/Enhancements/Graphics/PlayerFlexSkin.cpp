#include "global.h"
#include "2s2h/resource/type/PlayerAnimation.h"
#include "mods/forms/custom_forms.h"
#include "mods/actors/anju_rig.h"
#include "BenPort.h"
#include "2s2h/resource/type/Array.h"
#include "2s2h/resource/type/Skeleton.h"
#include "mods/pak_loader/pak_loader.h"
#include <fast/resource/type/DisplayList.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
extern "C" bool ResourceMgr_IsAltAssetsEnabled();
extern "C" int ResourceMgr_OTRSigCheck(char* path);
extern "C" uint8_t ResourceMgr_FileExists(const char* path);
extern "C" uint8_t ResourceMgr_FileAltExists(const char* path);

static std::shared_ptr<Ship::IResource> PlayerFlexSkin_Load(const std::string& path, bool exact = false) {
    auto context = Ship::Context::GetRawInstance();
    auto manager = context ? context->GetResourceManager() : nullptr;
    auto archive = manager ? manager->GetArchiveManager() : nullptr;
    if (!archive || (!archive->HasFile(path) && !archive->HasFile(path + ".meta") &&
                     !(!exact && manager->IsAltAssetsEnabled() && !path.starts_with("alt/") &&
                       (archive->HasFile("alt/" + path) || archive->HasFile("alt/" + path + ".meta")))))
        return nullptr;
    return manager->LoadResource(path, exact);
}
static bool PlayerFlexSkin_SpringHostEligible(const Player& player) {
    return !(player.stateFlags1 & PLAYER_STATE1_100000);
}

static s16 PlayerFlexSkin_SpringScene(const PlayState& play) {
    return play.sceneId;
}

#include "../../../../combo/actors/PlayerFlexSkinBridge.inc"

static Gfx* AnjuRig_LoadDisplayList(const std::string& path) {
    auto resource = std::dynamic_pointer_cast<Fast::DisplayList>(PlayerFlexSkin_Load(path, true));
    return resource && resource->GetPointerSize() ? resource->GetPointer() : nullptr;
}

extern "C" void AnjuRig_LoadFrame(AnjuRigFrame* frame, const SkelAnime* skelAnime, const AnjuRigDrawOptions* options) {
    *frame = {};
    std::string_view stem(options->skeletonPath);
    if (stem.starts_with("__OTR__"))
        stem.remove_prefix(7);
    if (stem != "objects/object_an1/gAnju1Skel" && stem != "objects/object_and/gAndSkel")
        return;
    const std::string base = "alt/" + std::string(stem) + "/Skin/";
    const char* eye = "Open";
    const char* bodyName = nullptr;
    if (options->eyeIndex == 1 || options->eyeIndex == 3) {
        eye = "Half";
        bodyName = "BodyHalf";
    } else if (options->eyeIndex == 2 || options->eyeIndex == 6) {
        eye = "Closed";
        bodyName = "BodyClosed";
    }
    frame->head = AnjuRig_LoadDisplayList(base + "Eyes/" + eye);
    if (frame->head)
        frame->weightedHead = AnjuRig_LoadDisplayList(base + (options->rain ? "Rain/Eyes/" : "Eyes/") + eye + "Skin");

    if (stem != "objects/object_an1/gAnju1Skel" || skelAnime->limbCount != ANJU_RIG_POSE_LIMBS + 1)
        return;

    const auto loadPose = [&](const std::string& path, size_t frameCount, size_t index) {
        auto poses = std::dynamic_pointer_cast<SOH::Array>(PlayerFlexSkin_Load(path, true));
        constexpr size_t headerWords = 4;
        constexpr size_t wordsPerFrame = ANJU_RIG_POSE_LIMBS * 6;
        const size_t wordCount = headerWords + frameCount * wordsPerFrame;
        if (!poses || poses->ArrayType != SOH::ArrayResourceType::Scalar ||
            poses->ArrayScalarType != SOH::ScalarType::ZSCALAR_U16 || poses->ArrayCount != wordCount ||
            poses->Scalars.size() != wordCount)
            return false;
        const auto* words = poses->Scalars.data();
        if (words[0].u16 != 0x4150 || words[1].u16 != 1 || words[2].u16 != frameCount ||
            words[3].u16 != ANJU_RIG_POSE_LIMBS)
            return false;

        words += headerWords + index * wordsPerFrame;
        for (auto& limb : frame->limbs) {
            auto value = [&words]() { return std::bit_cast<s16>((words++)->u16); };
            limb.position = { value(), value(), value() };
            limb.rotation = { value(), value(), value() };
        }
        return true;
    };

    if (options->motion >= ANJU_RIG_MOTION_IDLE && options->motion <= ANJU_RIG_MOTION_RAIN_STOP) {
        static constexpr struct {
            const char* name;
            int frames;
            bool rain;
        } clips[] = {
            { "Idle", 32, false },        { "Bow", 48, false },
            { "Sit", 30, false },         { "SittingInDisbelief", 30, false },
            { "LookUpLoop", 30, false },  { "BroomSweep", 23, false },
            { "UmbrellaIdle", 32, true }, { "UmbrellaSit", 34, true },
            { "UmbrellaCry", 43, true },  { "Stop", 8, false },
            { "Stop", 8, true },
        };
        static_assert(std::size(clips) == ANJU_RIG_MOTION_RAIN_STOP - ANJU_RIG_MOTION_IDLE + 1);
        const auto& clip = clips[options->motion - ANJU_RIG_MOTION_IDLE];
        if (clip.rain != options->rain)
            return;
        const float drawFrame = options->motion == ANJU_RIG_MOTION_STOP || options->motion == ANJU_RIG_MOTION_RAIN_STOP
                                    ? static_cast<float>(options->transitionFrame)
                                    : skelAnime->curFrame;
        if (!PlayerFlexSkin::Finite(drawFrame))
            return;
        const auto index = static_cast<unsigned>(std::clamp(drawFrame, 0.f, static_cast<float>(clip.frames - 1)));
        char suffix[6];
        std::snprintf(suffix, sizeof(suffix), "/%03u/", index);
        const std::string prefix =
            std::string("ClockTownR8/Review/") + (clip.rain ? "rain/" : "day/") + clip.name + suffix;
        Gfx* skirt = AnjuRig_LoadDisplayList(prefix + "Skirt");
        if (!skirt || !loadPose(prefix + "Pose", 1, 0))
            return;
        Gfx* body = nullptr;
        // The crying clip includes its own accepted closed-eye atlas.
        if (options->motion != ANJU_RIG_MOTION_UMBRELLA_CRY && bodyName)
            body = AnjuRig_LoadDisplayList(prefix + bodyName);
        if (!body)
            body = AnjuRig_LoadDisplayList(prefix + "Body");
        if (body) {
            frame->fittedBody = body;
            frame->weightedSkirt = skirt;
        }
        return;
    }

    if ((options->motion != ANJU_RIG_MOTION_WALK && options->motion != ANJU_RIG_MOTION_RAIN) ||
        !PlayerFlexSkin::Finite(skelAnime->animLength) || skelAnime->animLength <= 0.f ||
        !PlayerFlexSkin::Finite(skelAnime->curFrame))
        return;
    const float phase = skelAnime->curFrame / skelAnime->animLength;
    if (!PlayerFlexSkin::Finite(phase))
        return;
    const auto phaseIndex =
        std::min<unsigned>(ANJU_RIG_POSE_FRAMES - 1, (phase - std::floor(phase)) * ANJU_RIG_POSE_FRAMES);
    const std::string motion = base + (options->motion == ANJU_RIG_MOTION_RAIN ? "Motion/Rain/" : "Motion/Walk/");
    char suffix[3];
    std::snprintf(suffix, sizeof(suffix), "%02u", phaseIndex);
    Gfx* skirt = AnjuRig_LoadDisplayList(motion + "Frame" + suffix);
    if (skirt && loadPose(motion + "Pose", ANJU_RIG_POSE_FRAMES, phaseIndex)) {
        frame->skirt = skirt;
        frame->weightedSkirt = AnjuRig_LoadDisplayList(motion + "WeightedFrame" + suffix);
    }
}

extern "C" const void* PlayerFlexSkin_GetPlan(void** skeleton, s32 matrixCount) {
    if (const void* plan = PlayerSkinFindPlan(skeleton, matrixCount)) {
        return plan;
    }
    if (!ResourceMgr_IsAltAssetsEnabled()) {
        return nullptr;
    }
    // Adult Link draws its own archive model over the Human animation and does
    // not register that skeleton with SkeletonPatcher. Require the exact
    // alternate rig and companions before substituting any weighted limbs.
    return PlayerSkinResolve(skeleton, matrixCount, "alt/objects/object_link_boy/gLinkAdultSkel");
}

static bool PlayerFlexSkin_SeasonalIdleHostEligible(const Player& player) {
    return player.transformation == PLAYER_FORM_HUMAN && !(player.stateFlags1 & PLAYER_STATE1_100000) &&
           CustomForms_ActiveForm() == CUSTOM_FORM_NONE;
}
#include "../../../../combo/actors/SeasonalIdleBridge.inc"
#include "../../../../combo/actors/SeasonalRootBridge.inc"
#include "../../../../combo/menu/LivingFileSelectPlayer.inc"
