#include <cassert>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include "../soh/unbound/SceneDrawPreload.h"
#include "../soh/unbound/TempleSagesPreload.h"

namespace {
struct Archives {
    std::set<std::string> mounted;
    bool HasFile(const std::string& path) const {
        return mounted.contains(path);
    }
};
struct Owner {
    bool alt = false;
    bool fail = false;
    std::shared_ptr<Archives> archives = std::make_shared<Archives>();
    std::set<std::string> cached;
    std::vector<std::string> queued;
    auto GetArchiveManager() {
        return archives;
    }
    bool IsAltAssetsEnabled() const {
        return alt;
    }
    bool GetCachedResource(const std::string& path, bool exact) const {
        assert(exact);
        return cached.contains(path);
    }
    // No synchronous load or wait operation is available to the policy.
    void LoadResourceAsync(const std::string& path, bool exact, int priority) {
        assert(exact && priority == -1);
        assert(archives->HasFile(path) || archives->HasFile(path + ".meta"));
        if (fail) {
            throw std::runtime_error("worker unavailable");
        }
        queued.push_back(path);
    }
};
} // namespace

int main() {
    using namespace SOH::Unbound;
    Owner owner;
    const std::string annex = "custom/temple_sages/annex_opa";
    const std::string host = "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128";
    const std::string group = "custom/temple_sages/chamber/kenjyanoma_room_0DL_010CD8_tri_2";
    const std::string portal = "custom/temple_sages/portals/water/";
    owner.archives->mounted = { "alt/" + annex,
                                host,
                                "alt/" + host,
                                group,
                                "alt/" + group + ".meta",
                                portal + "geometry",
                                "scenes/tokinoma/rooms/0.json",
                                "custom/temple_sages/chamber/part_30" };
    auto run = [&]() {
        owner.queued.clear();
        SceneDrawPreload preload(owner, -1);
        PreloadTempleSagesDrawResources(preload);
    };
    run();
    assert(owner.queued.empty());
    owner.alt = true;
    run();
    assert(owner.queued == std::vector<std::string>({ "alt/" + host, "alt/" + annex, "alt/" + group }));
    owner.archives->mounted.insert(annex);
    owner.archives->mounted.insert(portal + "effect");
    owner.archives->mounted.insert(portal + "texture_detail");
    owner.cached.insert("alt/" + group);
    run();
    assert(owner.queued ==
           std::vector<std::string>({ "alt/" + host, "alt/" + annex, portal + "geometry", portal + "texture_detail" }));
    owner.alt = false;
    run();
    assert(owner.queued ==
           std::vector<std::string>({ host, annex, group, portal + "geometry", portal + "texture_detail" }));
    owner.cached.insert(owner.queued.begin(), owner.queued.end());
    run();
    assert(owner.queued.empty());
    owner.cached.clear();
    owner.fail = true;
    run();
    assert(owner.queued.empty());
    owner.archives.reset();
    run();
    assert(owner.queued.empty());
}
