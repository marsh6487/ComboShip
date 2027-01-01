#include "../../combo/hud/NotificationOotPickups.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <set>
using namespace ComboNotification;
static void TestPickupIcons() {
    for (int owner : { 0, 1 }) {
        const std::string inventory = owner ? "__OTR__icon_item_static_yar/" : "__OTR__textures/icon_item_static/";
        const std::string quest = owner ? "__OTR__icon_item_24_static_yar/" : "__OTR__textures/icon_item_24_static/";
        const std::string hud = owner ? "__OTR__parameter_static/" : "__OTR__textures/parameter_static/";
        std::set<std::array<float, 4>> colors;
        for (auto name : { "Green Rupee", "Blue Rupee", "Yellow Rupee", "Red Rupee", "Purple Rupee", "Silver Rupee",
                           "Huge Rupee" }) {
            auto icon = PickupIcon(owner, name);
            assert(icon.owner == owner && icon.path == hud + "gRupeeCounterIconTex");
            assert(icon.tint[3] == 1.f && colors.insert(icon.tint).second);
        }
        assert(PickupIcon(owner, "10 Rupees").tint == PickupIcon(owner, "Yellow Rupee").tint);
        assert(PickupIcon(owner, "Greg the Green Rupee").tint == PickupIcon(owner, "Green Rupee").tint);
        assert(PickupIcon(owner, "Heart Container").path == quest + "gQuestIconHeartContainerTex");
        assert(PickupIcon(owner, "Recovery Heart").path == hud + "gHeartFullTex");
        assert(PickupIcon(owner, "Heart Piece").path ==
               quest + (owner ? "gQuestIconPieceOfHeartTex" : "gQuestIconHeartPieceTex"));
        for (auto name : { "Deku Seeds", "Deku Seeds (30)", "Buy Deku Seeds (30)" }) {
            auto seed = PickupIcon(owner, name);
            assert(seed.owner == 0 && seed.path == "__OTR__textures/icon_item_static/gItemIconDekuSeedsTex");
        }
        for (auto name : { "Bombs (5)", "Bombs (10)", "Bombs (20)", "5 Bombs", "10 Bombs", "Buy Bombs (5) [25]" })
            assert(PickupIcon(owner, name).path == inventory + "gItemIconBombTex");
        assert(PickupIcon(owner, "10 Bombchus").path == inventory + "gItemIconBombchuTex");
        assert(PickupIcon(owner, "Buy Deku Nut (5)").path == inventory + "gItemIconDekuNutTex");
        assert(PickupIcon(owner, "5 Deku Sticks").path == inventory + "gItemIconDekuStickTex");
        assert(PickupIcon(owner, "Arrows (10)").path == inventory + "gItemIconBowTex");
        for (auto name : { "Heart Container Trap", "Bomb Bag", "Fire Arrows", "Deku Nut Bag", "Deku Seeds (Trap)", "" })
            assert(PickupIcon(owner, name).path.empty());
    }
    assert(OotPickupIcon(ITEM_RUPEE_GOLD).tint == PickupIcon(0, "Huge Rupee").tint);
    assert(OotPickupIcon(ITEM_HEART_CONTAINER).path == PickupIcon(0, "Heart Container").path);
    assert(OotPickupIcon(ITEM_HEART_PIECE_2).path == PickupIcon(0, "Piece of Heart").path);
    assert(PickupIcon(0, "Quarter Heart").path == PickupIcon(0, "Piece of Heart").path);
    assert(OotPickupIcon(ITEM_SEEDS_30).path == PickupIcon(0, "Deku Seeds").path);
    for (auto id : { ITEM_BOMBS_5, ITEM_BOMBS_10, ITEM_BOMBS_20, ITEM_BOMBS_30 })
        assert(OotPickupIcon(id).path == PickupIcon(0, "Bombs").path);
    assert(OotPickupIcon(ITEM_NONE).path.empty());
    std::cout << "PASS OoT and MM receipt pickup paths, owners, denominations, "
                 "counts and exclusions\n";
}
int main() {
    TestPickupIcons();
    for (bool items : { false, true }) {
        for (bool music : { false, true }) {
            assert(BannerEnabled(Kind::Item, items, music) == items);
            assert(BannerEnabled(Kind::Music, items, music) == music);
            assert(BannerEnabled(Kind::Generic, items, music));
        }
    }
    assert(std::strcmp(kItemBannerCvar, kMusicBannerCvar));
    for (int host = 0; host < 2; ++host) {
        assert(std::strcmp(OffsetX(host, Kind::Music), OffsetX(host, Kind::Item)));
        assert(std::strcmp(OffsetY(host, Kind::Music), OffsetY(host, Kind::Item)));
    }
    assert(std::strcmp(OffsetX(0, Kind::Music), OffsetX(1, Kind::Music)));
    assert(std::strcmp(OffsetY(0, Kind::Item), OffsetY(1, Kind::Item)));
    for (int corner = 0; corner < 4; ++corner) {
        for (float width : { 320.f, 640.f, 1280.f, 1920.f }) {
            for (float height : { 240.f, 480.f, 720.f, 1080.f }) {
                for (float size : { .8f, 1.8f, 3.6f }) {
                    for (Kind kind : { Kind::Music, Kind::Item }) {
                        for (int delta : { -2500, -250, 0, 250, 2500 }) {
                            const auto p =
                                Place(17, 23, width, height, Corner(corner, kind), size, delta, -delta, kind);
                            assert(p.x >= 17 && p.y >= 23 && p.x + p.width <= 17 + width + .01f &&
                                   p.y + p.height <= 23 + height + .01f);
                            const auto restored =
                                Place(17, 23, width, height, Corner(corner, kind), size, p.offsetX, p.offsetY, kind);
                            assert(std::abs(restored.x - p.x) <= width / 1000.f + .01f);
                            assert(std::abs(restored.y - p.y) <= height / 1000.f + .01f);
                        }
                    }
                }
            }
        }
    }
    const auto song = Place(0, 0, 1280, 720, Corner(3, Kind::Music), 1.8f, 0, 0, Kind::Music);
    const auto item = Place(0, 0, 1280, 720, 3, 1.8f, 0, 0, Kind::Item);
    const auto movedSong = Place(0, 0, 1280, 720, Corner(3, Kind::Music), 1.8f, -300, 200, Kind::Music);
    assert(song.y + song.height < item.y && movedSong.x != song.x && movedSong.y != song.y);
    assert(Visible(Kind::Music, true) && Visible(Kind::Item, true) && !Visible(Kind::Generic, true));
    assert(Visible(Kind::Generic, false) && Alpha(0, 10) == 0 && Alpha(1, 1) == 1 && Alpha(1, 0) == 0);
    std::array<float, 11> bars{};
    for (int i = 0; i < 300; ++i) {
        auto previous = bars;
        StepBars(bars, i / 60.f, 1.f / 60);
        for (int j = 0; j < 11; ++j)
            assert(bars[j] >= 0 && bars[j] <= 1 && std::abs(bars[j] - previous[j]) < .25f);
    }
    assert(bars[0] != bars[5]);
    std::cout << "PASS independent host/banner positions, viewport clamp, "
                 "rounded persistence, hidden UI filter, fades "
                 "and smooth bars\n";
}
