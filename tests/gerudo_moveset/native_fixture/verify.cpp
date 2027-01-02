#include "PlayerSkinSource.h"
#include "PlayerSpringMotion.h"
#include "GerudoPoc14Blade.h"
#include "GerudoPoc14Run.h"
#include <fstream>
#include <iterator>
#include <cassert>
#include <iostream>
#include <memory>
#include <set>
#include "ship/resource/archive/GerudoPoc14Priority.h"
std::vector<uint8_t> bytes(std::string p) {
    std::ifstream f(p, std::ios::binary);
    assert(f);
    return { std::istreambuf_iterator<char>(f), {} };
}
std::vector<uint16_t> words(std::string p) {
    auto v = bytes(p);
    std::vector<uint16_t> x;
    for (size_t i = 0; i < v.size(); i += 2)
        x.push_back(v[i] | (uint16_t(v[i + 1]) << 8));
    return x;
}
int main(int argc, char** argv) {
    assert(argc == 3);
    std::string age = argv[1], d = std::string(argv[2]) + "/";
    auto palette = words(d + "palette_" + age + ".bin");
    auto p = PlayerFlexSkin::Decode(palette, 18);
    assert(p);
    auto w = bytes(d + "weights_" + age + ".bin");
    auto path = "__OTR__objects/forms/gerudo/object_link_" + std::string(age == "Adult" ? "boy" : "child") + "/gLink" +
                age + "Skel/Skin/Source/";
    auto plan = PlayerSkinSource::Decode(w, p->inverse, path);
    assert(plan && plan->vertices.size() == 8954 && plan->buffers.size() == 19);
    auto springs = PlayerSpringMotion::Decode(words(d + "springs_" + age + ".bin"),
                                              PlayerSpringMotion::PaletteFingerprint(palette), 18, p->blends.size());
    assert(springs && springs->springs.size() == 7);
    for (const auto& original : springs->springs) {
        const auto spring = PlayerSpringMotion::GerudoPoc14Constrained(original);
        if (spring.anchor == 1 || spring.anchor == 4) {
            assert(spring.limit <= .73f && spring.strength < original.strength);
        } else {
            assert(spring == original);
        }
        PlayerSpringMotion::State state;
        float peak = 0;
        for (int i = 0; i < 300; ++i) {
            PlayerSpringMotion::Step(state, spring,
                                     { float(3 * std::sin(i * .45)), float(3 * std::cos(i * .45)), 0.f });
            float length = std::sqrt(state.offset.x * state.offset.x + state.offset.y * state.offset.y +
                                     state.offset.z * state.offset.z);
            assert(length <= spring.limit + .00001f && std::isfinite(length));
            peak = std::max(peak, length);
        }
        assert(peak > 0);
        PlayerSpringMotion::Step(state, spring, { 1000, 0, 0 });
        assert(state.offset.x == 0);
        std::cout << "bounded spring displacement " << peak << " / " << spring.limit << " native world units\n";
    }
    Vec3f l, b, r, rb;
    GerudoPoc14_BladePoints(age == "Adult", false, &l, &b);
    GerudoPoc14_BladePoints(age == "Adult", true, &r, &rb);
    assert(l.x > b.x && l.y == r.y && l.z == -r.z);
    s16 gait[20 * 67], carry[20 * 67], armed[20 * 67], output[20 * 67];
    for (int i = 0; i < 20 * 67; ++i) {
        gait[i] = i;
        carry[i] = -i;
        armed[i] = 2000 + i;
    }
    GerudoPoc14_ComposeRun(gait, carry, armed, output);
    for (int i = 0; i < 20 * 67; ++i)
        assert(output[i] == (i % 67 < 30 ? gait[i] : i % 67 < 66 ? armed[i] : carry[i]));
    GerudoPoc14_ComposeRun(gait, carry, nullptr, output);
    for (int i = 0; i < 20 * 67; ++i)
        assert(output[i] == (i % 67 < 30 ? gait[i] : carry[i]));
    s16 idle[67]{}, corrected[67]{};
    idle[1] = 3500; idle[12] = 4800; idle[13] = 1000;
    idle[21] = -4800; idle[22] = -1000; idle[14] = 1234; idle[66] = 9;
    GerudoPoc14_ComposeIdle(idle, corrected, 1, age == "Child");
    assert(corrected[1] == (age == "Child" ? 2321 : 3300));
    assert(corrected[12] == 2800 && corrected[21] == -2800 && corrected[13] == 500 && corrected[22] == -500);
    assert(corrected[14] == idle[14] && corrected[66] == idle[66]);
    struct MockArchive {
        std::set<std::string> files;
        bool HasFile(const std::string& path) const { return files.contains(path); }
    };
    using namespace Ship::GerudoPoc14Priority;
    auto approved = std::make_shared<MockArchive>();
    approved->files = {"objects/forms/gerudo/object_link_boy/POC14/FreeRun",
                       "objects/forms/gerudo/object_link_child/POC14/FreeRun",
                       "objects/forms/gerudo/object_link_boy/gLinkAdultSkel/Skin/Palette",
                       "objects/forms/gerudo/object_link_child/gLinkChildSkel/Skin/Palette"};
    auto legacy = std::make_shared<MockArchive>();
    assert(Approved(approved) && !Approved(legacy));
    const char* collision = "objects/forms/gerudo/object_link_child/gLinkChildSkel";
    assert(Preserve(collision, Approved(legacy), approved));
    assert(!Preserve(collision, Approved(approved), legacy));
    assert(!Preserve("objects/forms/kafei/object_link_boy/gLinkAdultSkel", false, approved));
    assert(!Preserve(collision, false, legacy));
    assert(!Preserve(collision, true, approved)); // full new authored pack may supersede
    std::cout << "PASS Gerudo legacy archive precedence, bounded hip springs, isolated idle retarget\n";
    std::cout << age << ": decoded " << plan->vertices.size() << " source vertices, " << plan->buffers.size()
              << " buffers; spring, blade, run contracts pass\n";
}
