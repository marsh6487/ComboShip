#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "fast/interpreter.h"
#include "fast/FieldCascade.h"
#include "fast/shadow_eye_material.h"
#ifdef GFX_HAS_DYNAMIC_SKY_REPAIR
#include "fast/FieldSky.h"
#endif

// The extracted production field handler reads CVar defaults through this ABI.
extern "C" int32_t CVarGetInteger(const char*, int32_t defaultValue) {
    return defaultValue;
}

namespace Fast {
struct ShaderProgram {
    uint64_t id0, id1;
    CCFeatures features{};
};
class BackendDefaults : public GfxRenderingAPI {
  public:
#include "backend_defaults.inc"
};
class RecordingBackend : public BackendDefaults {
  public:
    std::map<std::pair<uint64_t, uint64_t>, ShaderProgram> programs;
    std::vector<uint32_t> output;
    std::vector<uint64_t> events;
    GfxClipParameters clip{true, false};
    size_t queries = 0, triangles = 0;
    size_t indexedDraws = 0, indexedFloats = 0;
    std::vector<uint16_t> submittedIndices;
    size_t lastIndexedStride = 0;
    bool supportsIndexed = true;
    bool recording = true;
    std::array<int, 4> scissorState{}, lastNativeScissor{}, wetReplayScissor{}, iceReplayScissor{};
    std::vector<FieldWater::ReceiverRange> receiverRanges;
    std::vector<FieldWater::Vertex> replayVertices;
#ifdef GFX_HAS_FIELD_WATER
    bool acceptWater = true;
    size_t waterVertices = 0, materialDraws = 0, nativeBeforeMaterial = 0;
    float lastMaterial = 0.f;
    bool lakeTile = false;
#ifdef GFX_HAS_FIELD_WETNESS
    size_t wetVertices = 0, wetDraws = 0, opaqueBeforeWet = 0;
    FieldWater::Uniforms wetParams{};
    float wetMaterial = 0;
#endif
#ifdef GFX_HAS_FIELD_FOG
    size_t fogDraws = 0, fogVertices = 0, opaqueBeforeFog = 0;
    FieldWater::Uniforms fogParams{}, waterParams{};
    std::vector<std::array<float,4>> fogMap;
#endif
#ifdef GFX_HAS_DYNAMIC_SKY_REPAIR
    size_t skyDraws = 0;
    FieldWater::Uniforms skyParams{};
#endif
    bool DrawFieldWater(const FieldWater::Batch& batch) override {
#ifdef GFX_HAS_DYNAMIC_SKY_REPAIR
        if (!batch.vertices.empty() && batch.vertices.front().material == FieldSky::Material) {
            ++skyDraws;
            skyParams = batch.params;
            assert(batch.vertices.size() == 6 && batch.rainOverlay && batch.lightMode);
            return acceptWater;
        }
#endif
        if (batch.OverlayMode()) {
            ++materialDraws;
            lakeTile = batch.shelter.origin[2] < 0.f && batch.iceLayers == FieldWater::CascadeTile();
            iceReplayScissor = scissorState;
            replayVertices = batch.vertices;
            nativeBeforeMaterial=triangles;
            lastMaterial=batch.vertices.front().material;
            assert(!batch.lightMode && "ice/fall always read native snapshot");
        }
#ifdef GFX_HAS_FIELD_FOG
        if (batch.FogMode()) {
            ++fogDraws;
            fogVertices=batch.vertices.size();
            opaqueBeforeFog=triangles;
            fogParams=batch.params;
            fogMap=batch.fogGrid;
            return acceptWater;
        }
        if (batch.params.fog[3]<1.5f) waterParams=batch.params;
#endif
#ifdef GFX_HAS_FIELD_WETNESS
        if (batch.params.fog[3] > 1.5f) {
            wetReplayScissor = scissorState;
            receiverRanges = batch.receiverRanges;
            replayVertices = batch.vertices;
            wetVertices += batch.vertices.size();
            ++wetDraws;
            opaqueBeforeWet = triangles;
            wetParams = batch.params;
            wetMaterial = batch.vertices.empty() ? 0 : batch.vertices[0].material;
            return acceptWater;
        }
#endif
        waterVertices += batch.vertices.size();
        return acceptWater;
    }
#endif
#ifdef GFX_HAS_MODEL_OPACITY
    struct OpacityDraw {
        float opacity;
        bool shaderOpacity;
        bool shaderAlpha;
        unsigned depthFlags;
        bool blend;
    };
    std::vector<OpacityDraw> opacityDraws;
    ShaderProgram* active = nullptr;
    unsigned depthFlags = 0;
    bool blend = false;
    bool recordOpacity = false;
#endif
    GfxClipParameters GetClipParameters() override { return clip; }
    ShaderProgram* LookupShader(uint64_t a, uint64_t b) override {
        auto i = programs.find({a, b});
        return i == programs.end() ? nullptr : &i->second;
    }
    ShaderProgram* CreateAndLoadNewShader(uint64_t a, uint64_t b) override {
        auto& p = programs[{a, b}];
        p.id0 = a; p.id1 = b;
        gfx_cc_get_features(a, b, &p.features);
        LoadShader(&p);
        return &p;
    }
    void LoadShader(ShaderProgram* p) override {
        event(1, p->id0); event(2, p->id1);
#ifdef GFX_HAS_MODEL_OPACITY
        active = p;
#endif
    }
    void UnloadShader(ShaderProgram*) override { event(3, 0); }
    void ShaderGetInfo(ShaderProgram* p, uint8_t* count, bool textures[2]) override {
        ++queries;
        *count = p->features.numInputs;
        textures[0] = p->features.usedTextures[0];
        textures[1] = p->features.usedTextures[1];
    }
    void SetSamplerParameters(int s, bool linear, uint32_t cms, uint32_t cmt) override {
        event(4, s | (linear << 8) | (cms << 16) | (cmt << 24));
    }
    void SetDepthTestAndMask(bool a, bool b) override {
        event(5, a | (b << 1));
#ifdef GFX_HAS_MODEL_OPACITY
        depthFlags = a | (b << 1);
#endif
    }
    void SetZmodeDecal(bool a) override { event(6, a); }
    void SetViewport(int x, int y, int w, int h) override { event(7, x); event(7, y); event(7, w); event(7, h); }
    void SetScissor(int x, int y, int w, int h) override {
        scissorState = { x, y, w, h };
        event(8, x);
        event(8, y);
        event(8, w);
        event(8, h);
    }
    void SetUseAlpha(bool a) override {
        event(9, a);
#ifdef GFX_HAS_MODEL_OPACITY
        blend = a;
#endif
    }
    void SetCurrentPrimDepth(float z) override { uint32_t bits; memcpy(&bits, &z, 4); event(10, bits); }
    void DrawTriangles(float* data, size_t length, size_t count) override {
        lastNativeScissor = scissorState;
        triangles += count;
        event(11, count); event(12, length);
#ifdef GFX_HAS_MODEL_OPACITY
        if (recordOpacity) {
            opacityDraws.push_back(
                { mCurrentModelOpacity, active->features.opt_model_opacity, active->features.opt_alpha, depthFlags, blend });
        }
#endif
        if (recording) {
            size_t at = output.size();
            output.resize(at + length);
            memcpy(output.data() + at, data, length * sizeof(float));
        }
    }
#ifdef GFX_HAS_INDEXED_TRIANGLES
    bool SupportsIndexedTriangles() const override { return supportsIndexed; }
    void DrawIndexedTriangles(float* data, size_t length, const uint16_t* indices,
                              size_t count, size_t stride) override {
        assert(stride != 0 && length % stride == 0 && count % 3 == 0);
        for (size_t i = 0; i < count; ++i) assert(indices[i] < length / stride);
        ++indexedDraws;
        indexedFloats += length;
        lastIndexedStride = stride;
        if (recording) {
            submittedIndices.insert(submittedIndices.end(), indices, indices + count);
            GfxRenderingAPI::DrawIndexedTriangles(data, length, indices, count, stride);
        } else {
            triangles += count / 3;
        }
    }
#endif
    void event(uint64_t kind, uint64_t value) { if (recording) { events.push_back(kind); events.push_back(value); } }
};

// Texture pixels/archives are outside this fixture; preserve observable imports
// and sampler-node updates used by triangle submission.
void Interpreter::ImportTexture(int i, int tile, bool replacement) {
    static_cast<RecordingBackend*>(mRapi)->event(13, i | (tile << 8) | (replacement << 16));
}
void Interpreter::ImportTextureMask(int i, int tile) {
    static_cast<RecordingBackend*>(mRapi)->event(14, i | (tile << 8));
}
} // namespace Fast

struct ForestDrawLog {
    std::string layer, path, archive, backend;
    int format, width, height, tile, tmem;
    bool rdpGray, vertexGray, shaderGray;
    uint32_t rgba;
    uint64_t shader0, shader1;
    unsigned sample;
};
namespace Fast {
struct ForestArchiveFixture {
    std::map<std::string, std::shared_ptr<Ship::Archive>> files;
    auto GetArchiveFromFile(const std::string& path) {
        return files[path];
    }
};
struct ForestManagerFixture {
    ForestArchiveFixture archives;
    auto GetArchiveManager() {
        return &archives;
    }
};
static ForestManagerFixture* ActiveResMgr() {
    static ForestManagerFixture manager;
    return &manager;
}
// The recording backend runs without archives. Test actual channel decoding
// and geometry eligibility separately below.
static std::shared_ptr<const FieldWater::IceLayers> CavernIceLayers() {
    return {};
}
// Archive traversal and read-only Zora logging are outside the triangle/vertex
// fixtures. Production submission, sampler state and metadata classification run.
static void TraceZoraCosmeticDraw(const RawTexMetadata&, const RDP&, bool, uint64_t, uint64_t, uint32_t) {
}
} // namespace Fast
static std::vector<ForestDrawLog> forestDrawLogs;
static void recordForestDraw(const char*, const char* layer, const std::string& path, const std::string& archive,
                             int format, int width, int height, unsigned tile, unsigned tmem, bool rdpGray,
                             bool vertexGray, uint32_t rgba, bool shaderGray, uint64_t shader0, uint64_t shader1,
                             const char* backend, unsigned sample) {
    forestDrawLogs.push_back({ layer, path, archive, backend ? backend : "<none>", format, width, height, int(tile),
                               int(tmem), rdpGray, vertexGray, shaderGray, rgba, shader0, shader1, sample });
}
#define SPDLOG_INFO(...) recordForestDraw(__VA_ARGS__)
#include "triangle_production.inc"

using namespace Fast;

// Compile unchanged against the parent commit to demonstrate the missing reuse.
template<class T> void beginRun(T& gfx, bool enabled) {
    if constexpr (requires { gfx.mTriangleState; gfx.mTriangleStateReuseAllowed; }) {
        gfx.mTriangleState.valid = false;
        gfx.mTriangleStateReuseAllowed = enabled;
    }
    if constexpr (requires { gfx.mIndexedVertexMask; }) gfx.mIndexedVertexMask = 0;
}

struct Fixture {
    RecordingBackend backend;
    Interpreter gfx;
    TextureCacheNode textures[2]{};
    Fixture() {
        gfx.mRapi = &backend;
        *gfx.mRsp = {};
        *gfx.mRdp = {};
        gfx.mRdp->other_mode_l = Z_CMP | Z_UPD;
        gfx.mRsp->geometry_mode = G_ZBUFFER;
        gfx.mRdp->combine_mode = uint64_t(G_CCMUX_SHADE) << 13;
        gfx.mRdp->prim_color = {51, 102, 153, 204};
        gfx.mRdp->env_color = {200, 150, 100, 50};
        gfx.mRdp->fog_color = {10, 20, 30, 40};
        gfx.mRdp->blend_color = {40, 30, 20, 10};
        gfx.mRdp->grayscale_color = {100, 120, 130, 140};
        for (unsigned i = 0; i < MAX_VERTICES; ++i) {
            auto& v = gfx.mRsp->loaded_vertices[i];
            v = {float(i % 8) * .125f, float(i / 8) * .125f, .25f, 1.f + float(i % 3),
                 float(i * 17), float(i * 31), {uint8_t(i * 3), uint8_t(i * 5), uint8_t(i * 7), 255}, 0};
        }
        for (int i = 0; i < 2; ++i) {
            gfx.mRenderingState.mTextures[i] = &textures[i];
            gfx.mRdp->texture_tile[i].siz = G_IM_SIZ_16b;
            gfx.mRdp->texture_tile[i].line_size_bytes = 64;
            gfx.mRdp->texture_tile[i].tmem_index = i;
            gfx.mRdp->texture_tile[i].lrs = gfx.mRdp->texture_tile[i].lrt = 124;
            gfx.mRdp->loaded_texture[i].size_bytes = gfx.mRdp->loaded_texture[i].orig_size_bytes = 2048;
            gfx.mRdp->loaded_texture[i].line_size_bytes = 64;
            gfx.mRdp->loaded_texture[i].full_image_line_size_bytes = 64;
        }
    }
    void triangles(unsigned n) {
        for (unsigned t = 0; t < n; ++t) {
            unsigned i = t % 30;
            gfx.GfxSpTri1(i, i + 1, i + 2, false);
        }
    }
};

static void require(bool value, const char* message) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}

static void reuseTest() {
    Fixture f;
    beginRun(f.gfx, true);
    f.triangles(32);
    f.gfx.Flush();
    require(f.backend.triangles == 32, "reuse must preserve all 32 submitted triangles");
    require(f.backend.queries == 1, "unchanged 32-triangle run must query shader layout once");
    std::cout << "PASS unchanged triangle run prepares shader layout once\n";
}

static void configure(Fixture& f, unsigned variant);

static void indexedSubmissionTest() {
#ifdef GFX_HAS_INDEXED_TRIANGLES
    for (bool preparationReuse : {false, true}) {
        for (unsigned material : {0u, 3u}) {
            Fixture legacy, indexed;
            configure(legacy, material); configure(indexed, material);
            beginRun(legacy.gfx, preparationReuse); beginRun(indexed.gfx, preparationReuse);
            indexed.gfx.SetIndexedTrianglesEnabled(true);
            for (auto* f : {&legacy, &indexed}) {
                f->gfx.GfxSpTri1(0, 1, 2, false);
                if (f == &indexed) require(!f->gfx.mBufUsesIndices,
                                           "first triangle must stay direct until sharing is observed");
                f->gfx.GfxSpTri1(2, 1, 3, false);
                f->gfx.Flush();
            }
            require(legacy.backend.output == indexed.backend.output && legacy.backend.events == indexed.backend.events,
                    "indexed shared-edge triangles must preserve full ordered attributes and state events");
            require(indexed.backend.indexedDraws == 1 && indexed.backend.triangles == 2,
                    "eligible batch must use one indexed draw and preserve both triangles");
            require(indexed.backend.indexedFloats / indexed.backend.lastIndexedStride == 4,
                    "two shared-edge triangles must pack four unique complete vertex records");
            require(indexed.backend.submittedIndices == std::vector<uint16_t>({0,1,2,2,1,3}),
                    "indexed submission must preserve the original triangle order");
        }
    }
    Fixture unsupported;
    unsupported.backend.supportsIndexed = false;
    unsupported.gfx.SetIndexedTrianglesEnabled(true);
    beginRun(unsupported.gfx, false);
    unsupported.triangles(2); unsupported.gfx.Flush();
    require(unsupported.backend.indexedDraws == 0 && unsupported.backend.triangles == 2,
            "unsupported backend must retain ordinary triangle submission");
    std::cout << "PASS indexed shared-edge geometry, exact attributes/order and unsupported-backend fallback\n";
#else
    require(false, "indexed triangle submission is not implemented");
#endif
}

#ifdef GFX_HAS_INDEXED_TRIANGLES
static bool changeIndexedVertex(Interpreter* gfx, F3DGfx**) {
    gfx->mRsp->loaded_vertices[1].u += 93;
    return false;
}
static void indexedBoundariesTest() {
    Fixture legacy, indexed;
    UcodeHandler barrier{{1, {"change vertex", changeIndexedVertex}}};
    for (auto* f : {&legacy, &indexed}) {
        configure(*f, 3);
        f->gfx.SetIndexedTrianglesEnabled(f == &indexed);
        beginRun(f->gfx, true);
        f->gfx.GfxSpTri1(63, 1, 2, false);
        F3DGfx command{}; auto cursor = &command;
        barrier.invoke(1, &cursor, &f->gfx);
        f->gfx.GfxSpTri1(63, 1, 2, false);
        f->gfx.Flush();
        // Explicit flush and rollover must retire offsets/indices.
        f->triangles(600); f->gfx.Flush();
        // Toggle with data still pending; the old representation must be drawn first.
        f->gfx.GfxSpTri1(0,1,2,false);
        if (f == &legacy) f->gfx.Flush(); // Match the indexed toggle's required representation boundary.
        f->gfx.SetIndexedTrianglesEnabled(false);
        f->gfx.GfxSpTri1(0,1,2,false);
        f->gfx.Flush();
    }
    require(legacy.backend.output == indexed.backend.output && legacy.backend.events == indexed.backend.events,
            "indexed barriers/slot63/flush/rollover/toggle must preserve the expanded stream and draw boundaries");
    for (bool rectangle : {false, true}) {
        Fixture fallback;
        configure(fallback, 3); beginRun(fallback.gfx, true);
        fallback.gfx.SetIndexedTrianglesEnabled(true);
        if (!rectangle) fallback.gfx.mRdp->other_mode_l |= G_TL_LOD;
        fallback.gfx.GfxSpTri1(0,1,2,rectangle); fallback.gfx.Flush();
        require(fallback.backend.indexedDraws == 0 && fallback.backend.triangles == 1,
                "rectangle and triangle-dependent LOD retain direct emission");
    }
    Fixture generated;
    configure(generated, 3); beginRun(generated.gfx, true);
    generated.gfx.SetIndexedTrianglesEnabled(true);
    for (unsigned i = 0; i < 3; ++i)
        generated.gfx.mRsp->loaded_vertices[MAX_VERTICES + i] = generated.gfx.mRsp->loaded_vertices[i];
    generated.gfx.GfxSpTri1(MAX_VERTICES, MAX_VERTICES + 1, MAX_VERTICES + 2, false);
    generated.gfx.mRsp->loaded_vertices[MAX_VERTICES].x += 0.1f;
    generated.gfx.GfxSpTri1(MAX_VERTICES, MAX_VERTICES + 1, MAX_VERTICES + 2, false);
    generated.gfx.Flush();
    require(generated.backend.indexedDraws == 0 && generated.backend.triangles == 2,
            "generated shadow/temp vertex slots retain the direct path");

    Fixture shadowLegacy, shadowIndexed;
    for (auto* f : {&shadowLegacy, &shadowIndexed}) {
        configure(*f, 3); beginRun(f->gfx, true);
        f->gfx.SetIndexedTrianglesEnabled(f == &shadowIndexed);
        f->gfx.mRdp->toon_shadow = true;
        f->gfx.mRsp->geometry_mode |= G_LIGHTING;
        for (unsigned i = 0; i < 4; ++i) {
            auto& v = f->gfx.mRsp->loaded_vertices[i];
            v.wx = float(i); v.wy = float(i + 1); v.wz = float(i + 2);
        }
        f->gfx.GfxSpTri1(0,1,2,false); f->gfx.GfxSpTri1(2,1,3,false); f->gfx.Flush();
    }
    require(shadowLegacy.gfx.mShadowVerts == shadowIndexed.gfx.mShadowVerts &&
            shadowIndexed.gfx.mShadowVerts.size() == 18,
            "vertex sharing must retain the full ordered shadow geometry capture");
    std::cout << "PASS indexed invalidation, slot63, flush, rollover, toggle and dependent-output fallback\n";
}

static void indexedEquivalenceTest() {
    for (bool preparationReuse : {false, true}) {
        Fixture legacy, indexed;
        indexed.gfx.SetIndexedTrianglesEnabled(true);
        for (unsigned variant = 0; variant < 16384; ++variant) {
            configure(legacy, variant); configure(indexed, variant);
            beginRun(legacy.gfx, preparationReuse); beginRun(indexed.gfx, preparationReuse);
            const unsigned count = variant % 127 == 0 ? 600 : 17;
            legacy.triangles(count); indexed.triangles(count);
            legacy.gfx.Flush(); indexed.gfx.Flush();
            require(legacy.backend.output == indexed.backend.output && legacy.backend.events == indexed.backend.events,
                    "indexed variants must retain every float bit, triangle and state event");
            legacy.backend.output.clear(); indexed.backend.output.clear();
            legacy.backend.events.clear(); indexed.backend.events.clear();
        }
    }
    std::cout << "PASS indexed output: 16384 material/clip/cull variants in both preparation modes\n";
}

static void indexedSpecialCasesTest() {
    for (unsigned special = 0; special < 4; ++special) {
        Fixture legacy, indexed;
        UcodeHandler barrier{{1, {"vertex barrier", changeIndexedVertex}}};
        for (auto* f : {&legacy, &indexed}) {
            configure(*f, 3); beginRun(f->gfx, true);
            f->gfx.SetIndexedTrianglesEnabled(f == &indexed);
            if (special == 0) f->gfx.mRenderingState.mTextures[1] = f->gfx.mRenderingState.mTextures[0];
            if (special == 1) {
                f->gfx.mRdp->toon = true;
                f->gfx.mRsp->geometry_mode |= G_LIGHTING;
                for (unsigned i = 0; i < MAX_VERTICES; ++i) {
                    auto& v = f->gfx.mRsp->loaded_vertices[i];
                    v.nx = float(i)/64; v.ny = -.25f; v.nz = .75f;
                }
            }
            if (special == 2) {
                // Force all768 records to be unique within one maximum-sized GPU batch.
                for (unsigned tri = 0; tri < 256; ++tri) {
                    F3DGfx command{}; auto cursor = &command;
                    barrier.invoke(1, &cursor, &f->gfx);
                    f->gfx.GfxSpTri1(0,1,2,false);
                }
            } else if (special == 3) {
                f->gfx.GfxSpTri1(0,1,2,false);
                f->gfx.GfxSpTri1(2,1,3,false);
                if (f == &legacy) f->gfx.Flush();
                f->gfx.GfxSpTri1(0,1,2,true);
                if (f == &legacy) f->gfx.Flush();
                f->gfx.GfxSpTri1(2,1,3,false);
                f->gfx.GfxSpTri1(0,1,2,false);
            } else {
                f->triangles(32);
            }
            f->gfx.Flush();
        }
        require(legacy.backend.output == indexed.backend.output && legacy.backend.events == indexed.backend.events,
                "shared samplers/toon/full unique batch/index-direct transitions must preserve exact output");
        if (special == 0) require(indexed.backend.indexedDraws == 0, "shared samplers use direct fallback");
        if (special == 1) {
            const auto& state = indexed.gfx.mTriangleState;
            require(state.use_toon && indexed.backend.indexedDraws > 0,
                    "toon equivalence must exercise indexed normal attributes");
            const size_t inputFloats = state.numInputs * (3 + size_t(state.use_alpha));
            const size_t stride = indexed.backend.lastIndexedStride;
            require(stride >= inputFloats + 3, "toon layout must include three normal attributes");
            const float normal[] = {1.f / 64, -.25f, .75f};
            require(memcmp(indexed.backend.output.data() + 2 * stride - inputFloats - 3,
                           normal, sizeof(normal)) == 0,
                    "the second expanded vertex must retain its exact toon normal");
        }
        if (special == 2) require(indexed.backend.triangles == 256 && indexed.backend.indexedDraws == 0,
                                  "full unique batch preserves all768 records without unnecessary indexed upload");
        if (special == 3) require(indexed.backend.indexedDraws == 2, "populated rectangle transition returns to indexed mode");
    }
    std::cout << "PASS indexed shared samplers, toon normals, 768 unique records and representation transitions\n";
}
#endif

template<class T> uint64_t packedMask(const T& gfx) {
    if constexpr (requires { gfx.mTriangleState.packedVertexMask; }) return gfx.mTriangleState.packedVertexMask;
    return 0;
}

