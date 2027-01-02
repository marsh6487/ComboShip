// Standalone production-function fixture; see run_gfx_texture_address_tests.py.
// Moving validation after signature probing must crash the segment8/9 cases.
#include "fast/lus_gbi.h"
#include "fast/resource/type/Texture.h"
#include "libultraship/bridge/resourcebridge.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

template <typename... Args> static void IgnoreDiagnostic(const Args&...) {}
#define SPDLOG_ERROR(...) IgnoreDiagnostic(__VA_ARGS__)
#define SUPPORT_CHECK(condition) assert(condition)

// External linkage lets dladdr recognize these low mapped addresses in non-PIE tests.
alignas(8) unsigned char gTestRawTexture[128] = { 0x12, 0x34, 0x56, 0x78 };
alignas(16) unsigned char gTestWideFlame[128 * 256 * 2];
alignas(8) char gTestTexturePath[] = "__OTR__textures/test/scene_texture";
alignas(8) char gTestPauseTilePath[] = "__OTR__@pause-page:test";

static std::shared_ptr<Fast::Texture> sPauseTile;

std::shared_ptr<Ship::IResource> ResourceLoadPausePageTile(const char* route) {
    assert(std::strcmp(route, gTestPauseTilePath) == 0);
    return sPauseTile;
}

namespace Ship {
class ResourceManager {
  public:
    bool OtrSignatureCheck(const char* fileName);
    bool IsAltAssetsEnabled() { return false; }
    std::shared_ptr<IResource> LoadResourceProcess(const char* path) {
        assert(std::strcmp(path, gTestTexturePath) == 0);
        ++loads;
        return texture;
    }
    std::shared_ptr<Fast::Texture> texture;
    int loads = 0;
};
struct CrossRMRegistry {
    static std::shared_ptr<ResourceManager> Get(const std::string&) {
        return nullptr;
    }
};
#include "texture_signature.inc"
} // namespace Ship

namespace Fast {
#include "texture_metadata.inc"

class Interpreter {
  public:
    uintptr_t mSegmentPointers[16]{};
    void* SegAddr(uintptr_t address);
    void GfxDpSetTextureImage(uint32_t format, uint32_t size, uint32_t width, const void* path, uint32_t flags,
                              RawTexMetadata metadata, void* pixels) {
      assert((format == G_IM_FMT_RGBA && size == G_IM_SIZ_16b && width == 32) ||
             (format == G_IM_FMT_IA && size == G_IM_SIZ_16b && width == 128));
      ++sets;
      lastPath = path;
      lastFlags = flags;
      lastMetadata = metadata;
      lastPixels = pixels;
      rdp.texture_to_load = {metadata, static_cast<const uint8_t *>(pixels),
                             size, width, flags};
    }
    int sets = 0;
    const void* lastPath = nullptr;
    void* lastPixels = nullptr;
    uint32_t lastFlags = 0;
    RawTexMetadata lastMetadata{};

