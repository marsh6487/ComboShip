// Shared load and mount-scoped cache for private seasonal root anchors.
#include <bit>

namespace {
struct SeasonalRootCache {
    std::weak_ptr<Ship::ArchiveManager> archive;
    uint64_t revision = 0;
    bool alt = false;
    std::string route;
    std::optional<Vec3f> anchor;
};
SeasonalRootCache seasonalRootCache;
} // namespace

extern "C" bool PlayerFlexSkin_LoadSeasonalRoot(PlayState* play, const void* actor, void** skeleton,
                                                const Vec3s* joints, Vec3f* anchor) {
    if (!play || play != gPlayState || !actor || actor != GET_PLAYER(play) || !skeleton || !joints || !anchor ||
        joints != GET_PLAYER(play)->skelAnime.jointTable)
        return false;

    const char* active = PakLoader_GetSeasonalSkeletonPath();
    const char* drawn = PakLoader_GetSkinSkeletonPath(skeleton);
    if (!active || !drawn || std::string_view(active) != drawn)
        return false;
    const std::string_view route(active);
    if (!route.starts_with("__OTR__objects/seasonal_outfits/"))
        return false;

    auto context = Ship::Context::GetRawInstance();
    auto manager = context ? context->GetResourceManager() : nullptr;
    auto archives = manager ? manager->GetArchiveManager() : nullptr;
    if (!archives)
        return false;

    const auto revision = archives->GetMountRevision();
    const bool alt = manager->IsAltAssetsEnabled();
    if (seasonalRootCache.archive.lock() != archives || seasonalRootCache.revision != revision ||
        seasonalRootCache.alt != alt || seasonalRootCache.route != route) {
        seasonalRootCache = { archives, revision, alt, std::string(route), std::nullopt };
        const auto root = route.substr(7, route.rfind('/') - 7);
        const auto resource = std::dynamic_pointer_cast<SOH::Array>(
            PlayerFlexSkin_Load(std::string(root) + "/Animations/RootAnchor"));
        if (resource && resource->ArrayType == SOH::ArrayResourceType::Scalar &&
            resource->ArrayScalarType == SOH::ScalarType::ZSCALAR_U16 &&
            resource->ArrayCount == 5 && resource->Scalars.size() == 5 &&
            resource->Scalars[0].u16 == 0x5253 && resource->Scalars[1].u16 == 1) {
            seasonalRootCache.anchor = Vec3f{
                static_cast<f32>(std::bit_cast<s16>(resource->Scalars[2].u16)),
                static_cast<f32>(std::bit_cast<s16>(resource->Scalars[3].u16)),
                static_cast<f32>(std::bit_cast<s16>(resource->Scalars[4].u16)),
            };
        }
    }
    if (!seasonalRootCache.anchor)
        return false;
    *anchor = *seasonalRootCache.anchor;
    return true;
}