static void packedVertexReuseTest() {
    Fixture f;
    configure(f, 3);
    beginRun(f.gfx, true);
    f.gfx.GfxSpTri1(0, 1, 2, false);
    require(packedMask(f.gfx) == 7, "an unchanged triangle run must retain packed attributes for its three indices");
    f.gfx.GfxSpTri1(1, 2, 0, false);
    f.gfx.Flush();
    const auto& output = f.backend.output;
    const size_t stride = output.size() / 6;
    require(memcmp(output.data() + stride, output.data() + stride * 3, stride * sizeof(uint32_t)) == 0,
            "shared vertex must emit the same attributes when it changes position in a triangle");
    // New vertex/material commands reset prepared state. Reusing a stale packed
    // vertex here would corrupt animation or scrolling even when the index matches.
    beginRun(f.gfx, true);
    f.gfx.mRsp->loaded_vertices[0].u += 64;
    f.gfx.mRsp->loaded_vertices[0].color.r = 255;
    f.gfx.GfxSpTri1(0, 1, 2, false);
    f.gfx.Flush();
    Fixture expected;
    configure(expected, 3);
    *expected.gfx.mRsp = *f.gfx.mRsp;
    beginRun(expected.gfx, false);
    expected.gfx.GfxSpTri1(0, 1, 2, false);
    expected.gfx.Flush();
    require(memcmp(f.backend.output.data() + 6 * stride, expected.backend.output.data(),
                   expected.backend.output.size() * sizeof(uint32_t)) == 0,
            "new triangle run must repack a changed vertex");
    std::cout << "PASS shared packed vertices preserve output and reset between runs\n";
}

static void packedFlushAndBoundaryTest() {
    Fixture baseline, optimized;
    for (auto* f : {&baseline, &optimized}) {
        configure(*f, 3);
        beginRun(f->gfx, f == &optimized);
        f->gfx.GfxSpTri1(63, 0, 63, false);
        if (f == &optimized) require(packedMask(f->gfx) == ((uint64_t{1} << 63) | 1),
                                     "index 63 and repeated indices must fit the validity mask");
        f->gfx.Flush();
        require(packedMask(f->gfx) == 0, "explicit flush must invalidate submission-buffer offsets");
        // Preserve prepared material state across this flush, then overwrite the
        // buffer in a new index order. Stale offsets would alias the new output.
        f->gfx.GfxSpTri1(0, 1, 63, false);
        f->gfx.GfxSpTri1(1, 63, 0, false);
        f->gfx.Flush();
        for (unsigned i = 64; i < 68; ++i) f->gfx.mRsp->loaded_vertices[i] = f->gfx.mRsp->loaded_vertices[i-64];
        f->gfx.GfxSpTri1(64, 65, 67, true);
        f->gfx.GfxSpTri1(65, 66, 67, true);
        require(packedMask(f->gfx) == 0, "temporary rectangle vertices must bypass packed reuse");
        f->gfx.Flush();
    }
    require(baseline.backend.output == optimized.backend.output && baseline.backend.events == optimized.backend.events,
            "flush, index-63 repeats and rectangle vertices must preserve exact output");
    std::cout << "PASS packed offsets reset on flush and preserve index/rectangle boundaries\n";
}


static uint64_t combine(unsigned a, unsigned b, unsigned c, unsigned d, unsigned aa, unsigned ab, unsigned ac, unsigned ad) {
    return (a & 15) | ((b & 15) << 4) | ((c & 31) << 8) | ((d & 7) << 13) |
           (uint64_t((aa & 7) | ((ab & 7) << 3) | ((ac & 7) << 6) | ((ad & 7) << 9)) << 16);
}

static void configure(Fixture& f, unsigned variant) {
    auto& r = *f.gfx.mRdp;
    const unsigned material = variant % 5;
    uint64_t shade = combine(15, 15, 31, G_CCMUX_SHADE, 7, 7, 7, G_ACMUX_SHADE);
    uint64_t texture = combine(G_CCMUX_TEXEL0, 15, G_CCMUX_SHADE, 7, G_ACMUX_TEXEL0, 7, G_ACMUX_SHADE, 7);
    uint64_t dual = combine(G_CCMUX_TEXEL0, G_CCMUX_TEXEL1, G_CCMUX_ENVIRONMENT, G_CCMUX_PRIMITIVE,
                            G_ACMUX_TEXEL0, G_ACMUX_TEXEL1, G_ACMUX_PRIMITIVE, G_ACMUX_ENVIRONMENT);
    r.combine_mode = material == 0 ? shade : (material == 1 ? texture : dual);
    r.other_mode_h = (variant & 1 ? G_TF_BILERP : G_TF_POINT);
    if (material >= 3) {
        r.other_mode_h |= G_CYC_2CYCLE;
        r.combine_mode |= combine(G_CCMUX_COMBINED, 15, G_CCMUX_SHADE, 7, G_ACMUX_COMBINED, 7, G_ACMUX_SHADE, 7) << 28;
    }
    r.other_mode_l = Z_CMP | Z_UPD;
    if (variant & 2) r.other_mode_l |= (G_BL_CLR_MEM << 20) | (G_BL_1MA << 16);
    if (variant & 4) r.other_mode_l |= uint32_t(G_BL_CLR_FOG) << 30;
    if (variant & 8) r.other_mode_l = (r.other_mode_l & ~(3u << 30)) | (uint32_t(G_BL_CLR_BL) << 30);
    if (variant & 16) r.other_mode_l |= G_ZS_PRIM | ZMODE_DEC;
    if (variant & 32) r.other_mode_l |= CVG_X_ALPHA;
    r.grayscale = variant & 64;
    r.prim_depth = (variant * 71) % 32768;
    r.prim_lod_fraction = variant % 256;
    r.viewport = {int16_t(variant % 7), int16_t(variant % 11), 640, 480};
    r.scissor = {0, 0, 640, 480};
    r.viewport_or_scissor_changed = true;
    f.gfx.mRsp->geometry_mode = G_ZBUFFER;
    switch ((variant / 128) % 4) {
        case 1: f.gfx.mRsp->geometry_mode |= F3DEX2_G_CULL_FRONT; break;
        case 2: f.gfx.mRsp->geometry_mode |= F3DEX2_G_CULL_BACK; break;
        case 3: f.gfx.mRsp->geometry_mode |= F3DEX2_G_CULL_BOTH; break;
    }
    f.gfx.mRsp->extra_geometry_mode = variant & 512 ? G_EX_INVERT_CULLING : 0;
    f.backend.clip = {bool(variant & 1024), bool(variant & 2048)};
    for (unsigned i = 0; i < MAX_VERTICES; ++i) {
        auto& v = f.gfx.mRsp->loaded_vertices[i];
        v.w = (variant & 4096) && i % 3 == 0 ? -1.f : 1.f + float(i % 3);
        v.clip_rej = (variant & 8192) && i < 10 ? 1 : 0;
    }
    for (unsigned i = 0; i < 2; ++i) {
        auto& tile = r.texture_tile[i];
        tile.uls = float(variant % 16) * 1.25f;
        tile.ult = float(variant % 32) * 1.5f;
        tile.lrs = tile.uls + (variant & 64 ? 60 : 124);
        tile.lrt = tile.ult + 124;
        tile.cms = (variant / 4) % 4;
        tile.cmt = (variant / 16) % 4;
        tile.masks = variant & 8 ? 4 : 0;
        tile.maskt = variant & 16 ? 5 : 0;
        tile.shifts = (variant + i) % 16;
        tile.shiftt = (variant / 16 + i) % 16;
        r.textures_changed[i] = true;
        r.loaded_texture[i].masked = variant & 32;
        r.loaded_texture[i].blended = variant & 64;
        r.loaded_texture[i].raw_tex_metadata.h_byte_scale = variant & 128 ? 2.f : 1.f;
    }
}

static void equalOutput(const Fixture& a, const Fixture& b) {
    require(a.backend.output == b.backend.output, "reuse must preserve bitwise vertex output");
    require(a.backend.events == b.backend.events, "reuse must preserve backend draw/state event order");
    require(a.backend.triangles == b.backend.triangles, "reuse must preserve submitted triangle count");
}

static uint64_t digest(const std::vector<uint32_t>& data) {
    uint64_t result = 1469598103934665603ull;
    for (auto bits : data) { result ^= bits; result *= 1099511628211ull; }
    return result;
}

static void equivalenceTest() {
    Fixture baseline, optimized;
    for (unsigned variant = 0; variant < 16384; ++variant) {
        configure(baseline, variant);
        configure(optimized, variant);
        beginRun(baseline.gfx, false);
        beginRun(optimized.gfx, true);
        unsigned count = variant % 127 == 0 ? 600 : 17;
        baseline.triangles(count);
        optimized.triangles(count);
        baseline.gfx.Flush(); optimized.gfx.Flush();
        equalOutput(baseline, optimized);
        // Comparison above is exact; retain a compact reproducible parent-build digest below.
        if (variant % 1024 == 1023) {
            std::cout << "output " << variant << " " << std::hex << digest(optimized.backend.output) << std::dec << '\n';
            baseline.backend.output.clear(); optimized.backend.output.clear();
            baseline.backend.events.clear(); optimized.backend.events.clear();
        }
    }
    std::cout << "PASS 16384 state/clip/cull/texture variants; bitwise vertices and backend events identical\n";
}

template<class Table> bool dispatch(const Table& table, int8_t opcode, F3DGfx** cmd, Interpreter* gfx) {
    if constexpr (requires { table.invoke(opcode, cmd, gfx); }) return table.invoke(opcode, cmd, gfx);
    else return table.at(opcode).second(cmd);
}
template<class T> void enable(T& gfx, bool enabled) {
    if constexpr (requires { gfx.mTriangleStateReuseEnabled; }) gfx.mTriangleStateReuseEnabled = enabled;
}
#ifdef GFX_EXPLICIT_DISPATCH
#define HANDLER_CONTEXT Interpreter* gfx,
#define HANDLER_INSTANCE
#else
#define HANDLER_CONTEXT
#define HANDLER_INSTANCE auto gfx = mInstance.lock();
#endif
static bool changeColor(HANDLER_CONTEXT F3DGfx**) {
    HANDLER_INSTANCE
    gfx->mRdp->prim_color.r += 21;
    return false;
}
static bool temporaryDraw(HANDLER_CONTEXT F3DGfx**) {
    HANDLER_INSTANCE
    auto saved = gfx->mRdp->other_mode_l;
    gfx->mRdp->other_mode_l ^= G_ZS_PRIM | ZMODE_DEC;
    gfx->GfxSpTri1(1, 3, 2, true);
    gfx->mRdp->other_mode_l = saved;
    return false;
}

// Commands must operate on the interpreter executing this stream, even if the
// externally selected interpreter changes. Reacquiring the global weak pointer
// both violates that contract and adds atomic ownership work to every command.
static void dispatchContextTest() {
    constexpr UcodeHandler table = {{1, {"tri", gfx_tri2_handler_f3dex}},
                                   {2, {"depth", gfx_set_prim_depth_handler_rdp}}};
    Fixture selected, executing;
    auto selectedOwner = std::shared_ptr<Interpreter>(&selected.gfx, [](Interpreter*) {});
    mInstance = selectedOwner;
    F3DGfx cmd{};
    auto ptr = &cmd;
    cmd.words.w1 = 0x12340000;
    dispatch(table, 2, &ptr, &executing.gfx);
    require(executing.gfx.mRdp->prim_depth == 0x1234,
            "command must update the executing interpreter, not the selected global interpreter");
    require(selected.gfx.mRdp->prim_depth == 0, "dispatch must leave the other interpreter untouched");
    cmd.words.w0 = (1 << 9) | (2 << 1);
    cmd.words.w1 = (1 << 17) | (3 << 9) | (2 << 1);
    dispatch(table, 1, &ptr, &executing.gfx);
    executing.gfx.Flush();
    require(executing.backend.triangles == 2 && selected.backend.triangles == 0,
            "triangle dispatch must use the executing backend");
    std::cout << "PASS command dispatch stays with its executing interpreter\n";
}
static void dispatchTest() {
    const UcodeHandler table = {{1, {"tri", gfx_tri2_handler_f3dex}},
                               {2, {"change", changeColor}}, {3, {"temporary", temporaryDraw}}};
    Fixture baseline, optimized;
    for (auto* f : {&baseline, &optimized}) {
        auto owner = std::shared_ptr<Interpreter>(&f->gfx, [](Interpreter*) {});
        mInstance = owner;
        configure(*f, 2);
        enable(f->gfx, f == &optimized);
        F3DGfx cmd{};
        cmd.words.w0 = (0 << 17) | (1 << 9) | (2 << 1);
        cmd.words.w1 = (1 << 17) | (3 << 9) | (2 << 1);
        auto ptr = &cmd;
        for (int i : {1, 1, 2, 1, 1, 3, 1, 1}) dispatch(table, i, &ptr, &f->gfx);
        f->gfx.Flush();
    }
    equalOutput(baseline, optimized);
    require(optimized.backend.queries == 4, "two state barriers must split triangle preparation into three runs plus temporary draw");
    std::cout << "PASS production dispatcher invalidates before/after state and temporary rectangle draws\n";
}

static void sharedSamplerTest() {
    Fixture baseline, optimized;
    for (auto* f : {&baseline, &optimized}) {
        configure(*f, 3);
        f->gfx.mRenderingState.mTextures[1] = f->gfx.mRenderingState.mTextures[0];
        f->gfx.mRdp->texture_tile[0].cms = G_TX_WRAP;
        f->gfx.mRdp->texture_tile[1].cms = G_TX_MIRROR;
        beginRun(f->gfx, f == &optimized);
        f->triangles(32);
        f->gfx.Flush();
    }
    equalOutput(baseline, optimized);
    std::cout << "PASS shared texture nodes preserve sampler transitions and flushes\n";
}

#ifdef HAS_PRELUDE_MATERIAL_BINDING_REUSE
static void materialBindingReuseTest() {
    Fixture f;
    configure(f, 1);
    auto& loaded = f.gfx.mRdp->loaded_texture[0];
    std::vector<uint8_t> pixels(2048);
    auto resource = std::make_shared<Texture>();
    resource->ImageData = pixels.data();
    resource->ImageDataSize = pixels.size();
    resource->init->Path = "alt/arbitrary-scene/water";
    loaded.addr = pixels.data();
    loaded.raw_tex_metadata.resource = resource;
    loaded.raw_tex_metadata.type = TextureType::RGBA32bpp;
    const TextureCacheKey key = {loaded.addr, {}, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, loaded.orig_size_bytes};
    auto entry = f.gfx.mTextureCache.map.emplace(key, TextureCacheValue()).first;
    entry->second.lru_location = f.gfx.mTextureCache.lru.insert(f.gfx.mTextureCache.lru.end(), {entry});
    f.gfx.mRenderingState.mTextures[0] = &*entry;
    f.gfx.mPreludeMaterialBoundResources[0] = resource.get();
    const bool used[2] = {true, false};
    require(!f.gfx.TryReusePreludeMaterialBinding(0, 0, used), "material reuse stays opt-in");
    f.gfx.mPreludeMaterialBindingReuseEnabled = true;
    require(f.gfx.TryReusePreludeMaterialBinding(0, 0, used), "actual helper reuses a compatible live binding");
    f.gfx.mRdp->textures_changed[0] = true;
    beginRun(f.gfx, false);
    f.triangles(1);
    for (size_t i = 0; i < f.backend.events.size(); i += 2)
        require(f.backend.events[i] != 13, "triangle submission must avoid import for the compatible unchanged binding");
    loaded.masked = true;
    require(!f.gfx.TryReusePreludeMaterialBinding(0, 0, used), "masked materials retain the import path");
    loaded.masked = false;
    f.gfx.mRenderingState.mTextures[0] = nullptr;
    require(!f.gfx.TryReusePreludeMaterialBinding(0, 0, used), "retired bindings must not reuse a live cache key");
    std::cout << "PASS actual material binding helper: opt-in, live cache, triangle reuse and fallback guards\n";
}
#endif

static void frameResetTest() {
    constexpr UcodeHandler table = {{1, {"tri", gfx_tri2_handler_f3dex}}};
    Fixture baseline, optimized;
    for (auto* f : {&baseline, &optimized}) {
        auto owner = std::shared_ptr<Interpreter>(&f->gfx, [](Interpreter*) {});
        mInstance = owner;
        enable(f->gfx, f == &optimized);
        F3DGfx cmd{};
        cmd.words.w0 = (0 << 17) | (1 << 9) | (2 << 1);
        cmd.words.w1 = (1 << 17) | (3 << 9) | (2 << 1);
        auto ptr = &cmd;
        for (unsigned frame = 0; frame < 3; ++frame) {
            configure(*f, 3 + 1024 * frame);
            f->gfx.mRsp->modelview_matrix_stack[0][0][0] = 1;
            f->gfx.mRsp->modelview_matrix_stack[0][1][1] = 1;
            f->gfx.mRsp->modelview_matrix_stack[0][2][2] = 1;
            f->gfx.SpReset();
            dispatch(table, 1, &ptr, &f->gfx);
            dispatch(table, 1, &ptr, &f->gfx);
            f->gfx.Flush();
        }
    }
    equalOutput(baseline, optimized);
    require(optimized.backend.queries == 3, "each frame must prepare fresh state after SpReset");
    std::cout << "PASS frame reset invalidates prepared state across clip/material changes\n";
}

static void literalVertexTest() {
    Fixture f;
    beginRun(f.gfx, true);
    f.gfx.GfxSpTri1(0, 1, 2, false);
    f.gfx.Flush();
    const float expected[] = {0, 0, .625f, 1, 0, 0, 0,
                              .125f, 0, 1.125f, 2, 3/255.f, 5/255.f, 7/255.f,
                              .25f, 0, 1.625f, 3, 6/255.f, 10/255.f, 14/255.f};
    require(f.backend.output.size() == std::size(expected), "shade-only triangle must have seven floats per vertex");
    require(memcmp(f.backend.output.data(), expected, sizeof(expected)) == 0,
            "triangle must match hand-derived position/depth/color fixture");
    std::cout << "PASS hand-derived vertex positions, D3D depth conversion and colors\n";
}

static void lodInputTest() {
    Fixture baseline, optimized;
    for (auto* f : {&baseline, &optimized}) {
        auto& r = *f->gfx.mRdp;
        r.combine_mode = combine(G_CCMUX_PRIMITIVE, 15, G_CCMUX_LOD_FRACTION, 7,
                                  G_ACMUX_PRIMITIVE, 7, G_ACMUX_LOD_FRACTION, 7);
        r.other_mode_l = G_TL_LOD | (G_BL_CLR_MEM << 20) | (G_BL_1MA << 16);
        r.prim_color = {255, 255, 255, 255};
        r.prim_lod_fraction = 91;
        f->gfx.mRsp->loaded_vertices[0].w = 1500;
        f->gfx.mRsp->loaded_vertices[1].w = 4500;
        f->gfx.mRsp->loaded_vertices[2].w = 7500;
        beginRun(f->gfx, f == &optimized);
        f->gfx.GfxSpTri1(0, 1, 2, false);
        f->gfx.GfxSpTri1(1, 2, 0, false);
        f->gfx.GfxSpTri1(2, 0, 1, false);
        f->gfx.Flush();
    }
    equalOutput(baseline, optimized);
    const auto& data = optimized.backend.output;
    const size_t stride = data.size() / 9;
    // LOD is the second shader input: the first vertex's W determines it
    // for all three vertices of that triangle, even when indices are shared.
    const float want[] = {0.f, 127.f / 255.f, 1.f};
    for (size_t tri = 0; tri < 3; ++tri) {
        for (size_t v = 0; v < 3; ++v) {
            float got;
            memcpy(&got, &data[(tri * 3 + v) * stride + 8], sizeof(got));
            require(got == want[tri], "LOD input must follow first-vertex depth on each triangle");
        }
    }
    require(optimized.backend.queries == 1, "varying per-triangle LOD must not require shader preparation");
    std::cout << "PASS triangle-dependent LOD with shared/reordered vertex indices\n";
}

static void benchmark() {
    constexpr unsigned batches = 7680, perBatch = 16;
    for (unsigned material : {0u, 1u, 3u, 15u, 127u}) {
        std::vector<double> times[2];
        for (int repeat = 0; repeat < 11; ++repeat) {
            for (int pass = 0; pass < 2; ++pass) {
                const int mode = (pass + repeat) % 2;
                Fixture f;
                configure(f, material);
                f.backend.recording = false;
                auto start = std::chrono::steady_clock::now();
                for (unsigned batch = 0; batch < batches; ++batch) {
                    beginRun(f.gfx, mode);
                    f.triangles(perBatch);
                }
                f.gfx.Flush();
                auto end = std::chrono::steady_clock::now();
                require(f.backend.triangles == batches * perBatch, "benchmark must submit every triangle");
                if (repeat) times[mode].push_back(std::chrono::duration<double, std::milli>(end-start).count());
            }
        }
        std::sort(times[0].begin(), times[0].end()); std::sort(times[1].begin(), times[1].end());
        auto off = times[0][times[0].size()/2], on = times[1][times[1].size()/2];
        std::cout << "BENCH " << material << " triangles=" << batches * perBatch << " off_ms=" << off
                  << " on_ms=" << on << " saved_pct=" << 100*(off-on)/off << '\n';
    }
}

template<class T> static void indexBenchmarkMode(T& gfx, bool enabled) {
    if constexpr (requires { gfx.SetIndexedTrianglesEnabled(enabled); }) gfx.SetIndexedTrianglesEnabled(enabled);
}
static bool indexBenchmarkBarrier(Interpreter* gfx, F3DGfx**) {
    gfx->mRsp->loaded_vertices[1].u += 1;
    return false;
}
static void indexedBenchmark() {
    constexpr unsigned batches = 2048, perBatch = 16;
    UcodeHandler barrier{{1, {"vertex mutation", indexBenchmarkBarrier}}};
    for (unsigned material : {0u, 1u, 3u, 15u, 127u}) {
        for (bool disjoint : {false, true}) {
            std::vector<double> times[2];
            for (unsigned repeat = 0; repeat < 11; ++repeat) {
                for (unsigned pass = 0; pass < 2; ++pass) {
                    const unsigned mode = (pass + repeat) % 2;
                    Fixture f; configure(f, material); f.backend.recording = false;
                    indexBenchmarkMode(f.gfx, mode != 0);
                    F3DGfx command{}; auto cursor = &command;
                    const auto start = std::chrono::steady_clock::now();
                    for (unsigned batch = 0; batch < batches; ++batch) {
                        beginRun(f.gfx, true);
                        for (unsigned tri = 0; tri < perBatch; ++tri) {
                            if (disjoint) barrier.invoke(1, &cursor, &f.gfx);
                            f.gfx.GfxSpTri1(tri, tri + 1, tri + 2, false);
                        }
                    }
                    f.gfx.Flush();
                    const auto end = std::chrono::steady_clock::now();
                    require(f.backend.triangles == batches * perBatch, "index benchmark must retain all triangles");
                    if (repeat) times[mode].push_back(std::chrono::duration<double, std::milli>(end - start).count());
                }
            }
            for (auto& t : times) std::sort(t.begin(), t.end());
            std::cout << "INDEX_BENCH material=" << material << " disjoint=" << disjoint
                      << " triangles=" << batches * perBatch << " legacy_ms=" << times[0][5]
                      << " indexed_ms=" << times[1][5] << '\n';
        }
    }
}

static void commandBenchmark() {
    const UcodeHandler table = {{1, {"tri", gfx_tri2_handler_f3dex}},
                               {2, {"depth", gfx_set_prim_depth_handler_rdp}},
                               {3, {"key-r", gfx_set_key_r_handler_rdp}},
                               {4, {"key-gb", gfx_set_key_gb_handler_rdp}}};
    // Synthetic mixes approximate command/triangle counts, not scene replays.
    for (auto shape : {std::array<unsigned, 3>{7680, 8, 10}, {6250, 6, 25}}) {
      for (bool shared : {false, true}) {
        std::vector<double> times;
        for (unsigned repeat = 0; repeat < 16; ++repeat) {
            Fixture f;
            configure(f, 3);
            enable(f.gfx, true);
            f.backend.recording = false;
            auto owner = std::shared_ptr<Interpreter>(&f.gfx, [](Interpreter*) {});
            mInstance = owner;
            F3DGfx triangle{}, state{};
            triangle.words.w0 = (1 << 9) | (2 << 1);
            triangle.words.w1 = (1 << 17) | (3 << 9) | (2 << 1);
            state.words.w1 = 0x12345678;
            auto start = std::chrono::steady_clock::now();
            for (unsigned batch = 0; batch < shape[0]; ++batch) {
                for (unsigned s = 0; s < shape[2]; ++s) {
                    auto ptr = &state;
                    dispatch(table, 2 + s % 3, &ptr, &f.gfx);
                }
                for (unsigned t = 0; t < shape[1]; ++t) {
                    const unsigned first = shared ? 0 : t * 6;
                    triangle.words.w0 = (first << 17) | ((first + 1) << 9) | ((first + 2) << 1);
                    triangle.words.w1 = ((first + 1) << 17) | ((first + 3) << 9) | ((first + 2) << 1);
                    if (!shared) triangle.words.w1 = ((first + 3) << 17) | ((first + 4) << 9) | ((first + 5) << 1);
                    auto ptr = &triangle;
                    dispatch(table, 1, &ptr, &f.gfx);
                }
            }
            f.gfx.Flush();
            auto end = std::chrono::steady_clock::now();
            require(f.backend.triangles == shape[0] * shape[1] * 2, "command workload must draw every triangle");
            if (repeat) times.push_back(std::chrono::duration<double, std::milli>(end - start).count());
        }
        std::sort(times.begin(), times.end());
        std::cout << "COMMAND_BENCH commands=" << shape[0] * (shape[1] + shape[2])
                  << " triangles=" << shape[0] * shape[1] * 2 << " shared=" << shared
                  << " median_ms=" << times[times.size()/2] << '\n';
      }
    }
}

