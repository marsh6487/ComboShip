#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <unordered_map>
#include <map>
#include <list>
#include <cstddef>
#include <vector>
#include <stack>
#include <string>
#include <string_view>
#include <memory>

#include "fast/lus_gbi.h"
#include "fast/types.h"
#include "fast/toon_shading.h"
#include "fast/ucodehandlers.h"
#include "backends/gfx_rendering_api.h"
#include "fast/debug/GfxDebugger.h"

#include "fast/resource/type/Texture.h"
#include "fast/RenderCostProbe.h"
#include "fast/VertexInterpolation.h"
#include "fast/medallion_eye_flames.h"
#include "fast/FieldGrass.h"
#include "fast/FieldSkyHost.h"
#include "fast/FieldWetness.h"
#include "fast/FieldDynamicRain.h"
#include "fast/FieldFog.h"
#include "ship/resource/Resource.h"

// TODO figure out why changing these to 640x480 makes the game only render in a quarter of the window
#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240

// SOH [Enhancement] Max floats packed per vertex into the Fast3D VBO, sized for the largest layout
// (including the lit form normal, position and up to seven RGBA combiner inputs). The interpreter packs from this and every
// backend sizes its vertex buffers from it, so they stay in lockstep — change it in one place only.
#define VBO_MAX_FLOATS_PER_VERTEX 54
#define TRIANGLE_BATCH_MAX_TRIANGLES 256

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#include <compare>
#endif

/*enum {
    CC_0,
    CC_TEXEL0,
    CC_TEXEL1,
    CC_PRIM,
    CC_SHADE,
    CC_ENV,
    CC_TEXEL0A,
    CC_LOD
};*/

enum {
    SHADER_0,
    SHADER_INPUT_1,
    SHADER_INPUT_2,
    SHADER_INPUT_3,
    SHADER_INPUT_4,
    SHADER_INPUT_5,
    SHADER_INPUT_6,
    SHADER_INPUT_7,
    SHADER_TEXEL0,
    SHADER_TEXEL0A,
    SHADER_TEXEL1,
    SHADER_TEXEL1A,
    SHADER_1,
    SHADER_COMBINED,
    SHADER_NOISE
};

#ifdef __cplusplus
enum class ShaderOpts {
    ALPHA,
    FOG,
    TEXTURE_EDGE,
    NOISE,
    _2CYC,
    ALPHA_THRESHOLD,
    INVISIBLE,
    GRAYSCALE,
    TEXEL0_CLAMP_S,
    TEXEL0_CLAMP_T,
    TEXEL1_CLAMP_S,
    TEXEL1_CLAMP_T,
    TEXEL0_MASK,
    TEXEL1_MASK,
    TEXEL0_BLEND,
    TEXEL1_BLEND,
    PRIM_DEPTH,
    PRISM_SHADER, // 16-bit width
    TOON = 33,    // Preserve Prism shader id bits 17..32.
    MODEL_OPACITY,
    SHADOW_EYE,
    SHADOW_IRIS_ALPHA,
    SHADOW_EYE_APERTURE,
    SHADOW_SURFACE,
    SHADOW_HAIR,
    SHADOW_HAIR_MASK,
    SHADOW_EYE_CUTOUT,
    HYDROMANCER,
    HYDROMANCER_EYE,
    LUMINARY,
    LUMINARY_EYE,
    SOULWEAVER,
    SOULWEAVER_ECHO,
    SOULWEAVER_EYE,
    ZEPHYR,
    ZEPHYR_EYE,
    NIGHTSTALKER,
    NIGHTSTALKER_EYE,
    NIGHTSTALKER_HAIR,
    NIGHTSTALKER_HAIR_MASK,
    NIGHTSTALKER_VEIL,
    NIGHTSTALKER_BLINK,
    PYREBORN,
    PYREBORN_EYE,
    PYREBORN_HAIR,
    PYREBORN_HAIR_MASK,
    SPIRITUAL_CAUSTIC,
    MAX
};

static_assert(static_cast<int>(ShaderOpts::MAX) <= 64, "Shader option bits must fit the combiner key");
#define SHADER_OPT(opt) (uint64_t{1} << static_cast<int>(ShaderOpts::opt))
#endif

struct ColorCombinerKey {
    uint64_t combine_mode;
    uint64_t options;
    uint64_t shader_id;

#ifdef __cplusplus
    auto operator<=>(const ColorCombinerKey&) const = default;
#endif
};

#define SHADER_MAX_TEXTURES 6
#define SHADER_FIRST_TEXTURE 0
#define SHADER_FIRST_MASK_TEXTURE 2
#define SHADER_FIRST_REPLACEMENT_TEXTURE 4

