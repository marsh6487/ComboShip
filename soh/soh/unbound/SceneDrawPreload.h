#pragma once

#include <string>

namespace SOH::Unbound {

// One snapshot per approach. Never keep a path, resource, or pending future across pack changes.
// Both rooms use the ordinary OoT cache. Exact loads avoid applying Alt selection a second time.
template <typename Manager, typename Priority> class SceneDrawPreload {
  public:
    SceneDrawPreload(Manager& owner, Priority priority)
        : owner(owner), priority(priority), alternate(owner.IsAltAssetsEnabled()) {
    }

    bool Has(const std::string& path) const {
        return (alternate && Exists("alt/" + path)) || Exists(path);
    }

    bool Queue(const std::string& path) const {
        std::string selected = path;
        if (alternate && Exists("alt/" + path)) {
            selected = "alt/" + path;
        } else if (!Exists(path)) {
            return false;
        }
        if (owner.GetCachedResource(selected, true)) {
            return false;
        }

        // A speculative read may fail during shutdown. The normal scene loader owns errors and retries.
        try {
            (void)owner.LoadResourceAsync(selected, true, priority);
            return true;
        } catch (...) { return false; }
    }

  private:
    bool Exists(const std::string& path) const {
        const auto archives = owner.GetArchiveManager();
        return archives && (archives->HasFile(path) || archives->HasFile(path + ".meta"));
    }

    Manager& owner;
    Priority priority;
    bool alternate;
};

} // namespace SOH::Unbound