static void grayscaleBrightnessTest() {
    constexpr UcodeHandler table = { { 1, { "gray", gfx_set_grayscale_handler_custom } } };
    for (const RGBA color : { RGBA{ 185, 104, 72, 140 }, RGBA{ 255, 159, 145, 255 }, RGBA{ 185, 205, 217, 176 },
                              RGBA{ 196, 210, 201, 176 }, RGBA{ 190, 210, 194, 176 }, RGBA{ 0, 0, 0, 255 } }) {
        Fixture f;
        configure(f, 1);
        enable(f.gfx, true);
        f.gfx.mRdp->grayscale_color = color;
        F3DGfx cmd{};
        auto ptr = &cmd;
        // Switching mode with the same vertices must invalidate packed reuse,
        // even when the shader and its attribute layout stay the same.
        constexpr unsigned modes[] = { 3u, 2u, 1u, 3u, 1u, 2u };
        for (unsigned mode : modes) {
            cmd.words.w1 = mode;
            dispatch(table, 1, &ptr, &f.gfx);
            f.gfx.mTriangleStateReuseAllowed = true;
            f.gfx.GfxSpTri1(0, 1, 2, false);
        }
        f.gfx.Flush();
        const auto stride = f.backend.output.size() / 18;
        const unsigned sum = unsigned(color.r) + color.g + color.b;
        for (unsigned draw = 0; draw < 6; ++draw) {
            float packed[4];
            std::memcpy(packed, f.backend.output.data() + draw * 3 * stride + 6, sizeof(packed));
            require(std::isfinite(packed[0]) && std::isfinite(packed[1]) && std::isfinite(packed[2]),
                    "black normalized tint must produce finite attributes");
            require(packed[3] == color.a / 255.f, "brightness normalization must preserve the interpolation factor");
            if (modes[draw] == 1) {
                require(packed[0] == color.r / 255.f && packed[1] == color.g / 255.f && packed[2] == color.b / 255.f,
                        "legacy grayscale mode must retain its exact vertex attributes after normalized tint");
            } else if (sum) {
                const float mean = (packed[0] + packed[1] + packed[2]) / 3.f;
                const float expectedMean = modes[draw] == 3 ? 1.8f : 1.f;
                require(std::abs(mean - expectedMean) < 0.000001f,
                        "winter frost must brighten dark texels; returning to autumn must preserve mean intensity");
                require(std::abs(packed[0] / packed[1] - float(color.r) / color.g) < 0.000001f,
                        "brightness normalization must preserve the chosen warm hue");
            } else {
                require(packed[0] == 0 && packed[1] == 0 && packed[2] == 0,
                        "black tint must remain black in normalized mode");
            }
        }
        cmd.words.w1 = 0;
        dispatch(table, 1, &ptr, &f.gfx);
        require(!f.gfx.mRdp->grayscale, "the scoped Off command must disable normalized tint");
    }
    std::cout << "PASS winter frost lift/autumn intensity: actual vertex submission, legacy mode, black guard and mode "
                 "barriers\n";
}

static void forestTintTraceTest() {
    Fixture f;
    configure(f, 1);
    auto& r = *f.gfx.mRdp;
    f.gfx.GfxDpSetTextureImage(G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, reinterpret_cast<const char*>(uintptr_t{ 1 }), 0, {},
                               nullptr);
    require(!r.texture_to_load.raw_tex_metadata.resource,
            "forest diagnostics must not inspect raw N64 pixel pointers as resource names");
    r.first_tile_index = 2;
    r.texture_tile[2] = r.texture_tile[0];
    r.texture_tile[2].tmem_index = 1;
    const std::string root = "scenes/nonmq/Z2_00KEIKOKU/";
    auto texture = std::make_shared<Texture>();
    texture->init->Path = root + "Z2_00KEIKOKUTex_034098";
    texture->init->Parent = std::make_shared<Ship::Archive>();
    texture->init->Parent->path = "./mm.o2r";
    r.loaded_texture[1].raw_tex_metadata.resource = texture;
    r.grayscale = true;
    r.grayscale_color = { 185, 104, 72, 255 };
    f.gfx.GfxSpTri1(0, 1, 2, false);
    f.gfx.Flush();
    require(forestDrawLogs.size() == 1, "forest triangle submission must report the actual prepared shader state");
    const auto first = forestDrawLogs.back();
    require(first.layer == "wallpaper" && first.path == texture->init->Path && first.archive == "./mm.o2r",
            "forest trace must identify the selected wallpaper resource and its actual archive");
    require(first.tile == 2 && first.tmem == 1 && first.format == 4 && first.width == 64 && first.height == 32,
            "forest trace must follow the render tile into the correct TMEM slot");
    require(first.rdpGray && first.vertexGray && first.shaderGray && first.rgba == 0xB96848FF,
            "forest trace must report the copper palette and both vertex/shader tint flags");
    bool selectedShader = false;
    for (const auto& [key, program] : f.backend.programs)
        selectedShader |=
            program.id0 == first.shader0 && program.id1 == first.shader1 && program.features.opt_grayscale;
    require(selectedShader, "forest trace shader IDs must identify the prepared backend shader");
    float packedRed;
    std::memcpy(&packedRed, &f.backend.output[6], sizeof(packedRed));
    require(packedRed == 185.f / 255.f, "reported copper red must reach submitted vertex attributes");
    for (unsigned i = 0; i < 100; ++i)
        f.gfx.GfxSpTri1(0, 1, 2, false);
    require(forestDrawLogs.size() == 1, "unchanged forest draws must not spam the log");
    r.grayscale = false;
    f.gfx.GfxSpTri1(0, 1, 2, false);
    require(forestDrawLogs.size() == 2 && !forestDrawLogs.back().vertexGray && !forestDrawLogs.back().shaderGray,
            "forest trace must expose a draw that reaches the backend without tint");
    texture->init->Path = "alt/scenes/nonmq/Z2_00KEIKOKU_scene/Z2_00KEIKOKUTex_037098";
    texture->init->Parent->path = "mods/2ship/Termina-POC4.o2r";
    texture->Type = TextureType::RGBA32bpp;
    texture->Width = 1024;
    texture->Height = 512;
    f.gfx.GfxSpTri1(0, 1, 2, false);
    require(forestDrawLogs.size() == 3 && forestDrawLogs.back().layer == "canopy" &&
                forestDrawLogs.back().archive == texture->init->Parent->path && forestDrawLogs.back().format == 1 &&
                forestDrawLogs.back().width == 1024 && forestDrawLogs.back().height == 512,
            "forest trace must also identify Alt canopy resources in the generated scene namespace");
    texture->init->Path = "objects/unrelated/Z2_00KEIKOKUTex_034098";
    f.gfx.GfxSpTri1(0, 1, 2, false);
    require(forestDrawLogs.size() == 3, "matching filenames outside Termina Field must remain quiet");
    // A real .meta alias records the payload path, not the requested native name,
    // and ResourceLoader does not populate ResourceInitData::Parent.
    texture->init->Path = "foliage/private_forest_wall.png";
    texture->init->Parent.reset();
    auto owner = std::make_shared<Ship::Archive>();
    owner->path = "mods/2ship/Termina-POC4.o2r";
    ActiveResMgr()->archives.files[texture->init->Path] = owner;
    const auto requested = root + "Z2_00KEIKOKUTex_034098";
    f.gfx.GfxDpSetTextureImage(G_IM_FMT_RGBA, G_IM_SIZ_32b, 1024, requested.c_str(), 0,
                               r.loaded_texture[1].raw_tex_metadata, nullptr);
    r.loaded_texture[1].raw_tex_metadata = r.texture_to_load.raw_tex_metadata;
    f.gfx.GfxSpTri1(0, 1, 2, false);
    require(forestDrawLogs.size() == 4 && forestDrawLogs.back().layer == "wallpaper" &&
                forestDrawLogs.back().path == texture->init->Path && forestDrawLogs.back().archive == owner->path,
            "forest trace must follow requested texture identity through a private .meta payload and missing Parent");
    f.gfx.GfxDpSetTextureImage(G_IM_FMT_RGBA, G_IM_SIZ_32b, 1024, nullptr, 0, r.loaded_texture[1].raw_tex_metadata,
                               nullptr);
    r.loaded_texture[1].raw_tex_metadata = r.texture_to_load.raw_tex_metadata;
    r.grayscale = true;
    for (const auto* suffix : { "034098", "037098" }) {
        texture->init->Path = root + "Z2_00KEIKOKUTex_" + suffix;
        for (unsigned i = 0; i < 64; ++i) {
            r.grayscale_color.r = uint8_t(i);
            f.gfx.GfxSpTri1(0, 1, 2, false);
        }
    }
    const auto wallpaper = std::count_if(forestDrawLogs.begin(), forestDrawLogs.end(),
                                         [](const auto& x) { return x.layer == "wallpaper"; });
    const auto canopy = forestDrawLogs.size() - wallpaper;
    require(wallpaper == 16 && canopy == 16, "forest logging must stop independently at 16 samples per layer");
    std::cout << "PASS actual forest triangle/shader trace: selected TMEM resource, archive, palette, shader flags, "
                 "Alt and bounded output\n";
}

#ifdef GFX_HAS_MODEL_OPACITY
static void modelOpacityTest() {
    // Modes used by the native GI and Kin's cutout core, translucent shell,
    // and textured shine decal. Keep source alpha math in all four variants.
    constexpr uint32_t modes[] = {
        Z_CMP | Z_UPD,
        G_RM_PASS | G_RM_AA_ZB_OPA_SURF2,
        G_RM_PASS | G_RM_AA_ZB_TEX_EDGE2,
        G_RM_PASS | G_RM_AA_ZB_XLU_SURF2,
        G_RM_FOG_SHADE_A | G_RM_AA_ZB_XLU_DECAL2,
    };
    for (const bool indexed : { false, true }) {
        for (const auto mode : modes) {
            Fixture f;
            f.backend.recordOpacity = true;
            f.gfx.SetIndexedTrianglesEnabled(indexed);
            f.gfx.mRdp->other_mode_l = mode;
            f.gfx.mRdp->other_mode_h = G_CYC_2CYCLE;
            const auto drawTwice = [&] {
                f.gfx.GfxSpTri1(0, 1, 2, false);
                f.gfx.GfxSpTri1(2, 1, 3, false);
            };
            const auto push = [&](uint8_t opacity) {
                F3DGfx cmd{};
                cmd.words.w1 = opacity;
                F3DGfx* cursor = &cmd;
                gfx_model_opacity_push_handler_custom(&f.gfx, &cursor);
            };
            const auto pop = [&] {
                gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
            };

            beginRun(f.gfx, true);
            drawTwice();
            const bool indexedBaseline = f.gfx.mBufUsesIndices;
            push(128);
            drawTwice();
            push(64);
            drawTwice();
            pop();
            drawTwice();
            pop();
            drawTwice();
            f.gfx.Flush();

            const auto& draws = f.backend.opacityDraws;
            require(draws.size() == 5 && f.backend.triangles == 10, "opacity scopes must preserve each triangle run");
            constexpr float half = 128 / 255.0f;
            require(draws[0].opacity == 1 && draws[1].opacity == half && draws[2].opacity == half * (64 / 255.0f) &&
                        draws[3].opacity == half && draws[4].opacity == 1,
                    "nested opacity must compose and restore at the batch boundary");
            for (size_t i = 0; i < draws.size(); ++i) {
                const bool scoped = i > 0 && i < 4;
                require(draws[i].shaderAlpha == draws[0].shaderAlpha && draws[i].shaderOpacity == scoped,
                        "scoped opacity must preserve the original combiner alpha option");
                require(draws[i].blend == (scoped || draws[0].blend),
                        "active opacity must blend even when the original material is opaque");
                require(draws[i].depthFlags == (scoped ? draws[0].depthFlags & 1 : draws[0].depthFlags),
                        "opacity must preserve depth test and suppress depth writes only during fade");
            }
            const auto& output = f.backend.output;
            const auto stride = output.size() / draws.size();
            for (size_t i = 1; i < draws.size(); ++i) {
                require(std::equal(output.begin(), output.begin() + stride, output.begin() + i * stride),
                        "opacity must leave the model's original packed vertex inputs byte-identical");
            }
            require(f.backend.indexedDraws == (indexedBaseline ? draws.size() : 0),
                    "opacity must preserve the original indexed submission eligibility");

            push(32);
            f.gfx.mShaderStack.push(3);
            drawTwice();
            f.gfx.Flush();
            require(!draws.back().shaderOpacity && draws.back().depthFlags == draws[0].depthFlags,
                    "custom shaders must keep their original contracts inside opacity scopes");
            f.gfx.SpReset();
            require(f.gfx.CurrentModelOpacity() == 1, "frame reset must discard a leaked opacity scope");
            pop();
            require(f.gfx.CurrentModelOpacity() == 1, "unpaired opacity pop must be harmless");
        }
    }
    std::cout << "PASS nested model opacity, Kin material blend/depth, unchanged layout, custom shader and indexed runs\n";
}
#endif

#ifdef GFX_HAS_SHADOW_EYE
static void shadowEyeTest() {
    std::vector<uint8_t> face(256 * 4, 0);
    require(HasSparseIrisAlpha(face), "a closed HD atlas must keep the empty iris mask");
    face[3] = 244;
    require(HasSparseIrisAlpha(face), "a covered iris on an opaque RGB face chart must use alpha");
    std::fill(face.begin(), face.begin() + 32 * 4, 255);
    require(!HasSparseIrisAlpha(face), "sparse opaque UV islands are cutouts rather than iris masks");
    std::fill(face.begin(), face.end(), 255);
    require(!HasSparseIrisAlpha(face), "an ordinary opaque eye texture must keep the RGB highlight");
    require(IsPlayerEyeTexture("objects/gameplay_keep/gDekuMaskEyeTex"),
            "a stock texture with a singular eye name must use the eye shader");
    Fixture f;
    configure(f, 1);
    F3DGfx cmd{};
    cmd.words.w0 = 1;
    cmd.words.w1 = 0x584479A6;
    F3DGfx* cursor = &cmd;
    auto& eyeTexture = f.gfx.mRdp->loaded_texture[0].raw_tex_metadata;
    auto draw = [&] {
        f.gfx.GfxSpTri1(0, 1, 2, false);
        return f.backend.active->features.opt_shadow_eye;
    };
    eyeTexture.playerEyeSegment = true;
    beginRun(f.gfx, true);
    require(!draw(), "native eye material must use stock coloring outside the shadow scope");
    gfx_model_opacity_push_handler_custom(&f.gfx, &cursor);
    require(draw() && draw(), "native eye material must retain the highlight throughout a triangle run");
    require(f.backend.depthFlags == 3 && f.backend.active->features.opt_model_opacity,
            "Shadow Player must keep depth writes while blending translucent surfaces");
    f.gfx.mRdp->other_mode_l &= ~Z_UPD;
    beginRun(f.gfx, true);
    require(draw() && f.backend.depthFlags == 1, "shadow tint must respect materials that never write depth");
    f.gfx.mRdp->other_mode_l |= Z_UPD;

    eyeTexture.playerEyeSegment = false;
    eyeTexture.resource = std::make_shared<Texture>();
    eyeTexture.resource->GetInitData()->Path = "alt/objects/object_link_boy/gLinkAdultEyesOpenTex";
    beginRun(f.gfx, true);
    require(draw(), "a named eye atlas without a segment source must receive per-texel highlights");
#ifdef GFX_HAS_SHADOW_IRIS_ALPHA
    require(!f.backend.active->features.opt_shadow_iris_alpha, "an ordinary eye must still use the RGB highlight");

    eyeTexture.resource->HasShadowIrisAlpha = true;
    beginRun(f.gfx, true);
    require(draw() && f.backend.active->features.opt_shadow_iris_alpha,
            "a replacement atlas must use its authored iris coverage");
#endif

#ifdef GFX_HAS_SHADOW_EYE_APERTURE
    std::array<uint8_t, 4> original{}, marked{ 0, 255, 255, 255 };
    auto nativeEyes = eyeTexture.resource;
    nativeEyes->ImageData = original.data();
    auto replacement = std::make_shared<Texture>();
    replacement->GetInitData()->Path = nativeEyes->GetInitData()->Path;
    replacement->ImageData = marked.data();
    nativeEyes->shadowVariant = replacement;

    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, eyeTexture, original.data());
    auto& textureLoad = f.gfx.mRdp->texture_to_load;
    require(textureLoad.addr == marked.data(),
            "shadow eye atlas must replace the texture image alongside its metadata");
    eyeTexture = textureLoad.raw_tex_metadata;
    beginRun(f.gfx, true);
    require(draw() && f.backend.active->features.opt_shadow_eye_aperture &&
                !f.backend.active->features.opt_shadow_iris_alpha,
            "authored aperture must select the eye-opening shader");

    auto& loaded = f.gfx.mRdp->loaded_texture[0];
    loaded.addr = marked.data() + 1;
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    require(loaded.addr == original.data() + 1 && eyeTexture.resource == nativeEyes &&
                f.gfx.mRdp->textures_changed[0] && textureLoad.addr == original.data(),
            "popping shadow must restore pending and loaded textures with their original tile offset");
    gfx_model_opacity_push_handler_custom(&f.gfx, &cursor);
    nativeEyes->shadowVariant.reset();
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, eyeTexture, original.data());
    require(textureLoad.addr == original.data(), "an unknown chart must retain the original eye atlas");
    nativeEyes->shadowVariant = replacement;
#ifdef GFX_HAS_SHADOW_HAIR
    replacement->HasShadowIrisAlpha = true;
#ifdef GFX_HAS_SHADOW_EYE_CUTOUT
    replacement->HasShadowEyeCutout = true;
#endif
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, eyeTexture, original.data());
    eyeTexture = textureLoad.raw_tex_metadata;
    beginRun(f.gfx, true);
    require(draw() && f.backend.active->features.opt_shadow_iris_alpha &&
                !f.backend.active->features.opt_shadow_eye_aperture,
            "a corrected baseline cutout must retain its alpha-mask shader");
#ifdef GFX_HAS_SHADOW_EYE_CUTOUT
    require(f.backend.active->features.opt_shadow_eye_cutout,
            "a separate baseline eye sprite must not cover the surrounding face");
    replacement->HasShadowIrisAlpha = false;
    const auto previousMode = f.gfx.mRdp->other_mode_l;
    f.gfx.mRdp->other_mode_l = 0xc8112078;
    beginRun(f.gfx, true);
    require(draw() && f.backend.active->features.opt_shadow_eye_aperture &&
                !f.backend.active->features.opt_shadow_eye_cutout && f.backend.depthFlags == 3,
            "Adult Din's opaque eye-atlas pass must retain the face and its depth");
    f.gfx.mRdp->other_mode_l = 0xc8104dd8;
    beginRun(f.gfx, true);
    require(draw() && f.backend.active->features.opt_shadow_eye_cutout,
            "Adult Din's blended eye-atlas pass must clip outside the new aperture");
    f.gfx.mRdp->other_mode_l = previousMode;
    replacement->HasShadowEyeCutout = false;
#endif
    loaded.addr = marked.data();
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    gfx_model_opacity_push_handler_custom(&f.gfx, &cursor);
    replacement->HasShadowIrisAlpha = false;
#endif
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, eyeTexture, original.data());
    require(textureLoad.addr == original.data(), "normal player draw must retain the original eye atlas");
    gfx_model_opacity_push_handler_custom(&f.gfx, &cursor);
#ifdef GFX_HAS_SHADOW_HAIR
    nativeEyes->GetInitData()->Path =
        "objects/seasonal_outfits/din/child/summer/SeasonalHead/Textures/Hair";
    beginRun(f.gfx, true);
    require(!draw() && f.backend.active->features.opt_shadow_hair &&
                !f.backend.active->features.opt_shadow_hair_mask,
            "dedicated seasonal hair must use the ash palette without a mask lookup");
#ifdef GFX_HAS_SHADOW_EYE_CUTOUT
    nativeEyes->GetInitData()->Path = "objects/object_link_boy/AdultDinV6/Cosmetics/Textures/hair";
    beginRun(f.gfx, true);
    require(!draw() && f.backend.active->features.opt_shadow_hair &&
                !f.backend.active->features.opt_shadow_hair_mask,
            "Adult Din v6 has a dedicated hair material and must use the same ash shader");
#endif
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    F3DGfx fade{};
    fade.words.w1 = 128;
    F3DGfx* fadeCursor = &fade;
    gfx_model_opacity_push_handler_custom(&f.gfx, &fadeCursor);
    gfx_model_opacity_push_handler_custom(&f.gfx, &cursor);
    nativeEyes->GetInitData()->Path =
        "objects/object_link_child/YoungDinV4SoftEyesPOC1_OOT/Cosmetics/Textures/Hair";
    replacement->GetInitData()->Path = nativeEyes->GetInitData()->Path;
    replacement->HasBaselineShadowHair = true;
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, eyeTexture, original.data());
    eyeTexture = textureLoad.raw_tex_metadata;
    beginRun(f.gfx, true);
    require(!draw() && f.backend.active->features.opt_shadow_hair &&
                f.backend.active->features.opt_shadow_hair_mask,
            "baseline hair must use the corrected coverage instead of whitening the face atlas");
    loaded.addr = marked.data();
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    require(loaded.addr == original.data() && eyeTexture.resource == nativeEyes &&
                f.gfx.CurrentModelOpacity() == 128 / 255.0f,
            "popping shadow inside an ordinary fade must restore the hair atlas and keep the fade");
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    gfx_model_opacity_push_handler_custom(&f.gfx, &cursor);
#endif
#endif
    eyeTexture.resource->GetInitData()->Path = "alt/objects/object_link_boy/gLinkAdultTunicTex";
    beginRun(f.gfx, true);
    require(!draw() && f.backend.active->features.opt_grayscale,
            "other shadow materials must keep the body palette");
#ifdef GFX_HAS_SHADOW_IRIS_ALPHA
    require(!f.backend.active->features.opt_shadow_iris_alpha, "the eye mask must stay scoped to the eye texture");
#endif
    eyeTexture.playerEyeSegment = true;
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    require(!draw() && !f.backend.active->features.opt_grayscale, "popping shadow tint must restore stock coloring");
#ifdef GFX_HAS_SHADOW_SURFACE
    require(!f.backend.active->features.opt_shadow_surface, "shadow surface shading must end with the scope");
    cmd.words.w1 = (cmd.words.w1 & ~0xff) | 0xff;
    gfx_model_opacity_push_handler_custom(&f.gfx, &cursor);
    require(draw() && f.backend.active->features.opt_shadow_surface && !f.backend.active->features.opt_model_opacity &&
                f.backend.depthFlags == 3,
            "opaque shadow must keep its eye shading and depth without the model fade");
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
#endif
    std::cout << "PASS scoped shadow eye shader selection for native materials and replacement atlases\n";
}
#endif