    struct LoadedTexture {
        RawTexMetadata raw_tex_metadata{};
        const uint8_t* addr{};
        uint32_t orig_size_bytes{}, size_bytes{}, line_size_bytes{}, full_image_line_size_bytes{};
        uint32_t tex_flags{};
        bool masked{}, blended{};
    };
    struct {
      struct {
        RawTexMetadata raw_tex_metadata{};
        const uint8_t *addr{};
        uint32_t siz{}, width{}, tex_flags{};
      } texture_to_load;
        LoadedTexture loaded_texture[1];
        struct {
            uint32_t tmem_index = 0, line_size_bytes = 16;
        } texture_tile[8];
        bool textures_changed[1]{};
    } rdp;
    decltype(rdp)* mRdp = &rdp;
    struct {
        int GetMaxTextureSize() { return 512; }
    } api;
    decltype(api)* mRapi = &api;
    std::vector<uint8_t> texels = std::vector<uint8_t>(512 * 512 * 4);
    uint8_t* mTexUploadBuffer = texels.data();
    struct MaskedTexture {
        const uint8_t* replacementData;
    };
    std::map<std::string_view, MaskedTexture> mMaskedTextures;
    uint32_t uploadedWidth{}, uploadedHeight{};
    void UploadTextureMeasured(const uint8_t*, uint32_t width, uint32_t height) {
        uploadedWidth = width;
        uploadedHeight = height;
    }
    std::string_view GetBaseTexturePath(std::string_view path);
    void GfxDpLoadBlock(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs,
                        uint32_t dxt);
    void ImportTextureIA8(int tile, bool importReplacement);
    void ImportTextureIA16(int tile, bool importReplacement);
};

static auto sInterpreter = std::make_shared<Interpreter>();
static std::weak_ptr<Interpreter> mInstance = sInterpreter;
static auto sManager = std::make_shared<Ship::ResourceManager>();
static std::shared_ptr<Ship::ResourceManager> ActiveResMgr() {
    return sManager;
}

#define C0(pos, width) ((cmd->words.w0 >> (pos)) & ((1U << width) - 1))
#define SCALE_4_8(value) ((value) * 0x11)
#include "texture_address_production.inc"

static void Submit(uintptr_t address) {
    F3DGfx commands[2]{};
    commands[0].words.w0 = 0xFD10001F; // RGBA16 texture, width 32
    commands[0].words.w1 = address;
    F3DGfx* command = commands;
    assert(!gfx_set_timg_handler_rdp(sInterpreter.get(), &command));
    assert(command == commands); // Rejection must not skip the following GBI command.
}

static void Reject(uintptr_t address) {
    Submit(reinterpret_cast<uintptr_t>(gTestRawTexture));
    int sets = sInterpreter->sets;
    int loads = sManager->loads;
    Submit(address);
    assert(sInterpreter->sets == sets);
    assert(sManager->loads == loads);
    assert(sInterpreter->lastPixels == gTestRawTexture);
}

static void ValidTextures() {
#ifdef TEST_LOW_MODULE
    assert(reinterpret_cast<uintptr_t>(gTestRawTexture) < 0x10000000);
    assert(reinterpret_cast<uintptr_t>(gTestTexturePath) < 0x10000000);
#endif
    Submit(reinterpret_cast<uintptr_t>(gTestRawTexture));
    assert(sInterpreter->lastPixels == gTestRawTexture);
    assert(sInterpreter->lastFlags == 0);
    assert(sInterpreter->lastMetadata.h_byte_scale == 1);
    assert(sInterpreter->lastMetadata.v_pixel_scale == 1);

    sInterpreter->mSegmentPointers[8] = reinterpret_cast<uintptr_t>(gTestRawTexture);
    Submit(0x08000011); // Tagged segment 8, byte offset 16.
    assert(sInterpreter->lastPixels == gTestRawTexture + 16);
    sInterpreter->mSegmentPointers[8] = 0;

    auto texture = std::make_shared<Texture>();
    // A large allocation uses the mapped heap on Linux even in the non-PIE
    // variant; that variant specifically exercises low *module* addresses.
    texture->ImageData = new uint8_t[1024 * 1024]{};
    texture->ImageDataSize = 128;
    texture->Type = TextureType::RGBA32bpp;
    texture->Width = 8;
    texture->Height = 4;
    texture->HByteScale = 4;
    texture->VPixelScale = 2;
    texture->Flags = TEX_FLAG_LOAD_AS_RAW;
    sManager->texture = texture;
    Submit(reinterpret_cast<uintptr_t>(gTestTexturePath));
    assert(sInterpreter->lastPixels == texture->ImageData);
    assert(sInterpreter->lastPath == gTestTexturePath);
    assert(sInterpreter->lastFlags == TEX_FLAG_LOAD_AS_RAW);
    assert(sInterpreter->lastMetadata.resource == texture);
    assert(sInterpreter->lastMetadata.width == 8 && sInterpreter->lastMetadata.height == 4);
    assert(sInterpreter->lastMetadata.h_byte_scale == 4 && sInterpreter->lastMetadata.v_pixel_scale == 2);

    sPauseTile = texture;
    const int loads = sManager->loads;
    Submit(reinterpret_cast<uintptr_t>(gTestPauseTilePath));
    assert(sInterpreter->lastPath == gTestPauseTilePath);
    assert(sInterpreter->lastMetadata.resource == sPauseTile);
    assert(sManager->loads == loads);

    sInterpreter->mSegmentPointers[9] = reinterpret_cast<uintptr_t>(gTestTexturePath);
    Submit(0x09000001); // Bound segment may point at an OTR path, not just raw pixels.
    assert(sInterpreter->lastPixels == texture->ImageData);
    sInterpreter->mSegmentPointers[9] = 0;
    puts("PASS raw/module textures, bound segment offsets, OTR resources, pause tiles and HD metadata");
}

static void LegacySongNote() {
    Interpreter gfx;
    const auto init = std::make_shared<Ship::ResourceInitData>();
    auto texture = std::make_shared<Texture>(init);
    texture->ImageDataSize = 192 * 192;
    texture->ImageData = new uint8_t[texture->ImageDataSize]{};
    // The legacy pack starts with two transparent rows. Put an opaque pixel
    // in the image below the logical 384-byte block.
    constexpr size_t pixel = 4 * 192 + 16;
    texture->ImageData[pixel] = 0x7F;
    auto& loaded = gfx.rdp.loaded_texture[0];
    loaded.addr = texture->ImageData;
    loaded.size_bytes = loaded.line_size_bytes = loaded.full_image_line_size_bytes = 16 * 24;
    loaded.raw_tex_metadata = { 192, 192, 1, 1, texture, TextureType::GrayscaleAlpha8bpp };
    for (const char* path : { "textures/icon_item_static/gSongNoteTex", "alt/textures/icon_item_static/gSongNoteTex" }) {
        init->Path = path;
        gfx.ImportTextureIA8(0, false);
        assert(gfx.uploadedWidth == 192 && gfx.uploadedHeight == 192);
        assert(gfx.texels[4 * pixel] == 0x77 && gfx.texels[4 * pixel + 3] == 0xFF);
    }
    texture->ImageDataSize--;
    gfx.ImportTextureIA8(0, false);
    assert(gfx.uploadedWidth == 16 && gfx.uploadedHeight == 24);
    texture->ImageDataSize++;
    init->Path = "textures/test/unrelated";
    gfx.ImportTextureIA8(0, false);
    assert(gfx.uploadedWidth == 16 && gfx.uploadedHeight == 24);
    puts("PASS legacy quest note uploads its full IA8 image without changing unrelated tiles");
}

static void LegacyHeartPiece() {
    Interpreter gfx;
    const auto init = std::make_shared<Ship::ResourceInitData>();
    auto texture = std::make_shared<Texture>(init);
    texture->ImageDataSize = 96 * 144;
    texture->ImageData = new uint8_t[texture->ImageDataSize]{};
    constexpr size_t pixel = 55 * 96 + 32;
    texture->ImageData[pixel] = 0xAF;
    auto& loaded = gfx.rdp.loaded_texture[0];
    loaded.addr = texture->ImageData;
    loaded.orig_size_bytes = loaded.size_bytes = loaded.line_size_bytes = loaded.full_image_line_size_bytes = 48 * 48;
    loaded.raw_tex_metadata = { 96, 144, 1, 1, texture, TextureType::GrayscaleAlpha8bpp };
    gfx.rdp.texture_tile[0].line_size_bytes = 48;
    for (const char* path :
         { "icon_item_static_yar/gItemIconHeartPiece", "textures/icon_item_static/gHeartPieceIcon" }) {
        for (char count : { '1', '2', '3' }) {
            init->Path = std::string("alt/") + path + count + "Tex";
            gfx.ImportTextureIA8(0, false);
            assert(gfx.uploadedWidth == 96 && gfx.uploadedHeight == 144);
            assert(gfx.texels[4 * pixel] == 0xAA && gfx.texels[4 * pixel + 3] == 0xFF);
        }
    }
    init->Path = "icon_item_static_yar/gItemIconHeartPiece4Tex";
    gfx.ImportTextureIA8(0, false);
    assert(gfx.uploadedWidth == 48 && gfx.uploadedHeight == 48);
    puts("PASS legacy MM and OoT quest heart textures upload all IA8 pixels");
}

static void WideDeathFlame() {
  constexpr uint32_t width = 128, height = 256;
  static_assert(sizeof(gTestWideFlame) == width * height * 2);
  for (uint32_t i = 0; i < width * height; ++i) {
    gTestWideFlame[2 * i] = (i ^ (i >> 7)) & 255;
    gTestWideFlame[2 * i + 1] = (i * 19u + 71u) & 255;
  }
  // Submit the same raw IA16 commands as the HD death flame. The 32-bit
  // load count is much larger than the ordinary block's clamped field.
  F3DGfx commands[4]{};
  commands[0].words.w0 = (uint32_t(uint8_t(RDP_G_SETTIMG)) << 24) |
                         (G_IM_FMT_IA << 21) | (G_IM_SIZ_16b << 19) | (width - 1);
  commands[0].words.w1 = reinterpret_cast<uintptr_t>(gTestWideFlame);
  commands[1].words.w0 = (uint32_t(uint8_t(RDP_G_LOADBLOCK_WIDE)) << 24) | 7;
  commands[1].words.w1 = width * height - 1;
  Interpreter gfx;
  F3DGfx *command = commands;
  assert(!gfx_set_timg_handler_rdp(&gfx, &command));
  assert(command == commands);
  ++command;
  assert(!gfx_load_block_wide_handler_rdp(&gfx, &command));
  assert(command ==
         commands + 2); // Leave the following real command for the dispatcher.
  assert(gfx.rdp.loaded_texture[0].line_size_bytes == width * 2);
  assert(gfx.rdp.loaded_texture[0].orig_size_bytes == sizeof(gTestWideFlame));
  gfx.rdp.texture_tile[0].line_size_bytes = width * 2;
  gfx.ImportTextureIA16(0, false);
  assert(gfx.uploadedWidth == width && gfx.uploadedHeight == height);
  for (size_t i = 0; i < width * height; ++i) {
    for (size_t channel = 0; channel < 3; ++channel) {
      assert(gfx.texels[4 * i + channel] == gTestWideFlame[2 * i]);
    }
    assert(gfx.texels[4 * i + 3] == gTestWideFlame[2 * i + 1]);
  }
  puts("PASS wide IA16 death flame uploads heat and alpha for all 128 x 256 texels");
}

static void UnscaledHdHeartPiece() {
    Interpreter gfx;
    const auto init = std::make_shared<Ship::ResourceInitData>();
    init->ResourceVersion = 1;
    init->Path = "alt/textures/icon_item_static/gHeartPieceIcon1Tex";
    auto texture = std::make_shared<Texture>(init);
    constexpr uint32_t edge = 384;
    texture->ImageDataSize = edge * edge;
    texture->ImageData = new uint8_t[texture->ImageDataSize]{};
    // One quarter is opaque. The native-size byte prefix is entirely empty.
    for (uint32_t y = 8; y < edge / 2; ++y) {
        std::fill_n(texture->ImageData + y * edge, edge / 2, 0x7F);
    }
    auto& loaded = gfx.rdp.loaded_texture[0];
    loaded.addr = texture->ImageData;
    loaded.orig_size_bytes = loaded.size_bytes = loaded.line_size_bytes = loaded.full_image_line_size_bytes = 48 * 48;
    loaded.raw_tex_metadata = { edge, edge, 1, 1, texture, TextureType::GrayscaleAlpha8bpp };
    gfx.rdp.texture_tile[0].line_size_bytes = 48;

    gfx.ImportTextureIA8(0, false);
    assert(gfx.uploadedWidth == edge && gfx.uploadedHeight == edge);
    assert(gfx.texels[4 * (edge / 4 * edge + edge / 4) + 3] == 0xFF);
    assert(gfx.texels[4 * (edge / 4 * edge + edge * 3 / 4) + 3] == 0);
    assert(gfx.texels[4 * (edge * 3 / 4 * edge + edge / 4) + 3] == 0);
    puts("PASS unscaled 384px Quest Status heart preserves the transparent quarters");
}
static void BuiltinShadowEyeAperture() {
    Texture source;
    source.Type = TextureType::RGBA32bpp;
    source.Width = source.Height = 512;
    source.Flags = TEX_FLAG_LOAD_AS_IMG;
    source.ImageDataSize = source.Width * source.Height * 4;
    source.ImageData = new uint8_t[source.ImageDataSize];
    for (size_t i = 0; i < source.ImageDataSize; i += 4) {
        source.ImageData[i] = 80;
        source.ImageData[i + 1] = 130;
        source.ImageData[i + 2] = 140;
        source.ImageData[i + 3] = 177;
    }
    assert(FindShadowEyeLayout({ source.ImageData, source.ImageDataSize }, source.Width, source.Height) ==
           ShadowEyeLayout::None);
    assert(!source.GetShadowVariant());
    source.ShadowEyeShape = ShadowEyeLayout::YoungOpen;
    const auto aperture = source.GetShadowVariant();
    assert(aperture && source.GetShadowVariant() == aperture);
    const auto offset = (29 * source.Width + 135) * 4;
    assert(aperture->ImageData[offset] == 0 && aperture->ImageData[offset + 1] == 255 &&
           aperture->ImageData[offset + 3] == 177);
    assert(source.ImageData[offset] == 80 && aperture->ImageData[1] == aperture->ImageData[0]);
    assert(aperture->GetPointerSize() == source.GetPointerSize());
    const auto coverage = [&](const Texture& texture, int x, int y) {
        const auto* texel = texture.ImageData + (y * texture.Width + x) * 4;
        return texel[1] - texel[0];
    };
    assert(coverage(*aperture, 143, 77) > 190);
    assert(coverage(*aperture, 373, 12) > 190);
    assert(coverage(*aperture, 219, 22) > 190);
    assert(coverage(*aperture, 355, 12) == 0);
    // The flare reaches past the lid in the shadow-only material while the
    // aperture and the original alpha still exclude that texel.
    const auto* outer = aperture->ImageData + (37 * source.Width + 116) * 4;
    assert(outer[0] > 30 && outer[1] - outer[0] < 24 && outer[3] == 177);

    const auto glowHeight = [&](int x, int y) {
        const auto* texel = aperture->ImageData + (y * aperture->Width + x) * 4;
        return texel[1] - texel[2];
    };
    // Nearly the same height on the rendered eyelid, on different UV islands.
    assert(std::abs(glowHeight(144, 80) - glowHeight(373, 12)) <= 5);
    assert(std::abs(glowHeight(373, 12) - glowHeight(375, 12)) >= 5);

    assert(IsYoungDinEyeCutout("objects/object_link_child/YoungDinV4SoftEyesPOC1_OOT/Textures/eye_open"));
    assert(IsYoungDinEyeCutout("objects/object_link_child/YoungDinV4SoftEyesPOC1_MM/Textures/eye_wincing"));
    assert(!IsYoungDinEyeCutout("objects/object_link_child/OtherModel/Textures/eye_open"));
    assert(!IsYoungDinEyeCutout("objects/object_link_child/YoungDinV4SoftEyesPOC1_OOT/Face/eye_open"));
    puts("PASS built-in eye coverage without an archive, alpha preservation and cached material");
}
static void BaselineShadowMasks() {
    Texture eyes;
    eyes.Type = TextureType::RGBA32bpp;
    eyes.Width = 1024;
    eyes.Height = 512;
    eyes.Flags = TEX_FLAG_LOAD_AS_RAW;
    eyes.HasBaselineShadowEyes = true;
    eyes.ImageDataSize = eyes.Width * eyes.Height * 4;
    eyes.ImageData = new uint8_t[eyes.ImageDataSize]{};
    const auto at = [](const Texture& texture, int x, int y) {
        return texture.ImageData + (y * texture.Width + x) * 4;
    };
    const auto closed = eyes.GetShadowVariant();
    assert(closed->HasShadowIrisAlpha && std::equal(eyes.ImageData, eyes.ImageData + eyes.ImageDataSize,
                                                   closed->ImageData));

    auto eyeInit = std::make_shared<Ship::ResourceInitData>();
    eyeInit->Path = "objects/object_link_child/YoungDinV4SoftEyesPOC1_OOT/Textures/eye_open";
    Texture open(eyeInit);
    open.Type = eyes.Type;
    open.Width = eyes.Width;
    open.Height = eyes.Height;
    open.Flags = eyes.Flags;
    open.HasBaselineShadowEyes = true;
    open.ImageDataSize = eyes.ImageDataSize;
    open.ImageData = new uint8_t[open.ImageDataSize]{};
    for (int left : { 160, 680 }) {
        for (int y = 287; y <= 335; ++y) {
            for (int x = left; x <= left + 78; ++x) {
                if (y >= 322 || x < left + 14 || x > left + 64) {
                    at(open, x, y)[3] = 255;
                }
            }
        }
    }
    const auto corrected = open.GetShadowVariant();
    assert(corrected->HasShadowIrisAlpha && corrected->HasShadowEyeCutout &&
           at(*corrected, 200, 303)[3] == 255 && at(*corrected, 720, 303)[3] == 255 &&
           at(*corrected, 200, 270)[3] > 200 && at(*corrected, 720, 270)[3] > 200 &&
           at(*corrected, 161, 270)[3] == 0 && at(*corrected, 200, 260)[3] == 0 &&
           at(open, 200, 270)[3] == 0 && at(open, 200, 303)[3] == 0);
    assert(at(*corrected, 200, 278)[2] < at(*corrected, 200, 327)[2] &&
           at(*corrected, 200, 303)[2] == at(*corrected, 720, 303)[2]);
    assert(at(*corrected, 170, 260)[0] > 24 && at(*corrected, 170, 260)[3] == 0 &&
           at(open, 170, 260)[0] == 0);

    for (uint8_t skinAlpha : { 0, 177 }) {
        Texture adult;
        adult.Type = eyes.Type;
        adult.Width = eyes.Width;
        adult.Height = eyes.Height;
        adult.Flags = TEX_FLAG_LOAD_AS_IMG;
        adult.ShadowEyeShape = ShadowEyeLayout::AdultOpen;
        adult.ImageDataSize = eyes.ImageDataSize;
        adult.ImageData = new uint8_t[adult.ImageDataSize]{};
        for (size_t i = 3; i < adult.ImageDataSize; i += 4) {
            adult.ImageData[i] = skinAlpha;
        }
        // Simulate a native highlight outside the new aperture and a hole at
        // its center. Only the transparent sprite gets a generated alpha.
        at(adult, 190, 290)[3] = 255;
        const auto aperture = adult.GetShadowVariant();
        assert(aperture->HasShadowEyeCutout == (skinAlpha == 0) && !aperture->HasShadowIrisAlpha);
        assert(at(*aperture, 300, 285)[1] == 255 && at(*aperture, 750, 223)[1] == 255);
        assert(at(*aperture, 300, 285)[3] == (skinAlpha == 0 ? 255 : skinAlpha) &&
               at(*aperture, 750, 223)[3] == (skinAlpha == 0 ? 255 : skinAlpha) &&
               at(*aperture, 190, 290)[3] == (skinAlpha == 0 ? 0 : 255) && at(adult, 300, 285)[3] == skinAlpha);
        at(adult, 20, 20)[0] = 100;
        at(adult, 20, 20)[1] = 150;
        at(adult, 20, 20)[2] = 200;
        const auto water = adult.GetHydromancerEyeVariant();
        assert(water && water != aperture && water->HasHydromancerEyeMask);
        assert(water == adult.GetHydromancerEyeVariant() && aperture == adult.GetShadowVariant());
        assert(at(*water, 300, 285)[1] == 255 && at(*water, 750, 223)[1] == 255);
        assert(at(*water, 20, 20)[0] == 141 && at(*water, 20, 20)[1] == 0 &&
               at(*water, 20, 20)[2] == 0 && at(*water, 20, 20)[3] == skinAlpha);
        assert(at(adult, 20, 20)[0] == 100 && at(*water, 300, 285)[3] == (skinAlpha == 0 ? 255 : skinAlpha));
    }

    const auto waterClosed = eyes.GetHydromancerEyeVariant();
    assert(waterClosed && waterClosed->HasHydromancerEyeMask);
    for (size_t i = 0; i < waterClosed->ImageDataSize; i += 4) {
        assert(waterClosed->ImageData[i + 1] == 0 && waterClosed->ImageData[i + 2] == 0);
    }

    auto hairInit = std::make_shared<Ship::ResourceInitData>();
    hairInit->Path = "objects/object_link_child/YoungDinV4SoftEyesPOC1_OOT/Cosmetics/Textures/Hair";
    Texture atlas(hairInit);
    atlas.Type = TextureType::RGBA32bpp;
    atlas.Width = atlas.Height = 2048;
    atlas.Flags = TEX_FLAG_LOAD_AS_RAW;
    atlas.ImageDataSize = atlas.Width * atlas.Height * 4;
    atlas.ImageData = new uint8_t[atlas.ImageDataSize]{};
    atlas.HasBaselineShadowHair = true;
    at(atlas, 400, 600)[3] = 180;
    at(atlas, 411, 600)[0] = 180; // red atlas gutter beside an occupied chart
    at(atlas, 425, 630)[0] = 180; // unrelated red texture region
    at(atlas, 325, 1280)[3] = 180; // eyelid island on the shared baseline atlas
    at(atlas, 332, 1800)[3] = 180; // detached brow patch on the shared atlas
    at(atlas, 720, 933)[3] = 180; // ear skin chart on the shared hair atlas
    const auto shadow = atlas.GetShadowVariant();
    assert(shadow->HasBaselineShadowHair && at(*shadow, 400, 600)[2] == 255 &&
           at(*shadow, 400, 600)[3] == 180 && at(*shadow, 411, 600)[2] > 0 &&
           at(*shadow, 425, 630)[2] == 0 && at(*shadow, 325, 1280)[2] == 0 &&
           at(*shadow, 325, 1280)[3] == 180 && at(*shadow, 332, 1800)[2] == 0 &&
           at(*shadow, 720, 933)[2] == 0 && at(*shadow, 720, 933)[3] == 180 && at(atlas, 411, 600)[2] == 0);

    auto seasonInit = std::make_shared<Ship::ResourceInitData>();
    seasonInit->Path = "objects/seasonal_outfits/din/adult/summer/SeasonalHead/Textures/Hair";
    Texture seasonal(seasonInit);
    seasonal.Type = atlas.Type;
    seasonal.Width = seasonal.Height = 1024;
    seasonal.Flags = TEX_FLAG_LOAD_AS_IMG;
    seasonal.ImageDataSize = seasonal.Width * seasonal.Height * 4;
    seasonal.ImageData = new uint8_t[seasonal.ImageDataSize]{};
    seasonal.HasBaselineShadowHair = true;
    at(seasonal, 46, 476)[3] = 173; // Adult seasonal ear island
    const auto seasonMask = seasonal.GetShadowVariant();
    assert(FindShadowHairLayout(seasonInit->Path, seasonal.Width, seasonal.Height) == ShadowHairLayout::AdultSeasonal);
    assert(at(*seasonMask, 46, 476)[2] == 0 && at(*seasonMask, 46, 476)[3] == 173);
    assert(at(*seasonMask, 100, 475)[2] == 255 && at(seasonal, 100, 475)[2] == 0);
    puts("PASS baseline Young Din shadow hair coverage, filled eye aperture and closed blink");
}
} // namespace Fast

