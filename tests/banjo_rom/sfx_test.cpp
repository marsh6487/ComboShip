#include "BanjoMask.h"
#include "BanjoSfx.h"
#include "BanjoSfxDecode.h"
#include "banjo_rom.h"
#include "combo/gameplay/CrossoverAssetPath.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <iostream>
#include <string_view>
#include <vector>

static bool sTraceEnabled;
static std::array<char, 512> sCueTrace{};
static size_t sPcmTraceCount;
static const uint8_t *sSyntheticRom;

extern "C" const uint8_t *BanjoRom_GetFromFile(void);

extern "C" const uint8_t *BanjoRom_Get(void) {
  return sSyntheticRom != nullptr ? sSyntheticRom : BanjoRom_GetFromFile();
}

bool BanjoMask_IsActionTraceEnabled(void) {
  return sTraceEnabled;
}

extern "C" void lusprintf(const char *, int32_t, int32_t, const char *format, ...) {
  std::array<char, 512> line{};
  va_list args;
  va_start(args, format);
  const int length = std::vsnprintf(line.data(), line.size(), format, args);
  va_end(args);
  assert(length >= 0 && static_cast<size_t>(length) < line.size());
  const std::string_view message(line.data(), static_cast<size_t>(length));
  if (message.find(" queued=") != std::string_view::npos) {
    assert(message.size() < sCueTrace.size());
    std::copy_n(line.begin(), message.size() + 1, sCueTrace.begin());
  }
  if (message.find(" pcmMixed=1 ") != std::string_view::npos) {
    ++sPcmTraceCount;
  }
}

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

static size_t RevisionShift(uint8_t revision) {
  return revision ? 0x35E0 : 0;
}

static std::vector<uint8_t> MakeBankHeader(uint8_t revision, uint16_t soundCount) {
  const size_t ctl = 0xD846C0 + RevisionShift(revision);
  std::vector<uint8_t> rom(BANJO_ROM_SIZE);
  Store(rom, 0, 0x80371240, 4);
  rom[0x3E] = 'E';
  rom[0x3F] = revision;
  Store(rom, ctl, 0x42310001, 4); // ALBankFile with one bank
  Store(rom, ctl + 4, 0x10, 4);   // Bank offset
  Store(rom, ctl + 0x10, 1, 2);   // One instrument
  Store(rom, ctl + 0x1C, 0x20, 4);
  Store(rom, ctl + 0x2E, soundCount, 2);
  return rom;
}