#ifdef GFX_HAS_HYDROMANCER
static void medallionFrameTest() {
    Fixture f;
    configure(f, 1);
    auto& rsp = *f.gfx.mRsp;
    rsp.geometry_mode |= G_LIGHTING;
    rsp.modelview_matrix_stack_size = 1;
    auto& mat = rsp.modelview_matrix_stack[0];
    mat[0][2] = -64;
    mat[1][1] = 64;
    mat[3][0] = 10;
    mat[3][1] = 12;
    mat[3][2] = 14;
    rsp.P_matrix[0][0] = rsp.P_matrix[1][1] = 1;
    rsp.P_matrix[2][3] = -1;
    auto& v = rsp.loaded_vertices[0];
    v.wx = 2;
    v.wy = 44;
    v.wz = -2;
    v.nx = .25f;
    v.ny = .5f;
    v.nz = .75f;
    F3DGfx cmd{};
    F3DGfx* cursor = &cmd;
    auto mode = [&](unsigned value) {
        cmd.words.w1 = value;
        gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    };
    auto draw = [&] {
        beginRun(f.gfx, true);
        f.gfx.GfxSpTri1(0, 1, 2, false);
        const auto layout = GetShaderVertexLayout(f.backend.active->features);
        require(f.gfx.mBufVboLen == 3 * layout.numFloats, "medallion stream stride matches the backend");
        return f.gfx.mBufVbo + layout.normalOffset;
    };
    mode(0x800);
    mode(1);
    const auto* data = draw();
    require(data[0] == .25f && data[1] == .5f && data[2] == .75f, "R3 normal faces the camera");
    require(data[3] == .25f && data[4] == .125f && data[5] == .5f, "actor yaw, height and origin define R3 position");
    f.gfx.Flush();
    mode(0);
    mode(2);
    require(draw()[5] == -5000.f, "a following echo cannot inherit the player frame");
    std::cout << "PASS medallion body frame, view normal, vertex stride and echo isolation\n";
}

static void hydromancerTest() {
    Fixture f;
    configure(f, 1);
    F3DGfx cmd{};
    F3DGfx* cursor = &cmd;
    auto draw = [&] {
        beginRun(f.gfx, true);
        f.gfx.GfxSpTri1(0, 1, 2, false);
        return f.backend.active->features;
    };
    require(!draw().opt_hydromancer, "water material must default off");
    cmd.words.w1 = 1;
    gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    auto features = draw();
    require(features.opt_hydromancer && features.opt_toon && !features.opt_hydromancer_eye,
            "lit water draws reuse the normal lane");
    cmd.words.w1 = 0x401;
    gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    features=draw();
    require(features.opt_spiritual_caustic && features.opt_hydromancer,
            "sapphire caustic and existing water form must coexist");
    f.gfx.mRsp->geometry_mode &= ~G_LIGHTING;
    require(!draw().opt_spiritual_caustic, "unlit effect geometry cannot inherit sapphire caustics");
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    cmd.words.w1 = 0x400;
    gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    features=draw();
    require(!features.opt_spiritual_caustic && features.opt_hydromancer,
            "sapphire pop restores material without changing the form");
    auto& eye = f.gfx.mRdp->loaded_texture[0].raw_tex_metadata;
    auto native = std::make_shared<Texture>();
    auto packedEye = std::make_shared<Texture>();
    std::array<uint8_t,4> original{}, packed{};
    native->ImageData = original.data();
    packedEye->ImageData = packed.data();
    packedEye->HasHydromancerEyeMask = true;
    native->hydromancerEyeVariant = packedEye;
    eye.resource = native;
    f.gfx.GfxDpSetTextureImage(0,0,1,nullptr,0,eye,original.data());
    require(f.gfx.mRdp->texture_to_load.raw_tex_metadata.resource == packedEye,
            "water uses its own packed aperture variant");
    eye = f.gfx.mRdp->texture_to_load.raw_tex_metadata;
    f.gfx.mRdp->loaded_texture[0].addr = packed.data();
    features=draw();
    require(features.opt_hydromancer_eye && features.opt_hydromancer,
            "packed eye and body options coexist");
    f.gfx.mRsp->geometry_mode &= ~G_LIGHTING;
    features=draw();
    require(features.opt_hydromancer_eye && !features.opt_hydromancer,
            "unlit eye overlay must glow without normals");
    cmd.words.w1 = 0;
    gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    require(f.gfx.mRdp->loaded_texture[0].raw_tex_metadata.resource == native,
            "water exit restores original eye texture");
    require(!draw().opt_hydromancer_eye && !draw().opt_hydromancer,
            "water scope cannot leak to following actors");
    std::cout << "PASS Hydromancer body, lit and unlit eye scope, normal lane and original resource restore\n";
}
#endif

#ifdef GFX_HAS_LUMINARY
static void luminaryTest() {
    Fixture f;
    configure(f, 1);
    F3DGfx cmd{};
    F3DGfx* cursor = &cmd;
    auto draw = [&] {
        beginRun(f.gfx, true);
        f.gfx.GfxSpTri1(0, 1, 2, false);
        return f.backend.active->features;
    };
    require(!draw().opt_luminary, "light material must default off");
    cmd.words.w1 = 2;
    gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    auto features = draw();
    require(features.opt_luminary && features.opt_toon && !features.opt_hydromancer &&
                !features.opt_hydromancer_eye && !features.opt_luminary_eye,
            "gold and water feature bits must be mutually exclusive");
    auto& eye = f.gfx.mRdp->loaded_texture[0].raw_tex_metadata;
    auto native = std::make_shared<Texture>();
    auto packedEye = std::make_shared<Texture>();
    std::array<uint8_t,4> original{}, packed{};
    native->ImageData = original.data();
    packedEye->ImageData = packed.data();
    packedEye->HasHydromancerEyeMask = true;
    native->hydromancerEyeVariant = packedEye;
    eye.resource = native;
    f.gfx.GfxDpSetTextureImage(0,0,1,nullptr,0,eye,original.data());
    require(f.gfx.mRdp->texture_to_load.raw_tex_metadata.resource == packedEye,
            "gold uses the shared packed eyelid aperture");
    eye = f.gfx.mRdp->texture_to_load.raw_tex_metadata;
    f.gfx.mRdp->loaded_texture[0].addr = packed.data();
    features=draw();
    require(features.opt_luminary_eye && features.opt_luminary && !features.opt_hydromancer_eye,
            "gold eye and body options coexist");
    f.gfx.mRsp->geometry_mode &= ~G_LIGHTING;
    features=draw();
    require(features.opt_luminary_eye && features.opt_luminary && !features.opt_toon,
            "unlit gold eye requires no normal attribute");
    // Destination echo: native model-opacity blends without a depth write.
    F3DGfx fade{};
    F3DGfx* fadeCursor = &fade;
    fade.words.w1 = 70;
    gfx_model_opacity_push_handler_custom(&f.gfx, &fadeCursor);
    features=draw();
    require(features.opt_luminary_eye && features.opt_luminary && features.opt_model_opacity &&
                f.backend.depthFlags == 1,
            "gold echo supports native plain opacity and never writes depth");
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    require(draw().opt_luminary && !f.backend.active->features.opt_model_opacity,
            "echo opacity pop must restore gold body coverage");
    // Mode transitions restore original packed textures and shader features.
    cmd.words.w1 = 1;
    gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    require(f.gfx.mRdp->loaded_texture[0].raw_tex_metadata.resource == native,
            "switching to water restores original texture");
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    features=draw();
    require(features.opt_hydromancer && !features.opt_luminary && !features.opt_luminary_eye,
            "switching to water restores water shader feature");
    cmd.words.w1 = 0;
    gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    features=draw();
    require(!features.opt_luminary && !features.opt_hydromancer && !features.opt_luminary_eye,
            "form material must default back to ordinary on exit");
    cmd.words.w1 = 2;
    gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    f.gfx.SpReset();
    require(!draw().opt_luminary, "frame reset must discard a leaked material scope");
    std::cout << "PASS Luminary gold/eye/echo shader selection, opacity and mode transitions\n";
}
#endif

#ifdef GFX_HAS_SOULWEAVER
static void soulweaverTest() {
    Fixture f;
    configure(f, 1);
    F3DGfx cmd{};
    F3DGfx* cursor = &cmd;
    auto mode = [&](unsigned m) {
        cmd.words.w1 = m;
        gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    };
    auto draw = [&](bool rect = false) {
        beginRun(f.gfx, true);
        f.gfx.GfxSpTri1(0, 1, 2, rect);
        return f.backend.active->features;
    };
    require(!draw().opt_soulweaver, "Spirit material is off by default");
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    mode(3);
    auto features = draw();
    require(features.opt_soulweaver && !features.opt_soulweaver_echo && features.opt_toon &&
                !features.opt_soulweaver_eye && !features.opt_luminary && !features.opt_hydromancer,
            "active Spirit body uses the normal lane and lilac role only");

    auto& eye = f.gfx.mRdp->loaded_texture[0].raw_tex_metadata;
    auto native = std::make_shared<Texture>();
    auto packedEye = std::make_shared<Texture>();
    std::array<uint8_t, 4> original{}, packed{};
    native->ImageData = original.data();
    packedEye->ImageData = packed.data();
    packedEye->HasHydromancerEyeMask = true;
    native->hydromancerEyeVariant = packedEye;
    auto loadEye = [&] {
        eye.resource = native;
        f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, eye, original.data());
        require(f.gfx.mRdp->texture_to_load.raw_tex_metadata.resource == packedEye,
                "Spirit uses the shared iris aperture and native alpha");
        eye = f.gfx.mRdp->texture_to_load.raw_tex_metadata;
        f.gfx.mRdp->loaded_texture[0].addr = packed.data();
    };
    loadEye();
    features = draw();
    require(features.opt_soulweaver_eye && features.opt_soulweaver && !features.opt_soulweaver_echo &&
                !features.opt_luminary_eye && !features.opt_hydromancer_eye,
            "active Spirit eye and active body options coexist");

    mode(4);
    require(f.gfx.mRdp->loaded_texture[0].raw_tex_metadata.resource == native,
            "active to echo transition must restore source eye texture");
    loadEye();
    f.gfx.mRsp->geometry_mode &= ~G_LIGHTING;
    F3DGfx fade{};
    F3DGfx* fadeCursor = &fade;
    fade.words.w1 = 160;
    gfx_model_opacity_push_handler_custom(&f.gfx, &fadeCursor);
    features = draw();
    require(features.opt_soulweaver && features.opt_soulweaver_echo && features.opt_soulweaver_eye &&
                !features.opt_toon && features.opt_model_opacity && f.backend.depthFlags == 1,
            "copper echo supports ordinary model opacity, unlit eye and no depth writes");
    auto rectFeatures = draw(true);
    require(!rectFeatures.opt_soulweaver && !rectFeatures.opt_soulweaver_echo && !rectFeatures.opt_soulweaver_eye,
            "screen rectangles cannot inherit Spirit shaders");
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    mode(3);
    require(!draw().opt_soulweaver_echo && !f.backend.active->features.opt_model_opacity,
            "roles swap back without leaking echo palette or alpha scope");
    mode(1);
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    features = draw();
    require(features.opt_hydromancer && !features.opt_soulweaver && !features.opt_soulweaver_echo,
            "Hydromancer remains independent");
    mode(2);
    features = draw();
    require(features.opt_luminary && !features.opt_soulweaver && !features.opt_soulweaver_eye,
            "Luminary remains independent");
    mode(4);
    mode(99);
    features = draw();
    require(!features.opt_soulweaver && !features.opt_soulweaver_echo &&
                !features.opt_hydromancer && !features.opt_luminary,
            "invalid material mode fails closed");
    mode(3);
    f.gfx.SpReset();
    require(!draw().opt_soulweaver, "frame reset clears leaked Spirit scope");
    std::cout << "PASS Soulweaver independent active/echo colors, eyes, opacity, rectangles and mode restoration\n";
}
#endif

#ifdef GFX_HAS_ZEPHYR
static void zephyrTest() {
    Fixture f;
    configure(f, 1);
    F3DGfx cmd{};
    F3DGfx* cursor = &cmd;
    auto mode = [&](unsigned m) {
        cmd.words.w1 = m;
        gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    };
    auto draw = [&](bool rect = false) {
        beginRun(f.gfx, true);
        f.gfx.GfxSpTri1(0, 1, 2, rect);
        return f.backend.active->features;
    };
    require(!draw().opt_zephyr && !f.backend.active->features.opt_zephyr_eye,
            "Zephyr material defaults off");
    mode(5);
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    auto features = draw();
    require(features.opt_zephyr && features.opt_toon && !features.opt_zephyr_eye &&
                !features.opt_hydromancer && !features.opt_luminary && !features.opt_soulweaver,
            "Zephyr uses the existing normal lane and independent emerald palette");

    auto& eye = f.gfx.mRdp->loaded_texture[0].raw_tex_metadata;
    auto native = std::make_shared<Texture>();
    auto packedEye = std::make_shared<Texture>();
    std::array<uint8_t, 4> original{}, packed{};
    native->ImageData = original.data();
    packedEye->ImageData = packed.data();
    packedEye->HasHydromancerEyeMask = true;
    native->hydromancerEyeVariant = packedEye;
    eye.resource = native;
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, eye, original.data());
    require(f.gfx.mRdp->texture_to_load.raw_tex_metadata.resource == packedEye,
            "Zephyr uses the shared packed iris aperture and native alpha");
    eye = f.gfx.mRdp->texture_to_load.raw_tex_metadata;
    f.gfx.mRdp->loaded_texture[0].addr = packed.data();
    features = draw();
    require(features.opt_zephyr_eye && features.opt_zephyr && features.opt_toon &&
                !features.opt_hydromancer_eye && !features.opt_luminary_eye && !features.opt_soulweaver_eye,
            "Zephyr eye and body coexist without other form shaders");

    f.gfx.mRsp->geometry_mode &= ~G_LIGHTING;
    F3DGfx fade{};
    F3DGfx* fadeCursor = &fade;
    fade.words.w1 = 170;
    gfx_model_opacity_push_handler_custom(&f.gfx, &fadeCursor);
    features = draw();
    require(features.opt_zephyr && features.opt_zephyr_eye && !features.opt_toon &&
                features.opt_model_opacity && f.backend.depthFlags == 1,
            "unlit Zephyr eyes and body support native opacity fades with no depth writes");
    auto rectFeatures = draw(true);
    require(!rectFeatures.opt_zephyr && !rectFeatures.opt_zephyr_eye,
            "screen rectangles cannot inherit Zephyr shaders");
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    require(draw().opt_zephyr && !f.backend.active->features.opt_model_opacity,
            "fade pop restores normal coverage");

    mode(1);
    require(f.gfx.mRdp->loaded_texture[0].raw_tex_metadata.resource == native,
            "Zephyr exit restores original source eye texture");
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    features = draw();
    require(features.opt_hydromancer && !features.opt_zephyr && !features.opt_zephyr_eye,
            "Hydromancer remains independent");
    mode(2);
    features = draw();
    require(features.opt_luminary && !features.opt_zephyr && !features.opt_zephyr_eye,
            "Luminary remains independent");
    mode(3);
    features = draw();
    require(features.opt_soulweaver && !features.opt_soulweaver_echo && !features.opt_zephyr,
            "Soulweaver active material remains independent");
    mode(4);
    features = draw();
    require(features.opt_soulweaver && features.opt_soulweaver_echo && !features.opt_zephyr,
            "Soulweaver echo material remains independent");
    mode(5);
    require(draw().opt_zephyr && !f.backend.active->features.opt_soulweaver_echo,
            "echo-to-Zephyr transition clears the detached role");
    mode(99);
    require(!draw().opt_zephyr, "invalid mode fails closed");
    mode(5);
    f.gfx.SpReset();
    require(!draw().opt_zephyr, "frame reset clears any leaked Zephyr material scope");
    std::cout << "PASS Zephyr scoped emerald material, iris, opacity, rectangle/room-frame isolation and prior modes\n";
}
#endif

#ifdef GFX_HAS_NIGHTSTALKER
static void nightstalkerTest() {
    Fixture f;
    configure(f, 1);
    F3DGfx cmd{};
    F3DGfx* cursor = &cmd;
    auto mode = [&](unsigned m) {
        cmd.words.w1 = m;
        gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    };
    auto draw = [&](bool rect = false) {
        beginRun(f.gfx, true);
        f.gfx.GfxSpTri1(0, 1, 2, rect);
        return f.backend.active->features;
    };
    require(!draw().opt_nightstalker, "Nightstalker scope defaults off");
    mode(6);
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    auto features = draw();
    require(features.opt_nightstalker && features.opt_toon && !features.opt_nightstalker_eye &&
                !features.opt_grayscale && !features.opt_shadow_surface && !features.opt_zephyr &&
                !features.opt_hydromancer && !features.opt_luminary && !features.opt_soulweaver,
            "Nightstalker uses independent charcoal and existing normal lane; no legacy tint");
    // Coverage variants must retain the native depth flags and avoid
    // forcing translucent blending or model opacity.
    const auto depth = f.backend.depthFlags;
    mode(7);
    features = draw();
    require(features.opt_nightstalker && features.opt_nightstalker_veil && !features.opt_nightstalker_blink &&
                !features.opt_model_opacity && f.backend.depthFlags == depth,
            "Veil preserves native depth for covered fragments");
    mode(8);
    features = draw();
    require(features.opt_nightstalker && features.opt_nightstalker_blink && !features.opt_nightstalker_veil &&
                !features.opt_model_opacity && f.backend.depthFlags == depth,
            "Blink preserves depth on surviving wisps");
    features = draw(true);
    require(!features.opt_nightstalker && !features.opt_nightstalker_blink && !features.opt_nightstalker_veil,
            "rectangles never inherit Nightstalker coverage");

    // At the exact Ambush transfer frame, even a custom material cannot
    // emit world triangles or contribute to the local toon-shadow capture.
    mode(9);
    const auto hiddenTriangles = f.backend.triangles;
    const auto hiddenEvents = f.backend.events.size();
    const auto hiddenShadowVertices = f.gfx.mShadowVerts.size();
    for (bool reused : {false, true}) {
        f.gfx.mRdp->toon_shadow = true;
        f.gfx.mShaderStack.push(1);
        beginRun(f.gfx, reused);
        f.gfx.GfxSpTri1(0, 1, 2, false);
        f.gfx.Flush();
        f.gfx.mShaderStack.pop();
        require(f.backend.triangles == hiddenTriangles && f.backend.events.size() == hiddenEvents &&
                    f.gfx.mShadowVerts.size() == hiddenShadowVertices,
                "Ambush transfer completely suppresses model triangles including custom shaders");
    }
    f.gfx.mRdp->toon_shadow = false;
    features = draw(true);
    f.gfx.Flush();
    require(f.backend.triangles > hiddenTriangles && !features.opt_nightstalker,
            "Ambush transfer does not obscure unrelated rectangles");
    const auto revealTriangles = f.backend.triangles;
    mode(8);
    features = draw();
    f.gfx.Flush();
    require(f.backend.triangles > revealTriangles && features.opt_nightstalker_blink,
            "post-transfer blink restores model submission");

    // Ash hair uses only the known chart; the restored original remains
    // the sole owner of ordinary texture data when switching material roles.
    auto& tex = f.gfx.mRdp->loaded_texture[0].raw_tex_metadata;
    auto hair = std::make_shared<Texture>();
    auto mask = std::make_shared<Texture>();
    std::array<uint8_t, 4> hOrig{}, hPacked{};
    hair->ImageData = hOrig.data();
    mask->ImageData = hPacked.data();
    hair->HasBaselineShadowHair = mask->HasBaselineShadowHair = true;
    hair->shadowVariant = mask;
    tex.resource = hair;
    mode(6);
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, tex, hOrig.data());
    require(f.gfx.mRdp->texture_to_load.raw_tex_metadata.resource == mask,
            "Nightstalker selects the vetted shared hair chart and ear mask");
    tex = f.gfx.mRdp->texture_to_load.raw_tex_metadata;
    f.gfx.mRdp->loaded_texture[0].addr = hPacked.data();
    features = draw();
    require(features.opt_nightstalker_hair && features.opt_nightstalker_hair_mask &&
                !features.opt_shadow_hair && !features.opt_nightstalker_eye,
            "Nightstalker uses its own ash-hair flags");
    mode(0);
    require(tex.resource == hair && f.gfx.mRdp->loaded_texture[0].addr == hOrig.data(),
            "hair texture is restored outside its local scope");
    require(!draw().opt_nightstalker_hair && !f.backend.active->features.opt_nightstalker,
            "ordinary actors receive neither the ash mask nor charcoal material");

    // Native packed iris aperture, not heuristics on unknown face textures.
    auto eye = std::make_shared<Texture>();
    auto iris = std::make_shared<Texture>();
    std::array<uint8_t, 4> eOrig{}, ePacked{};
    eye->ImageData = eOrig.data();
    iris->ImageData = ePacked.data();
    iris->HasHydromancerEyeMask = true;
    eye->hydromancerEyeVariant = iris;
    tex.resource = eye;
    mode(6);
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, tex, eOrig.data());
    tex = f.gfx.mRdp->texture_to_load.raw_tex_metadata;
    f.gfx.mRdp->loaded_texture[0].addr = ePacked.data();
    require(tex.resource == iris && draw().opt_nightstalker_eye &&
                !f.backend.active->features.opt_hydromancer_eye && !f.backend.active->features.opt_shadow_eye,
            "Nightstalker crimson eye receives packed aperture only");
    mode(5);
    require(tex.resource == eye && draw().opt_zephyr && !f.backend.active->features.opt_nightstalker,
            "Zephyr remains independent and restores packed eyes");
    mode(8);
    mode(255);
    require(!draw().opt_nightstalker, "unknown material modes fail closed");
    mode(7);
    f.gfx.SpReset();
    require(!draw().opt_nightstalker, "frame reset clears leaked Nightstalker scope");
    std::cout << "PASS Nightstalker body, veil/blink depth, Ambush transfer suppression, ash hair, crimson iris and restoration\n";
}
#endif

#ifdef GFX_HAS_PYREBORN
static void pyrebornTest() {
    Fixture f;
    configure(f, 1);
    F3DGfx cmd{};
    F3DGfx* cursor = &cmd;
    auto mode = [&](unsigned m) {
        cmd.words.w1 = m;
        gfx_hydromancer_material_handler_custom(&f.gfx, &cursor);
    };
    auto draw = [&](bool rect = false) {
        beginRun(f.gfx, true);
        f.gfx.GfxSpTri1(0, 1, 2, rect);
        return f.backend.active->features;
    };
    require(!draw().opt_pyreborn, "Pyreborn defaults off");
    mode(10);
    f.gfx.mRsp->geometry_mode |= G_LIGHTING;
    auto fire = draw();
    require(fire.opt_pyreborn && fire.opt_toon && !fire.opt_pyreborn_eye &&
                !fire.opt_grayscale && !fire.opt_shadow_surface && !fire.opt_nightstalker &&
                !fire.opt_hydromancer && !fire.opt_luminary && !fire.opt_soulweaver && !fire.opt_zephyr,
            "Pyreborn owns the fire palette on the shared normal lane independently");
    const auto depth = f.backend.depthFlags;
    require(!fire.opt_model_opacity, "body material retains native coverage");
    require(!draw(true).opt_pyreborn, "rectangles never inherit Pyreborn");
    f.gfx.mShaderStack.push(1);
    require(!draw().opt_pyreborn, "custom Prism shader keeps original contract");
    f.gfx.mShaderStack.pop();
    require(draw().opt_pyreborn && f.backend.depthFlags == depth, "regular model draw resumes native depth");

    auto& tex = f.gfx.mRdp->loaded_texture[0].raw_tex_metadata;
    auto unknown = std::make_shared<Texture>();
    unknown->GetInitData()->Path = "objects/unknown/accessoryEyes";
    std::array<uint8_t, 4> rawUnknown{255, 255, 255, 255};
    unknown->ImageData = rawUnknown.data();
    tex.resource = unknown;
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, tex, rawUnknown.data());
    tex = f.gfx.mRdp->texture_to_load.raw_tex_metadata;
    f.gfx.mRdp->loaded_texture[0].addr = rawUnknown.data();
    require(tex.resource == unknown && !tex.shadowOriginal,
            "unknown eye named material does not receive a guessed aperture variant");
    fire = draw();
    require(fire.opt_pyreborn && !fire.opt_pyreborn_eye && !fire.opt_pyreborn_hair,
            "unknown eye remains base fire shading, never whole-atlas emissive");

    auto hair = std::make_shared<Texture>();
    auto hairMask = std::make_shared<Texture>();
    std::array<uint8_t, 4> hOrig{}, hPacked{};
    hair->ImageData = hOrig.data();
    hairMask->ImageData = hPacked.data();
    hair->HasBaselineShadowHair = hairMask->HasBaselineShadowHair = true;
    hair->shadowVariant = hairMask;
    tex.resource = hair;
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, tex, hOrig.data());
    require(f.gfx.mRdp->texture_to_load.raw_tex_metadata.resource == hairMask,
            "Pyreborn selects the vetted hair mask and ear chart");
    tex = f.gfx.mRdp->texture_to_load.raw_tex_metadata;
    f.gfx.mRdp->loaded_texture[0].addr = hPacked.data();
    fire = draw();
    require(fire.opt_pyreborn && fire.opt_pyreborn_hair && fire.opt_pyreborn_hair_mask &&
                !fire.opt_nightstalker_hair && !fire.opt_shadow_hair && !fire.opt_pyreborn_eye,
            "golden hair only uses recognized coverage");
    mode(0);
    require(tex.resource == hair && f.gfx.mRdp->loaded_texture[0].addr == hOrig.data(),
            "Pyreborn hair variant must restore original texture on release");
    require(!draw().opt_pyreborn_hair && !f.backend.active->features.opt_pyreborn,
            "following actors cannot inherit any golden hair");

    auto eye = std::make_shared<Texture>();
    auto iris = std::make_shared<Texture>();
    std::array<uint8_t, 4> eOrig{}, ePacked{};
    eye->ImageData = eOrig.data();
    iris->ImageData = ePacked.data();
    iris->HasHydromancerEyeMask = true;
    eye->hydromancerEyeVariant = iris;
    tex.resource = eye;
    mode(10);
    f.gfx.GfxDpSetTextureImage(0, 0, 1, nullptr, 0, tex, eOrig.data());
    tex = f.gfx.mRdp->texture_to_load.raw_tex_metadata;
    f.gfx.mRdp->loaded_texture[0].addr = ePacked.data();
    fire = draw();
    require(tex.resource == iris && fire.opt_pyreborn_eye && fire.opt_pyreborn &&
                !fire.opt_hydromancer_eye && !fire.opt_shadow_eye && !fire.opt_nightstalker_eye &&
                !fire.opt_pyreborn_hair,
            "Pyreborn uses only the recognized native iris aperture");
    f.gfx.mRsp->geometry_mode &= ~G_LIGHTING;
    require(draw().opt_pyreborn_eye && !f.backend.active->features.opt_toon,
            "unlit aperture uses the same recognized mask without a normal lane");
    F3DGfx fade{};
    F3DGfx* fadeCursor = &fade;
    fade.words.w1 = 170;
    gfx_model_opacity_push_handler_custom(&f.gfx, &fadeCursor);
    fire = draw();
    require(fire.opt_pyreborn && fire.opt_pyreborn_eye && fire.opt_model_opacity && f.backend.depthFlags == 1,
            "native model opacity keeps the flame aperture and disables depth writes while fading");
    require(!draw(true).opt_pyreborn_eye, "eye flags cannot leak to UI rectangles");
    gfx_model_opacity_pop_handler_custom(&f.gfx, nullptr);
    mode(6);
    require(tex.resource == eye && f.gfx.mRdp->loaded_texture[0].addr == eOrig.data(),
            "switch to another form restores source eye texture");
    require(draw().opt_nightstalker && !f.backend.active->features.opt_pyreborn,
            "Nightstalker remains independent");
    mode(255);
    require(!draw().opt_pyreborn && !f.backend.active->features.opt_nightstalker,
            "unknown material modes fail closed");
    mode(10);
    f.gfx.SpReset();
    require(!draw().opt_pyreborn, "frame reset clears leaked Pyreborn scope");
    std::cout << "PASS Pyreborn molten body, recognized aperture, no guess for unknown eyes, depth and texture restoration\n";
}
#endif

