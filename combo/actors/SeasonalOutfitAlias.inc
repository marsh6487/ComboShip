// Included after the host's active seasonal skeleton lookup.
extern "C" const char* PakLoader_GetSeasonalAlias(const char* symbol) {
    const char* skeleton = PakLoader_GetSeasonalSkeletonPath();
    if (!skeleton || !symbol || !*symbol || std::strchr(symbol, '/'))
        return nullptr;

    const auto resources = Ship::Context::GetRawInstance()->GetResourceManager();
    const auto archives = resources ? resources->GetArchiveManager() : nullptr;
    if (!archives)
        return nullptr;

    const char* root = std::strncmp(skeleton, "__OTR__", 7) == 0 ? skeleton + 7 : skeleton;
    std::string path(root, std::strrchr(root, '/') + 1);
    path += symbol;
    // Private archives mount on demand, after the legacy extension index is built.
    if (resources->IsAltAssetsEnabled()) {
        const std::string alternate = "alt/" + path;
        if (archives->HasFile(alternate) || archives->HasFile(alternate + ".meta"))
            path = alternate;
    }
    if (!archives->HasFile(path) && !archives->HasFile(path + ".meta"))
        return nullptr;

    // The segment command consumes this path after the player callback returns.
    static std::set<std::string> retainedPaths;
    return retainedPaths.insert("__OTR__" + path).first->c_str();
}
