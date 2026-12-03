// The load, tile and RGBA16 decode functions are extracted unchanged from
// production. Only the resource lookup and GPU upload are boundaries of this
// material probe.
#include "fast/resource/type/Texture.h"
#include "libultraship/libultra/gbi.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#define SPDLOG_ERROR(...) ((void)0)
#define SPDLOG_WARN(...) ((void)0)
#define SUPPORT_CHECK(value) assert(value)
#define SCALE_5_8(value) ((value)*255 / 31)

#include "wall_layout.inc"

static std::string_view GetBaseTexturePath(const std::string &path) {
  return path;
}

class Interpreter {
public:
  RDP state{};
  RDP *mRdp = &state;
  struct MaskedTexture {
    uint8_t *replacementData = nullptr;
  };
  std::map<std::string, MaskedTexture, std::less<>> mMaskedTextures;
  std::vector<uint8_t> buffer = std::vector<uint8_t>(16384);
  uint8_t *mTexUploadBuffer = buffer.data();
  std::vector<uint8_t> uploaded;
  unsigned uploadedWidth = 0, uploadedHeight = 0;

  void GfxDpSetTile(uint8_t, uint32_t, uint32_t, uint32_t, uint8_t, uint32_t,
                    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
  void GfxDpLoadBlock(uint8_t, uint32_t, uint32_t, uint32_t, uint32_t);
  void GfxDpLoadTile(uint8_t, uint32_t, uint32_t, uint32_t, uint32_t);
  void ImportTextureRgba16(int, bool);
  void UploadTextureMeasured(const uint8_t *data, uint32_t width,
                             uint32_t height) {
    uploadedWidth = width;
    uploadedHeight = height;
    uploaded.assign(data, data + width * height * 4);
  }
};

#include "wall_renderer.inc"

static void TestHammerTextureBounds() {
  Interpreter renderer;
  renderer.buffer.resize(128 * 128 * 4);
  renderer.mTexUploadBuffer = renderer.buffer.data();

  auto initData = std::make_shared<Ship::ResourceInitData>();
  initData->Path = "objects/DinHandsPOC1/NativeEquipment/ModernDinPOC2_HAMMER_tex3";
  auto texture = std::make_shared<Fast::Texture>(initData);
  texture->Type = Fast::TextureType::RGBA16bpp;
  texture->Width = 64;
  texture->Height = 32;
  texture->ImageDataSize = 64 * 32 * 2;
  // Include a serialized header before the image, like a loaded O2R texture.
  texture->mImageBuffer = std::make_shared<std::vector<char>>(16 + texture->ImageDataSize);
  texture->ImageData = reinterpret_cast<uint8_t*>(texture->mImageBuffer->data() + 16);
  for (unsigned y = 0; y < texture->Height; ++y) {
    for (unsigned x = 0; x < texture->Width; ++x) {
      const uint16_t pixel = static_cast<uint16_t>(((y & 31) << 11) | ((x & 31) << 6) | 1);
      const size_t offset = (y * texture->Width + x) * 2;
      texture->ImageData[offset] = pixel >> 8;
      texture->ImageData[offset + 1] = pixel & 255;
    }
  }
  auto& load = renderer.state.texture_to_load;
  load.addr = texture->ImageData;
  load.siz = G_IM_SIZ_16b;
  load.raw_tex_metadata.width = texture->Width;
  load.raw_tex_metadata.height = texture->Height;
  load.raw_tex_metadata.type = texture->Type;
  load.raw_tex_metadata.resource = texture;

  // The crash dump had a 128x128 RGBA16 load with 256-byte rows.
  load.width = 128;
  renderer.GfxDpLoadTile(G_TX_LOADTILE, 0, 0, 127 << 2, 127 << 2);
  assert(renderer.state.loaded_texture[0].size_bytes == 32768);
  assert(renderer.state.loaded_texture[0].full_image_line_size_bytes == 256);
  renderer.ImportTextureRgba16(0, false);
  assert(renderer.uploadedWidth == 64 && renderer.uploadedHeight == 32);
  assert(renderer.uploaded.size() == 64 * 32 * 4);
  const auto last = renderer.uploaded.end() - 4;
  assert(last[0] == 255 && last[1] == 255 && last[2] == 0 && last[3] == 255);

  // A real sub-tile must still decode using the full 64-texel source stride.
  load.width = 64;
  renderer.GfxDpLoadTile(G_TX_LOADTILE, 4 << 2, 2 << 2, 11 << 2, 5 << 2);
  renderer.ImportTextureRgba16(0, false);
  assert(renderer.uploadedWidth == 8 && renderer.uploadedHeight == 4);
  assert(renderer.uploaded[0] == SCALE_5_8(2));
  assert(renderer.uploaded[1] == SCALE_5_8(4));
  assert(renderer.uploaded[8 * 4] == SCALE_5_8(3));

  // One-past-end reads use a defined fallback rather than retaining an old texture.
  renderer.GfxDpLoadTile(G_TX_LOADTILE, 0, 32 << 2, 7 << 2, 35 << 2);
  renderer.ImportTextureRgba16(0, false);
  assert(renderer.uploadedWidth == 1 && renderer.uploadedHeight == 1);
  assert(renderer.uploaded == std::vector<uint8_t>(4));
  std::puts("PASS RGBA16 hammer bounds: 128x128 request, 64x32 backing image, valid sub-tile and invalid offset");
}

int main(int argc, char **argv) {
  assert(argc == 2);
  std::ifstream stream(argv[1], std::ios::binary);
  std::vector<uint8_t> image((std::istreambuf_iterator<char>(stream)), {});
  assert(image.size() == 32 * 32 * 2);
  Interpreter renderer;
  renderer.state.texture_to_load.addr = image.data();
  renderer.state.texture_to_load.siz = G_IM_SIZ_16b;
  renderer.state.texture_to_load.width = 1;
  auto &metadata = renderer.state.texture_to_load.raw_tex_metadata;
  metadata.width = metadata.height = 32;
  metadata.h_byte_scale = metadata.v_pixel_scale = 1;
#include "wall_commands.inc"
  assert(renderer.state.loaded_texture[0].size_bytes == image.size());
  renderer.ImportTextureRgba16(0, false);
  assert(renderer.uploadedWidth == 32 && renderer.uploadedHeight == 32);
  assert(renderer.uploaded.size() == 32 * 32 * 4);
  for (size_t i = 0; i < image.size() / 2; ++i) {
    const uint16_t pixel = (image[2 * i] << 8) | image[2 * i + 1];
    assert(renderer.uploaded[4 * i] == ((pixel >> 11) * 255 / 31));
    assert(renderer.uploaded[4 * i + 1] == (((pixel >> 6) & 31) * 255 / 31));
    assert(renderer.uploaded[4 * i + 2] == (((pixel >> 1) & 31) * 255 / 31));
    assert(renderer.uploaded[4 * i + 3] == ((pixel & 1) ? 255 : 0));
  }
  TestHammerTextureBounds();
  std::puts("PASS baked Woods wall: native32x32 load, stride, masks and exact "
            "RGBA16 pixels (ASan/UBSan)");
}