#ifdef GFX_HAS_MEDALLION_EYES
static void medallionEyeFlamesTest() {
    using namespace MedallionEyes;
    for (unsigned mode : {1u,2u,3u,4u,5u,6u,7u,8u,9u,10u}) {
        for (unsigned maskCase : {0u,1u,2u}) {
            Fixture f; configure(f,1);
            // Orthographic native world-to-clip test context. Both eyes have
            // independent actual geometry, not hard-coded attachment points.
            f.gfx.mCurDimensions.width=640; f.gfx.mCurDimensions.height=480;
            f.gfx.mRsp->P_matrix[0][0]=f.gfx.mRsp->P_matrix[1][1]=f.gfx.mRsp->P_matrix[2][2]=0.1f;
            f.gfx.mRsp->P_matrix[3][3]=1;
            f.gfx.mRsp->geometry_mode=G_ZBUFFER;
            F3DGfx cmd{}; auto cursor=&cmd;
            auto set=[&](unsigned value) { cmd.words.w1=value; gfx_hydromancer_material_handler_custom(&f.gfx,&cursor); };
            set(0x100u | mode);
            auto original=std::make_shared<Texture>();
            auto packed=std::make_shared<Texture>();
            std::array<uint8_t,32*32*4> nativePixels{},packedPixels{};
            for (size_t i=0;i<packedPixels.size();i+=4) {
                nativePixels[i]=90; nativePixels[i+3]=255;
                packedPixels[i]=90; packedPixels[i+1]=maskCase==0?0:255;
                packedPixels[i+2]=255; packedPixels[i+3]=255;
            }
            const auto maskCopy=packedPixels;
            original->Type=packed->Type=TextureType::RGBA32bpp;
            original->Width=packed->Width=original->Height=packed->Height=32;
            original->ImageData=nativePixels.data(); original->ImageDataSize=uint32_t(nativePixels.size());
            packed->ImageData=packedPixels.data(); packed->ImageDataSize=uint32_t(packedPixels.size());
            packed->HasHydromancerEyeMask=true;
            if (maskCase!=2) original->hydromancerEyeVariant=packed; // unknown has no recognized resource
            auto& loaded=f.gfx.mRdp->loaded_texture[0];
            loaded.raw_tex_metadata.resource=original;
            f.gfx.GfxDpSetTextureImage(0,0,32,nullptr,0,loaded.raw_tex_metadata,nativePixels.data());
            loaded.raw_tex_metadata=f.gfx.mRdp->texture_to_load.raw_tex_metadata;
            loaded.addr=f.gfx.mRdp->texture_to_load.addr;
            for (int eye=0;eye<2;++eye) {
                const float x=eye?2.0f:-2.0f;
                const std::array<Point,3> pos={Point{x-0.65f,0,1},Point{x+0.65f,0,1},Point{x,0.8f,1}};
                for (unsigned i=0;i<3;++i) {
                    auto& v=f.gfx.mRsp->loaded_vertices[i];
                    v.wx=pos[i].x; v.wy=pos[i].y; v.wz=pos[i].z;
                    v.x=v.wx*.1f; v.y=v.wy*.1f; v.z=.1f;v.w=1;
                    v.u=(i==0?8:i==1?24:16)*32; v.v=(i==2?24:8)*32;
                    v.clip_rej=0;
                }
                beginRun(f.gfx,true); f.gfx.GfxSpTri1(0,1,2,false);
            }
            const bool expected=mode!=9 && maskCase==1;
            require((f.gfx.mMedallionEyeCapture.eyes[0].weight>0)==expected,
                "only tagged recognized G aperture triangles can seed external flames");
            if (expected) require(f.gfx.mMedallionEyeCapture.eyes[1].weight>0,
                "both physical eye surfaces captured separately");
            set(0x100); // OPA pop, no flame drawn yet
            require(f.backend.triangles==(mode==9?0:2), "first stream defers flame until XLU pop");
            require(loaded.raw_tex_metadata.resource==original, "opaque pop restores original texture");
            set(0x200u|mode);
            const auto before=f.backend.triangles, offset=f.backend.output.size();
            set(0x200);
            const auto emitted=f.backend.triangles-before;
            require(emitted==(expected?MaxTriangles:0), "bounded paired scope emission, zero unknown/closed/hidden");
            require(maskCopy==packedPixels, "effect never edits approved iris pixels");
            if (expected) {
                const auto& features=f.backend.active->features;
                require(features.opt_alpha && features.numInputs==1 &&
                    !features.usedTextures[0] && !features.usedTextures[1] &&
                    f.backend.depthFlags==1 && f.backend.blend,
                    "actual effect pipeline is one shade-alpha input with depth test/no write");
                const auto n=f.backend.output.size()-offset;
                require(n==emitted*24, "bounded one ordinary shade RGBA draw, no hidden attribute");
                size_t visible=0; float ymax=-1, zmin=1;
                for (size_t i=offset;i<f.backend.output.size();i+=8) {
                    float v[8]; memcpy(v,f.backend.output.data()+i,sizeof(v));
                    if (v[7]>.1f) { ++visible; ymax=std::max(ymax,v[1]); zmin=std::min(zmin,v[2]); }
                    for(float value:v) require(std::isfinite(value), "finite effect vertex");
                }
                require(visible>0 && ymax>.08f && zmin<.1f,
                    "external flame projects up beyond the sampled eyelid and forward toward camera");
                // No leftover blend/depth/shader/material scope on subsequent scene geometry.
                beginRun(f.gfx,true); f.gfx.GfxSpTri1(0,1,2,false); f.gfx.Flush();
                require(!f.backend.active->features.opt_pyreborn && !f.backend.active->features.opt_nightstalker &&
                    !f.backend.active->features.opt_hydromancer && f.backend.depthFlags==3,
                    "material exit restores normal subsequent opaque draw");
            }
            f.gfx.SpReset();
            require(!f.gfx.mMedallionEyeStream && !f.gfx.mMedallionEyeWrite &&
                !f.gfx.mMedallionEyeCapture.mode, "graphics reset discards all pending eye captures");
        }
    }
    // Echo and player share paired material commands, sometimes even the same
    // mode (Luminary anchor + real body). Preserve capture order and position.
    {
        Fixture f;
        auto scope=[&](unsigned encoded) { f.gfx.MedallionEyeScope(encoded); };
        scope(0x100|2); f.gfx.mMedallionEyeCapture.Add({31,1,1},1,0.3f); scope(0x100);
        scope(0x100|2); f.gfx.mMedallionEyeCapture.Add({-12,1,1},1,1); scope(0x100);
        scope(0x200|2);
        require(f.gfx.mMedallionEyeCapture.eyes[0].Center().x==31 &&
            f.gfx.mMedallionEyeCapture.eyes[0].opacity==0.3f,
            "first Luminary translucent scope inherits the anchor, not Din");
        scope(0x200);
        scope(0x200|2);
        require(f.gfx.mMedallionEyeCapture.eyes[0].Center().x==-12 &&
            f.gfx.mMedallionEyeCapture.eyes[0].opacity==1,
            "second Luminary translucent scope inherits Din, not the anchor");
        scope(0x200);
        f.gfx.SpReset();
        scope(0x100|4); f.gfx.mMedallionEyeCapture.Add({42,1,1},1,0.45f); scope(0x100);
        scope(0x100|3); f.gfx.mMedallionEyeCapture.Add({-4,1,1},1,1); scope(0x100);
        scope(0x200|4);
        require(f.gfx.mMedallionEyeCapture.mode==4 && f.gfx.mMedallionEyeCapture.eyes[0].Center().x==42,
            "copper Soulweaver echo associates with its own capture");
        scope(0x200); scope(0x200|3);
        require(f.gfx.mMedallionEyeCapture.mode==3 && f.gfx.mMedallionEyeCapture.eyes[0].Center().x==-4,
            "violet active Soulweaver associates with Din");
        scope(0x200);
    }
    Capture capture{};
    capture.mode=1;
    capture.Add({-2.5f,0,1},1,1); capture.Add({-1.5f,0,1},1,1);
    capture.Add({1.5f,0,1},1,1); capture.Add({2.5f,0,1},1,1);
    float sum[2]={}; unsigned idx=0;
    for (float time:{0.0f,0.45f}) {
        BuildFlames(capture,{1,0,0},{0,1,0},{0,0,-1},time,
            [&](const MedallionEyes::Vertex& a,const MedallionEyes::Vertex& b,const MedallionEyes::Vertex& c) {
                sum[idx]+=a.pos.y*a.pos.y+b.pos.x*b.pos.x+c.color.a;
            });
        ++idx;
    }
    require(sum[0]!=sum[1], "flame height, shape and opacity animate on game clock");
    std::cout << "PASS all six forms: native G-mask anchoring, paired stream depth/alpha, projected animated eye flames, closed/unknown/hidden/reset guards\n";
}
#endif

