#include "Rando/EntranceTracker.h"

#ifdef COMBO_BUILD
#include "2s2h/ShipUtils.h"
#include "Rando/EntranceTrackerDiscovery.h"
#include "Rando/EntranceTrackerNames.h"
#include "Rando/Logic/Logic.h"
#include "Rando/Rando.h"
#include "combo/ComboExport.h"
#include "combo/ComboGameMode.h"
#include "combo/ComboResolve.h"
#include "combo/rando/CrossDungeonTracker.h"
#include "combo/rando/CrossEntranceMmCatalogue.h"
#include "combo/rando/EntranceTrackerFilter.h"
#include "combo/rando/SoloEntranceMmRuntime.h"
#include "combo/rando/SoloEntranceMmOverworld.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/window/Window.h>
#include <spdlog/fmt/fmt.h>
#include <string_view>
#include "combo/menu/ComboMenuSharedContext.h"

namespace Rando::EntranceTracker {
namespace {
using namespace ComboRando::CrossDungeon;
namespace CategoryFilter = ComboRando::EntranceTrackerFilter;
using CategoryFilter::Category;

struct Row {
    std::vector<int32_t> indices;
    Pool pool;
    bool exit;
    std::string source;
    std::string destination;
    Category sourceCategory;
    Category destinationCategory;

