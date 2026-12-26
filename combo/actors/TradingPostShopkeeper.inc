#include <fast/resource/type/DisplayList.h>
#include <fast/resource/type/Texture.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
#include <algorithm>
#include <array>
#include <bit>
#include <bitset>
#include <exception>
#include <memory>
#include <string>
#include <vector>

namespace {

struct ModelPaths {
    const char* stockSkeleton;
    const char* root;
    size_t limbCount;
    int matrixCount;
    int idleFrames;
    int noticeFrames;
};

// The stock FSN header overcounts both limbs and display lists. Its table
// contains 17 limbs, 16 of which own a drawable matrix.
constexpr ModelPaths kPurah = { "objects/object_fsn/gFsnSkel", "alt/objects/object_fsn/PurahTradingPost/",
                               17, 16, 24, 0 };
constexpr ModelPaths kIrene = { "objects/object_ani/gAniSkel", "alt/objects/object_ani/IreneTradingPost/",
                               15, 15, 64, 72 };
constexpr size_t kAtlasDimension = 2048;
constexpr uint16_t kMotionMagic = 0x5450;
constexpr std::array<const char*, TRADING_POST_EYE_COUNT> kEyeFolders = { "", "Eyes/Half/", "Eyes/Closed/" };

using LimbTable = std::vector<std::shared_ptr<SOH::SkeletonLimb>>;

struct RigResources {
    std::string path;
    std::shared_ptr<SOH::Skeleton> skeleton;
    LimbTable limbs;
    std::shared_ptr<SOH::Array> palette;
    std::vector<std::shared_ptr<Ship::IResource>> drawResources;
};

// Validate the archive-owned rig before its topology reaches the flex renderer.
bool VisitLimb(const LimbTable& limbs, size_t index, std::bitset<32>& seen) {
    if (index == 0xFF) {
        return true;
    }
    if (index >= limbs.size() || seen.test(index)) {
        return false;
    }
    seen.set(index);
    const auto& limb = limbs[index];
    return VisitLimb(limbs, limb->childIndex, seen) && VisitLimb(limbs, limb->siblingIndex, seen);
}

struct ModelResources : TradingPostShopkeeperModel {
    std::array<RigResources, TRADING_POST_EYE_COUNT> rigs;
    std::vector<int16_t> idleWords;
    std::vector<int16_t> noticeWords;
};

template <typename T>
std::shared_ptr<T> Load(Ship::ResourceManager& manager, const std::string& path) {
    return std::dynamic_pointer_cast<T>(manager.LoadResource(path, true));
}

bool HasResource(Ship::ResourceManager& manager, const std::string& path) {
    const auto archive = manager.GetArchiveManager();
    return archive && (archive->HasFile(path) || archive->HasFile(path + ".meta"));
}

bool MatchesLimbTable(const std::shared_ptr<SOH::Skeleton>& rig, size_t limbCount) {
    return rig && rig->type == SOH::SkeletonType::Flex && rig->limbType == SOH::LimbType::Standard &&
           rig->limbTableType == SOH::LimbType::Standard && rig->limbTable.size() == limbCount &&
           rig->skeletonHeaderSegments.size() == limbCount;
}

bool IsU16Array(const std::shared_ptr<SOH::Array>& array) {
    return array && array->ArrayType == SOH::ArrayResourceType::Scalar &&
           array->ArrayScalarType == SOH::ScalarType::ZSCALAR_U16 && array->ArrayCount == array->Scalars.size();
}

bool MatchesPalette(const std::shared_ptr<SOH::Array>& palette, int matrices, const RigResources* openRig) {
    if (!IsU16Array(palette)) {
        return false;
    }
    // Native flex palettes encode magic, version, native matrices and blend
    // matrices, followed by 24 words per inverse transform and 3 per blend.
    // Read through the resource type because GBI headers can define u16 as
    // a macro after the array resource has been declared.
    const auto& words = palette->Scalars;
    if (words.size() < 4 || words[0].GetU16() != 0x4E53 ||
        (words[1].GetU16() != 1 && words[1].GetU16() != 2) || words[2].GetU16() != matrices ||
        words[3].GetU16() > 256 - matrices ||
        words.size() != 4 + size_t(matrices) * 24 + size_t(words[3].GetU16()) * 3) {
        return false;
    }
    return !openRig || std::equal(words.begin(), words.end(), openRig->palette->Scalars.begin(),
                                  openRig->palette->Scalars.end(),
                                  [](const SOH::ScalarData& a, const SOH::ScalarData& b) {
                                      return a.GetU16() == b.GetU16();
                                  });
}

RigResources LoadRig(Ship::ResourceManager& manager, const std::string& root, const ModelPaths& paths,
                     const LimbTable& reference, const RigResources* openRig = nullptr) {
    RigResources rig;
    rig.path = root + "Skel";
    if (!HasResource(manager, rig.path)) {
        return {};
    }
    rig.skeleton = Load<SOH::Skeleton>(manager, rig.path);
    if (!MatchesLimbTable(rig.skeleton, paths.limbCount) ||
        rig.skeleton->limbCount != static_cast<int>(paths.limbCount) || rig.skeleton->dListCount != paths.matrixCount ||
        !rig.skeleton->skeletonData.flexSkeletonHeader.sh.segment) {
        return {};
    }
    rig.palette = Load<SOH::Array>(manager, rig.path + "/Skin/Palette");
    if (!MatchesPalette(rig.palette, paths.matrixCount, openRig)) {
        return {};
    }

    rig.limbs.reserve(paths.limbCount);
    rig.drawResources.reserve(1 + 2 * paths.matrixCount);
    int matrices = 0;
    for (size_t i = 0; i < paths.limbCount; ++i) {
        const std::string number = (i < 10 ? "0" : "") + std::to_string(i);
        const std::string limbPath = root + "Rig/Limb" + number;
        if (rig.skeleton->limbTable[i] != limbPath) {
            return {};
        }
        const auto limb = Load<SOH::SkeletonLimb>(manager, limbPath);
        if (!limb || limb->limbType != SOH::LimbType::Standard ||
            rig.skeleton->skeletonHeaderSegments[i] != limb->GetRawPointer()) {
            return {};
        }
        if (!reference.empty()) {
            const auto& original = reference[i];
            if (limb->childIndex != original->childIndex || limb->siblingIndex != original->siblingIndex ||
                limb->dListPtr.empty() != original->dListPtr.empty() ||
                (openRig && (limb->transX != original->transX || limb->transY != original->transY ||
                             limb->transZ != original->transZ))) {
                return {};
            }
        }
        rig.limbs.push_back(limb);
        if (!limb->dListPtr.empty()) {
            const std::string bodyPath = root + "Body/Limb" + number;
            if (limb->dListPtr != "__OTR__" + bodyPath) {
                return {};
            }
            const auto body = Load<Fast::DisplayList>(manager, bodyPath);
            const auto weighted = Load<Fast::DisplayList>(manager, rig.path + "/Skin/Limbs/Limb" + number);
            if (!body || !body->GetPointerSize() || !weighted || !weighted->GetPointerSize()) {
                return {};
            }
            rig.drawResources.push_back(body);
            rig.drawResources.push_back(weighted);
            ++matrices;
        }
    }
    std::bitset<32> seen;
    if (matrices != paths.matrixCount || rig.limbs.front()->siblingIndex != 0xFF ||
        !VisitLimb(rig.limbs, 0, seen) || seen.count() != rig.limbs.size()) {
        return {};
    }

    const auto atlas = Load<Fast::Texture>(manager, root + "Textures/Diffuse");
    if (!atlas || atlas->Type != Fast::TextureType::RGBA32bpp || atlas->Width != kAtlasDimension ||
        atlas->Height != kAtlasDimension || atlas->Flags != TEX_FLAG_LOAD_AS_RAW || atlas->HByteScale != 4.0f ||
        atlas->VPixelScale != 4.0f || !atlas->ImageData ||
        atlas->GetPointerSize() != kAtlasDimension * kAtlasDimension * 4) {
        return {};
    }
    rig.drawResources.push_back(atlas);
    return rig;
}

std::vector<int16_t> LoadMotion(Ship::ResourceManager& manager, const std::string& path, int frames, size_t joints) {
    try {
        if (!HasResource(manager, path)) {
            return {};
        }
        const auto array = Load<SOH::Array>(manager, path);
        const size_t sampleCount = size_t(frames) * joints * 3;
        if (!IsU16Array(array) || array->ArrayCount != 4 + sampleCount) {
            return {};
        }
        const auto& words = array->Scalars;
        if (words[0].GetU16() != kMotionMagic || words[1].GetU16() != 1 || words[2].GetU16() != frames ||
            words[3].GetU16() != joints) {
            return {};
        }
        std::vector<int16_t> samples;
        samples.reserve(sampleCount);
        for (size_t i = 4; i < words.size(); ++i) {
            samples.push_back(std::bit_cast<int16_t>(words[i].GetU16()));
        }
        return samples;
    } catch (const std::exception&) {
        return {};
    }
}

const TradingPostShopkeeperModel* LoadTradingPostShopkeeper(
    const std::shared_ptr<Ship::ResourceManager>& manager, const ModelPaths& paths, bool validateMmDonor) {
    try {
        const std::string root(paths.root);
        if (!manager || !HasResource(*manager, root + "Skel")) {
            return nullptr;
        }
        LimbTable stockLimbs;
        if (validateMmDonor) {
            const auto stock = Load<SOH::Skeleton>(*manager, paths.stockSkeleton);
            if (!MatchesLimbTable(stock, paths.limbCount)) {
                return nullptr;
            }
            stockLimbs.reserve(paths.limbCount);
            for (const auto& limbPath : stock->limbTable) {
                auto limb = Load<SOH::SkeletonLimb>(*manager, limbPath);
                if (!limb || limb->limbType != SOH::LimbType::Standard) {
                    return nullptr;
                }
                stockLimbs.push_back(std::move(limb));
            }
        }

        auto model = std::make_unique<ModelResources>();
        auto& openRig = model->rigs[TRADING_POST_EYE_OPEN];
        openRig = LoadRig(*manager, root, paths, stockLimbs);
        if (!openRig.skeleton) {
            return nullptr;
        }
        for (size_t i = TRADING_POST_EYE_HALF; i < kEyeFolders.size(); ++i) {
            try {
                model->rigs[i] = LoadRig(*manager, root + kEyeFolders[i], paths, openRig.limbs, &openRig);
            } catch (const std::exception&) {
                // A damaged optional eyelid pose falls back to the open rig.
            }
        }
        for (size_t i = 0; i < model->rigs.size(); ++i) {
            auto& rig = model->rigs[i];
            if (rig.skeleton) {
                model->eyes[i] = { rig.skeleton->skeletonData.flexSkeletonHeader.sh.segment, rig.path.c_str() };
            }
        }

        const size_t joints = paths.limbCount + 1;
        model->idleWords = LoadMotion(*manager, root + "Motion/Idle", paths.idleFrames, joints);
        if (!model->idleWords.empty()) {
            model->idle = { model->idleWords.data(), paths.idleFrames, static_cast<int>(joints) };
            if (paths.noticeFrames > 0) {
                model->noticeWords = LoadMotion(*manager, root + "Motion/Notice", paths.noticeFrames, joints);
                const size_t stride = joints * 3;
                const auto first = model->idleWords.begin();
                if (!model->noticeWords.empty() && std::equal(first, first + stride, model->noticeWords.begin()) &&
                    std::equal(first, first + stride, model->noticeWords.end() - stride)) {
                    model->notice = { model->noticeWords.data(), paths.noticeFrames, static_cast<int>(joints) };
                }
            }
        }
        model->dListCount = paths.matrixCount;
        return model.release();
    } catch (const std::exception&) {
        // An incomplete optional pack can fail during resource import.
        return nullptr;
    }
}

const TradingPostShopkeeperModel* LoadTradingPostShopkeeper(
    const std::shared_ptr<Ship::ResourceManager>& manager, bool partTimer, bool validateMmDonor) {
    return LoadTradingPostShopkeeper(manager, partTimer ? kIrene : kPurah, validateMmDonor);
}

void ReleaseTradingPostShopkeeper(const TradingPostShopkeeperModel* model) {
    delete static_cast<const ModelResources*>(model);
}

} // namespace
