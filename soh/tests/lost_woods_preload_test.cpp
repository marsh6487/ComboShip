#include "../soh/unbound/LostWoodsPreload.h"

#include <cstdlib>
#include <iostream>
#include <set>
#include <string>

namespace {
const std::string root = "custom/prelude/spot10_scene/";
const std::string authored = root + "reauthorPOC1/room10/" + root;
const std::string room = root + "added/room0";
const std::string water = "objects/object_spot06_objects/gLakeHyliaWaterTex";

void Check(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

struct Probe {
    std::set<std::string> mounted;
    std::set<std::string> queued;
    int probes = 0;

    bool Has(const std::string& path) {
        ++probes;
        return mounted.count(path) != 0;
    }

    bool Queue(const std::string& path) {
        if (!Has(path)) {
            return false;
        }
        Check(queued.insert(path).second, "duplicate request");
        return true;
    }
};
} // namespace

int main() {
    using SOH::Unbound::PreloadLostWoodsDrawResources;
    Probe p;
    for (int i = -1; i <= 11; ++i) {
        if (i != 8) {
            PreloadLostWoodsDrawResources(p, i, room.c_str());
        }
    }
    PreloadLostWoodsDrawResources(p, 8, nullptr);
    PreloadLostWoodsDrawResources(p, 8, "scenes/spot10/rooms/10.json");
    Check(p.probes == 0, "unrelated visits should not touch the archive");

    const auto approach = [&] {
        p.queued.clear();
        PreloadLostWoodsDrawResources(p, 8, room.c_str());
    };
    p.mounted = { water, authored + "moved0", root + "recipe17_tex0" };
    approach();
    Check(p.queued.empty(), "missing custom room");
    p.mounted.insert(room);
    approach();
    Check(p.queued.empty(), "orphaned overlay leaf");
    p.mounted.insert(authored + "moved0Vtx");
    approach();
    Check(p.queued == std::set<std::string>{ authored + "moved0", authored + "moved0Vtx" },
          "unrelated large textures must stay cold");

    p.mounted = { room,
                  room + "OpaDL",
                  room + "XluDL",
                  water,
                  root + "paste259",
                  root + "paste260",
                  root + "moved1790",
                  root + "recipe17_tex0",
                  root + "recipe17_tex1" };
    for (const char* part : { "moved0", "moved0Vtx", "paste7Vtx", "paste33Vtx", "paste224Vtx", "cuboid29_tex0",
                              "layer_moved1791_416_0Tex", "layer_extrude0_416_0Tex", "layer_extrude1_416_0Tex" }) {
        p.mounted.insert(root + part);
    }
    for (const char* name : { "sp10_kabe_02r_35800", "sp10_kabe_03r_46300", "s04_kusa_04_0", "s04_kusa_05_2A00" }) {
        p.mounted.insert(std::string("scenes/shared/spot10_scene/") + name);
    }
    approach();
    Check(p.queued.size() == 18 && p.queued.count(room) == 0, "draw-only budget");
    Check(p.queued.count(room + "OpaDL") && p.queued.count(room + "XluDL") && p.queued.count(water) &&
              p.queued.count(root + "recipe17_tex0") && p.queued.count(root + "recipe17_tex1"),
          "stump layout missing entry lists or cold dependencies");

    p.mounted.insert({ authored + "moved0", authored + "moved0Vtx", authored + "paste7Vtx" });
    approach();
    Check(p.queued.size() == 18 && p.queued.count(authored + "paste7Vtx") && !p.queued.count(root + "paste7Vtx") &&
              p.queued.count(root + "paste33Vtx"),
          "mixed layout must prefer reauthored paths and retain existing dependencies");

    p.mounted.erase(root + "paste260");
    p.mounted.erase(root + "moved1790");
    approach();
    Check(p.queued.size() == 15 && !p.queued.count(water) && !p.queued.count(root + "recipe17_tex0") &&
              !p.queued.count(root + "recipe17_tex1"),
          "missing consumers must exclude large textures");
    return 0;
}