struct CCFeatures {
    int c[2][2][4];
    bool opt_alpha;
    bool opt_fog;
    bool opt_texture_edge;
    bool opt_noise;
    bool opt_2cyc;
    bool opt_alpha_threshold;
    bool opt_invisible;
    bool opt_grayscale;
    bool opt_prim_depth;
    bool opt_toon; // SOH [Enhancement] toon lighting
    bool opt_model_opacity;
    bool opt_shadow_eye;
    bool opt_shadow_iris_alpha;
    bool opt_shadow_eye_aperture;
    bool opt_shadow_surface;
    bool opt_shadow_hair;
    bool opt_shadow_hair_mask;
    bool opt_shadow_eye_cutout;
    bool opt_hydromancer;
    bool opt_hydromancer_eye;
    bool opt_luminary;
    bool opt_luminary_eye;
    bool opt_soulweaver;
    bool opt_soulweaver_echo;
    bool opt_soulweaver_eye;
    bool opt_zephyr;
    bool opt_zephyr_eye;
    bool opt_nightstalker;
    bool opt_nightstalker_eye;
    bool opt_nightstalker_hair;
    bool opt_nightstalker_hair_mask;
    bool opt_nightstalker_veil;
    bool opt_nightstalker_blink;
    bool opt_pyreborn;
    bool opt_pyreborn_eye;
    bool opt_pyreborn_hair;
    bool opt_pyreborn_hair_mask;
    bool opt_spiritual_caustic;
    bool usedTextures[2];
    bool used_masks[2];
    bool used_blend[2];
    bool clamp[2][2];
    int numInputs;
    bool do_single[2][2];
    bool do_multiply[2][2];
    bool do_mix[2][2];
    bool color_alpha_same[2];
    int16_t shader_id;
};

void gfx_cc_get_features(uint64_t shader_id0, uint64_t shader_id1, struct CCFeatures* cc_features);

union Gfx;

namespace Fast {

class GfxRenderingAPI;
class GfxWindowBackend;

constexpr size_t MAX_SEGMENT_POINTERS = 16;
constexpr size_t SHADER_ID_SHIFT = 17;
constexpr uint64_t ShaderIdMask(int16_t id) {
    return static_cast<uint64_t>(static_cast<uint16_t>(id)) << SHADER_ID_SHIFT;
}
constexpr int16_t ShaderIdUnmask(uint64_t id) {
    return (id >> SHADER_ID_SHIFT) & 0xFFFF;
}

struct GfxExecStack {
    // This is a dlist stack used to handle dlist calls.
    std::stack<F3DGfx*> cmd_stack = {};
    // This is also a dlist stack but a std::vector is used to make it possible
    // to iterate on the elements.
    // The purpose of this is to identify an instruction at a poin in time
    // which would not be possible with just a F3DGfx* because a dlist can be called multiple times
    // what we do instead is store the call path that leads to the instruction (including branches)
    std::vector<const F3DGfx*> gfx_path = {};
    struct CodeDisp {
        const char* file;
        int line;
    };
    // stack for OpenDisp/CloseDisps
    std::vector<CodeDisp> disp_stack{};

    void start(F3DGfx* dlist);
    void stop();
    F3DGfx*& currCmd();
    void openDisp(const char* file, int line);
    void closeDisp();
    const std::vector<CodeDisp>& getDisp() const;
    void branch(F3DGfx* caller);
    void call(F3DGfx* caller, F3DGfx* callee);
    F3DGfx* ret();
};

struct XYWidthHeight {
    int16_t x, y;
    uint32_t width, height;
};

struct GfxDimensions {
    float internal_mul;
    uint32_t width, height;
    float aspect_ratio;
};

struct TextureCacheKey {
    const uint8_t* texture_addr;
    const uint8_t* palette_addrs[2];
    uint8_t fmt, siz;
    uint8_t palette_index;
    uint32_t size_bytes;

    bool operator==(const TextureCacheKey&) const noexcept = default;

    struct Hasher {
        size_t operator()(const TextureCacheKey& key) const noexcept {
            uintptr_t addr = (uintptr_t)key.texture_addr;
            return (size_t)(addr ^ (addr >> 5));
        }
    };
};

typedef std::unordered_map<TextureCacheKey, struct TextureCacheValue, TextureCacheKey::Hasher> TextureCacheMap;
typedef std::pair<const TextureCacheKey, struct TextureCacheValue> TextureCacheNode;

struct TextureCacheValue {
    uint32_t texture_id;
    uint8_t cms, cmt;
    bool linear_filter;