    bool IsDiscovered(std::span<const uint16_t> discovered) const {
        return std::any_of(indices.begin(), indices.end(), [&](int32_t index) {
            return std::find(discovered.begin(), discovered.end(), index) != discovered.end();
        });
    }
};

std::string MmArrivalName(Endpoint endpoint, const std::vector<Dungeon>& catalogue) {
    bool preferSceneName = false;
    if (const auto* portal = FindTrackerPortal(catalogue, endpoint)) {
        if (endpoint == portal->entrance) {
            if (const auto* doorway = NamedDoorway(portal->id))
                return doorway->arrival;
            preferSceneName = portal->pool == Pool::Dungeon || portal->pool == Pool::Boss;
        }
        if (portal->pool == Pool::Grotto || IsInteriorPool(portal->pool)) {
            const std::string name = PortalSourceName(*portal);
            if (!name.empty())
                return endpoint == portal->entrance ? name : "Outside " + name;
        }
    }
    const auto region = Logic::Regions.find(Logic::GetRegionIdFromEntrance(endpoint.index));
    if (region != Logic::Regions.end()) {
        // Dungeon regions describe individual rooms, such as "Entrance" or "Lower".
        const std::string_view room = region->second.name;
        if (!preferSceneName && !room.empty() && room != "Entrance")
            return std::string(room);
        if (const std::string_view scene = Ship_GetSceneName(region->second.sceneId); scene != "Unknown")
            return std::string(scene);
    }
    return {};
}

std::string ArrivalName(Endpoint endpoint, const std::vector<Dungeon>& catalogue) {
    if (endpoint.game == 0) {
        const auto getName = reinterpret_cast<const char* (*)(int32_t)>(
            Combo_ResolveSym("soh", "SOH_GetEntranceTrackerDestinationLabel"));
        if (const char* name = getName ? getName(endpoint.index) : nullptr)
            return std::string("OoT · ") + name;
        return fmt::format("OoT entrance {:#06x}", endpoint.index);
    }
    if (auto name = MmArrivalName(endpoint, catalogue); !name.empty())
        return name;
    return fmt::format("Entrance {:#06x}", endpoint.index);
}

bool IsMmRetailShop(int32_t index) {
    const auto& interiors = ComboCrossMmCatalogue::Interiors();
    return std::any_of(interiors.begin(), interiors.end(), [index](const auto& interior) {
        return (interior.kind == InteriorKind::ShopDoor || interior.kind == InteriorKind::ShopPassage) &&
               (interior.entrance == index || interior.exit == index);
    });
}

Category ClassifyPortal(const Dungeon& portal) {
    if (portal.pool == Pool::Dungeon || portal.pool == Pool::Boss)
        return Category::Dungeon;
    if (portal.pool == Pool::Shop ||
        (portal.pool == Pool::Interior && portal.entrance.game == 1 && IsMmRetailShop(portal.entrance.index))) {
        return Category::Shop;
    }
    return Category::None;
}

Category ArrivalCategory(Endpoint endpoint, const std::vector<Dungeon>& catalogue) {
    if (const auto* portal = FindTrackerPortal(catalogue, endpoint)) {
        if (const auto category = ClassifyPortal(*portal); category != Category::None)
            return category;
    }
    if (endpoint.game == 0) {
        static const auto lookup =
            reinterpret_cast<int (*)(int32_t)>(Combo_ResolveSym("soh", "SOH_GetEntranceTrackerCategory"));
        if (lookup)
            return static_cast<Category>(lookup(endpoint.index));
    }
    return endpoint.game == 1 && IsMmRetailShop(endpoint.index) ? Category::Shop : Category::None;
}

std::vector<Row> BuildRows(const RuntimeState& runtime, bool showExits) {
    // A native index can be shared by an ingress and an exit. Resolve the source
    // the same way as MM's transition dispatcher, which tries BeforeNative first.
    std::map<int32_t, const Route*> routes;
    for (const auto& route : runtime.Routes()) {
        if (route.from.game == 1 && (route.phase == Phase::BeforeNative || !routes.contains(route.from.index)))
            routes[route.from.index] = &route;
    }
    const auto& catalogue = runtime.Catalogue();
    std::vector<Row> result;
    std::map<std::pair<Endpoint, Endpoint>, size_t> exitRows;
    for (const auto& [index, route] : routes) {
        const Dungeon* portal = nullptr;
        const bool exit = route->phase == Phase::BeforeNative;
        if (exit && !showExits)
            continue;
        if (!exit) {
            portal = runtime.FindEntrance(index);
        } else {
            const auto isExit = [&](const Dungeon& entry) {
                return entry.exit == route->from || std::find(entry.escapeExits.begin(), entry.escapeExits.end(),
                                                              route->from) != entry.escapeExits.end();
            };
            auto found = std::find_if(catalogue.begin(), catalogue.end(),
                                      [&](const Dungeon& entry) { return entry.pool == Pool::Boss && isExit(entry); });
            if (found == catalogue.end())
                found = std::find_if(catalogue.begin(), catalogue.end(), isExit);
            if (found != catalogue.end())
                portal = &*found;
        }
        if (!portal)
            continue;
        if (exit) {
            // First and repeat blue warps can use different indices for the same route.
            const auto [row, inserted] = exitRows.try_emplace({ portal->entrance, route->to }, result.size());
            if (!inserted) {
                result[row->second].indices.push_back(index);
                continue;
            }
        }
        const auto* doorway = NamedDoorway(portal->id);
        std::string source = doorway && !exit ? doorway->source : PortalSourceName(*portal);
        if (source.empty())
            source = ArrivalName(portal->entrance, catalogue);
        if (exit)
            source += portal->pool == Pool::Boss ? " (blue warp)" : " (exit)";
        result.push_back({ { index },
                           portal->pool,
                           exit,
                           std::move(source),
                           ArrivalName(route->to, catalogue),
                           ClassifyPortal(*portal),
                           ArrivalCategory(route->to, catalogue) });
    }
    std::sort(result.begin(), result.end(), [](const Row& a, const Row& b) {
        return std::tie(a.pool, a.exit, a.source, a.indices.front()) <
               std::tie(b.pool, b.exit, b.source, b.indices.front());
    });
    return result;
}

bool DrawIncomingFromOot(int slot, bool reveal, const ImGuiTextFilter& search, const std::vector<Dungeon>& catalogue,
                         Category category, bool expandMatches) {
    static const auto read =
        reinterpret_cast<ReadMmTrackerArrivals>(Combo_ResolveSym("soh", "SOH_ReadMmEntranceTrackerArrivals"));
    if (!read || !Combo_IsCombinedGame())
        return false;

    struct Incoming {
        const ImGuiTextFilter& search;
        const std::vector<Dungeon>& catalogue;
        Category category;
        std::vector<std::pair<std::string, std::string>> matches;
    } incoming{ search, catalogue, category, {} };
    const auto append = [](void* context, const char* source, int32_t index) {
        auto& data = *static_cast<Incoming*>(context);
        const Endpoint arrival{ 1, index };
        if (data.category != Category::None && data.category != ArrivalCategory(arrival, data.catalogue))
            return;
        auto destination = ArrivalName(arrival, data.catalogue);
        if (data.search.PassFilter(source) || data.search.PassFilter(destination.c_str()))
            data.matches.emplace_back(source, std::move(destination));
    };
    read(slot, reveal, append, &incoming);
    if (incoming.matches.empty())
        return false;
    if (expandMatches)
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    if (ImGui::TreeNode("Entrances from OoT")) {
        for (const auto& [source, destination] : incoming.matches)
            ImGui::TextWrapped("%s -> %s", source.c_str(), destination.c_str());
        ImGui::TreePop();
    }
    return true;
}

void DrawRoutes(int expectedSlot, bool foreground) {
    if ((foreground && !gPlayState) || gSaveContext.gameMode != GAMEMODE_NORMAL || expectedSlot < 0 ||
        expectedSlot > 2 || gSaveContext.fileNum != expectedSlot) {
        ImGui::TextUnformatted("Waiting for file load...");
        return;
    }

    uint64_t revision;
    const auto& runtime = GetRuntime(revision);
    if (!IS_RANDO || !runtime.Enabled()) {
        ImGui::TextUnformatted("This file has no shuffled MM entrances.");
        return;
    }

    static uint64_t previousRevision = UINT64_MAX;
    static std::vector<Row> rows;
    static ImGuiTextFilter search;
    static int selectedCategory = 0;
    if (previousRevision != revision) {
        rows = BuildRows(runtime, HasDecoupledExits());
        previousRevision = revision;
    }
    constexpr char revealCvar[] = "gRando.EntranceTracker.RevealDestinations";
    const bool allowReveal = !CVarGetInteger("gSettings.DisableChanges", 0);
    bool reveal = allowReveal && CVarGetInteger(revealCvar, 0);
    search.Draw("Search entrances");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
    const bool categoryChanged =
        ImGui::Combo("Filter", &selectedCategory, CategoryFilter::Labels, IM_ARRAYSIZE(CategoryFilter::Labels));
    const auto category = static_cast<Category>(selectedCategory);
    const bool expandMatches = search.IsActive() || categoryChanged;
    ImGui::BeginDisabled(!allowReveal);
    if (ImGui::Checkbox("Reveal undiscovered destinations", &reveal)) {
        CVarSetInteger(revealCvar, reveal);
        Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    }
    ImGui::EndDisabled();

    constexpr const char* pools[] = { "Dungeons", "Bosses", "Interiors", "Grottos", "Shops", "Doors", "Overworld" };
    const auto discovered = Discovered(gSaveContext.save.shipSaveInfo.rando);
    ImGui::BeginChild("MM Entrance Tracker Routes");
    auto group = rows.begin();
    bool hasMatches = DrawIncomingFromOot(expectedSlot, reveal, search, runtime.Catalogue(), category, expandMatches);
    while (group != rows.end()) {
        const auto pool = group->pool;
        const auto end = std::find_if(group, rows.end(), [pool](const Row& row) { return row.pool != pool; });
        std::vector<std::pair<const Row*, bool>> matches;
        for (auto row = group; row != end; ++row) {
            const bool visited = row->IsDiscovered(discovered);
            const bool showDestination = visited || reveal;
            if (CategoryFilter::Matches(category, row->sourceCategory,
                                        showDestination ? row->destinationCategory : Category::None) &&
                (search.PassFilter(row->source.c_str()) ||
                 (showDestination && search.PassFilter(row->destination.c_str())))) {
                matches.emplace_back(&*row, visited);
            }
        }
        if (!matches.empty()) {
            hasMatches = true;
            ImGui::SetNextItemOpen(true, expandMatches ? ImGuiCond_Always : ImGuiCond_Once);
            if (ImGui::TreeNode(pools[static_cast<size_t>(pool)])) {
                for (const auto& [row, visited] : matches)
                    ImGui::TextWrapped("%s -> %s", row->source.c_str(),
                                       visited || reveal ? row->destination.c_str() : "???");
                ImGui::TreePop();
            }
        }
        group = end;
    }
    if (!hasMatches)
        ImGui::TextUnformatted("No matching entrances.");
    ImGui::EndChild();
}
} // namespace

std::string GetRouteSourceLabel(int32_t entrance) {
    uint64_t revision;
    const auto& runtime = GetRuntime(revision);
    const Endpoint endpoint{ 1, entrance };
    const auto* portal = FindTrackerPortal(runtime.Catalogue(), endpoint);
    if (!portal) {
        return {};
    }
    if (endpoint == portal->entrance) {
        if (const auto* doorway = NamedDoorway(portal->id)) {
            return doorway->source;
        }
        return PortalSourceName(*portal);
    }
    auto name = MmArrivalName(portal->entrance, runtime.Catalogue());
    return name.empty() ? name : "Exit from " + name;
}

bool HasShuffledEntranceRoutes() {
    uint64_t revision;
    return IS_RANDO && GetRuntime(revision).Enabled();
}

std::string DiscoveredShuffledEntranceDestination(int32_t source) {
    if (!Combo_IsCombinedGame()) {
        source = ComboSoloMmOverworld::Canonicalize(source);
    }
    const auto discovered = Discovered(gSaveContext.save.shipSaveInfo.rando);
    if (std::find(discovered.begin(), discovered.end(), source) == discovered.end())
        return {};

    uint64_t revision;
    const auto& runtime = GetRuntime(revision);
    auto route = runtime.Lookup(Phase::BeforeNative, source);
    if (!route) {
        route = runtime.Lookup(Phase::AfterNative, source);
    }
    if (!route || route->to == Endpoint{ 1, source })
        return {};
    auto name = ArrivalName(route->to, runtime.Catalogue());
    if (constexpr std::string_view prefix = "OoT · "; route->to.game == 0 && name.starts_with(prefix)) {
        name.erase(0, prefix.size());
    }
    return name;
}

void Window::DrawElement() {
    DrawRoutes(gSaveContext.fileNum, true);
}
} // namespace Rando::EntranceTracker

extern "C" COMBO_EXPORT void MM_DrawEntranceTracker(int expectedSlot, int foreground) {
    ComboMenuContext::UseSharedImGuiContext();
    Rando::EntranceTracker::DrawRoutes(expectedSlot, foreground != 0);
}

extern "C" COMBO_EXPORT const char* MM_GetEntranceTrackerDestinationLabel(int32_t entrance) {
    using namespace Rando::EntranceTracker;
    uint64_t revision;
    const auto& runtime = GetRuntime(revision);
    static std::string label;
    label = MmArrivalName({ 1, entrance }, runtime.Catalogue());
    return label.empty() ? nullptr : label.c_str();
}

extern "C" COMBO_EXPORT int MM_IsEntranceTrackerShop(int32_t entrance) {
    return Rando::EntranceTracker::IsMmRetailShop(entrance);
}
#endif
