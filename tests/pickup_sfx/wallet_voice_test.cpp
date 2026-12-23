#include "combo/audio/OptionalSfxMixer.h"
#include "combo/audio/WalletSfx.h"
#include "tests/test_require.h"

#include <array>
#include <cstdio>

using namespace ComboWalletSfx;
constexpr size_t kBase = 7; // leave existing pickup cue IDs untouched
constexpr size_t kWallet = 1;
using Mixer = ComboOptionalSfx::Mixer<kBase + CueCount, 2>;

static Mixer::Bank Bank() {
    Mixer::Bank bank{};
    bank[0] = { 10, 20, 30 }; // independent pickup voice
    bank[kBase + CountUp] = { 100, 101, 102 };
    bank[kBase + CountUpEnd] = { 200, 201, 202 };
    bank[kBase + CountDown] = { 300, 301, 302 };
    bank[kBase + CountDownEnd] = { 400, 401, 402 };
    bank[kBase + Max] = { 500, 501, 502 };
    return bank;
}

static void Frame(Mixer& mixer, int value) {
    std::array<int16_t, 2> out{};
    mixer.Mix(out.data(), 1, 1.0f);
    REQUIRE(out[0] == value && out[1] == value);
}

int main() {
    Mixer mixer;
    mixer.SetBank(Bank());
    auto update = [&](int before, int after, int remaining, int cap = 99) {
        return Update(mixer, kBase, kWallet, before, after, remaining, cap);
    };
    REQUIRE(mixer.Play(0, 0));
    REQUIRE(update(0, 1, 10));
    Frame(mixer, 110);
    REQUIRE(update(1, 2, 9));
    Frame(mixer, 121); // no restart: the second sample, plus independent pickup
    REQUIRE(update(2, 3, 8));
    Frame(mixer, 132);
    REQUIRE(update(3, 4, 7));
    Frame(mixer, 100); // repeat after the clip actually finishes
    REQUIRE(update(4, 5, 0));
    Frame(mixer, 200); // exact final step replaces the count with the end cue
    REQUIRE(!update(5, 5, 0));
    Frame(mixer, 201); // an idle tick does not interrupt the ending
    Frame(mixer, 202);
    Frame(mixer, 0);

    REQUIRE(update(50, 40, -30));
    Frame(mixer, 300);
    REQUIRE(update(40, 39, -29));
    Frame(mixer, 301);
    REQUIRE(update(39, 38, 3));
    Frame(mixer, 400);
    REQUIRE(update(38, 39, 5)); // new actual direction replaces old terminal
    Frame(mixer, 100);
    REQUIRE(update(39, 38, -5));
    Frame(mixer, 300);
    REQUIRE(update(1, 0, -100)); // overdraw clamps early; end, not repeat
    Frame(mixer, 400);
    REQUIRE(update(98, 99, 50)); // cap achieved with pending excess
    Frame(mixer, 500);
    REQUIRE(!update(99, 99, 50));
    Frame(mixer, 501);
    REQUIRE(!update(99, 99, 0));
    Frame(mixer, 502);
    Frame(mixer, 0);

    REQUIRE(update(30, 31, 9));
    Frame(mixer, 100);
    REQUIRE(!update(31, 31, 0)); // canceled/netted transaction stops running cue
    Frame(mixer, 0);
    REQUIRE(update(30, 31, 9));
    mixer.Reset(); // inactive host, teardown or audio reset
    Frame(mixer, 0);
    REQUIRE(update(31, 32, 8));
    Frame(mixer, 100);

    auto bank = Bank();
    bank[kBase + CountDown].clear();
    bank[kBase + Max].clear();
    mixer.SetBank(std::move(bank));
    REQUIRE(update(20, 21, 5));
    Frame(mixer, 100);
    REQUIRE(!update(21, 20, -5)); // native fallback should not leave old voice running
    Frame(mixer, 0);
    REQUIRE(update(20, 19, 0)); // available end despite missing continuing cue
    Frame(mixer, 400);
    REQUIRE(!update(98, 99, 0)); // missing max requests fallback instead
    Frame(mixer, 0);
    puts("PASS wallet voice: direction, sample continuity/repeat, terminal cues, full/empty/cancel/reset, pickup overlap and absent-cue fallback");
}
