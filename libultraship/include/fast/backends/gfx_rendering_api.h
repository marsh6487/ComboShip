#pragma once

#include <stdint.h>
#include <nlohmann/json.hpp>

#include <unordered_map>
#include <set>
#include <algorithm>
#include <cassert>
#include <vector>
#include "imconfig.h"
#include "fast/toon_shading.h"
#include "fast/FieldWater.h"

namespace Fast {
struct ShaderProgram;

struct GfxClipParameters {
    bool z_is_from_0_to_1;
    bool invertY;
};

enum FilteringMode { FILTER_THREE_POINT, FILTER_LINEAR, FILTER_NONE };

// The interpreter packs this layout independently of a selected Prism shader. In particular,
// legacy custom templates may ignore the normal while still reading the inputs after it.
struct ShaderVertexLayout {
    size_t normalOffset;
    size_t numFloats;
};

// A lit form carries the camera normal followed by its player-relative position.
template <typename Features> constexpr bool UsesMedallionField(const Features& features) {
    return features.opt_toon &&
           (features.opt_hydromancer || features.opt_luminary || features.opt_soulweaver || features.opt_zephyr ||
            features.opt_nightstalker || features.opt_pyreborn);
}

template <typename Features> constexpr ShaderVertexLayout GetShaderVertexLayout(const Features& features) {
    size_t offset = 4; // clip-space position
    for (size_t texture = 0; texture < 2; ++texture) {
        if (features.usedTextures[texture]) {
            offset += 2 + (features.clamp[texture][0] ? 1 : 0) + (features.clamp[texture][1] ? 1 : 0);
        }
    }
    offset += (features.opt_fog ? 4 : 0) + (features.opt_grayscale ? 4 : 0);
    const size_t vectors = (features.opt_toon ? 3 : 0) + (UsesMedallionField(features) ? 3 : 0);
    return { offset, offset + vectors + features.numInputs * (features.opt_alpha ? 4 : 3) };
}

// A legacy Metal template has no normal attribute, so input indices remain unchanged while
// input offsets skip the normal carried by the interpreter's vertex payload.
constexpr size_t GetShaderVertexAttributeOffset(size_t offset, const ShaderVertexLayout& layout,
                                                bool missingNormal) {
    return offset + (missingNormal && offset >= layout.normalOffset ? 3 : 0);
}

// A hash function used to hash a: pair<float, float>
struct hash_pair_ff {
    size_t operator()(const std::pair<float, float>& p) const {
        const auto hash1 = std::hash<float>{}(p.first);
        const auto hash2 = std::hash<float>{}(p.second);

        // If hash1 == hash2, their XOR is zero.
        return (hash1 != hash2) ? hash1 ^ hash2 : hash1;
    }
};

class GfxRenderingAPI {
  public:
    virtual ~GfxRenderingAPI() = default;
    virtual const char* GetName() = 0;
    virtual int GetMaxTextureSize() = 0;
    virtual GfxClipParameters GetClipParameters() = 0;
    virtual void UnloadShader(ShaderProgram* oldPrg) = 0;
    virtual void LoadShader(ShaderProgram* newPrg) = 0;
    virtual void ClearShaderCache() = 0;
    virtual ShaderProgram* CreateAndLoadNewShader(uint64_t shaderId0, uint64_t shaderId1) = 0;
    virtual ShaderProgram* LookupShader(uint64_t shaderId0, uint64_t shaderId1) = 0;
    virtual void ShaderGetInfo(ShaderProgram* prg, uint8_t* numInputs, bool usedTextures[2]) = 0;
    virtual uint32_t NewTexture() = 0;
    virtual void SelectTexture(int tile, uint32_t textureId) = 0;
    virtual void UploadTexture(const uint8_t* rgba32Buf, uint32_t width, uint32_t height) = 0;
    virtual void SetSamplerParameters(int sampler, bool linear_filter, uint32_t cms, uint32_t cmt) = 0;
    virtual void SetDepthTestAndMask(bool depth_test, bool z_upd) = 0;
    virtual void SetZmodeDecal(bool decal) = 0;
    virtual void SetViewport(int x, int y, int width, int height) = 0;
    virtual void SetScissor(int x, int y, int width, int height) = 0;
    virtual void SetUseAlpha(bool useAlpha) = 0;
    virtual void DrawTriangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) = 0;
    // Returning false leaves the original translucent draw intact.
    virtual bool DrawFieldWater(const FieldWater::Batch&) { return false; }
    virtual bool SupportsIndexedTriangles() const { return false; }
    // Full packed vertex records plus ordered uint16 triangle indices. Unsupported
    // backends keep DrawTriangles; expansion is a correctness fallback for callers.
    virtual void DrawIndexedTriangles(float vertices[], size_t floatCount, const uint16_t* indices,
                                      size_t indexCount, size_t stride) {
        if (stride == 0 || floatCount % stride != 0 || indexCount % 3 != 0) {
            assert(false && "Invalid indexed triangle layout");
            return;
        }
        const size_t vertexCount = floatCount / stride;
        std::vector<float> expanded(indexCount * stride);
        for (size_t i = 0; i < indexCount; ++i) {
            if (indices[i] >= vertexCount) {
                assert(false && "Indexed triangle vertex outside submitted buffer");
                return;
            }
            std::copy_n(vertices + size_t(indices[i]) * stride, stride, expanded.data() + i * stride);
        }
        DrawTriangles(expanded.data(), expanded.size(), indexCount / 3);
    }
    // Diagnostic hooks are opt-in and unsupported on backends without GPU queries.
    virtual void BeginGpuTiming(uint64_t, bool) {}
    virtual void EndGpuTiming() {}
    virtual nlohmann::json GetGpuTimingTelemetry() {
        return {{"status", "unsupported"}, {"gpu_ms", nullptr}, {"samples", nlohmann::json::array()}};
    }
    virtual void Init() = 0;
    virtual void OnResize() = 0;
    virtual void StartFrame() = 0;
    virtual void EndFrame() = 0;
    virtual void FinishRender() = 0;
    virtual int CreateFramebuffer() = 0;
    virtual void UpdateFramebufferParameters(int fb_id, uint32_t width, uint32_t height, uint32_t msaa_level,
                                             bool opengl_invertY, bool render_target, bool has_depth_buffer,
                                             bool can_extract_depth) = 0;
    virtual void StartDrawToFramebuffer(int fbId, float noiseScale) = 0;
    virtual void CopyFramebuffer(int fbDstId, int fbSrcId, int srcX0, int srcY0, int srcX1, int srcY1, int dstX0,
                                 int dstY0, int dstX1, int dstY1) = 0;
    virtual void ClearFramebuffer(bool color, bool depth, float clearAlpha = 1.0f) = 0;
    virtual void ClearDepthRegion(int x, int y, int w, int h) {
        // Default: full depth clear. Backends that support scissored depth clears
        // (e.g. OpenGL) should override for a more precise partial clear.
        ClearFramebuffer(false, true);
    }
    virtual void ReadFramebufferToCPU(int fbId, uint32_t width, uint32_t height, uint16_t* rgba16Buf) = 0;
    virtual void ResolveMSAAColorBuffer(int fbIdTarger, int fbIdSrc) = 0;
    virtual std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff>
    GetPixelDepth(int fb_id, const std::set<std::pair<float, float>>& coordinates) = 0;
    virtual void* GetFramebufferTextureId(int fbId) = 0;
    virtual void SelectTextureFb(int fbId) = 0;
    virtual void DeleteTexture(uint32_t texId) = 0;
    virtual void SetTextureFilter(FilteringMode mode) = 0;
    virtual FilteringMode GetTextureFilter() = 0;
    virtual void SetSrgbMode() = 0;
    virtual ImTextureID GetTextureById(int id) = 0;
    virtual void SetCurrentPrimDepth(float depth) = 0;