    std::list<struct TextureCacheMapIter>::iterator lru_location;
};

struct TextureCacheMapIter {
    TextureCacheMap::iterator it;
};

struct RGBA {
    uint8_t r, g, b, a;
};

struct LoadedVertex {
    float x, y, z, w;
    float u, v;
    struct RGBA color;
    uint8_t clip_rej;
    // SOH [Enhancement] World-space vertex normal, forwarded to the fragment shader for toon lighting.
    float nx, ny, nz;
    // SOH [Enhancement] World-space vertex position (object x modelview, camera lives in the projection
    // matrix). Captured for the actor-shadow pass so geometry can be flattened onto the ground plane.
    float wx, wy, wz;
    float shadowLight = 0.5f; // Surface lighting independent of atlas RGB and material prim colors.
};

struct RawTexMetadata {
    uint16_t width, height;
    float h_byte_scale = 1, v_pixel_scale = 1;
    std::shared_ptr<Fast::Texture> resource;
    Fast::TextureType type;
    uint8_t autumnForestLayer = 0; // Requested forest identity survives private .meta payload paths.
    uint8_t zoraCosmeticLayer = 0;
    bool fieldGrass = false;
    bool playerEyeSegment = false;
    std::shared_ptr<Fast::Texture> shadowOriginal = {};
    uint8_t wetSurfaceMaterial = 0; // Canonical render-tile identity, including redirected HD replacements.
    uint8_t wetSurfaceFamily = 0;   // Material mode + 1 and optional building scope bit; zero means unknown.
    uint8_t fieldGrassFamily = 0; // low bits: 1=OoT, 2=MM; cover/canopy flags above.
    uint8_t fieldRegionalPool = 0; // exact requested swamp/road pool identity, survives HD replacement.
    bool fieldGrassRoad = false; // exact authored receiver, never a generic road heuristic.
};

#define MAX_LIGHTS 32
#define MAX_VERTICES 64

struct RSP {
    float modelview_matrix_stack[11][4][4];
    uint8_t modelview_matrix_stack_size;

    float MP_matrix[4][4];
    float P_matrix[4][4];

    F3DLight_t lookat[2];
    F3DLight current_lights[MAX_LIGHTS + 1];
    float current_lights_coeffs[MAX_LIGHTS][3];
    float current_lookat_coeffs[2][3]; // lookat_x, lookat_y
    uint8_t current_num_lights;        // includes ambient light
    bool lights_changed;

    // SOH [Enhancement] Toon lighting: the single dominant light chosen for the current object,
    // recomputed when lights change. World-space direction, light color, and ambient color (0..1).
    float toon_light_dir[3];
    float toon_light_color[3];
    float toon_ambient[3];

    // SOH [Enhancement] Toon lighting: a per-object key light supplied by the game (gSPToonKey),
    // world-space direction + color. When valid it overrides the renderer's own light averaging so
    // the game can drive a Wind Waker-style sun/torch key with smooth day-night animation.
    bool toon_key_valid;
    float toon_key_dir[3];
    float toon_key_color[3];

    // SOH [Enhancement] Actor shadow: per-object state supplied by gSPToonShadow, including the eased key
    // direction snapshotted when the object armed. The snapshot — not the live toon_key_dir, which the
    // next object overwrites before this object's deferred shadow flush — keeps the drop shadow on the
    // same light the cel shading uses.
    float toon_shadow_size;   // eased 0..1 drop-shadow size for this object (carried in the arm command's w1)
    float toon_shadow_dir[3]; // key direction captured at arm time, used by the deferred shadow flush
    // Optional per-object feet clamp: when armed, raise the shadow slab's feet UP to this world Y so a model
    // whose geometry dips below the floor (a signpost's buried post) doesn't sink the slab below ground. The
    // flag is false when the object passed TOON_SHADOW_NO_CLAMP (the default — leave the feet at the geometry).
    float toon_shadow_feet_clamp_y;
    bool toon_shadow_clamp_feet;

    uint32_t geometry_mode;
    float fog_mul, fog_offset; // SOH [Unbound] float so fog can start beyond the s16 range (OTR_G_FOGF)

    uint32_t extra_geometry_mode;

    struct {
        // U0.16
        uint16_t s, t;
    } texture_scaling_factor;

    struct LoadedVertex loaded_vertices[MAX_VERTICES + 4];
};

struct RDP {
    const uint8_t* palettes[2];
    // Original DRAM source address of the most recent TLUT load per palette half.
    // Used in texture cache keys instead of palettes[] (which always points to staging).
    const uint8_t* palette_dram_addr[2];
    // CI4 palette staging buffer: N64 TMEM holds up to 16 CI4 palettes (16 entries x 2 bytes each = 32 bytes per
    // palette). palettes[0] covers indices 0-7 (256 bytes), palettes[1] covers 8-15 (256 bytes). GfxDpLoadTlut copies
    // TLUT data here at the correct offset so multi-palette CI4 models work.
    uint8_t palette_staging[2][256];
    struct {
        const uint8_t* addr;
        uint8_t siz;
        uint32_t width;
        uint32_t tex_flags;
        struct RawTexMetadata raw_tex_metadata;
    } texture_to_load;
    struct {
        const uint8_t* addr;
        uint32_t orig_size_bytes;
        uint32_t size_bytes;
        uint32_t full_image_line_size_bytes;
        uint32_t line_size_bytes;
        uint32_t tex_flags;
        struct RawTexMetadata raw_tex_metadata;
        bool masked;
        bool blended;
    } loaded_texture[2];
    struct {
        uint8_t fmt;
        uint8_t siz;
        uint8_t cms, cmt;
        uint8_t masks, maskt; // mask exponents from SetTile; 2^mask is the WRAP/MIRROR period
        uint8_t shifts, shiftt;
        float uls, ult, lrs, lrt;
        uint16_t tmem; // 0-511, in 64-bit word units
        uint32_t line_size_bytes;
        uint8_t palette;
        uint8_t tmem_index; // 0 or 1 for offset 0 kB or offset 2 kB, respectively
    } texture_tile[8];
    bool textures_changed[2];