#ifdef GFX_HAS_FIELD_WATER
static void fieldWaterTest() {
    for (unsigned test=0; test<10; ++test) {
        Fixture f;
        configure(f, test==8 ? 1024 : 1);
        auto& g=f.gfx;
        g.mCurDimensions.width=1280; g.mCurDimensions.height=720;
        auto& rsp=*g.mRsp;
        rsp.modelview_matrix_stack_size=1;
        rsp.P_matrix[0][0]=1.3f;
        rsp.P_matrix[1][1]=1.73f;
        rsp.P_matrix[2][2]=rsp.P_matrix[2][3]=-1;
        rsp.P_matrix[3][1]=test==2 ? 200 : -104;
        rsp.P_matrix[3][2]=test==4 ? 0 : -12;
        F3DGfx cmd{};
        auto cursor=&cmd;
        auto command=[&](unsigned slot, unsigned flags, unsigned tick) {
            cmd.words.w0=(unsigned(OTR_G_FIELD_GRASS)<<24)|(slot<<16)|flags;
            cmd.words.w1=tick;
            gfx_field_grass_handler_custom(&g,&cursor);
        };
        command(7,205+512+(test==7?2048:0),40);
        auto& w=g.mFieldWater;
        require(w.active && !g.mFieldGrass.active && w.lightMode==(test==7) && w.reflect==(test!=7),
                "water controls independent from grass");
        w.Mark(0,64,true);
        require(w.Match(63,62,0),"water source upper slot");
        if (test==1) w.Mark(2,1,false);
        if (test==3) f.backend.acceptWater=false;
        if (test==8) g.SetIndexedTrianglesEnabled(true);
        for (int i=0; i<3; ++i) rsp.loaded_vertices[i].wy=test==6 ? -315.f : -60.f;
        if (test==5) rsp.loaded_vertices[2].wy=-45;
        beginRun(g,true);
        g.GfxSpTri1(0,1,2,false);
        g.GfxSpTri1(1,2,0,false);
        if (test==9) {
            w.Mark(0,1,false);
            g.GfxSpTri1(0,1,2,false);
        }
        command(8,0,0);
        bool matched=test!=1 && test!=2 && test!=4 && test!=5;
        require(f.backend.waterVertices==(matched?6u:0u),"only the two field surfaces viewed from above");
        require(f.backend.triangles==(test==9?1u:(!matched||test==3)?2u:0u),"exact original fallback or replacement");
        require(g.mFieldProbe.water==(matched && test!=3),"record actual water draws");
        require(!w.active && w.vertices.empty() && !w.slots,"no XLU scope leak");
        float seconds=w.seconds;
        command(7,1024,200);
        require(w.seconds==seconds,"pause freezes ripples");
        command(9,512,0);
        require(g.mFieldProbe.mode==512,"performance control baseline");
        g.SpReset();
        require(!w.active && !g.mFieldProbe.mode,"frame reset");
    }
    for (unsigned test=0; test<10; ++test) {
        Fixture f;
        configure(f, test==4 ? 0 : 1);
        auto& g=f.gfx;
        auto& rsp=*g.mRsp;
        g.mCurDimensions.width=1280; g.mCurDimensions.height=720;
        rsp.modelview_matrix_stack_size=1;
        rsp.P_matrix[0][0]=1.3f;
        rsp.P_matrix[1][1]=1.73f;
        rsp.P_matrix[2][2]=rsp.P_matrix[2][3]=-1;
        rsp.P_matrix[3][1]=test==6 ? 100 : -104;
        rsp.P_matrix[3][2]=-12;
        F3DGfx cmd{};
        auto cursor=&cmd;
        auto command=[&](unsigned slot, unsigned flags, unsigned value) {
            cmd.words.w0=(unsigned(OTR_G_FIELD_GRASS)<<24)|(slot<<16)|flags;
            cmd.words.w1=value;
            gfx_field_grass_handler_custom(&g,&cursor);
        };
        const bool actor = test==5 || test==7;
        command(7,205+(actor?4096:0),1);
        if (!actor) {
            // The Kokiri Forest pool, with a second offscreen box and a malformed packet.
            command(12,100,0);
            command(10,0,-120);
            command(11,500,-100000);
            command(12,500,84000);
            command(10,0,-12);
            command(11,1400,73);
            if (test!=8) command(12,1040,-588);
        }
        for (int i=0;i<3;++i) {
            auto& v=rsp.loaded_vertices[i];
            v.wx=(test==1 ? 1900.f : 200.f)+(i==1 ? 60.f : 0.f);
            v.wz=-435.f+(i==2 ? 60.f : 0.f);
            v.wy=actor ? -1313.f : (test==2 ? 0.f : -12.f);
            if ((test==3 || test==7) && i==1) v.wy+=125.f;
            if (test==9 && i==1) v.wy+=6.f;
        }
        if (test==9) g.SetIndexedTrianglesEnabled(true);
        beginRun(g,true);
        g.GfxSpTri1(0,1,2,false);
        command(8,0,0);
        const bool expected=test==0 || test==5 || test==9;
        require(f.backend.waterVertices==(expected?3u:0u),"water level, extent, slope, texture and camera guards");
        require(f.backend.triangles==(expected?0u:1u),"stock fallback outside the water surface");
        require(!g.mFieldWater.actor && !g.mFieldWater.count && !g.mFieldWater.next,"bounded room/actor packet reset");
    }
    {
        FieldWater::Batch w;
        w.Begin(205, 0, 0.f);
        w.Bounds(10, 0, 1);
        w.Bounds(11, 507, 1864);
        w.Bounds(12, 597, -1127);
        struct P { float wx, wy, wz; };
        const P a{1896,-20,-1069}, b{1896,-20,-630}, c{2341,-20,-630};
        constexpr auto pool = "scenes/shared/spot10_scene/spot10_room_3Tex_0052A8";
        require(w.IsSurface(a,b,c,false,true,pool) && !w.IsSurface(a,b,c,false,true,"other"),
                "Lost Woods replacement pool retains a separate swim level");
        w.pools[0].x = 0;
        require(!w.IsSurface(a,b,c,false,true,pool), "Lost Woods still requires the pool bounds");
    }
    {
        using B=FieldWater::Batch;
        struct P { float wx, wy, wz; };
        const P a{0,0,0}, b{60,0,0}, flat{0,0,60}, steep{0,60,0}, outside{600,0,600};
        B w;
        w.Begin(205|FIELD_SURFACE_ACTOR|FIELD_SURFACE_FALL|FIELD_SURFACE_ONLY,0,0);
        require(w.Material(a,b,steep,false,true,"known fall",false)==5.f &&
                w.Material(a,b,flat,false,true,"known fall",false)<0.f &&
                w.Material(a,b,a,false,true,"known fall",false)<0.f,
                "fall is restricted to steep nondegenerate faces in exclusive actor list");
        constexpr auto domainPool = "alt/objects/object_spot07_object/object_spot07_object_Tex_003930";
        constexpr auto domainSheet = "objects/object_spot07_object/object_spot07_object_Tex_004930";
        constexpr auto domainFoam = "objects/object_spot07_object/object_spot07_object_Tex_004130";
        for (unsigned options : { 0u, FIELD_ROOM_WATER, FIELD_ROOM_DRY, FIELD_ROOM_DRY | FIELD_ROOM_WATER }) {
            w.Begin(205 | FIELD_SURFACE_ACTOR, 0, 0);
            w.Policy(FIELD_DOMAIN_POOL_ONLY | options);
            const float expected = (options & FIELD_ROOM_DRY) ? -2.f : (options & FIELD_ROOM_WATER) ? 0.f : -1.f;
            require(w.Material(a, b, flat, false, true, domainPool, false) == expected &&
                        w.Material(a, b, steep, false, true, domainPool, false) == -2.f &&
                        w.Material(a, b, steep, false, true, domainSheet, false) == -2.f &&
                        w.Material(a, b, flat, false, true, domainFoam, false) == -2.f &&
                        w.Material(a, b, flat, false, true, "unrelated", false) == -1.f,
                    "Domain actor keeps its pool and removes only the replaced cascade and impact");
        }
        w.Begin(205 | FIELD_SURFACE_ACTOR | FIELD_SURFACE_FALL | FIELD_SURFACE_ONLY, 0, 0);
        require(w.Material(a, b, steep, false, true, domainSheet, false) == 5.f &&
                    w.Material(a, b, flat, false, true, domainFoam, false) == 5.25f,
                "pool-only policy ends before generated Domain sheet and foam");
        w.Begin(205|FIELD_SURFACE_ACTOR|FIELD_SURFACE_FALL,0,0);
        require(w.Material(a,b,flat,false,true,"water",false)==0.f,
                "cascade may retain horizontal liquid path when separately enabled");
        w.Begin(205|FIELD_SURFACE_ACTOR|FIELD_SURFACE_ICE|FIELD_SURFACE_ONLY,0,0);
        require(w.Material(a,b,steep,false,true,"ice block",true)==6.f &&
                w.Material(a,b,flat,false,true,"frozen ice",false)==4.f,
                "authored ice covers explicit opaque or translucent faces");
        w.Begin(205|FIELD_SURFACE_ICE,0,0);
        w.Bounds(10,0,0); w.Bounds(11,100,-5); w.Bounds(12,100,-5);
        require(w.Material(a,b,flat,false,true,"object/object_spot07_object_Tex_005530",false)==4.f &&
                w.Material(a,b,steep,false,true,"ordinary bank",false)<0.f &&
                w.Material(outside,P{660,0,600},P{600,0,660},false,true,"other room",false)<0.f &&
                w.Material(a,b,flat,false,true,"opaque bank",true)<0.f,
                "seasonal ice is restricted to actual horizontal pool bounds");
        w.Begin(205 | FIELD_SURFACE_ICE, 0, 0);
        for (int i = 0; i < 40; ++i) {
            w.Bounds(10, 0, 0);
            w.Bounds(11, 100, i == 39 ? -5 : 2000);
            w.Bounds(12, 100, -5);
        }
        require(w.Material(a, b, flat, false, true, "water", false) == 4.f &&
                    w.Material(a, b, flat, false, true, "objects/object_spot07_object/object_spot07_object_Tex_005530",
                               true) == 6.f &&
                    w.Material(a, b, flat, false, true, "opaque bank", true) < 0.f,
                "winter retains late water boxes and only identified opaque ice");
        w.Begin(205 | FIELD_SURFACE_ICE, 0, 0);
        require(w.Material(a, b, flat, false, true, "water", false) < 0.f, "previous room winter bounds cannot leak");
        w.Begin(205|FIELD_SURFACE_FALL,0,0);
        require(w.Material(a,b,steep,false,true,"unscoped wall",false)<0.f,
                "no arbitrary waterfall walls");
        w.Begin(205,0,0);
        w.Policy(FIELD_ROOM_DRY|FIELD_ROOM_FALL);
        for (const auto fall : {"custom/cor/lake_hylia_great_bay_curtain/curtain_tex",
                               "custom/cor/kokiri_graveyard_passage/waterfall_tex",
                               "scenes/shared/spot04_scene/s04_kawa_02_3CF80",
                               "scenes/shared/spot09_scene/spot09_sceneTex_00F160",
                               "objects/object_spot07_object/object_spot07_object_Tex_004930"}) {
            require(w.Material(a,b,steep,false,true,fall,false)==5.f &&
                    w.Material(a,b,flat,false,true,fall,false)==5.f,
                    "authored curtain and lip remain flowing in Summer without waterbox");
        }
        constexpr auto perimeter="custom/cor/lake_hylia_continuous_cliff/waterfall_tex";
        require(w.Material(a,b,steep,false,true,perimeter,false)==5.0625f &&
                w.Material(a,b,flat,false,true,perimeter,false)==5.0625f &&
                w.Material(a,b,steep,false,true,perimeter,true)==-1.f,
                "perimeter waterfall and horizontal top lip receive distant cascade material, not opaque geometry");
        constexpr auto cliffFoam="custom/cor/lake_hylia_continuous_cliff/foam_tex";
        require(w.Material(a,b,flat,false,true,cliffFoam,false)==5.25f &&
                w.Material(a,b,steep,false,true,"custom/cor/lake_hylia_continuous_cliff/canopy_tex",false)==-1.f,
                "perimeter foam is scoped and foliage never becomes water");
        for (const auto pool : {"alt/scenes/shared/spot04_scene/s04_kawa_01_3C500",
                               "scenes/shared/spot10_scene/spot10_room_3Tex_0052A8",
                               "scenes/shared/spot09_scene/spot09_sceneTex_00E160",
                               "objects/object_spot07_object/object_spot07_object_Tex_003930"})
            require(w.Material(a,b,flat,false,true,pool,false)==-2.f,
                    "verified authored pool dries without waterbox/shader");
        require(w.Material(a,b,steep,false,true,"scenes/shared/spot09_scene/spot09_sceneTex_00E160",false)==5.f,
                "mixed river resources preserve steep falling water");
        require(w.Material(a, b, P{ 0, -200, 0 }, false, true, "scenes/shared/spot09_scene/spot09_sceneTex_00E160",
                           false) == -1.f,
                "the submerged sides of the Valley river have no whitewater");
        require(w.Material(a,b,flat,false,true,"custom/cor/lake_hylia_great_bay_curtain/impact_tex",false)==5.25f &&
                w.Material(a,b,flat,false,true,"other/custom/cor/lake_hylia_great_bay_curtain/curtain_tex",false)==-1.f,
                "impact foam enhanced in scope and foreign namespace ignored");
        w.Policy(FIELD_ROOM_DRY);
        require(w.Material(a,b,flat,false,true,"custom/cor/lake_hylia_great_bay_curtain/impact_tex",false)==-1.f,
                "Summer dry policy alone preserves native impact foam");
        require(w.Material(a,b,flat,false,true,"scenes/shared/spot06_scene/s06_uvwater_01_50381___Copie",true)==-1.f,
                "Lake Hylia opaque caustic floor/wall remains native, never a dry pool");
        require(w.Material(a,b,flat,false,true,perimeter,false)==-1.f &&
                w.Material(a,b,flat,false,true,cliffFoam,false)==-1.f,
                "perimeter stays native when Summer dries pools with waterfalls disabled");
        constexpr auto lakeWater="objects/object_spot06_objects/gLakeHyliaWaterTex";
        for (const auto impact : {"custom/cor/lake_hylia_splash_impact/whitewater_tex",
                                  "custom/cor/lake_hylia_splash_impact/spray_tex",
                                  "custom/cor/lake_hylia_splash_impact/droplets_tex"}) {
            w.Begin(205|FIELD_SURFACE_ACTOR,0,0);
            w.Policy(FIELD_ROOM_FALL);
            require(w.Material(a,b,flat,false,true,impact,false)==5.25f &&
                    w.Material(a,b,steep,false,true,impact,false)==5.25f &&
                    w.Material(a,b,flat,false,true,lakeWater,false)==-1.f &&
                    w.Material(a,b,steep,false,true,lakeWater,false)==-1.f,
                    "lake actor-only fall option routes exact splash, not ordinary lake water");
            w.Policy(FIELD_ROOM_FALL|FIELD_ROOM_WATER);
            require(w.Material(a,b,flat,false,true,lakeWater,false)==0.f &&
                    w.Material(a,b,flat,false,true,impact,false)==5.25f,
                    "independent liquid and lake impact material");
            w.Begin(205|FIELD_SURFACE_ACTOR|FIELD_SURFACE_ICE,0,0);
            w.Policy(FIELD_ROOM_WATER);
            require(w.Material(a,b,flat,false,true,lakeWater,false)==4.f &&
                    w.Material(a,b,flat,false,true,impact,false)==-1.f,
                    "Winter freezes the pool, not decorative impact geometry");
        }
        for (const auto water : { 0u, FIELD_ROOM_WATER }) {
            w.Begin(205, 0, 0);
            w.Policy(FIELD_HIDE_LAKE_FALLS | water);
            for (const auto hidden : { perimeter, cliffFoam, "alt/custom/cor/lake_hylia_great_bay_curtain/curtain_tex",
                                       "custom/cor/lake_hylia_great_bay_curtain/impact_tex" })
                require(w.Material(a, b, steep, false, true, hidden, false) == -2.f &&
                            w.Material(a, b, flat, false, true, hidden, false) == -2.f,
                        "Lake off removes only the two add-on falls, lips and foam");
            require(w.Material(a, b, steep, false, true, "custom/cor/lake_hylia_continuous_cliff/canopy_tex", false) ==
                            -1.f &&
                        w.Material(a, b, steep, false, true, "custom/cor/kokiri_graveyard_passage/waterfall_tex",
                                   false) == -1.f,
                    "canopy and non-Lake paths unaffected");
            w.Begin(205 | FIELD_SURFACE_ACTOR, 0, 0);
            w.Policy(FIELD_HIDE_LAKE_FALLS | water);
            for (const auto spray : { "custom/cor/lake_hylia_splash_impact/whitewater_tex",
                                      "custom/cor/lake_hylia_splash_impact/spray_tex",
                                      "custom/cor/lake_hylia_splash_impact/droplets_tex" })
                require(w.Material(a, b, flat, false, true, spray, false) == -2.f, "hide the high-water splash");
            require(w.Material(a, b, flat, false, true, lakeWater, false) == (water ? 0.f : -1.f),
                    "Lake water remains independent");
        }
        w.Begin(205 | FIELD_SURFACE_ACTOR | FIELD_SURFACE_ICE, 0, 0);
        w.Policy(FIELD_HIDE_LAKE_FALLS | FIELD_ROOM_WATER);
        require(w.Material(a, b, flat, false, true, lakeWater, false) == 4.f &&
                    w.Material(a, b, flat, false, true, cliffFoam, false) == -2.f,
                "hide falls without losing winter ice");
        w.Begin(205 | FIELD_SURFACE_ACTOR, 0, 0);
        w.Policy(FIELD_DOMAIN_POOL_ONLY | FIELD_ROOM_FALL);
        require(w.Material(a, b, steep, false, true, domainPool, false) == 5.f &&
                    w.Material(a, b, P{ 0, 60, 50 }, false, true, domainPool, false) == 5.f &&
                    w.Material(a, b, flat, false, true, domainPool, false) == -1.f &&
                    w.Material(a, b, steep, false, true, domainSheet, false) == -2.f,
                "keep the independent Domain spillway without doubling the replacement curtain");
        w.Reset();
        require(!w.ice && !w.waterfall && !w.surfaceOnly && !w.active && !w.policy && !w.hasPolicy,"surface scope reset");
    }
    for (unsigned test = 0; test < 7; ++test) {
        Fixture f;
        configure(f,test==1?3:1); // true alpha for waterfall only
        auto& g=f.gfx;
        auto& rsp=*g.mRsp;
        auto& r=*g.mRdp;
        g.mCurDimensions.width=1280; g.mCurDimensions.height=720;
        rsp.modelview_matrix_stack_size=1;
        rsp.P_matrix[0][0]=1.3f; rsp.P_matrix[1][1]=1.73f;
        rsp.P_matrix[2][2]=rsp.P_matrix[2][3]=-1.f;
        rsp.P_matrix[3][1]=-104.f; rsp.P_matrix[3][2]=-12.f;
        for(unsigned i=0;i<3;++i) {
            auto& v=rsp.loaded_vertices[i];
            v.wx=i==1?60.f:0.f;
            v.wz=test==1?0.f:i==2?60.f:0.f;
            v.wy=test==1&&i==2?60.f:0.f;
        }
        if (test == 6) {
            f.backend.clip = { true, false };
            r.viewport = { 0, 0, 640, 480 };
            r.scissor = { 0, 140, 640, 340 };
            rsp.loaded_vertices[0].x = 0;
            rsp.loaded_vertices[0].y = 0;
            rsp.loaded_vertices[0].z = -2;
            rsp.loaded_vertices[0].w = -1;
            rsp.loaded_vertices[0].clip_rej = 15;
            rsp.loaded_vertices[1].z = -2;
            rsp.loaded_vertices[1].w = 1;
        }
        if (test==3) r.other_mode_l |= CVG_X_ALPHA;
        if (test==4) r.other_mode_l &= ~Z_UPD;
        if (test==5) g.mFbActive=true;
        if (test==2) f.backend.acceptWater=false;
        F3DGfx cmd{}; auto cursor=&cmd;
        const unsigned flags=205|2048|FIELD_SURFACE_ACTOR|FIELD_SURFACE_ONLY|
                             (test==1?FIELD_SURFACE_FALL:FIELD_SURFACE_ICE);
        cmd.words.w0=(unsigned(OTR_G_FIELD_GRASS)<<24)|(7u<<16)|flags; cmd.words.w1=12;
        gfx_field_grass_handler_custom(&g,&cursor);
        beginRun(g,true);
        g.GfxSpTri1(0,1,2,false);
        cmd.words.w0=(unsigned(OTR_G_FIELD_GRASS)<<24)|(8u<<16); cmd.words.w1=0;
        gfx_field_grass_handler_custom(&g,&cursor);
        if (test == 6) {
            require(f.backend.triangles == 1 && f.backend.materialDraws == 1 &&
                        f.backend.replayVertices[0].clip[3] == -1.f && f.backend.replayVertices[0].clip[2] == -1.5f &&
                        f.backend.iceReplayScissor == f.backend.lastNativeScissor &&
                        f.backend.iceReplayScissor == std::array<int, 4>{ 0, 140, 640, 340 },
                    "immediate ice uses native scissor and retains eye-plane crossing");
            std::cout << "PASS immediate actor ice submits near/eye-plane crossing under same native scissor\n";
            continue;
        }
        require(f.backend.triangles==1,"native surface always submitted exactly once");
        require(f.backend.materialDraws==(test<3?1u:0u),"ice/fall overlay eligibility and safe fallback");
        if(test<3) require(f.backend.nativeBeforeMaterial==1 && f.backend.lastMaterial==(test==1?5.f:6.f),
                           "overlay reads actual native draw and tagged material");
        require(g.mFieldProbe.water==(test<2),"overlay support and failure accounting");
    }
    // Exercise the real command decoder and native triangle submission when
    // the enhancement is OFF. A dry room filters only the known pool.
    for (unsigned test=0; test<5; ++test) {
        Fixture f; configure(f,3);
        auto& g=f.gfx; auto& r=*g.mRdp; auto& rsp=*g.mRsp;
        rsp.modelview_matrix_stack_size=1;
        auto tex=std::make_shared<Texture>();
        tex->init->Path=test==1 ? "custom/cor/lake_hylia_great_bay_curtain/curtain_tex" :
                       test==2 ? "unrelated/pool_tex" : "scenes/shared/spot04_scene/s04_kawa_01_3C500";
        r.loaded_texture[0].raw_tex_metadata.resource=tex;
        for (unsigned i=0;i<3;++i) {
            auto& v=rsp.loaded_vertices[i];
            v.wx=i==1?60.f:0.f; v.wz=i==2?60.f:0.f; v.wy=0;
        }
        F3DGfx cmd{}; auto cursor=&cmd;
        auto packet=[&](unsigned field,unsigned flags) {
            cmd.words.w0=(unsigned(OTR_G_FIELD_GRASS)<<24)|(field<<16)|flags;
            cmd.words.w1=0; gfx_field_grass_handler_custom(&g,&cursor);
        };
        packet(7,205);
        packet(FIELD_SURFACE_POLICY,test==3?0:FIELD_ROOM_DRY);
        if(test==4) g.mFbActive=true;
        beginRun(g,true);
        g.GfxSpTri1(0,1,2,false);
        packet(8,0);
        require(f.backend.triangles==(test==0?0u:1u),"Summer authored pool native omission, no fall or offscreen removal");
        require(!g.mFieldWater.active && !g.mFieldWater.hasPolicy,"room policy closes");
    }
    // Mirror the perimeter O2R's actual translucent render state, native
    // room vs high-water actor packet, and texture metadata path.
    for (unsigned test=0;test<5;++test) {
        Fixture f; configure(f,3);
        auto& g=f.gfx; auto& r=*g.mRdp; auto& rsp=*g.mRsp;
        g.mCurDimensions.width=1280; g.mCurDimensions.height=720;
        rsp.modelview_matrix_stack_size=1;
        rsp.P_matrix[0][0]=1.3f; rsp.P_matrix[1][1]=1.73f;
        rsp.P_matrix[2][2]=rsp.P_matrix[2][3]=-1.f;
        rsp.P_matrix[3][1]=-104.f; rsp.P_matrix[3][2]=-12.f;
        r.other_mode_l=G_RM_PASS|G_RM_AA_ZB_XLU_SURF2;
        auto tex=std::make_shared<Texture>();
        tex->init->Path=test==2 ? "custom/cor/lake_hylia_splash_impact/whitewater_tex" :
                        test==3 ? "custom/cor/lake_hylia_continuous_cliff/canopy_tex" :
                                  "custom/cor/lake_hylia_continuous_cliff/waterfall_tex";
        r.loaded_texture[0].raw_tex_metadata.resource=tex;
        for (unsigned i=0;i<3;++i) {
            auto& v=rsp.loaded_vertices[i];
            v.wx=i==1?60.f:0.f;
            v.wy=test==0&&i==2?60.f:0.f;
            v.wz=test!=0&&i==2?60.f:0.f;
        }
        F3DGfx cmd{}; auto cursor=&cmd;
        auto packet=[&](unsigned field,unsigned flags) {
            cmd.words.w0=(unsigned(OTR_G_FIELD_GRASS)<<24)|(field<<16)|flags;
            cmd.words.w1=12; gfx_field_grass_handler_custom(&g,&cursor);
        };
        packet(7,205|(test==2?FIELD_SURFACE_ACTOR:0));
        packet(FIELD_SURFACE_POLICY,FIELD_ROOM_DRY|(test!=4?FIELD_ROOM_FALL:0));
        beginRun(g,true);
        g.GfxSpTri1(0,1,2,false);
        packet(8,0);
        require(f.backend.triangles==1,"perimeter/lip/spray/canopy never omitted in Summer");
        require(f.backend.materialDraws==(test<3?1u:0u),"exact perimeter room and actor impact routing");
        if(test<3) require(f.backend.lastMaterial==(test==2?5.25f:5.0625f),"perimeter and impact native-first labels");
    }
    for (unsigned test = 0; test < 5; ++test) {
        Fixture f;
        configure(f, 3);
        auto& g = f.gfx;
        auto& r = *g.mRdp;
        auto& rsp = *g.mRsp;
        g.mCurDimensions.width = 1280;
        g.mCurDimensions.height = 720;
        rsp.modelview_matrix_stack_size = 1;
        rsp.P_matrix[0][0] = 1.3f;
        rsp.P_matrix[1][1] = 1.73f;
        rsp.P_matrix[2][2] = rsp.P_matrix[2][3] = -1.f;
        rsp.P_matrix[3][2] = -12.f;
        const bool river = test < 3;
        r.other_mode_l = river ? 0x0c1849d8u : (G_RM_PASS | G_RM_AA_ZB_XLU_SURF2);
        auto tex = std::make_shared<Texture>();
        tex->init->Path = river       ? "objects/object_spot03_object/object_spot03_object_Tex_000000"
                          : test == 3 ? "custom/cor/lake_hylia_continuous_cliff/waterfall_tex"
                                      : "alt/custom/cor/lake_hylia_splash_impact/droplets_tex";
        r.loaded_texture[0].raw_tex_metadata.resource = tex;
        for (unsigned i = 0; i < 3; ++i) {
            auto& v = rsp.loaded_vertices[i];
            v.wx = i == 1 ? 80.f : 0.f;
            v.wy = i == 1 && test != 2 ? 83.4f : 0.f;
            v.wz = i == 2 ? 50.f : 0.f;
            v.color.a = i == 0 ? 0 : 255;
        }
        F3DGfx cmd{};
        auto cursor = &cmd;
        auto packet = [&](unsigned field, unsigned flags) {
            cmd.words.w0 = (unsigned(OTR_G_FIELD_GRASS) << 24) | (field << 16) | flags;
            cmd.words.w1 = 12;
            gfx_field_grass_handler_custom(&g, &cursor);
        };
        packet(7, 205 | (test == 3 ? 0 : FIELD_SURFACE_ACTOR) | (river ? FIELD_SURFACE_ONLY | FIELD_SURFACE_FALL : 0));
        packet(FIELD_SURFACE_POLICY, !river      ? FIELD_HIDE_LAKE_FALLS
                                     : test == 0 ? FIELD_RIVER_CURTAIN
                                                 : FIELD_RIVER_STREAM);
        beginRun(g, true);
        g.GfxSpTri1(0, 1, 2, false);
        g.GfxSpTri1(0, 1, 2, false);
        packet(8, 0);
        require(f.backend.triangles == (river ? 2u : 0u) && f.backend.materialDraws == (river ? 1u : 0u),
                "native River crest with one batched overlay or complete Lake omission");
        if (river) {
            require(f.backend.lakeTile == (test != 2),
                    "River curtain and steep stream share Lake froth, impact keeps native alpha");
            const float kind = test == 2 ? 5.25f : 5.125f;
            require(f.backend.replayVertices.size() == 6 && f.backend.lastMaterial == kind + 1.f / 64.f &&
                        f.backend.replayVertices[1].material == kind,
                    "River stream and crest preserve transparent and opaque vertex coverage");
        }
    }
    {
        using namespace FieldWater;
        const auto tile = CascadeTile();
        require(tile->size == 512 && tile->rg.size() == 512 * 512 * 2 && tile == CascadeTile(),
                "shared Lake Hylia master");
        Batch b;
        for (const auto path : { "scenes/shared/spot04_scene/spot04_room_0Tex_018A90",
                                 "custom/cor/kokiri_graveyard_passage/waterfall_tex",
                                 "custom/cor/lake_hylia_great_bay_curtain/curtain_tex" }) {
            require(CascadeFor(b, path, 0, 0, 0)[2] < 0.f, "custom and room curtains use the master");
        }
        for (const auto path :
             { "scenes/shared/spot09_scene/unrelated", "custom/cor/lake_hylia_continuous_cliff/waterfall_tex",
               "scenes/shared/spot04_scene/s04_kawa_01_3C500" }) {
            require(CascadeFor(b, path, 0, 0, 0) == Cascade{}, "unrelated meshes, authored perimeter, pool left alone");
        }
        const auto valley = "__OTR__@oot:alt/scenes/shared/spot09_scene/spot09_sceneTex_00F160";
        require(CascadeFor(b, valley, -1600, -2000, 0)[0] == -1030.f / 60.f &&
                    CascadeFor(b, valley, -2400, 0, 0)[0] == -2185.f / 60.f &&
                    CascadeFor(b, valley, -3000, 1200, 0)[0] == -2785.f / 60.f,
                "three Valley tiers have separate crests");
        b.actor = true;
        b.active = true;
        b.Policy(FIELD_DOMAIN_CURTAIN);
        const auto upper = CascadeFor(b, "", 80, 0, 60), lower = CascadeFor(b, "", -100, 0, 60);
        require(upper[0] == 942.f / 60.f && lower[0] < 0 && lower[3] == upper[3] && upper[3] == 74.f / 60.f,
                "translated Domain sheets retain accepted flow");
    }
    std::cout << "PASS Lake off, River crest and stream with coverage, separate Domain spillway\n";
    std::cout << "PASS exact Lake Hylia perimeter room curtain/lip, raised-water splash, Summer preservation, distant cascade class\n";
    std::cout << "PASS ice/cascade scopes, depth/alpha guards, native-first material and fallback\n";
    FieldWater::FrameProbe probe;
    for (int i=0;i<=180;++i) {
        probe.Start(); probe.mode=512; probe.water=i%2;
        probe.Note(0,2000000,100);probe.Note(1,250000,20);probe.Note(2,500000,10);
        bool ready=probe.Finish(100+i*10000000ULL,1280,720,1);
        require(ready==(i==180),"exact timing window");
    }
    require(probe.fps==100 && probe.median==10 && probe.p95==10 && probe.waterFrames==90,"field timing units");
    require(probe.CpuMS(0)==2. && probe.Calls(1)==1. && probe.Triangles(2)==10.,"CPU pass work exact timing window");
    probe.mode=514;
    require(!probe.Finish(1810000100ULL,1280,720,1) && !probe.count,"changing effect settings resets timing");
    std::cout << "PASS field water draw, fallback, pause, viewport, mixed geometry, depth, timing and reset\n";
}
#endif

