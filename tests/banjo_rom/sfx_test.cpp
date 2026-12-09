#include "BanjoSfx.h"
#include "BanjoSfxDecode.h"
#include "banjo_rom.h"
#include "combo/gameplay/CrossoverAssetPath.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <iostream>

extern "C" FILE *Nei_OpenCrossoverFile(const char *path) {
  return Crossover::OpenFile(path);
}

static void Store(std::vector<uint8_t> &bytes, size_t offset, uint32_t value,
                  size_t width) {
  while (width != 0) {
    bytes[offset + --width] = static_cast<uint8_t>(value);
    value >>= 8;
  }
}

static std::vector<uint8_t> MakeBank(uint8_t revision) {
  const size_t shift = revision ? 0x35E0 : 0;
  const size_t ctl = 0xD846C0 + shift;
  const size_t tbl = 0xD954B0 + shift;
  std::vector<uint8_t> rom(BANJO_ROM_SIZE);
  Store(rom, 0, 0x80371240, 4);
  rom[0x3E] = 'E';
  rom[0x3F] = revision;
  Store(rom, ctl, 0x42310001, 4); // ALBankFile with one bank
  Store(rom, ctl + 4, 0x10, 4);   // Bank offset
  Store(rom, ctl + 0x10, 1, 2);   // One instrument
  Store(rom, ctl + 0x1C, 0x20, 4);
  Store(rom, ctl + 0x2E, 2, 2); // Two sounds
  Store(rom, ctl + 0x30, 0x40, 4);
  Store(rom, ctl + 0x34, 0x50, 4);
  Store(rom, ctl + 0x44, 0x60, 4); // First key map, then wave
  Store(rom, ctl + 0x48, 0x80, 4);
  Store(rom, ctl + 0x54, 0x68, 4);
  Store(rom, ctl + 0x58, 0x80, 4);
  rom[ctl + 0x4D] = rom[ctl + 0x5D] = 127; // Full sample volume
  rom[ctl + 0x60] = 2; // Original bank links use one-based IDs
  rom[ctl + 0x69] = 1; // Linked sound starts one audio tick later
  rom[ctl + 0x64] = rom[ctl + 0x6C] = 60; // Unity key-map pitch
  Store(rom, ctl + 0x84, 9, 4);           // One VADPCM frame
  Store(rom, ctl + 0x90, 0xA0, 4);        // Predictor book offset
  Store(rom, ctl + 0xA0, 2, 4);           // Order two, one zeroed predictor
  Store(rom, ctl + 0xA4, 1, 4);
  std::fill_n(rom.begin() + tbl + 1, 8, 0x11);
  return rom;
}

static void CheckDecoder() {
  for (uint8_t revision : {0, 1}) {
    auto rom = MakeBank(revision);
    const auto linked = BanjoSfxDecode(rom, 0, 1000);
    assert(linked.size() == 1090 && linked.front() == 1 && linked.back() == 1);
    assert(std::all_of(linked.begin() + 24, linked.begin() + 1066,
                       [](int16_t pcm) { return pcm == 0; }));
    assert(BanjoSfxDecode(rom, 1, 2000).size() == 1078);
    assert(BanjoSfxDecode(rom, 2, 1000).empty());
    assert(BanjoSfxDecode(rom, 0, 0).empty());
    assert(BanjoSfxDecode(std::span(rom).first(0x1000), 0, 1000).empty());
    const size_t ctl = 0xD846C0 + (revision ? 0x35E0 : 0);
    Store(rom, ctl + 0x48, UINT32_MAX, 4);
    assert(BanjoSfxDecode(rom, 0, 1000).empty());
  }
}

static void CheckMixer(const char *path) {
  std::array<int16_t, 64000> buffer{};
  const auto silent = [&] {
    return std::all_of(buffer.begin(), buffer.end(),
                       [](int16_t pcm) { return pcm == 0; });
  };
  assert(BanjoSfx_Prepare() == 0);
  BanjoSfx_Play(BANJO_SFX_ROLL);
  BanjoSfx_Mix(buffer.data(), buffer.size() / 2, 1.0f);
  assert(silent());

  if (!path) {
    return;
  }
  assert(BanjoRom_Load(path));
  assert(BanjoSfx_Prepare() == BANJO_SFX_COUNT);
  assert(BanjoSfx_Prepare() == BANJO_SFX_COUNT);
  BanjoSfx_Mix(buffer.data(), buffer.size() / 2, 1.0f);
  assert(silent());
  for (int cue = 0; cue < BANJO_SFX_COUNT; ++cue) {
    buffer.fill(0);
    BanjoSfx_Play(static_cast<BanjoSfxCue>(cue));
    BanjoSfx_Mix(buffer.data(), buffer.size() / 2, 1.0f);
    assert(!silent());
    BanjoSfx_Reset();
  }

  buffer.fill(0);
  BanjoSfx_Play(BANJO_SFX_FORWARD_WINDUP);
  BanjoSfx_Play(BANJO_SFX_FORWARD_EGG);
  BanjoSfx_Mix(buffer.data(), buffer.size() / 2, 0.0f);
  assert(silent());
  BanjoSfx_Play(BANJO_SFX_DART);
  BanjoSfx_Reset();
  BanjoSfx_Mix(buffer.data(), buffer.size() / 2, 1.0f);
  assert(silent());
  std::cout << "PASS all native Banjo sounds decoded and reached the stereo "
               "mixer from the local ROM\n";
}

int main(int argc, char **argv) {
  CheckDecoder();
  std::cout << "PASS both Banjo sound bank layouts, layered cues, resampling, "
               "and invalid bank bounds\n";
  CheckMixer(argc > 1 ? argv[1] : nullptr);
}