int main(int argc, char** argv) {
    const std::string test = argc > 1 ? argv[1] : "all";
    assert(test == "all" || test == "segment8" || test == "segment9" || test == "valid");
    if (test == "all" || test == "segment8") {
        Fast::Reject(0x08000000);
        puts("PASS reported segment 8 crash address");
    }
    if (test == "all" || test == "segment9") {
        Fast::Reject(0x09000000);
        puts("PASS reported segment 9 crash address");
    }
    if (test == "all") {
        for (uintptr_t address : { 0u, 0x4000u, 0x08000001u, 0x09000001u }) {
            Fast::Reject(address);
        }
        puts("PASS null/low/unbound tagged addresses preserve current texture and command position");
#if UINTPTR_MAX > 0xFFFFFFFFu
        // The actual blended-texture crash reached this shared signature probe directly.
        assert(Fast::gfx_check_image_signature(reinterpret_cast<const char*>(0x80000000ull)) == 0);
        assert(Fast::gfx_check_image_signature(reinterpret_cast<const char*>(0xA0000000ull)) == 0);
        assert(Fast::gfx_check_image_signature(gTestTexturePath) == 1);
        puts("PASS N64 KSEG signature probes and valid OTR path");
#endif
    }
    if (test == "all" || test == "valid") {
        Fast::ValidTextures();
        Fast::LegacySongNote();
        Fast::LegacyHeartPiece();
        Fast::UnscaledHdHeartPiece();
        Fast::WideDeathFlame();
        Fast::BuiltinShadowEyeAperture();
        Fast::BaselineShadowMasks();
    }
}