static std::vector<uint8_t> MakeBank(uint8_t revision) {
  const size_t ctl = 0xD846C0 + RevisionShift(revision);
  const size_t tbl = 0xD954B0 + RevisionShift(revision);
  auto rom = MakeBankHeader(revision, 2);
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

struct ExpectedCue {
  uint16_t soundId;
  unsigned pitchMilli;
  unsigned volume;
};

// Keep this expectation independent of the production table so swapping or
// dropping two entries cannot pass just because both produce nonzero PCM.
static constexpr auto kExpectedCues = std::to_array<ExpectedCue>({
  {0x70, 1000, 18000}, {0x54, 1000, 25000}, {0x32, 1000, 26000},
  {0x49, 1000, 22000}, {0x44, 1117, 22000}, {0x4E, 1240, 20000},
  {0x47, 1000, 22000}, {0x0C, 700, 26000}, {0x02, 650, 18000},
  {0x50, 1300, 25000}, {0x45, 1200, 25000}, {0x13, 1000, 25000},
  {0x46, 1000, 22000}, {0x57, 1000, 22000}, {0x3E, 1400, 22000},
  {0x21, 1000, 18000}, {0x0D, 1650, 13000}, {0x1B, 1000, 22000},
  {0x0F, 1000, 18000}, {0x33, 1000, 22000}, {0x02, 558, 22000},
});
static_assert(kExpectedCues.size() == BANJO_SFX_COUNT);

static constexpr std::array<uint16_t, 2> kJumpAlternates{0x55, 0x56};
static constexpr size_t kFixtureClips = kExpectedCues.size() + kJumpAlternates.size();

static ExpectedCue FixtureCue(size_t clip) {
  return clip < kExpectedCues.size()
             ? kExpectedCues[clip]
             : ExpectedCue{kJumpAlternates[clip - kExpectedCues.size()], 1000, 25000};
}

static size_t FixtureWaveIndex(size_t clip) {
  const auto soundId = FixtureCue(clip).soundId;
  const auto first = std::find_if(kExpectedCues.begin(), kExpectedCues.end(),
                                 [soundId](ExpectedCue cue) { return cue.soundId == soundId; });
  return first == kExpectedCues.end() ? clip : static_cast<size_t>(first - kExpectedCues.begin());
}

static unsigned FixtureSampleShift(size_t wave) {
  return static_cast<unsigned>(std::min<size_t>(5 + 3 * (wave / 7), 12));
}

static std::vector<uint8_t> MakeActionBank(uint8_t revision, bool omitFirstJump) {
  const size_t ctl = 0xD846C0 + RevisionShift(revision);
  const size_t tbl = 0xD954B0 + RevisionShift(revision);
  auto rom = MakeBankHeader(revision, 0x71);
  constexpr size_t book = 0x200;
  Store(rom, ctl + book, 2, 4);
  Store(rom, ctl + book + 4, 1, 4);
  for (size_t clip = 0; clip < kFixtureClips; ++clip) {
    if (FixtureWaveIndex(clip) != clip || (omitFirstJump && clip == BANJO_SFX_JUMP)) {
      continue;
    }
    const size_t sound = 0x300 + clip * 0x30;
    const size_t key = sound + 0x10;
    const size_t wave = sound + 0x18;
    const size_t frame = clip * 9;
    Store(rom, ctl + 0x30 + FixtureCue(clip).soundId * 4, sound, 4);
    Store(rom, ctl + sound + 4, key, 4);
    Store(rom, ctl + sound + 8, wave, 4);
    rom[ctl + sound + 13] = 127;
    rom[ctl + key + 4] = 60;
    Store(rom, ctl + wave, frame, 4);
    Store(rom, ctl + wave + 4, 9, 4);
    Store(rom, ctl + wave + 16, book, 4);

    // One predictor-free ADPCM frame with a distinct constant amplitude for
    // each sound. The decoder's tail and pitch are observable in stereo.
    const auto residual = static_cast<uint8_t>(clip % 7 + 1);
    const uint8_t nibble = clip % 2 == 0 ? residual : 16 - residual;
    rom[tbl + frame] = static_cast<uint8_t>(FixtureSampleShift(clip) << 4);
    std::fill_n(rom.begin() + tbl + frame + 1, 8, (nibble << 4) | nibble);
  }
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
    const size_t ctl = 0xD846C0 + RevisionShift(revision);
    Store(rom, ctl + 0x48, UINT32_MAX, 4);
    assert(BanjoSfxDecode(rom, 0, 1000).empty());
  }
}

static constexpr float kHostGain = 0.4f;

static int16_t ExpectedSyntheticSample(size_t clip) {
  const size_t wave = FixtureWaveIndex(clip);
  const int32_t magnitude = (wave % 7 + 1) * (1 << FixtureSampleShift(wave));
  const int32_t source = wave % 2 == 0 ? magnitude : -magnitude;
  const int32_t volumeAdjusted = source * static_cast<int32_t>(FixtureCue(clip).volume) / 32767;
  return static_cast<int16_t>(volumeAdjusted * kHostGain);
}

static size_t ExpectedSyntheticFrames(size_t clip, unsigned pitchMilli = 1000) {
  const auto frames = static_cast<size_t>(std::ceil(16.0 * 32000 * 1000 / (22000.0 * FixtureCue(clip).pitchMilli)));
  return (frames * 1000 + pitchMilli - 1) / pitchMilli;
}

static unsigned CheckQueuedCue(BanjoSfxCue cue, uint16_t soundId) {
  sTraceEnabled = true;
  BanjoSfx_Play(cue);
  sTraceEnabled = false;
  const std::string_view queue(sCueTrace.data());
  const size_t fields = queue.find("soundId=");
  unsigned actualSound = 0;
  unsigned pitchMilli = 0;
  int queued = 0;
  assert(fields != std::string_view::npos);
  assert(std::sscanf(sCueTrace.data() + fields, "soundId=0x%X queued=%d pitchMilli=%u", &actualSound, &queued,
                     &pitchMilli) == 3);
  assert(actualSound == soundId && queued == 1);
  assert(cue == BANJO_SFX_JUMP ? pitchMilli >= 930 && pitchMilli <= 1090
                             : pitchMilli == kExpectedCues[cue].pitchMilli);
  return pitchMilli;
}