#ifdef GFX_HAS_FIELD_WETNESS
static void fieldWetnessTest() {
    using FieldWetness::Material;
    for (const auto* scene : { "entra", "entra_n", "market_day", "market_night", "market_alley", "market_alley_n" }) {
        const std::string prefix = std::string("alt/scenes/shared/") + scene + "_scene/";
        require(Material(prefix + "hairal_yuka_01_33E80", 3) == 2 && !Material(prefix + "room_0Background_000370", 3) &&
                    !Material(prefix + "door", 3),
                "six Market exteriors accept paving, not painted backgrounds or doors");
    }
    {
        FieldWater::Batch batch;
        const FieldWater::ReceiverScissor full{ 0, 0, 640, 480 }, inset{ 20, 40, 600, 400 };
        batch.vertices.resize(3);
        batch.RecordReceiverScissor(0, full);
        batch.vertices.resize(6);
        batch.RecordReceiverScissor(3, full);
        batch.vertices.resize(9);
        batch.RecordReceiverScissor(6, inset);
        batch.RecordReceiverScissor(9, inset);
        batch.vertices.resize(12);
        batch.RecordReceiverScissor(9, full);
        require(batch.receiverRanges.size() == 3 && batch.receiverRanges[0].count == 6 &&
                    batch.receiverRanges[1].first == 6 && batch.receiverRanges[1].scissor == inset &&
                    batch.receiverRanges[2].first == 9 && batch.receiverRanges[2].scissor == full,
                "receiver ranges preserve native scissor changes and draw order without splitting unchanged geometry");
        batch.Reset();
        require(batch.receiverRanges.empty() && batch.vertices.empty(),
                "no receiver range survives a frame or scope reset");
    }
    {
        FieldWater::Batch batch;
        batch.Begin(2048u|205u,0,0); batch.Cove();
        require(batch.params.wetness[2]==1.f && !batch.lightMode && !batch.reflect,
                "cove refracts even in lightweight mode, without forcing reflections");
        batch.Reset(); batch.Begin(205,0,0);
        require(batch.params.wetness[2]==0.f,"no cove optics leak into the next water scope");
        batch.Begin(8192u|205u,0,0); batch.Cove();
        require(batch.params.wetness[2]==0.f,"no refraction on frozen water");
    }
    require(Material("@oot:alt/scenes/nonmq/ice_doukutu_scene/ice_doukutu_room_1Tex_00AB30_cor_clear_ice",4)==0u &&
            Material("scenes/nonmq/ice_doukutu_scene/ice_doukutu_room_1Tex_00AB30",4)==0u &&
            Material("scenes/nonmq/ice_doukutu_scene/ice_doukutu_room_0Tex_005F50",4)==6u &&
            Material("scenes/nonmq/ice_doukutu_scene/ice_doukutu_room_1Tex_005110",4)==0u &&
            Material("custom/prelude/ice_doukutu_scene/cor_wall_mist_density",4)==0u &&
            Material("@mm:scenes/nonmq/ice_doukutu_scene/ice_doukutu_room_0Tex_005F50",4)==0u,
            "authored clear floor bypasses procedural ice, no rock or mist or wrong-game bleed");
    {
        FieldWetness::Capture ice;
        ice.Begin(255,0); ice.Floor(4,0);
        struct V { float wx,wy,wz,x=0,y=0,z=0,w=1; };
        V a{0,0,0}, b{60,0,0}, c{0,60,0};
        const auto atlas = Material("@oot:alt/scenes/nonmq/ice_doukutu_scene/ice_doukutu_cor_room_3_baked_ice", 4);
        V d{ 0, 0, 60 };
        require(ice.Eligible(a, b, d, atlas) && !ice.Eligible(a, b, c, atlas), "scythe rim only, no atlas walls");
        a.wy = b.wy = d.wy = -4;
        require(ice.Eligible(a, b, d, atlas), "scythe glacial floor");
        a.wy = b.wy = d.wy = 789;
        require(!ice.Eligible(a, b, d, atlas), "no atlas ceiling");
        a.wy = b.wy = d.wy = 0;
        FieldWater::IceLayers layers;
        const uint8_t raw[16] = { 0, 115, 0, 255 };
        const uint8_t packed[8] = { 7, 192 };
        require(layers.Set(0, raw, sizeof(raw), 2, 2, true) && layers.Set(1, packed, sizeof(packed), 2, 2, false) &&
                    layers.rg[0] == 115 && layers.rg[1] == 255 && !layers.Set(0, raw, 15, 2, 2, true) &&
                    !layers.Set(1, packed, 8, 4, 4, false),
                "raw and native cavern texture channels, short/unequal pair");
        require(ice.Eligible(a,b,c,6) && !ice.Eligible(a,b,c,2) && !ice.Eligible(a,b,a,6),
                "opaque glacial room includes walls and excludes unrelated or degenerate geometry");
    }

    require(Material("__OTR__@oot:alt/scenes/shared/spot06_scene/s06_yuka_01_60F80",false)==1 &&
            Material("scenes/shared/spot06_scene/s06_iseki_01_1C600",false)==2 &&
            Material("scenes/shared/spot06_scene/s06_hatake_01_15D00",false)==3 &&
            Material("@mm:alt/scenes/nonmq/Z2_TOWN/Z2_TOWNTex_000000",true)==2,
            "known Lake Hylia materials and scoped Clock Town family");
    require(!Material("scenes/shared/spot06_scene/s06_uvwater_01_50381___Copie", false) &&
                Material("scenes/shared/spot06_scene/s06_kabe_01_26E00", false) == FieldWetness::WallFilm &&
                !Material("scenes/nonmq/Z2_BACKTOWN/Z2_BACKTOWNTex_007A40", true) &&
                !Material("objects/object_link_child/boots", true) &&
                !Material("scenes/nonmq/Z2_TOWN/Z2_TOWNTex_000000", false) &&
                !Material("scenes/nonmq/Z2_TOWN/snow_tile", true),
            "reject unrelated, snow, water, and foliage");
    require(Material("@mm:alt/scenes/nonmq/Z2_00KEIKOKU/Z2_00KEIKOKUTex_01BE50", 2) == 1 &&
                Material("scenes/nonmq/Z2_00KEIKOKU/Z2_00KEIKOKUTex_000000", 2) == FieldWetness::OutdoorUnknown &&
                Material("scenes/nonmq/Z2_BACKTOWN/Z2_BACKTOWNTex_005A40", 1) == 1 &&
                Material("@oot:scenes/shared/market_day_scene/paving", 3) == 2 &&
                !Material("@oot:scenes/shared/spot06_scene/s06_yuka_01_60F80", 2) &&
                !Material("scenes/nonmq/Z2_00KEIKOKU/water", 2),
            "both games have turf, outdoor wet-ground, and supported plaza modes");
    require(Material("scenes/shared/market_day_scene/wood_wall", 3) == FieldWetness::WallFilm &&
                Material("scenes/shared/spot04_scene/s04_yane_01", 0) == FieldWetness::RoofFilm &&
                Material("scenes/nonmq/Z2_30GYOSON/RoofTile", 2) == FieldWetness::RoofFilm &&
                !Material("scenes/nonmq/Z2_SHOP/roof_tile", 2) && !Material("scenes/nonmq/Z2_TOWN/interior/wall", 1) &&
                !Material("scenes/nonmq/Z2_TOWN/roof_glass", 1) && !Material("scenes/nonmq/Z2_TOWN/wall_banner", 1) &&
                !Material("scenes/shared/spot04_scene/roof_foliage", 0),
            "both game architecture namespaces remain scoped, nonwettable materials excluded");
    for (unsigned mode : { 0u, 1u, 2u, 3u }) {
        require(Material("custom/exterior/stone_facade", mode, true) == FieldWetness::WallFilm &&
                    Material("custom/exterior/kawara", mode, true) == FieldWetness::RoofFilm &&
                    Material("custom/exterior/masonry", mode, true) == FieldWetness::BuildingUnknown &&
                    !Material("custom/props/stone_facade", mode, true) &&
                    !Material("scenes/shared/spot04_scene/s04_kawa_01", mode, true) &&
                    !Material("custom/exterior/awning", mode, true) &&
                    !Material("custom/exterior/stone_facade", mode, false),
                "architecture-only exterior materials in both hosts");
    }
    require(Material("scenes/nonmq/Z2_31MISAKI/stone_wall", 6, true) == FieldWetness::WallFilm &&
                Material("scenes/nonmq/Z2_31MISAKI/stone_wall", 6, false) == 7u &&
                Material("scenes/nonmq/Z2_31MISAKI/roof_tile", 6, true) == FieldWetness::RoofFilm,
            "damp MM coast retains independent rain film on walls and roofs");
    {
        FieldWetness::Capture capture;
        struct V {
            float wx, wy, wz, x = 0, y = 0, z = 0, w = 1;
        };
        V a{ 0, 0, 0 }, b{ 60, 0, 0 }, c{ 0, 60, 60 };
        capture.Begin(255, 0);
        capture.Floor(1, 0);
        capture.hasCamera = true;
        capture.batch.params.eyeTime[2] = 3.f;
        capture.batch.vertices.resize((FieldWater::MaxWetTriangles - 1) * 3);
        require(capture.Eligible(a, b, c, 2), "last triangle below cap");
        capture.Add(a, b, c, 2, false, false);
        require(FieldWater::MaxWetTriangles == 65536 && capture.batch.vertices.size() == 65536 * 3 &&
                    !capture.Eligible(a, b, c, 2) && !capture.Eligible(a, b, c, FieldWetness::RoofFilm),
                "shared receiver cap remains exactly 65536 triangles across material classes");
        capture.Add(a, b, c, FieldWetness::RoofFilm, false, false);
        require(capture.batch.vertices.size() == 65536 * 3, "architecture cannot overrun bounded receiver buffer");
    }
    for (unsigned test = 0; test < 27; ++test) {
        Fixture f;
        configure(f,1);
        if (test >= 17)
            f.backend.clip = { true, false };
        auto& g=f.gfx;
        auto& r=*g.mRdp;
        auto& rsp=*g.mRsp;
        g.mCurDimensions.width=1280; g.mCurDimensions.height=720;
        rsp.modelview_matrix_stack_size=1;
        rsp.P_matrix[0][0]=1.3f; rsp.P_matrix[1][1]=1.73f;
        rsp.P_matrix[2][2]=rsp.P_matrix[2][3]=-1.f;
        rsp.P_matrix[3][1]=-104.f; rsp.P_matrix[3][2]=-12.f;
        auto texture=std::make_shared<Texture>();
        texture->init->Path = test == 3                  ? "scenes/nonmq/Z2_TOWN/water"
                              : test == 14               ? "scenes/nonmq/Z2_00KEIKOKU/Z2_00KEIKOKUTex_01BE50"
                              : test == 15               ? "scenes/shared/market_day_scene/paving"
                              : test == 16               ? "scenes/nonmq/Z2_00KEIKOKU/Z2_00KEIKOKUTex_000000"
                              : test == 20               ? "scenes/nonmq/ice_doukutu_scene/ice_doukutu_room_0Tex_005F50"
                              : test == 22               ? "scenes/nonmq/Z2_TOWN/wood_wall"
                              : test == 23 || test == 24 ? "scenes/nonmq/Z2_TOWN/roof_tile"
                              : test == 25               ? "scenes/nonmq/Z2_TOWN/skybox_roof"
                              : test == 26               ? "scenes/nonmq/Z2_SHOP/roof_tile"
                                                         : "scenes/nonmq/Z2_TOWN/Z2_TOWNTex_000000";
        r.loaded_texture[0].raw_tex_metadata.resource=texture;
        for(unsigned i=0;i<3;++i) {
            auto& v=rsp.loaded_vertices[i];
            v.wx= i==1 ? 60.f : 0.f;
            v.wz= i==2 ? 60.f : 0.f;
            v.wy=test==4 ? 500.f : test==5 && i==1 ? 90.f : 0.f;
            if (test == 21 || test == 23)
                v.wy = i == 1 ? 60.f : 0.f;
            if (test == 22) {
                v.wy = i == 2 ? 300.f : 140.f;
                v.wz = 0.f;
            }
            if (test == 24)
                v.wy = 500.f;
        }
        if (test >= 17) {
            r.viewport = { 0, 0, 640, 480 };
            r.scissor = { 0, 0, 640, 480 };
        }
        if (test == 18) {
            // Explicitly straddle the eye and near plane; CPU trivial reject
            // uses common clip bits (no near-plane bit), as native loader does.
            auto& v = rsp.loaded_vertices[0];
            v.x = 0.f;
            v.y = 0.f;
            v.z = -2.f;
            v.w = -1.f;
            v.clip_rej = 15;
            rsp.loaded_vertices[1].z = -2.f;
            rsp.loaded_vertices[1].w = 1.f;
        }
        if(test==6) r.other_mode_l |= CVG_X_ALPHA;
        if(test==7) r.other_mode_l &= ~Z_UPD;
        if(test==8) g.mFbActive=true;
        if(test==9) rsp.P_matrix[3][2]=0;
        F3DGfx command{}; auto cursor=&command;
        auto cmd=[&](unsigned field,unsigned lo,unsigned w1) {
            command.words.w0=(unsigned(OTR_G_FIELD_GRASS)<<24)|(field<<16)|(lo&65535);
            command.words.w1=w1;
            gfx_field_grass_handler_custom(&g,&cursor);
        };
        cmd(13,test==1||test==2||test==12||test==15 ? 0 : (190 | (204<<8)),120);
        if (test != 10)
            cmd(19, test == 14 || test == 16 ? 2 : test == 15 ? 3 : test == 20 ? 4 : 1, 0);
        if(test==0) {
            // Canonical material identity survives an HD payload redirect.
            const auto canonical=texture->init->Path;
            texture->init->Path="custom/hd/redirected_png";
            g.GfxDpSetTextureImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,64,canonical.c_str(),0,r.loaded_texture[0].raw_tex_metadata,nullptr);
            r.loaded_texture[0].raw_tex_metadata=r.texture_to_load.raw_tex_metadata;
            cmd(39,2,(unsigned(uint16_t(-60))<<16)|120);
            cmd(42,0,uint32_t(int32_t(-45)));
            cmd(39,256|3,(unsigned(uint16_t(240))<<16)|uint16_t(-120));
            cmd(42,1,120);
        }
        if(test==1 || test==11 || test==12 || test==15) {
            cmd(14,0,(unsigned(uint16_t(-60))<<16)|120);
            cmd(15,0,(unsigned(uint16_t(-180))<<16)|300);
            if(test!=12) cmd(16,0,0x96C8FF);
        }
        beginRun(g,true);
        g.GfxSpTri1(0,1,2,false);
        if (test == 19) {
            for (size_t n = 1; n < FieldWater::InitialWetTriangles + 1; ++n)
                g.GfxSpTri1(0, 1, 2, false);
        }
        require(f.backend.wetDraws==0,"wet surface must not replace original opaque draw");
        if (test == 17 || test == 20) {
            g.Flush();
            require(f.backend.lastNativeScissor == std::array<int, 4>{ 0, 0, 640, 480 }, "capture native full scissor");
        }
        cmd(17,0,0);
        if(test==13) g.SpReset();
        else {
            // Actor, using the same material identity for a worst-case check:
            // the capture bracket is closed, so it cannot become another receiver.
            if (test == 17 || test == 20) {
                // Later opaque actor changes scissor, but leaves viewport alone.
                r.scissor = { 0, 140, 640, 340 };
                r.viewport_or_scissor_changed = true;
                beginRun(g, true);
            }
            g.GfxSpTri1(0,1,2,false);
            if(test==11) f.backend.acceptWater=false;
            cmd(18,0,0);
        }
        if (test >= 21) {
            const bool expected = test <= 23;
            require(f.backend.wetDraws == unsigned(expected) && f.backend.wetVertices == (expected ? 3u : 0u),
                    "only eligible exterior receivers replay after opaque draw");
            if (expected) {
                const float expectedMaterial = test == 21 ? 2.f : test == 22 ? 10.f : 11.f;
                require(f.backend.wetMaterial == expectedMaterial && f.backend.receiverRanges.size() == 1 &&
                            f.backend.receiverRanges[0].scissor == FieldWater::ReceiverScissor{ 0, 0, 640, 480 },
                        "floor, above-camera wall and named roof use distinct replay classes with full scissor");
            }
            continue;
        }
        if (test >= 17) {
            if (test == 17 || test == 20) {
                require(f.backend.wetDraws == 1 && f.backend.wetVertices == 3 &&
                            f.backend.wetReplayScissor == std::array<int, 4>{ 0, 140, 640, 340 } &&
                            f.backend.receiverRanges.size() == 1 && f.backend.receiverRanges[0].first == 0 &&
                            f.backend.receiverRanges[0].count == 3 &&
                            f.backend.receiverRanges[0].scissor == FieldWater::ReceiverScissor{ 0, 0, 640, 480 },
                        "deferred replay carries the full captured terrain scissor, not the later actor rectangle");
                std::cout << "PASS " << (test == 20 ? "opaque ice" : "wetness")
                          << ": native terrain 640x480 retains captured scissor after later actor shrinks bound state "
                             "by 29.17%\n";
            } else if (test == 18) {
                require(f.backend.wetDraws == 1 && f.backend.wetVertices == 3 &&
                            f.backend.replayVertices[0].clip[3] == -1.f &&
                            f.backend.replayVertices[0].clip[2] == -1.5f && f.backend.replayVertices[1].clip[2] == -.5f,
                        "visible native receiver crossing eye/near plane is captured unmodified");
                std::cout << "PASS wetness eye/near-plane crossing reaches DX11 replay with original homogeneous W and "
                             "converted Z\n";
            } else if (test == 19) {
                require(f.backend.wetDraws == 1 && f.backend.wetVertices == (FieldWater::InitialWetTriangles + 1) * 3 &&
                            f.backend.triangles == FieldWater::InitialWetTriangles + 2 &&
                            f.backend.receiverRanges.size() == 1 &&
                            f.backend.receiverRanges[0].count == f.backend.wetVertices,
                        "dense wet capture retains eligible triangle 8193 and coalesces identical scissor");
                std::cout
                    << "PASS dense wet capture retains all 8193 eligible triangles including the old cap overflow\n";
            }
            continue;
        }
        const bool expect = test == 0 || test == 1 || test == 5 || test == 11 || test >= 14;
        require(f.backend.wetDraws==unsigned(expect) &&
                f.backend.wetVertices==(expect?3u:0u),"one bounded deferred wet pass or stock-only output");
        if(expect) {
            if(test==0) require(f.backend.wetParams.lightColor[0][3]==(-45+32770)*16+3 &&
                               f.backend.wetParams.lightColor[3][3]==(120+32770)*16+4 &&
                               f.backend.wetParams.wetness[2]==-1.f && f.backend.wetParams.wetness[3]==-2.f,
                               "actual contact height packets reach the fixed shader ABI");
            if (test >= 14)
                require(r.loaded_texture[0].raw_tex_metadata.wetSurfaceFamily == (test == 15 ? 4 : 3) &&
                            r.loaded_texture[0].raw_tex_metadata.wetSurfaceMaterial ==
                                (test == 14   ? 1
                                 : test == 16 ? FieldWetness::OutdoorUnknown
                                              : 2),
                        "late-bound material identity cached for repeated terrain triangles");
            float expectedWetTime = 6.f;
#ifdef GFX_HAS_DYNAMIC_RAIN
            // Rain and wet rings now share the interpolated frame clock.
            if (test != 1 && test != 15)
                expectedWetTime += std::clamp(g.mInterpolationT, 0.f, 1.f) * .05f;
#endif
            require(f.backend.opaqueBeforeWet == 2 &&
                        f.backend.wetMaterial == (test == 14   ? 1.f
                                                  : test == 16 ? 3.f
                                                  : test == 5  ? 11.f
                                                               : 2.f) &&
                        std::abs(f.backend.wetParams.eyeTime[3] - expectedWetTime) < 1e-6f,
                    "late pass after actor and original terrain");
            if(test==1 || test==11 || test==15)
                require(f.backend.wetParams.lightPosition[0][0]==-1.f &&
                        f.backend.wetParams.lightPosition[0][1]==3.f &&
                        f.backend.wetParams.lightPosition[0][2]==2.f &&
                        f.backend.wetParams.lightPosition[0][3]==5.f &&
                        f.backend.wetParams.lightColor[0][2]==1.f,"signed real light coordinates and color");
        }
        require(!g.mFieldWetness.open && !g.mFieldWetness.closed && g.mFieldWetness.batch.vertices.empty(),
                "reset/consume packet; no frame or actor scope leak");
        // The actual dispatcher must retain rain after opaque wet rendering,
        // including native fallback, until translucent water begins.
        const float rain = test==1 || test==2 || test==12 || test==13 || test==15 ? 0.f : .8f;
        cmd(7,205,120);
        require(std::abs(g.mFieldWater.params.wetness[1]-rain)<1e-6f,
                "translucent water receives current frame rain after wet pass");
        cmd(8,0,0);
        cmd(7,8192u|205u,120);
        require(g.mFieldWater.params.wetness[1]==0.f,"ice ignores rain");
        cmd(8,0,0);
        g.SpReset();
        cmd(7,205,121);
        require(g.mFieldWater.params.wetness[1]==0.f,"scene/frame reset removes stale rain");
        cmd(8,0,0);
        g.Flush();
    }
    std::cout << "PASS exterior wall/roof classes, slope threshold, underside and material guards, 65536 cap\n";
    std::cout << "PASS deferred wet ground: material, slope, depth, late actor snapshot, dry lights, signed packets and reset guards\n";
}
#endif

#ifdef GFX_HAS_FIELD_FOG
static void fieldFogTest() {
    for (unsigned test=0;test<14;++test) {
        Fixture f;
        configure(f,1);
        auto& g=f.gfx;
        auto& rsp=*g.mRsp;
        auto& r=*g.mRdp;
        g.mCurDimensions.width=1280; g.mCurDimensions.height=720;
        rsp.modelview_matrix_stack_size=1;
        rsp.P_matrix[0][0]=1.3f; rsp.P_matrix[1][1]=1.73f;
        rsp.P_matrix[2][2]=rsp.P_matrix[2][3]=-1.f;
        rsp.P_matrix[3][1]=-104.f; rsp.P_matrix[3][2]=test==7?0.f:-12.f;
        for (unsigned i=0;i<3;++i) {
            auto& v=rsp.loaded_vertices[i];
            v.wx=i==1?240.f:-120.f;
            v.wz=i==2?240.f:-120.f;
            v.wy=0.f;
            if (test==11 && i==1) v.wy=600.f; // steep wall
        }
        if (test==3) r.other_mode_l |= CVG_X_ALPHA;
        if (test==4) r.other_mode_l &= ~Z_UPD;
        if (test==5) g.mFbActive=true;
        F3DGfx command{}; auto cursor=&command;
        auto cmd=[&](unsigned field,unsigned lo,unsigned value) {
            command.words.w0=(unsigned(OTR_G_FIELD_GRASS)<<24)|(field<<16)|(lo&65535);
            command.words.w1=value;
            gfx_field_grass_handler_custom(&g,&cursor);
        };
        cmd(26,test==12?0:(220|(150<<8)),100);
        cmd(27,uint16_t(-15),uint16_t(-12)); // x=-.25, y=.2, z=0 (signed)
        if (test!=2) cmd(28,test==8?4:test==13?2:test==1,0x30001);
        cmd(31,0,(uint32_t(uint16_t(-60))<<16)|120);
        cmd(32,0,(uint32_t(uint16_t(-180))<<16)|300);
        cmd(33,0,0x96C8FF);
        if (test==1 || test==13) {
            cmd(34,test==13?1:0,-30);
            cmd(35,120,240);
            cmd(36,180,-120);
        }
        beginRun(g,true);
        g.GfxSpTri1(0,1,2,false);
        require(f.backend.fogDraws==0,"fog never replaces scene triangle");
        cmd(29,0,0);
        if (test==6) g.SpReset();
        // Later opaque/actor triangle must not enter closed room capture.
        g.GfxSpTri1(0,1,2,false);
        if (test==9) f.backend.acceptWater=false;
        cmd(30,0,0);
        cmd(30,0,0); // consume once even on unsupported backend
        const bool expected=test==0||test==1||test==9||test==10||test==13;
        require(f.backend.fogDraws==size_t(expected),"scope/depth/game/camera/fallback gates");
        require(f.backend.fogVertices==(expected?3u:0u),"one fullscreen primitive");
        if (expected) {
            require(f.backend.opaqueBeforeFog==2,"fog uses fully submitted scene including actor");
            require(f.backend.fogMap.size()==FieldWater::FogTile*FieldWater::FogTile,"bounded grid");
            require(f.backend.fogParams.fog[3]==(test==13?4.f:3.f) &&
                    f.backend.fogParams.eyeTime[3]==5.f,"mode and frozen native clock");
            require(f.backend.fogParams.lightPosition[0][0]==-1.f &&
                    f.backend.fogParams.lightPosition[0][1]==3.f &&
                    f.backend.fogParams.lightPosition[0][2]==2.f &&
                    f.backend.fogParams.lightPosition[0][3]==5.f &&
                    f.backend.fogParams.lightColor[0][2]==1.f,"same signed native light packet");
            bool ground=false, water=false, wake=false;
            for (const auto& c:f.backend.fogMap) {
                ground|=c[2]>0.f && c[1]<=0.f;
                water|=c[2]>0.f && c[1]>0.f;
                wake|=c[3]>0.f;
            }
            require(ground && wake && water==(test==1),"actual terrain/map, water, and actor interaction");
        }
        require(!g.mFieldFog.closed && !g.mFieldFog.open &&
                    g.mFieldFog.batch.fogGrid.empty(),"consumed fog resets per-frame raster");
        g.Flush();
    }
    // Compare the shared wake and light history directly, independently of
    // captured triangles. Repeat interpolation ticks may not advance history.
    FieldFog::Capture fog;
    auto packet=[&](unsigned tick,int x,unsigned scene) {
        fog.FrameReset();
        fog.Begin(255,tick);
        fog.Player(uint16_t(x),0);
        fog.Context(0,scene);
    };
    packet(10,-120,1);
    packet(11,-60,1);
    require(fog.sampleCount==1,"motion history measured in logic ticks");
    packet(11,-60,1);
    require(fog.sampleCount==1,"interpolation/inactive clock does not append");
    packet(12,0,1);
    require(fog.sampleCount==2,"two trail stamps");
    fog.Light(31,0,(uint32_t(uint16_t(-60))<<16)|60);
    fog.Light(32,0,180);
    require(!fog.HasLights(),"incomplete packet cannot light");
    fog.Light(33,0,0xFF6432);
    require(fog.HasLights() && fog.VertexLight({-1,0,1}).r>.4f,"local grass light falloff");
    FieldWater::Batch water;
    water.Begin(205,12,0);
    fog.CopyLights(water.params);
    require(water.params.lightPosition[0][3]==3.f,"water sees identical fog light");
    water.Begin(205,13,0);
    require(water.params.lightPosition[0][3]==0.f,"no glint leaks after toggle");
    fog.MagicPulse(255,12);
    fog.MagicPulse(255,12);
    require(fog.pulseIndex==1,"same magic event emits once");
    packet(13,0,2);
    require(fog.sampleCount==0 && !fog.HasLights() && fog.pulseIndex==0,"scene reset clears fog effects");
    packet(14,60,2);
    packet(15,120,2);
    packet(63,120,2);
    require(fog.sampleCount==0,"wake eventually decays");
    std::cout << "PASS field fog: both game scopes, real depth terrain and water, late compositing, native lights, bounded wake, pulse and off/reset guards\n";
}
#endif

