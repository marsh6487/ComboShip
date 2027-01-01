#include "../../combo/hud/NotificationBannerState.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace ComboNotification;
int main() {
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
    std::cout << "PASS independent host/banner positions, viewport clamp, rounded persistence, hidden UI filter, fades "
                 "and smooth bars\n";
}