static void CheckSyntheticCue(BanjoSfxCue cue, size_t clip) {
  constexpr int16_t leftBase = 100;
  constexpr int16_t rightBase = -100;
  std::array<int16_t, 128> buffer{};
  const size_t frames = buffer.size() / 2;
  const size_t traceCount = sPcmTraceCount;
  const unsigned pitchMilli = CheckQueuedCue(cue, FixtureCue(clip).soundId);
  const auto sample = ExpectedSyntheticSample(clip);
  const unsigned mixerPitch = cue == BANJO_SFX_JUMP ? pitchMilli : 1000;
  const size_t length = ExpectedSyntheticFrames(clip, mixerPitch);
  assert(sample != 0 && length < frames);
  for (size_t frame = 0; frame < frames; ++frame) {
    buffer[2 * frame] = leftBase;
    buffer[2 * frame + 1] = rightBase;
  }
  constexpr size_t firstBatch = 7;
  BanjoSfx_Mix(buffer.data(), firstBatch, kHostGain);
  BanjoSfx_Mix(buffer.data() + 2 * firstBatch, frames - firstBatch, kHostGain);
  assert(sPcmTraceCount == traceCount + 1);
  for (size_t frame = 0; frame < frames; ++frame) {
    const int16_t delta = frame < length ? sample : 0;
    if (buffer[2 * frame] != leftBase + delta || buffer[2 * frame + 1] != rightBase + delta) {
      std::cerr << "Unexpected stereo output for Banjo cue " << cue
                << " (bank sound " << FixtureCue(clip).soundId << ") at frame " << frame << '\n';
      assert(false);
    }
  }
}

static void CheckSyntheticCueMixing() {
  for (size_t cue = 0; cue < kExpectedCues.size(); ++cue) {
    CheckSyntheticCue(static_cast<BanjoSfxCue>(cue), cue);
  }
  CheckSyntheticCue(BANJO_SFX_JUMP, kExpectedCues.size());
  CheckSyntheticCue(BANJO_SFX_JUMP, kExpectedCues.size() + 1);
  CheckSyntheticCue(BANJO_SFX_JUMP, BANJO_SFX_JUMP);
  BanjoSfx_Reset();
  CheckSyntheticCue(BANJO_SFX_JUMP, BANJO_SFX_JUMP);

  // The release must add to the windup's remaining samples, with their
  // separate positions retained across two host audio batches.
  constexpr size_t leadFrames = 6;
  std::array<int16_t, 128> buffer{};
  const size_t frames = buffer.size() / 2;
  BanjoSfx_Play(BANJO_SFX_FORWARD_WINDUP);
  BanjoSfx_Mix(buffer.data(), leadFrames, kHostGain);
  BanjoSfx_Play(BANJO_SFX_FORWARD_EGG);
  BanjoSfx_Mix(buffer.data() + 2 * leadFrames, frames - leadFrames, kHostGain);
  for (size_t frame = 0; frame < frames; ++frame) {
    const auto windup = frame < ExpectedSyntheticFrames(BANJO_SFX_FORWARD_WINDUP)
                            ? ExpectedSyntheticSample(BANJO_SFX_FORWARD_WINDUP) : 0;
    const auto release = frame >= leadFrames && frame - leadFrames < ExpectedSyntheticFrames(BANJO_SFX_FORWARD_EGG)
                             ? ExpectedSyntheticSample(BANJO_SFX_FORWARD_EGG) : 0;
    assert(buffer[2 * frame] == windup + release && buffer[2 * frame + 1] == windup + release);
  }
}

static void CheckRomCueMixing(BanjoSfxCue cue, uint16_t soundId) {
  constexpr size_t batchFrames = BanjoSfxBank::kOutputRate / 60;
  std::array<int16_t, 2 * batchFrames> buffer{};
  const size_t traceCount = sPcmTraceCount;
  CheckQueuedCue(cue, soundId);
  size_t firstFrame = BanjoSfxBank::kMaxOutputFrames;
  size_t lastFrame = 0;
  int peak = 0;
  double squareSum = 0.0;
  for (size_t offset = 0; offset < BanjoSfxBank::kMaxOutputFrames; offset += batchFrames) {
    const size_t frames = std::min(batchFrames, BanjoSfxBank::kMaxOutputFrames - offset);
    buffer.fill(0);
    BanjoSfx_Mix(buffer.data(), frames, kHostGain);
    for (size_t frame = 0; frame < frames; ++frame) {
      const int sample = buffer[2 * frame];
      assert(sample == buffer[2 * frame + 1]);
      if (sample != 0) {
        firstFrame = std::min(firstFrame, offset + frame);
        lastFrame = offset + frame;
        peak = std::max(peak, std::abs(sample));
        squareSum += sample * static_cast<double>(sample);
      }
    }
  }
  assert(peak > 0 && sPcmTraceCount == traceCount + 1);
  const double rms = std::sqrt(squareSum / (lastFrame - firstFrame + 1));
  const double firstMs = 1000.0 * firstFrame / BanjoSfxBank::kOutputRate;
  const double lastMs = 1000.0 * lastFrame / BanjoSfxBank::kOutputRate;
  std::printf("  %s stereo first=%.2f ms last=%.2f ms peak=%d rms=%.0f at gain=%.2f\n",
              sCueTrace.data(), firstMs, lastMs, peak, rms, kHostGain);
}