    void SetCurrentModelOpacity(float opacity) {
        if (mCurrentModelOpacity != opacity) {
            mCurrentModelOpacity = opacity;
            mModelOpacityDirty = true;
        }
    }

    // SOH [Enhancement] Toon lighting: the interpreter pushes the per-object dominant light here
    // before each batch; backends read the mToon* members in their per-draw uniform paths.
    virtual void SetToonLighting(const float dir[3], const float color[3], const float ambient[3]) {
        for (int i = 0; i < 3; i++) {
            mToonLightDir[i] = dir[i];
            mToonLightColor[i] = color[i];
            mToonAmbient[i] = ambient[i];
        }
    }

    // SOH [Enhancement] Toon lighting: the application pushes the frame-global ramp shape here (the
    // values are app-side tuning, so the framework never reaches into the app's config to read them).
    // Backends read the mToonRamp* members in their per-draw uniform paths; they keep their default
    // (a plain two-tone ramp) until the application overrides them.
    // debug != 0 switches the toon variant to a diagnostic view: each relit object is drawn as flat
    // white on the lit side of the ramp and flat black on the shadow side (albedo discarded), so it is
    // obvious at a glance which draws actually receive toon lighting.
    virtual void SetToonRamp(float center, float softness, float highlight, float shadow, float debug) {
        mToonRampCenter = center;
        mToonRampSoftness = softness;
        mToonHighlightIntensity = highlight;
        mToonShadowIntensity = shadow;
        mToonDebug = debug;
    }

    // SOH [Enhancement] World light casting / actor shadows: the interpreter pushes the current stencil
    // mode here when a gSPStencil command is seen, or directly from RenderShadowVolumes; backends read
    // mStencilMode in their per-draw path. Off (0) is normal rendering, so ordinary draws are unaffected.
    virtual void SetStencilMode(int mode) {
        mStencilMode = mode >= (int)StencilMode::Off && mode <= (int)StencilMode::VolumeIncrDecr
                           ? mode : (int)StencilMode::Off;
    }

  protected:
    float mToonLightDir[3] = { 0.0f, 0.0f, 1.0f };
    float mToonLightColor[3] = { 1.0f, 1.0f, 1.0f };
    float mToonAmbient[3] = { 0.0f, 0.0f, 0.0f };
    float mToonRampCenter = TOON_SHADING_DEFAULT_RAMP_CENTER;
    float mToonRampSoftness = TOON_SHADING_DEFAULT_RAMP_SOFTNESS;
    float mToonHighlightIntensity = TOON_SHADING_DEFAULT_HIGHLIGHT;
    float mToonShadowIntensity = TOON_SHADING_DEFAULT_SHADOW;
    float mToonDebug = 0.0f;
    int mStencilMode = 0; // SOH [Enhancement] world light casting / actor shadows (see StencilMode)
    int8_t mCurrentDepthTest = 0;
    int8_t mCurrentDepthMask = 0;
    int8_t mCurrentZmodeDecal = 0;
    int8_t mLastDepthTest = -1;
    int8_t mLastDepthMask = -1;
    int8_t mLastZmodeDecal = -1;
    bool mSrgbMode = false;
    float mCurrentPrimDepth = 0.0f;
    bool mPrimDepthDirty = true;
    float mCurrentModelOpacity = 1.0f;
    bool mModelOpacityDirty = false;
};
} // namespace Fast