    uint8_t first_tile_index;

    uint32_t other_mode_l, other_mode_h;
    uint64_t combine_mode;
    bool grayscale;
    bool grayscale_normalize; // G_SETGRAYSCALE modes 2/3 normalize the palette.
    bool grayscale_frost;     // Mode 3 lifts mean RGB by 1.8 for scoped winter foliage.
    bool toon;        // SOH [Enhancement] toon lighting active for the current draw (set by gSPToon)
    bool toon_shadow; // SOH [Enhancement] actor shadow armed for the current object (set by gSPToonShadow)

    uint8_t prim_lod_fraction;
    uint16_t prim_depth;
    struct RGBA env_color, prim_color, fog_color, blend_color, fill_color, grayscale_color;

    // Chroma key parameters (G_SETKEYR / G_SETKEYGB)
    struct RGBA key_center;
    struct RGBA key_scale;
    int16_t convert_k[6]; // YUV convert coefficients (G_SETCONVERT) — K0-K5

    struct XYWidthHeight viewport, scissor;
    bool viewport_or_scissor_changed;
    void* z_buf_address;
    void* color_image_address;
};

typedef enum Attribute {
    MTX_PROJECTION,
    MTX_LOAD,
    MTX_PUSH,
    MTX_NOPUSH,
    CULL_FRONT,
    CULL_BACK,
    CULL_BOTH,
    MV_VIEWPORT,
    MV_LIGHT,
} Attribute;

// ComboShip: g_exec_stack is libultraship data that soh references across the shared-DLL boundary
// (CrashHandlerExt.cpp). Data symbols need explicit dllimport on the consumer side (functions
// auto-thunk through the import lib, data does not -> LNK2001). libultraship exports it via the
// all-symbols /DEF pipeline, so only the consumer needs marking; libultraship_EXPORTS is defined
// by CMake only while building libultraship itself. See docs/UPSTREAM_MERGES.md.
#if defined(_WIN32) && !defined(libultraship_EXPORTS)
extern __declspec(dllimport) GfxExecStack g_exec_stack;
#else
extern GfxExecStack g_exec_stack;
#endif

struct GfxTextureCache {
    TextureCacheMap map;
    std::list<TextureCacheMapIter> lru;
    std::vector<uint32_t> free_texture_ids;
};

struct ColorCombiner {
    uint64_t shader_id0;
    uint64_t shader_id1;
    bool usedTextures[2];
    struct ShaderProgram* prg[16];
    uint8_t shader_input_mapping[2][7];
};

// Prepared state is valid only within consecutive pure triangle commands.
// No resource ownership or vertex transforms survive a command boundary.
struct TriangleRenderState {
    bool valid = false;
    ColorCombiner* comb = nullptr;
    bool use_alpha = false, use_fog = false, use_blend_color = false, use_grayscale = false, use_toon = false;
    uint32_t tm = 0;
    uint32_t tex_width[2]{}, tex_height[2]{}, tex_width2[2]{}, tex_height2[2]{}, effective_tile[2]{};
    uint8_t numInputs = 0;
    bool usedTextures[2]{};
    GfxClipParameters clip_parameters{};
    bool reusePackedVertices = false;
    uint64_t packedVertexMask = 0;
};

// Reuse attributes already emitted into the current submission buffer. Entries
// cannot survive a flush, command barrier or frame boundary.
struct PackedTriangleVertex {
    size_t offset;
    uint8_t count;
};

struct RenderingState {
    uint8_t depth_test_and_mask; // 1: depth test, 2: depth mask
    bool decal_mode;
    bool alpha_blend;
    struct XYWidthHeight viewport, scissor;
    struct ShaderProgram* mShaderProgram;
    TextureCacheNode* mTextures[SHADER_MAX_TEXTURES];
};

struct FBInfo {
    uint32_t orig_width, orig_height;       // Original shape
    uint32_t applied_width, applied_height; // Up-scaled for the viewport
    uint32_t native_width, native_height;   // Max "native" size of the screen, used for up-scaling
    bool resize;                            // Scale to match the viewport
    bool forceFixedAspect;                  // Preserve aspect ratio even if resize is true
};

struct MaskedTextureEntry {
    uint8_t* mask;
    uint8_t* replacementData;
};

class Interpreter {
  public:
    Interpreter();
    ~Interpreter();