static void CheckMixer(const char *path) {
  std::array<int16_t, 64000> buffer{};
  const auto silent = [&] {
    return std::all_of(buffer.begin(), buffer.end(),
                       [](int16_t pcm) { return pcm == 0; });
  };
  assert(BanjoSfx_Prepare() == 0);
  BanjoSfx_Play(BANJO_SFX_ROLL);
  assert(sCueTrace.front() == '\0');
  sTraceEnabled = true;
  BanjoSfx_Play(BANJO_SFX_ROLL);
  assert(std::string_view(sCueTrace.data()).find("cue=roll soundId=0x32 queued=0") != std::string_view::npos);
  sTraceEnabled = false;
  BanjoSfx_Mix(buffer.data(), buffer.size() / 2, 1.0f);
  assert(silent());

  const bool revision1 = path != nullptr && std::string_view(path) == "--synthetic-rev1";
  const bool partialJump = path != nullptr && std::string_view(path) == "--synthetic-partial-jump";
  const bool synthetic = path == nullptr || revision1 || partialJump;
  std::vector<uint8_t> fixture;
  if (synthetic) {
    fixture = MakeActionBank(revision1, partialJump);
    sSyntheticRom = fixture.data();
  } else {
    assert(BanjoRom_Load(path));
  }
  assert(BanjoSfx_Prepare() == BANJO_SFX_COUNT);
  assert(BanjoSfx_Prepare() == BANJO_SFX_COUNT);
  BanjoSfx_Mix(buffer.data(), buffer.size() / 2, 1.0f);
  assert(silent());
  CheckQueuedCue(BANJO_SFX_JUMP, partialJump ? 0x55 : 0x54);
  BanjoSfx_Reset();
  if (partialJump) {
    CheckSyntheticCue(BANJO_SFX_JUMP, kExpectedCues.size());
    CheckSyntheticCue(BANJO_SFX_JUMP, kExpectedCues.size() + 1);
    CheckSyntheticCue(BANJO_SFX_JUMP, kExpectedCues.size());
    BanjoSfx_Reset();
    CheckSyntheticCue(BANJO_SFX_JUMP, kExpectedCues.size());
  } else if (synthetic) {
    CheckSyntheticCueMixing();
  } else {
    for (size_t cue = 0; cue < kExpectedCues.size(); ++cue) {
      CheckRomCueMixing(static_cast<BanjoSfxCue>(cue), kExpectedCues[cue].soundId);
    }
    CheckRomCueMixing(BANJO_SFX_JUMP, 0x55);
    CheckRomCueMixing(BANJO_SFX_JUMP, 0x56);
    CheckRomCueMixing(BANJO_SFX_JUMP, 0x54);
    BanjoSfx_Reset();
    CheckRomCueMixing(BANJO_SFX_JUMP, 0x54);
  }

  buffer.fill(0);
  const size_t traceCount = sPcmTraceCount;
  sTraceEnabled = true;
  BanjoSfx_Play(BANJO_SFX_FORWARD_WINDUP);
  BanjoSfx_Play(BANJO_SFX_FORWARD_EGG);
  sTraceEnabled = false;
  BanjoSfx_Mix(buffer.data(), buffer.size() / 2, 0.0f);
  assert(silent() && sPcmTraceCount == traceCount);
  BanjoSfx_Play(BANJO_SFX_DART);
  BanjoSfx_Reset();
  BanjoSfx_Mix(buffer.data(), buffer.size() / 2, 1.0f);
  assert(silent());
  sSyntheticRom = nullptr;
  if (partialJump) {
    std::cout << "PASS jump rotation and reset with a missing first variant in a synthetic bank\n";
  } else if (synthetic) {
    std::cout << "PASS all " << BANJO_SFX_COUNT << " Banjo cues at host gain, overlapping egg sounds, mute and reset "
                 "with synthetic USA " << (revision1 ? "Rev 1" : "Rev 0") << " PCM and three jump voices\n";
  } else {
    std::cout << "PASS all " << BANJO_SFX_COUNT << " Banjo cues including all three native jump voices "
                 "decoded from the local ROM and mixed at host gain\n";
  }
}

int main(int argc, char **argv) {
  CheckDecoder();
  std::cout << "PASS both Banjo sound bank layouts, layered cues, resampling, "
               "and invalid bank bounds\n";
  CheckMixer(argc > 1 ? argv[1] : nullptr);
}
