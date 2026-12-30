#include "combo/audio/OptionalSfxMixer.h"
#include "combo/audio/WalletSfx.h"
#include "tests/test_require.h"

#include <cstdio>

using namespace ComboWalletSfx;

static Player::Bank Bank() {
    Player::Bank bank;
    for (unsigned cue = 0; cue < CueCount; ++cue) {
        bank[cue].assign(2000, 10);
        bank[cue][0] = (cue + 1) * 1000;
    }
    return bank;
}

static void CheckSteps(Player& player, std::initializer_list<Cue> expected) {
    const size_t frames = Player::CoalesceSamples + expected.size() * Player::StepSamples + 2000;
    std::vector<int16_t> out(frames * 2, 10); // independent pickup already in output
    player.Mix(out.data(), frames, 1.0f);
    auto it = expected.begin();
    for (size_t i = 0; i < frames; ++i) {
        REQUIRE(out[2 * i] == out[2 * i + 1]);
        if (i >= Player::CoalesceSamples && (i - Player::CoalesceSamples) % Player::StepSamples == 0 &&
            it != expected.end()) {
            const int onset = (*it + 1) * 1000;
            REQUIRE(out[2 * i] > onset * 0.59 && out[2 * i] <= onset + 30);
            ++it;
        } else {
            REQUIRE(out[2 * i] < 100);
        }
    }
    REQUIRE(it == expected.end());
    REQUIRE(out.back() == 10);
}

int main() {
    Player player;
    player.SetBank(Bank());
    REQUIRE(player.Update(10, 14, 10, 99, 1));
    REQUIRE(player.Update(14, 15, 9, 99, 1)); // accelerated + native, same visible step
    REQUIRE(player.Update(15, 20, 4, 99, 2));
    REQUIRE(player.Update(20, 23, 1, 99, 3));
    REQUIRE(player.Update(23, 24, 0, 99, 3)); // terminal supersedes same-frame count
    REQUIRE(!player.Update(24, 24, 0, 99, 4));
    CheckSteps(player, { CountUp, CountUp, CountUpEnd });

    player.Reset();
    REQUIRE(player.Update(80, 70, -45, 99, 10));
    REQUIRE(player.Update(70, 66, -41, 99, 10));
    REQUIRE(player.Update(66, 30, -5, 99, 11));
    REQUIRE(player.Update(30, 25, 0, 99, 12));
    REQUIRE(!player.Update(25, 25, 0, 99, 13));
    CheckSteps(player, { CountDown, CountDown, CountDownEnd });

    player.Reset();
    REQUIRE(player.Update(1, 0, -100, 99, 20));
    REQUIRE(player.Update(90, 99, 50, 99, 21));
    REQUIRE(!player.Update(99, 99, 50, 99, 22));
    CheckSteps(player, { CountDownEnd, Max });

    auto bank = Bank();
    bank[CountDown].clear();
    bank[Max].clear();
    player.SetBank(std::move(bank));
    REQUIRE(player.Update(20, 21, 5, 99, 30));
    REQUIRE(!player.Update(21, 20, -5, 99, 31));
    CheckSteps(player, {});
    REQUIRE(player.Update(20, 19, 0, 99, 32));
    CheckSteps(player, { CountDownEnd });
    REQUIRE(!player.Update(98, 99, 0, 99, 33));
    CheckSteps(player, {});
    REQUIRE(player.Update(30, 31, 9, 99, 34));
    player.Reset();
    CheckSteps(player, {});
    puts("PASS wallet cadence: both directions, same-frame coalescing, endings, max, pickup overlap, fallback and reset");
}