#ifdef GFX_HAS_FIELD_GRASS
static void fieldGrassTest() {
    using namespace Fast::FieldGrass;
    require(IsGround("__OTR__alt/scenes/shared/spot00_scene/s00_yuka_01_78B00___Copie") &&
            IsGround("custom/prelude/spot00_scene/s00_yuka_04_85D00") &&
            IsGround("scenes/shared/spot00_scene/spot00_sceneTex_01B398"), "field materials");
    require(!IsGround("scenes/shared/spot00_scene/s00_road_01_41180") &&
            !IsGround("scenes/shared/spot00_scene/s00_kabe_01_11300") &&
            !IsGround("@mm:scenes/shared/spot00_scene/spot00_sceneTex_01B398"), "exclude roads, walls and MM");
    require(IsGround("__OTR__alt/scenes/shared/spot04_scene/s04_yuka_01r_46800") &&
            IsGround("scenes/shared/spot05_scene/sp5_yuka_01_62180") &&
            IsGround("scenes/shared/spot10_scene/s10_yuka_01r_AD00") &&
            IsGround("scenes/shared/spot04_scene/spot04_sceneTex_010618") &&
            IsGround("scenes/shared/spot10_scene/spot10_sceneTex_00FC30") &&
            IsGround("custom/prelude/spot01_scene/recipe8_tex0"), "four additional turf materials");
    require(IsGround("scenes/shared/spot02_scene/s2_yuka_01_58B00") &&
            IsGround("scenes/shared/spot02_scene/spot02_room_1Tex_00E308") &&
            IsGround("@oot:alt/scenes/shared/spot03_scene/s03_yuka_01_24A80") &&
            IsGround("scenes/shared/spot03_scene/spot03_sceneTex_009D58") &&
            IsGround("__OTR__alt/scenes/shared/spot20_scene/s20_yuka_01_67300") &&
            IsGround("scenes/shared/spot20_scene/s20_yuka_02_71B00") &&
            IsGround("scenes/shared/spot20_scene/spot20_sceneTex_00D1E0"),
            "Graveyard, Zora's River and Lon Lon Ranch turf");
    require(!IsGround("scenes/shared/spot02_scene/s02_yuka_05_11100") &&
            !IsGround("scenes/shared/spot02_scene/spot02_room_1Tex_016D88") &&
            !IsGround("scenes/shared/spot02_scene/s2_tsuchi_01_4C300") &&
            !IsGround("scenes/shared/spot03_scene/s03_yuka_02_2BD80") &&
            !IsGround("scenes/shared/spot03_scene/s03_yuka_03_2F280") &&
            !IsGround("scenes/shared/spot03_scene/spot03_sceneTex_008D58") &&
            !IsGround("scenes/shared/spot20_scene/s20_road_01_45100") &&
            !IsGround("scenes/shared/spot20_scene/s20_road_02_4F900") &&
            !IsGround("@mm:scenes/shared/spot20_scene/s20_yuka_01_67300"),
            "exclude grave paths, river stone, water, ranch track and MM");
    require(!IsGround("scenes/shared/spot10_scene/sp10_yuka_02_45380") &&
            !IsGround("scenes/shared/spot01_scene/s01_yuka_02_83100") &&
            !IsGround("scenes/shared/spot05_scene/spot05_sceneTex_011360") &&
            !IsGround("scenes/shared/spot04_scene/s04_kawa_01_3C500"), "exclude dirt, mixed edges and water");
    require(IsGround("scenes/shared/spot06_scene/s06_yuka_01_60F80") &&
            IsGround("__OTR__@oot:alt/scenes/shared/spot06_scene/s06_yama_01_55780") &&
            IsGround("scenes/shared/spot06_scene/spot06_sceneTex_0184B8") &&
            IsGround("alt/scenes/shared/spot06_scene/spot06_sceneTex_018CB8"),
            "Lake Hylia reviewed terrain");
    require(!IsGround("scenes/shared/spot06_scene/s06_yuka_02_6B780") &&
            !IsGround("scenes/shared/spot06_scene/s06_hatake_01_15D00") &&
            !IsGround("scenes/shared/spot06_scene/spot06_sceneTex_00C2B8") &&
            !IsGround("scenes/shared/spot06_scene/spot06_sceneTex_010EB8") &&
            !IsGround("scenes/shared/spot06_scene/spot06_sceneTex_0170B8") &&
            !IsGround("@mm:scenes/shared/spot06_scene/s06_yuka_01_60F80"),
            "Lake Hylia excludes mixed atlases, sand, stone, water and MM");
    const auto termina="scenes/nonmq/Z2_00KEIKOKU/Z2_00KEIKOKUTex_01BE50";
    require(IsGround(termina,true) && !IsGround(termina) &&
            IsGround("__OTR__@mm:alt/scenes/nonmq/Z2_00KEIKOKU_scene/Z2_00KEIKOKUTex_01BE50",true) &&
            IsGround("scenes/nonmq/Z2_BACKTOWN/Z2_BACKTOWNTex_005A40",true) &&
            !IsGround("scenes/nonmq/Z2_00KEIKOKU/Z2_00KEIKOKUTex_034098",true) &&
            !IsGround("scenes/nonmq/Z2_00KEIKOKU/Z2_00KEIKOKUTex_021650",true) &&
            !IsGround("@oot:scenes/nonmq/Z2_00KEIKOKU/Z2_00KEIKOKUTex_01BE50",true),
            "MM canonical turf and alias; exclude detail, canopy and other game");
    {
        Meadow meadow;
        meadow.Command(20u<<16,73);
        meadow.Command(0,20);
        require(meadow.scene==73 && !meadow.IsMM(),"full OoT scene ID");
        meadow.trail.count=2;
        meadow.Command(20u<<16|1u,73);
        meadow.Command(0,21);
        require(meadow.scene==0x10049 && meadow.IsMM() && meadow.trail.count==0,"cross-game trail reset");
        meadow.trail.count=2;
        meadow.Command(20u<<16|1u,73);
        meadow.Command(0,22);
        require(meadow.trail.count==2,"same scene preserves contact history");
        meadow.Command(20u<<16|1u,137);
        meadow.Command(0,23);
        require(meadow.trail.count==0,"full scene ID prevents 6-bit alias");
    }
    for (int tier=1; tier<=3; ++tier) {
        Fixture f;
        configure(f,1);
        auto& g=f.gfx;
        auto& rsp=*g.mRsp;
        auto& r=*g.mRdp;
        g.mCurDimensions.width=1280;
        g.mCurDimensions.height=720;
        rsp.modelview_matrix_stack_size=1;
        rsp.P_matrix[0][0]=1.3f;
        rsp.P_matrix[1][1]=1.73f;
        rsp.P_matrix[2][2]=rsp.P_matrix[2][3]=-1;
        rsp.P_matrix[3][1]=-104;
        auto& loaded=r.loaded_texture[0];
        auto texture=std::make_shared<Texture>();
        loaded.raw_tex_metadata.resource=texture;
        F3DGfx cmd{};
        auto cursor=&cmd;
        auto command=[&](unsigned slot, unsigned lo, unsigned value) {
            cmd.words.w0=(unsigned(OTR_G_FIELD_GRASS)<<24)|(slot<<16)|(lo&65535);
            cmd.words.w1=value;
            gfx_field_grass_handler_custom(&g,&cursor);
        };
        auto frame=[&](const char* path,uint32_t tick, bool paused=false, unsigned distant=0, unsigned season=0, bool mm=false) {
            if (mm) command(20,1,73);
            command(0,tier|(14<<2)|(season<<7)|(unsigned(paused)<<9),tick);
            command(1,0,60<<16);
            for (int j=2;j<=4;++j) command(j,-12,65536-150);
            command(5,205,distant);
            if (mm) {
                command(FIELD_GRASS_CONTEXT, 0xff03, 1u << 21);
                require(g.mFieldGrass.hasCoverContext && g.mFieldGrass.coverContext.rooms == 0xff03 &&
                        g.mFieldGrass.coverContext.environment == (1u << 21), "MM grass context dispatch");
            }
            require(g.mFieldGrass.active && g.mFieldGrass.input.player.z<0, "signed world packet");
            texture->init->Path="redirected/field.png";
            g.GfxDpSetTextureImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,64,path,0,loaded.raw_tex_metadata,nullptr);
            loaded.raw_tex_metadata=r.texture_to_load.raw_tex_metadata;
            auto v=rsp.loaded_vertices;
            v[0].wx=-3600; v[0].wy=0; v[0].wz=0;
            v[1].wx=3600; v[1].wy=0; v[1].wz=0;
            v[2].wx=0; v[2].wy=0; v[2].wz=-3600;
            beginRun(g,true);
            g.GfxSpTri1(0,1,2,false);
            g.Flush();
            f.backend.output.clear();
            f.backend.events.clear();
            f.backend.triangles=0;
            command(6,0,0);
            require(!g.mFieldGrass.active && !g.mTriangleState.valid, "no prepared state leaks");
            require(f.backend.output.size()==f.backend.triangles*21, "RGB-only stride");
            require(f.backend.triangles<=size_t(g.mFieldGrass.Budget()), "bounded submissions");
            for (size_t j=0; j<f.backend.events.size(); j+=2)
                if (f.backend.events[j]==12)
                    require(f.backend.events[j+1]<=TRIANGLE_BATCH_MAX_TRIANGLES*3*VBO_MAX_FLOATS_PER_VERTEX,
                            "device float allocation");
            return f.backend.output;
        };
        auto path="alt/scenes/shared/spot00_scene/s00_yuka_01_78B00___Copie";
        require(frame("scenes/shared/spot00_scene/s00_road_01_41180",20).empty(), "road stays clear");
        auto grass=frame(path,21);
        require(!grass.empty() && g.mRenderingState.depth_test_and_mask==3 && !g.mRenderingState.alpha_blend,
                "grass emits opaque, depth-writing geometry");
        require(std::all_of(grass.begin(),grass.end(),[](uint32_t bits) {
            float value;
            std::memcpy(&value,&bits,sizeof(value));
            return std::isfinite(value);
        }), "finite clip coordinates");
#ifdef GFX_HAS_MODEL_OPACITY
        require(f.backend.active && f.backend.active->features.numInputs==1 &&
                !f.backend.active->features.opt_alpha && !f.backend.active->features.usedTextures[0],
                "packed RGB shader matches the submitted vertex format");
#endif
        require(frame(path,21)==grass, "same tick is deterministic");
        const float originalInterpolation=g.mInterpolationT;
        for (unsigned season=1;season<=3;++season) {
            const auto variant=frame(path,21,false,0,season);
            require(!variant.empty() && variant!=grass, "each seasonal cover has distinct geometry");
            require(std::all_of(variant.begin(),variant.end(),[](uint32_t bits) {
                float value;
                std::memcpy(&value,&bits,sizeof(value));
                return std::isfinite(value);
            }), "seasonal cover emits finite coordinates and colors");
            require(variant==frame(path,21,false,0,season), "seasonal ground cover is spatially deterministic");
            require(frame("scenes/shared/spot00_scene/s00_road_01_41180",21,false,0,season).empty(),
                    "seasonal cover respects material boundaries");
            require(frame(path,22,false,0,season)!=variant,"seasonal animation advances");
            const auto frozen=frame(path,23,true,0,season);
            g.mInterpolationT=.7f;
            require(frame(path,23,true,0,season)==frozen,"seasonal cover pauses");
            g.mInterpolationT=originalInterpolation;
        }
        // The accepted white winter grass still uses its ordinary two-layer
        // rendering and the Hyrule Field optional distant cover.
        const auto winterNear=frame(path,30,false,0,2);
        const auto winterFar=frame(path,30,false,1,2);
        require(winterFar.size()>winterNear.size() &&
                std::equal(winterNear.begin(),winterNear.end(),winterFar.begin()),
                "winter retains original near stream and distant grass");
        // Restore the same two input samples as the original reference.
        frame("scenes/shared/spot00_scene/s00_road_01_41180",20);
        require(frame(path,21)==grass, "switching season restores original summer stream");
        require(frame("alt/scenes/shared/spot06_scene/s06_yuka_01_60F80",21)==grass &&
                frame("scenes/shared/spot06_scene/spot06_sceneTex_0184B8",21)==grass,
                "Lake Hylia native and replaced turf submits the same grass");
        require(frame("scenes/shared/spot06_scene/s06_yuka_02_6B780",21).empty() &&
                frame("scenes/shared/spot06_scene/spot06_sceneTex_0170B8",21).empty(),
                "Lake Hylia mixed ground and water remain clear");
        auto light=frame(path,21,false,1);
        auto dense=frame(path,21,false,2);
        require(light.size()>grass.size() && dense.size()>light.size(), "both distant layers increase coverage");
        require(std::equal(grass.begin(),grass.end(),light.begin()) &&
                std::equal(grass.begin(),grass.end(),dense.begin()), "whole R2 vertex stream stays byte-identical");
        require(light==frame(path,21,false,1), "distant layer is deterministic");
        require(frame(path,21)==grass, "R2 restored when distant layer is disabled");
        require(frame(path,22)!=grass, "wind advances");
        g.mInterpolationT=.1f;
        auto paused=frame(path,23,true);
        g.mInterpolationT=.7f;
        require(frame(path,23,true)==paused,"paused wind and player");
        require(frame("unrelated",24,false,1).empty(), "no stale near or distant geometry");
        for(unsigned season=0;season<4;++season) {
            const auto oot=frame(path,40,false,0,season);
            const auto mm=frame(termina,40,false,0,season,true);
            require(!mm.empty() && mm==oot && g.mFieldGrass.IsMM(),
                    "same exact seasonal vertex stream in both games");
            require(frame(path,40,false,0,season,true).empty(),"MM cannot capture OoT terrain");
        }
        r.other_mode_l &= ~Z_UPD;
        require(frame(termina,41,false,0,0,true).empty(),"MM never covers non-depth-writing geometry");
        r.other_mode_l |= Z_UPD;
        if (tier==1) {
            // Exact Kokiri archive decal render mode 0xc8104f50: blended,
            // depth compare enabled, depth write disabled. Use the canonical
            // request even with a replacement resource's redirected InitData.
            configure(f,1);
            command(20,0,85);
            command(0,1|(14<<2),42);
            command(1,0,60<<16);
            for (int j=2;j<=4;++j) command(j,0,0);
            command(5,205,0);
            texture->init->Path="redirected/field.png";
            auto v=rsp.loaded_vertices;
            v[0].wx=-600; v[0].wy=0; v[0].wz=0;
            v[1].wx=600; v[1].wy=0; v[1].wz=0;
            v[2].wx=0; v[2].wy=0; v[2].wz=-600;
            auto drawMaterial=[&](const char* requested) {
                g.GfxDpSetTextureImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,64,requested,0,loaded.raw_tex_metadata,nullptr);
                loaded.raw_tex_metadata=r.texture_to_load.raw_tex_metadata;
                beginRun(g,true);
                g.GfxSpTri1(0,1,2,false);
                g.Flush();
            };
            drawMaterial("scenes/shared/spot04_scene/s04_yuka_01r_46800");
            command(FIELD_GRASS_WAIT_ROAD,0,0);
            require(!g.mFieldGrass.active && g.mFieldGrass.waitingForRoad,
                    "Kokiri opaque turf waits for both room passes");
            command(FIELD_GRASS_ROAD_BEGIN,0,0);
            r.other_mode_l=0xc8104f50;
            drawMaterial("alt/scenes/shared/spot04_scene/spot04_sceneTex_00F218");
            require(g.mTriangleState.use_alpha && !(r.other_mode_l&Z_UPD) &&
                    g.mFieldGrass.KokiriRoadExcluded({0,0,-2}),
                    "actual alpha/depth-compare road draw masks opaque turf");
            command(FIELD_GRASS_ROAD_END,0,0);
            require(!g.mFieldGrass.active && !g.mFieldGrass.roadOnly && !g.mFieldGrass.waitingForRoad,
                    "Kokiri mask closes exactly once");
            r.other_mode_l=Z_CMP|Z_UPD;
            std::puts("PASS Kokiri translucent road receiver: actual render mode, canonical alias and deferred generation");
        }
        command(0,0,0);
        command(5,0,0);
        require(!g.mFieldGrass.active,"interrupted field command");
        g.SpReset();
        require(!g.mFieldGrass.active,"scene reset");
    }
    Trail trail;
    Sample s{};
    s.feet[0]=s.feet[1]={10,10,10};
    for (unsigned i=0;i<=32;++i) {
        s.tick=i;
        s.player.x=(float(i)-8)*.12f;
        trail.Push(s);
        V bend=trail.Bend({0,0,.10f},s,1);
        if (i==8) require(bend.y>.9f && bend.z>0,"outward footpath pressure");
        if (i==32) require(std::abs(bend.y)<.1f,"damped recovery");
    }
    s.tick++;
    s.player.z=9;
    trail.Push(s);
    require(trail.count==1,"no streak from a warp");
    std::cout<<"PASS field grass materials, draw packet, tier budgets, replay, trail and reset\n";
}
#endif

#ifdef GFX_HAS_DYNAMIC_SKY_REPAIR
static void fieldSkyDispatchTest() {
    Fixture f;
    configure(f, 1);
    auto& g = f.gfx;
    auto& rsp = *g.mRsp;
    auto& r = *g.mRdp;
    g.mCurDimensions.width = 1280;
    g.mCurDimensions.height = 720;
    r.viewport = { 0, 0, 1280, 720 };
    rsp.P_matrix[0][0] = 1.3f;
    rsp.P_matrix[1][1] = 1.73f;
    rsp.P_matrix[2][2] = rsp.P_matrix[2][3] = -1.f;
    rsp.P_matrix[3][2] = -12.f;
    auto packet = [](unsigned field, unsigned low, uint32_t value) {
        F3DGfx cmd{};
        cmd.words.w0 = (unsigned(OTR_G_FIELD_GRASS) << 24) | (field << 16) | (low & 65535u);
        cmd.words.w1 = value;
        return cmd;
    };
    auto sky = [&](bool mm, bool backendSuccess) {
        f.backend.acceptWater = backendSuccess;
        F3DGfx packets[] = {
            packet(FIELD_SKY_DRAW, FieldSkyHost_Flags(220, 1, mm, 0), 123),
            packet(FIELD_SKY_COLOR, 0, 0xCCE6FFu),
        };
        auto* cursor = packets;
        gfx_field_grass_handler_custom(&g, &cursor);
        require(cursor == packets + 1, "sky command consumes its color packet");
        require(f.backend.skyParams.wetness[0] == 220.f / 255.f &&
                    f.backend.skyParams.wetness[3] == float(mm),
                "sky packet preserves overcast and host identity");
    };
    auto overlay = [&](unsigned field, unsigned op, bool branch = false) {
        F3DGfx packets[] = { packet(field, 0, 0), {} };
        packets[1].words.w0 = (unsigned(uint8_t(op)) << 24) | (branch ? (1u << 16) : 0u);
        auto* cursor = packets;
        gfx_field_grass_handler_custom(&g, &cursor);
        return cursor == packets + 1;
    };
    sky(false, true);
    require(overlay(FIELD_SKY_NATIVE_MOON, F3DEX2_G_DL), "OoT replaces native moon on success");
    require(overlay(FIELD_SKY_NATIVE_FILTER, RDP_G_FILLRECT), "OoT skips only the later native fog fill");
    require(!overlay(FIELD_SKY_NATIVE_FILTER, RDP_G_FILLRECT), "fog skip is consumed once");
    require(!overlay(FIELD_SKY_NATIVE_STARS, F3DEX2_G_DL), "OoT does not own MM star DL");
    sky(true, true);
    require(!overlay(FIELD_SKY_NATIVE_MOON, F3DEX2_G_DL), "MM retains native moon");
    require(overlay(FIELD_SKY_NATIVE_STARS, F3DEX2_G_DL), "MM replaces static native stars on success");
    require(overlay(FIELD_SKY_NATIVE_FILTER, F3DEX2_G_DL), "MM skips its native fog DL");
    sky(false, false);
    require(!overlay(FIELD_SKY_NATIVE_MOON, F3DEX2_G_DL) &&
                !overlay(FIELD_SKY_NATIVE_FILTER, RDP_G_FILLRECT),
            "failed sky draw preserves native moon and fog");
    sky(true, false);
    require(!overlay(FIELD_SKY_NATIVE_STARS, F3DEX2_G_DL) &&
                !overlay(FIELD_SKY_NATIVE_FILTER, F3DEX2_G_DL),
            "failed MM sky draw preserves native stars and fog");
    sky(true, true);
    require(!overlay(FIELD_SKY_NATIVE_FILTER, F3DEX2_G_DL, true), "never skip a branch display list");
    require(!overlay(FIELD_SKY_NATIVE_FILTER, F3DEX2_G_DL), "malformed marker cannot leak to a later draw");
    require(f.backend.skyDraws == 5, "all sky packets reached the actual draw backend");
    std::cout << "PASS dynamic sky dispatch: overcast packets, both hosts, successful overlay replacement and failure fallback\n";
}
#endif

#ifdef GFX_HAS_WORLD_CAPTURE_TEST
static void worldCaptureTest() {
    Fixture f;
    auto& gfx = f.gfx;
    auto& rsp = *gfx.mRsp;
    rsp.modelview_matrix_stack_size = 1;
    auto& mv = rsp.modelview_matrix_stack[0];
    mv[0][0] = 2;
    mv[1][1] = -1;
    mv[2][2] = 3;
    mv[3][0] = 4;
    mv[3][1] = 5;
    mv[3][2] = 6;
    rsp.current_num_lights = 1;
    F3DVtx v{};
    v.v.ob[0] = 2;
    v.v.ob[1] = 3;
    v.v.ob[2] = -4;
    for (int mask = 0; mask < 8; ++mask) {
        rsp.geometry_mode = G_LIGHTING | ((mask & 1) ? G_LIGHTING_POSITIONAL : 0);
        gfx.mFieldGrass.active = (mask & 2) != 0;
        gfx.mRdp->toon = (mask & 4) != 0;
        auto& dst = rsp.loaded_vertices[0];
        dst.wx = dst.wy = dst.wz = 55;
        gfx.GfxSpVertex(1, 0, &v);
        require((mask & 6) ? dst.wx == 8 && dst.wy == 2 && dst.wz == -6
                           : dst.wx == 55 && dst.wy == 55 && dst.wz == 55, "world capture scope/position");
    }
    F3DGfx cmd{};
    F3DGfx* cursor = &cmd;
    cmd.words.w0 = 0x4DFF7F00;
    cmd.words.w1 = 0x1280FF;
    gfx_set_toon_key_handler_custom(&gfx, &cursor);
    require(rsp.toon_key_valid && rsp.lights_changed && rsp.toon_key_dir[0] == -1.f/127.f, "first key");
    rsp.lights_changed = false;
    gfx.mIndexedVertexMask = 1;
    gfx_set_toon_key_handler_custom(&gfx, &cursor);
    require(!rsp.lights_changed && gfx.mIndexedVertexMask == 1, "identical key retains batch");
    rsp.lights_changed = true;
    gfx_set_toon_key_handler_custom(&gfx, &cursor);
    require(gfx.mIndexedVertexMask == 0, "ambient change separates batch");
    gfx.mIndexedVertexMask = 1;
    rsp.lights_changed = false;
    cmd.words.w1 ^= 1;
    gfx_set_toon_key_handler_custom(&gfx, &cursor);
    require(rsp.lights_changed && gfx.mIndexedVertexMask == 0, "changed key separates batch");
}
#endif

int main(int argc, char** argv) {
    bool reference = false, bench = false, indexBench = false;
    for (int i = 1; i < argc; ++i) {
        reference |= std::string(argv[i]) == "--reference";
        bench |= std::string(argv[i]) == "--benchmark";
        indexBench |= std::string(argv[i]) == "--index-benchmark";
    }
#ifdef GFX_HAS_WORLD_CAPTURE_TEST
    if (!reference) worldCaptureTest();
#endif
    if (bench) { benchmark(); commandBenchmark(); return 0; }
    if (indexBench) { indexedBenchmark(); return 0; }
#ifdef GFX_HAS_FIELD_GRASS
    if (!reference) fieldGrassTest();
#ifdef GFX_HAS_FIELD_WATER
    if (!reference) fieldWaterTest();
#ifdef GFX_HAS_FIELD_WETNESS
    if (!reference) fieldWetnessTest();
#endif
#ifdef GFX_HAS_FIELD_FOG
    if (!reference) fieldFogTest();
#endif
#endif
#endif
#ifdef GFX_HAS_DYNAMIC_SKY_REPAIR
    if (!reference) fieldSkyDispatchTest();
#endif
    if (!reference) indexedSubmissionTest();
#ifdef GFX_HAS_MEDALLION_EYES
    if (!reference) medallionEyeFlamesTest();
#endif
#ifdef GFX_HAS_INDEXED_TRIANGLES
    if (!reference) { indexedBoundariesTest(); indexedEquivalenceTest(); indexedSpecialCasesTest(); }
#endif
#ifdef GFX_HAS_MODEL_OPACITY
    if (!reference) modelOpacityTest();
#endif
#ifdef GFX_HAS_SHADOW_EYE
    if (!reference) shadowEyeTest();
#endif
#ifdef GFX_HAS_HYDROMANCER
    if (!reference) medallionFrameTest();
    if (!reference) hydromancerTest();
#endif
#ifdef GFX_HAS_LUMINARY
    if (!reference) luminaryTest();
#endif
#ifdef GFX_HAS_SOULWEAVER
    if (!reference) soulweaverTest();
#endif
#ifdef GFX_HAS_ZEPHYR
    if (!reference) zephyrTest();
#endif
#ifdef GFX_HAS_NIGHTSTALKER
    if (!reference) nightstalkerTest();
#endif
#ifdef GFX_HAS_PYREBORN
    if (!reference) pyrebornTest();
#endif
    if (!reference) {
        grayscaleBrightnessTest();
        forestTintTraceTest();
    }
    if (!reference) { dispatchContextTest(); packedVertexReuseTest(); packedFlushAndBoundaryTest(); }
    if (!reference) reuseTest();
#ifdef HAS_PRELUDE_MATERIAL_BINDING_REUSE
    if (!reference) materialBindingReuseTest();
#endif
    equivalenceTest();
    literalVertexTest();
    if (!reference) { dispatchTest(); sharedSamplerTest(); frameResetTest(); lodInputTest(); }
}