    void Init(GfxWindowBackend* wapi, class GfxRenderingAPI* rapi, const char* game_name, bool start_in_fullscreen,
              uint32_t width, uint32_t height, uint32_t posX, uint32_t posY);
    void Destroy();
    void SetGfxDebugger(std::shared_ptr<GfxDebugger> debugger);
    std::shared_ptr<GfxDebugger> GetGfxDebugger() const;
    void GetDimensions(uint32_t* width, uint32_t* height, int32_t* posX, int32_t* posY);
    GfxRenderingAPI* GetCurrentRenderingAPI();
    // SOH [Enhancement] Actor shadow: global look tuning pushed once per frame by the game. alpha is the
    // core blend strength; minElevation is the floor the key's elevation is remapped into (higher = the
    // light is forced steeper = shorter shadows); slabDepth/slabRise bound the shadow slab below/above
    // the feet; edgeSoftness is the number of penumbra rings (0 = hard edge, max 2); showVolume draws the
    // volumes translucently for debugging.
    void SetToonShadowParams(float alpha, float minElevation, float slabDepth, float slabRise, int edgeSoftness,
                             bool showVolume) {
        mToonShadowAlpha = alpha;
        mToonShadowMinElevation = minElevation;
        mShadowSlabDepth = slabDepth;
        mShadowSlabRise = slabRise;
        mShadowEdgeSoftness = edgeSoftness;
        mShadowShowVolume = showVolume;
    }
    void StartFrame();
    void RunGuiOnly();
    void Run(Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtx_replacements,
             std::span<const VertexInterpolationRange> vertexInterpolation = {});
    void EndFrame();
    void HandleWindowEvents();
    bool IsFrameReady();
    bool ViewportMatchesRendererResolution();
    int GetTargetFps();
    void SetTargetFps(int fps);
    void SetMaxFrameLatency(int latency);
    int CreateFrameBuffer(uint32_t width, uint32_t height, uint32_t native_width, uint32_t native_height,
                          uint8_t resize, bool forceFixedAspect = false);
    void SetFrameBuffer(int fb, float noiseScale);
    void CopyFrameBuffer(int fb_dst_id, int fb_src_id, bool copyOnce, bool* hasCopiedPtr);
    void ResetFrameBuffer();
    void AdjustPixelDepthCoordinates(float& x, float& y);
    void GetPixelDepthPrepare(float x, float y);
    uint16_t GetPixelDepth(float x, float y);
    void RegisterBlendedTexture(const char* name, uint8_t* mask, uint8_t* replacement);
    void UnregisterBlendedTexture(const char* name);

    // Register a CPU address as a mirror of a GPU framebuffer texture.
    // When ImportTexture encounters this address, it uses SelectTextureFb instead
    // of reading from CPU memory — giving full GPU resolution with no readback.
    void RegisterFbTexture(const void* cpuAddr, int fbId);
    void UnregisterFbTexture(const void* cpuAddr);

    void SetNativeDimensions(float width, float height);
    void SetResolutionMultiplier(float multiplier);
    void SetMsaaLevel(uint32_t level);
    void GetCurDimensions(uint32_t* width, uint32_t* height);

    // private: TODO make these private
    void Flush();
    void SetIndexedTrianglesEnabled(bool enabled) {
        const bool supported = enabled && mRapi != nullptr && mRapi->SupportsIndexedTriangles();
        if (supported != mIndexedTrianglesEnabled) Flush();
        mIndexedTrianglesEnabled = supported;
        mIndexedVertexMask = 0;
    }
    bool mRenderCostEveryFrame = false;
    uint64_t mDiagnosticFrameId = 0;
    bool mAltRenderLookup = false; // scoped by OoT RunCommands; never enabled by MM
    void SetCollectRenderCosts(bool enabled) {
        mCollectRenderCosts = enabled;
    }
    const RenderCostReport& GetRenderCostReport() const {
        return mRenderCost.Report();
    }
    void UploadTextureMeasured(const uint8_t* rgba32, uint32_t width, uint32_t height);
    ShaderProgram* LookupOrCreateShaderProgram(uint64_t id0, uint64_t id1);
    ColorCombiner* LookupOrCreateColorCombiner(const ColorCombinerKey& key);
    void ShaderCacheClear();
    void TextureCacheClear();
    std::shared_ptr<Ship::IResource> ResolveResourceCached(const char* path);
    bool TextureCacheLookup(int i, const TextureCacheKey& key);
    bool TryReusePreludeMaterialBinding(int i, uint32_t tile, const bool usedTextures[2]);
    void TextureCacheDelete(const uint8_t* origAddr);
    void TextureCacheDeleteByPalette(const uint8_t* paletteAddr, size_t paletteSize);
    void ImportTextureRgba16(int tile, bool importReplacement);
    void ImportTextureRgba32(int tile, bool importReplacement);
    void ImportTextureIA4(int tile, bool importReplacement);
    void ImportTextureIA8(int tile, bool importReplacement);
    void ImportTextureIA16(int tile, bool importReplacement);
    void ImportTextureI4(int tile, bool importReplacement);
    void ImportTextureI8(int tile, bool importReplacement);
    void ImportTextureCi4(int tile, bool importReplacement);
    void ImportTextureCi8(int tile, bool importReplacement);
    void ImportTextureRaw(int tile, bool importReplacement);
    void ImportTextureImg(int tile, bool importReplacement);
    void ImportTexture(int i, int tile, bool importReplacement);
    void ImportTextureMask(int i, int tile);
    void CalculateNormalDir(const F3DLight_t*, float coeffs[3]);
    // Opt-in memoization of OTR texture-path resolution, keyed by display-list
    // pointer and dropped with the texture cache. Safe for ports whose display
    // lists carry stable path pointers; off by default.
    void SetResolvedResourceCacheEnabled(bool enabled);
    // SOH [Enhancement] Toon lighting: pick the single dominant light for the current object and
    // cache its world-space direction / color / ambient in the RSP for the fragment shader.
    void SelectToonLight();

    // SOH [Enhancement] Actor shadow: build the current object's shadow-slab volume from its captured
    // world-space triangles (projected along the toon key direction) and accumulate it for the frame —
    // nothing draws here. Called at each per-object boundary; RenderShadowVolumes draws the batch.
    void FlushToonShadow();
    void MedallionEyeScope(uint32_t encodedMode);
    void DrawMedallionEyeFlames();
    FieldWater::FrameProbe mFieldProbe;
    FieldWater::Batch mFieldWater;
    FieldSky::MoonFallback mFieldSkyMoon;
    FieldWater::CelestialFrame mWaterSky;
    FieldWetness::Capture mFieldWetness;
    FieldRain::WeatherColumns mDynamicRain;
    bool mRoomHaze = false;
    FieldFog::Capture mFieldFog;
    FieldGrass::Meadow mFieldGrass;
    void DrawFieldGrass();
    // SOH [Enhancement] Actor shadow: draw all volumes accumulated this frame (batched z-fail stencil +
    // composite), then clear them. Called once per frame at the pre-actor hook so shadows fall only on the
    // environment (no self-shadow / no shadowing other actors).
    void RenderShadowVolumes();

    void GfxSpMatrix(uint8_t params, const int32_t* addr);
    void GfxSpPopMatrix(uint32_t count);
    void GfxSpVertex(size_t numVertices, size_t destIndex, const F3DVtx* vertices);
    void GfxSpModifyVertex(uint16_t vtxIdx, uint8_t where, uint32_t val);
    template <bool ReuseState, bool PackVertices>
    void GfxSpTri1Impl(uint8_t vtx1Idx, uint8_t vtx2Idx, uint8_t vtx3Idx, bool isRect);
    void GfxSpTri1(uint8_t vtx1Idx, uint8_t vtx2Idx, uint8_t vtx3Idx, bool isRect);
    void GfxSpGeometryMode(uint32_t clear, uint32_t set);
    void GfxSpExtraGeometryMode(uint32_t clear, uint32_t set);
    void GfxSpMovememF3dex2(uint8_t index, uint8_t offset, const void* data);
    void GfxSpMovememF3d(uint8_t index, uint8_t offset, const void* data);
    void GfxSpMovewordF3dex2(uint8_t index, uint16_t offset, uintptr_t data);
    void GfxSpMovewordF3d(uint8_t index, uint16_t offset, uintptr_t data);
    void GfxSpTexture(uint16_t sc, uint16_t tc, uint8_t level, uint8_t tile, uint8_t on);
    void GfxDpSetScissor(uint32_t mode, uint32_t ulx, uint32_t uly, uint32_t lrx, uint32_t lry);
    void GfxDpSetTextureImage(uint32_t format, uint32_t size, uint32_t width, const char* texPath, uint32_t texFlags,
                              RawTexMetadata rawTexMetdata, const void* addr);
    void GfxDpSetTile(uint8_t fmt, uint32_t siz, uint32_t line, uint32_t tmem, uint8_t tile, uint32_t palette,
                      uint32_t cmt, uint32_t maskt, uint32_t shiftt, uint32_t cms, uint32_t masks, uint32_t shifts);
    void GfxDpSetTileSize(uint8_t tile, uint16_t uls, uint16_t ult, uint16_t lrs, uint16_t lrt);
    void GfxDpLoadTlut(uint8_t tile, uint32_t high_index);
    void GfxDpLoadBlock(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t dxt);
    void GfxDpLoadTile(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t lrt);
    void GfxDpSetCombineMode(uint32_t rgb, uint32_t alpha, uint32_t rgb_cyc2, uint32_t alpha_cyc2);
    void GfxDpSetGrayscaleColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetEnvColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetPrimColor(uint8_t m, uint8_t r, uint8_t l, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetFogColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetBlendColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetFillColor(uint32_t pickedColor);
    void GfxDrawRectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry);
    void GfxDpTextureRectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, uint8_t tile, int16_t uls,
                               int16_t ult, int16_t dsdx, int16_t dtdy, bool flip);
    void GfxDpImageRectangle(int32_t tile, int32_t w, int32_t h, int32_t ulx, int32_t uly, int16_t uls, int16_t ult,
                             int32_t lrx, int32_t lry, int16_t lrs, int16_t lrt);
    void GfxDpFillRectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry);
    void GfxDpSetZImage(void* zBufAddr);
    void GfxDpSetColorImage(uint32_t format, uint32_t size, uint32_t width, void* address);
    void GfxSpSetOtherMode(uint32_t shift, uint32_t num_bits, uint64_t mode);
    void GfxDpSetOtherMode(uint32_t h, uint32_t l);

    void Gfxs2dexBgCopy(F3DuObjBg* bg);
    void Gfxs2dexBg1cyc(F3DuObjBg* bg);
    void Gfxs2dexRecyCopy(F3DuObjSprite* spr);

    void AdjustWidthHeightForScale(uint32_t& width, uint32_t& height, uint32_t nativeWidth,
                                   uint32_t nativeHeight) const;
    float AdjXForAspectRatio(float x) const;
    void AdjustVIewportOrScissor(XYWidthHeight* area);
    void CalcAndSetViewport(const F3DVp_t* viewport);

    void SpReset();
    void* SegAddr(uintptr_t w1);
    // Same, for vertex references: the encoded offset is in units of the archive's 16-byte vertex,
    // which is not sizeof(F3DVtx) under GBI_S32_VTX. See OTR_EXPORTED_VTX_SIZE.
    F3DVtx* SegAddrVtx(uintptr_t w1);

    static const char* CCMUXtoStr(uint32_t ccmux);
    static const char* ACMUXtoStr(uint32_t acmux);
    static void GenerateCC(ColorCombiner* comb, const ColorCombinerKey& key);
    static std::string_view GetBaseTexturePath(std::string_view path);
    static void NormalizeVector(float v[3]);
    static void TransposedMatrixMul(float res[3], const float a[3], const float b[4][4]);
    static void MatrixMul(float res[4][4], const float a[4][4], const float b[4][4]);

    RSP* mRsp;
    RDP* mRdp;
    RenderingState mRenderingState{};
    TriangleRenderState mTriangleState{};
    PackedTriangleVertex mPackedTriangleVertices[MAX_VERTICES]{};
    bool mTriangleStateReuseEnabled = false; // Port opt-in; MM retains the original path.
    bool mTriangleStateReuseAllowed = false; // Only set while dispatching pure triangle commands.
    bool mIndexedTrianglesEnabled = false;
    uint64_t mIndexedVertexMask = 0; // Retired by every nontriangle command and Flush.
    uint16_t mIndexedVertexIds[MAX_VERTICES]{};
    bool mPreludeMaterialBindingReuseEnabled = false; // Sampled once per Run; compatible material opt-in.
    // Identity only: never dereferenced. Cleared at Run/FB binds; the loaded
    // texture owns the resource and reuse re-finds the live texture cache node.
    const Fast::Texture* mPreludeMaterialBoundResources[2]{};

    GfxTextureCache mTextureCache{};
    RenderCostProbe mRenderCost;
    bool mCollectRenderCosts = false;
    uint64_t mDiagnosticCacheClears = 0, mDiagnosticCacheDeletes = 0;
    std::unordered_map<const void*, std::shared_ptr<Ship::IResource>> mResolvedResourceCache;
    bool mResolvedResourceCacheEnabled = false;
    std::map<ColorCombinerKey, ColorCombiner> mColorCombinerPool; // color_combiner_pool;
    std::map<ColorCombinerKey, ColorCombiner>::iterator mPrevCombiner = mColorCombinerPool.end();
    uint8_t* mTexUploadBuffer = nullptr;

    GfxDimensions mGfxCurrentWindowDimensions{}; // gfx_current_window_dimensions;
    int32_t mCurWindowPosX{};
    int32_t mCurWindowPosY{};
    GfxDimensions mCurDimensions{};        // gfx_current_dimensions;
    GfxDimensions mPrvDimensions{};        // gfx_prev_dimensions;
    XYWidthHeight mGameWindowViewport{};   // gfx_current_game_window_viewport;
    XYWidthHeight mNativeDimensions{};     // gfx_native_dimensions;
    XYWidthHeight mPrevNativeDimensions{}; // gfx_prev_native_dimensions;
    uintptr_t mGfxFrameBuffer{};

    unsigned int mMsaaLevel = 1;
    bool mDroppedFrame{};
    float* mBufVbo; // Expanded records or unique indexed records, bounded by the original allocation.
    size_t mBufVboLen{};
    size_t mBufVboNumTris{};
    uint16_t mBufIndices[TRIANGLE_BATCH_MAX_TRIANGLES * 3]{};
    size_t mBufIndexLen{}, mBufIndexedVertices{}, mBufVertexStride{};
    bool mBufUsesIndices = false;
    bool mBufIndexable = false;
    // SOH [Enhancement] Actor shadow: world-space positions of the current object's triangles (9 floats
    // per tri), accumulated as the object draws and drained by FlushToonShadow at each object boundary.
    std::vector<float> mShadowVerts;
    // SOH [Enhancement] Actor shadow: opacity bands the soft edge is built from. Band 0 is the full-opacity
    // core; higher bands are the one-cell penumbra rings around the silhouette, composited at stepped-down
    // alpha. Hard edge (EdgeSoftness 0) uses band 0 only.
    static constexpr int kShadowBands = 3;
    // SOH [Enhancement] Actor shadow: all shadow-volume triangles built this frame (9 floats/tri, outward
    // wound), per band, drained by RenderShadowVolumes() at the pre-actor hook so shadows fall only on the
    // environment.
    std::vector<float> mShadowVolumeAccum[kShadowBands];
    // Per accumulated tri: 0 = cap, 1 = wall (only filled for the debug view).
    std::vector<uint8_t> mShadowVolumeKind[kShadowBands];
    // Clip-space transform scratch, reused per band in RenderShadowVolumes so the two stencil passes (and
    // the debug overlay) reuse it instead of re-running the projection per pass.
    std::vector<LoadedVertex> mShadowXform;
    float mToonShadowAlpha = 0.5f;        // core blend strength (set per frame by SetToonShadowParams)
    float mToonShadowMinElevation = 0.6f; // min remapped key height above the floor (bounds shadow length)
    float mShadowSlabDepth = 40.0f;    // stencil-volume: how far below the feet the slab reaches (ground band)
    float mShadowSlabRise = 10.0f;     // stencil-volume: how far ABOVE the feet the slab top reaches (uphill)
    int mShadowEdgeSoftness = 1;       // penumbra rings around the silhouette (0 = hard edge, max 2)
    bool mShadowShowVolume = false;    // debug: draw the translucent shadow volume (black caps, blue walls)
    GfxWindowBackend* mWapi = nullptr;
    GfxRenderingAPI* mRapi = nullptr;
    std::shared_ptr<GfxDebugger> mGfxDebugger;

    uintptr_t mSegmentPointers[MAX_SEGMENT_POINTERS]{};

    bool mFbActive{};
    bool mRendersToFb{}; // game_renders_to_framebuffer;
    std::map<int, FBInfo>::iterator mActiveFrameBuffer;
    std::map<int, FBInfo> mFrameBuffers;

    int mGameFb{};             // game_framebuffer;
    int mGameFbMsaaResolved{}; // game_framebuffer_msaa_resolved;

    std::set<std::pair<float, float>> mGetPixelDepthPending; // get_pixel_depth_pending;
    std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff> mGetPixelDepthCached; // get_pixel_depth_cached;
    std::map<std::string, MaskedTextureEntry, std::less<>> mMaskedTextures;
    std::unordered_map<uintptr_t, int> mFbTextures; // CPU addr -> GPU FB id

    const std::unordered_map<Mtx*, MtxF>* mCurMtxReplacements;
    std::span<const VertexInterpolationRange> mVertexInterpolation;
    bool mMarkerOn; // This was originally a debug feature. Now it seems to control s2dex?
    std::unordered_map<size_t, std::string> mShaders;

    typedef size_t ShaderId;
    std::stack<ShaderId> mShaderStack;
    std::vector<float> mModelOpacity;
    std::vector<RGBA> mModelTint;
    // Native opaque/XLU material pairs. Deferred effect captures cannot
    // cross graphics runs or an unbounded number of models.
    uint16_t mMedallionEyeStream = 0;
    MedallionEyes::Capture mMedallionEyeCapture{};
    std::array<MedallionEyes::Capture, 8> mMedallionEyePending{};
    size_t mMedallionEyeRead = 0, mMedallionEyeWrite = 0;
    // The 0x800 marker arms one draw scope. Never share the actor frame with echoes.
    struct MedallionFrame {
        float x, y, z, rightX, rightZ, inverseHeight;
    };
    MedallionFrame mPendingFormFrame{}, mFormFrame{};
    uint8_t mHydromancerMode = 0;
    bool mSpiritualStoneCaustics = false;
    float mHydromancerView[3][3] = {{1,0,0}, {0,1,0}, {0,0,1}};
    float CurrentModelOpacity() const {
        return mModelOpacity.empty() ? 1.0f : mModelOpacity.back();
    }
    size_t mShadersIndex = 0;
    int mInterpolationIndex;
    int mInterpolationIndexTarget;
    // Interpolation factor for the current rendered frame within a game tick:
    // 0 = previous tick, 1 = current tick. Set by the port before each
    // DrawAndRunGraphicsCommands call, like mInterpolationIndex.
    float mInterpolationT = 1.0f;
    // Port-owned gameplay clock, sampled once before interpolated redraws.
    // Instance-local: OoT and MM must never share a scrolling clock.
    uint32_t mGameTick = 0;
};

void gfx_set_target_ucode(UcodeHandlers ucode);
void gfx_push_current_dir(char* path);
int32_t gfx_check_image_signature(const char* imgData);
const char* gfx_get_shader(int16_t id);
const char* GfxGetOpcodeName(int8_t opcode);

} // namespace Fast

extern "C" void gfx_texture_cache_clear();
extern "C" void gfx_shader_cache_clear();
extern "C" int gfx_create_framebuffer(uint32_t width, uint32_t height, uint32_t native_width, uint32_t native_height,
                                      uint8_t resize, bool forceFixedAspect = false);
