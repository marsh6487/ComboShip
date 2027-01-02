#define NOMINMAX

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#ifndef _WIN32
#include <dlfcn.h>
#endif

#include "fast/MedallionField.h"
#include "fast/FieldIceStrata.h"
#include "fast/FieldSky.h"
#include "fast/FieldCascade.h"
#include <any>
#include <array>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <list>
#include <stack>
#include "fast/resource/type/Light.h"
#include "fast/resource/type/DisplayList.h"
#include "fast/resource/type/Vertex.h"

#ifndef _LANGUAGE_C
#define _LANGUAGE_C
#endif
#include "fast/debug/GfxDebugger.h"
#include "fast/types.h"
#include <string>

#include "fast/interpreter.h"
#include "fast/shadow_eye_material.h"
#include "fast/lus_gbi.h"
#include "fast/backends/gfx_window_manager_api.h"
#include "fast/backends/gfx_rendering_api.h"

#include "ship/window/gui/Gui.h"
#include "ship/resource/ResourceManager.h"
#include "ship/resource/CrossRMRegistry.h"
#include "ship/utils/Utils.h"
#include "ship/Context.h"
#include "ship/config/ConsoleVariable.h"
#include "libultraship/bridge/resourcebridge.h"
#include "libultraship/bridge/consolevariablebridge.h"

#include "libultraship/libultra/os.h"

#include <spdlog/fmt/fmt.h>

#ifdef _WIN32
#include <windows.h>
#endif

std::stack<std::string> currentDir;

#define SEG_ADDR(seg, addr) (addr | (seg << 24) | 1)
#define SUPPORT_CHECK(x) assert(x)

// SCALE_M_N: upscale/downscale M-bit integer to N-bit
#define SCALE_5_8(VAL_) (((VAL_)*0xFF) / 0x1F)
#define SCALE_8_5(VAL_) ((((VAL_) + 4) * 0x1F) / 0xFF)
#define SCALE_4_8(VAL_) ((VAL_)*0x11)
#define SCALE_8_4(VAL_) ((VAL_) / 0x11)
#define SCALE_3_8(VAL_) ((VAL_)*0x24)
#define SCALE_8_3(VAL_) ((VAL_) / 0x24)

// Based off the current set native dimensions or active framebuffer
#define HALF_SCREEN_WIDTH(activeFb) ((mFbActive ? activeFb->second.orig_width : mNativeDimensions.width) / 2)
#define HALF_SCREEN_HEIGHT(activeFb) ((mFbActive ? activeFb->second.orig_height : mNativeDimensions.height) / 2)

// Ratios for current window dimensions or active framebuffer scaled size
#define RATIO_X(activeFb, dims) \
    ((mFbActive ? activeFb->second.applied_width : dims.width) / (2.0f * HALF_SCREEN_WIDTH(activeFb)))
#define RATIO_Y(activeFb, dims) \
    ((mFbActive ? activeFb->second.applied_height : dims.height) / (2.0f * HALF_SCREEN_HEIGHT(activeFb)))

#define TEXTURE_CACHE_MAX_SIZE 8192 // SOH [Unbound] was 1024

namespace Fast {

static UcodeHandlers ucode_handler_index = ucode_f3dex2;

const static uint32_t f3dex2AttrHandler[] = {
    F3DEX2_G_MTX_PROJECTION, F3DEX2_G_MTX_LOAD,  F3DEX2_G_MTX_PUSH,  F3DEX_G_MTX_NOPUSH,
    F3DEX2_G_CULL_FRONT,     F3DEX2_G_CULL_BACK, F3DEX2_G_CULL_BOTH,
};

const static uint32_t f3dexAttrHandler[] = { F3DEX_G_MTX_PROJECTION, F3DEX_G_MTX_LOAD,   F3DEX_G_MTX_PUSH,
                                             F3DEX_G_MTX_NOPUSH,     F3DEX_G_CULL_FRONT, F3DEX_G_CULL_BACK,
                                             F3DEX_G_CULL_BOTH };

static constexpr std::array ucode_attr_handlers = {
    &f3dexAttrHandler,  // ucode_f3db
    &f3dexAttrHandler,  // ucode_f3d
    &f3dexAttrHandler,  // ucode_f3dex
    &f3dexAttrHandler,  // ucode_f3exb
    &f3dex2AttrHandler, // ucode_f3ex2
    &f3dex2AttrHandler, // ucode_s2dex
};

static uint32_t get_attr(Attribute attr) {
    const auto ucode_map = ucode_attr_handlers[ucode_handler_index];
    // assert(ucode_map->contains(attr) && "Attribute not found in the current ucode handler");
    return (*ucode_map)[attr];
}

static std::string GetPathWithoutFileName(char* filePath) {
    size_t len = strlen(filePath);

    for (size_t i = len - 1; (long)i >= 0; i--) {
        if (filePath[i] == '/' || filePath[i] == '\\') {
            return std::string(filePath).substr(0, i);
        }
    }

    return filePath;
}

// ComboShip: cross-game resource routing. A "@<game>:" marker after "__OTR__" in a DL path routes
// that DL — and everything it references (textures/vtx/sub-DLs, by path OR hash) — to the named
// game's ResourceManager. Both games' archives share one path namespace ("__OTR__objects/..."
// exists in soh.o2r AND mm.o2r with different data), so resolving an MM path through the active
// (OOT) RM would return the wrong asset or null; per-game RMs stay resident, so routing by name is
// safe. The override is scoped to the routed DL by exec-stack depth: pushed in
// gfx_dl_otr_filepath_handler_custom on entry, popped in gfx_end_dl_handler_common when
// g_exec_stack unwinds to/below the push depth.
// Only the FILEPATH DL handler recognizes the marker; hash-form outer DLs aren't routed directly
// (they inherit an already-pushed override for sub-DLs, which suffices today).
struct CrossRMOverride {
    std::shared_ptr<Ship::ResourceManager> rm;
    size_t execDepthAtPush;
};
static std::vector<CrossRMOverride> g_crossRMStack;

// ComboShip: G_COMBO_RM_PUSH/POP bracket entries use this sentinel depth. The ENDDL unwind loop
// must explicitly exclude sentinel entries (`size() <= SIZE_MAX` is always true — see
// gfx_end_dl_handler_common); with the exclusion, only an explicit G_COMBO_RM_POP (or the
// frame-start clear) removes a bracket. Brackets exist because skeletal draws submit limb DLs as
// raw Gfx* pointers (no "__OTR__@game:" path marker, so no override is pushed) whose inner
// hash/path refs would otherwise resolve against the wrong game's RM. Host code scopes such spans
// with PUSH("mm") ... raw submissions ... POP.
// Assumes brackets come only from host game code at top-of-DL level, never inside extracted
// resources: a bracket pushed inside a routed DL would sit above the routed entry and stop the
// ENDDL unwind loop early, leaking the routed entry until the frame-start clear().
static constexpr size_t kBracketSentinel = SIZE_MAX;
// Balances POP against PUSHes that were skipped (unknown game name): each skipped PUSH increments,
// the matching POP decrements instead of popping a real entry. Reset wherever g_crossRMStack is
// cleared (GfxExecStack::start()/stop()).
static int g_skippedBracketPushes = 0;

static std::shared_ptr<Ship::ResourceManager> ActiveResMgr() {
    if (!g_crossRMStack.empty()) {
        return g_crossRMStack.back().rm;
    }
    return Ship::Context::GetRawInstance()->GetResourceManager();
}

constexpr size_t MAX_TRI_BUFFER = TRIANGLE_BATCH_MAX_TRIANGLES;

Interpreter::Interpreter() {
    mRsp = new RSP();
    mRdp = new RDP();
    // SOH [Enhancement] Sized by VBO_MAX_FLOATS_PER_VERTEX so there is room for the toon normal attribute.
    mBufVbo = new float[MAX_TRI_BUFFER * (VBO_MAX_FLOATS_PER_VERTEX * 3)];
}

Interpreter::~Interpreter() {
    delete mRsp;
    delete mRdp;
    delete[] mBufVbo;
}

static std::weak_ptr<Interpreter> mInstance;
// Set a cached pointer to the instance so we don't need to go through the window every time
void GfxSetInstance(std::shared_ptr<Interpreter> gfx) {
    mInstance = gfx;
}

// N64 prim_depth is 15-bit (0 near, 0x7FFF far).
static constexpr float N64_PRIM_DEPTH_MAX = 32767.0f;

void Interpreter::Flush() {
    mTriangleState.packedVertexMask = 0;
    mIndexedVertexMask = 0;
    if (mBufVboLen > 0) {
        RenderOperationScope timing(&mRenderCost, RenderCostOperation::DriverDraw);
        if (mRenderCost.Active()) {
            mRenderCost.MutableReport().submittedTriangles += mBufVboNumTris;
        }
        mRapi->SetCurrentPrimDepth((float)mRdp->prim_depth / N64_PRIM_DEPTH_MAX);
        mRapi->SetCurrentModelOpacity(CurrentModelOpacity());
        // SOH [Enhancement] Push the dominant toon light for this batch. The backend only consumes it
        // when the bound shader is a toon variant, so it is a no-op for ordinary draws.
        mRapi->SetToonLighting(mRsp->toon_light_dir, mRsp->toon_light_color, mRsp->toon_ambient);
        // With no reused vertices the records already form the exact expanded
        // stream. Avoid an extra index upload/map when it cannot save anything.
        const bool matching = !mFieldWater.vertices.empty() &&
                              mFieldWater.vertices.size() == 3 * mBufVboNumTris;
        const bool overlay = matching && mFieldWater.OverlayMode();
        auto drawWater = [&]() {
            const bool measuring=mFieldProbe.Measuring();
            const uint64_t start=measuring ? RenderCostNow() : 0;
            const bool drawn=mRapi->DrawFieldWater(mFieldWater);
            if (measuring) mFieldProbe.Note(1,RenderCostNow()-start,mFieldWater.vertices.size()/3);
            return drawn;
        };
        const bool waterDrawn = matching && !overlay && drawWater();
        if (waterDrawn) mFieldProbe.water = true;
        if (!waterDrawn && mBufUsesIndices && mBufIndexedVertices < mBufIndexLen) {
            mRapi->DrawIndexedTriangles(mBufVbo, mBufVboLen, mBufIndices, mBufIndexLen, mBufVertexStride);
        } else if (!waterDrawn) {
            mRapi->DrawTriangles(mBufVbo, mBufVboLen, mBufVboNumTris);
        }
        if (overlay) {
            // Native color AND depth are already written. The private material
            // pass reads this completed surface and augments it with no depth
            // writes. Failure therefore leaves the original draw untouched.
            const bool lite = mFieldWater.lightMode;
            mFieldWater.lightMode = false; // ice/falls require the scene snapshot
            // The cascade borrows the ice sampler for this draw only.
            const bool cascade = mFieldWater.shelter.origin[2] < 0.f;
            auto layers = cascade ? FieldWater::CascadeTile() : nullptr;
            if (cascade)
                layers.swap(mFieldWater.iceLayers);
            if (drawWater()) mFieldProbe.water = true;
            if (cascade)
                layers.swap(mFieldWater.iceLayers);
            mFieldWater.lightMode = lite;
        }
        // Clear even on native fallback or an incomplete vertex capture.
        if (mFieldWater.shelter.origin[2] < 0.f)
            std::fill_n(mFieldWater.shelter.origin, 4, 0.f);
        mFieldWater.vertices.clear();
        mBufVboLen = 0;
        mBufVboNumTris = 0;
    }
    mBufIndexLen = mBufIndexedVertices = mBufVertexStride = 0;
    mBufUsesIndices = false;
    mBufIndexable = false;
}

ShaderProgram* Interpreter::LookupOrCreateShaderProgram(uint64_t id0, uint64_t id1) {
    ShaderProgram* prg = mRapi->LookupShader(id0, id1);
    if (prg == nullptr) {
        RenderOperationScope timing(&mRenderCost, RenderCostOperation::ShaderCreate);
        mRapi->UnloadShader(mRenderingState.mShaderProgram);
        prg = mRapi->CreateAndLoadNewShader(id0, id1);
        mRenderingState.mShaderProgram = prg;
    }
    return prg;
}

const char* Interpreter::CCMUXtoStr(uint32_t ccmux) {
    static constexpr std::array tbl = {
        "G_CCMUX_COMBINED",
        "G_CCMUX_TEXEL0",
        "G_CCMUX_TEXEL1",
        "G_CCMUX_PRIMITIVE",
        "G_CCMUX_SHADE",
        "G_CCMUX_ENVIRONMENT",
        "G_CCMUX_1",
        "G_CCMUX_COMBINED_ALPHA",
        "G_CCMUX_TEXEL0_ALPHA",
        "G_CCMUX_TEXEL1_ALPHA",
        "G_CCMUX_PRIMITIVE_ALPHA",
        "G_CCMUX_SHADE_ALPHA",
        "G_CCMUX_ENV_ALPHA",
        "G_CCMUX_LOD_FRACTION",
        "G_CCMUX_PRIM_LOD_FRAC",
        "G_CCMUX_K5",
    };
    if (ccmux > tbl.size()) {
        return "G_CCMUX_0";
    }
    return tbl[ccmux];
}

// Seems unused
const char* Interpreter::ACMUXtoStr(uint32_t acmux) {
    static constexpr std::array tbl = {
        "G_ACMUX_COMBINED or G_ACMUX_LOD_FRACTION",
        "G_ACMUX_TEXEL0",
        "G_ACMUX_TEXEL1",
        "G_ACMUX_PRIMITIVE",
        "G_ACMUX_SHADE",
        "G_ACMUX_ENVIRONMENT",
        "G_ACMUX_1 or G_ACMUX_PRIM_LOD_FRAC",
        "G_ACMUX_0",
    };
    return tbl[acmux];
}

void Interpreter::GenerateCC(ColorCombiner* comb, const ColorCombinerKey& key) {
    const bool is2Cyc = (key.options & SHADER_OPT(_2CYC)) != 0;

    uint8_t c[2][2][4];
    uint64_t shaderId0 = 0;
    uint64_t shaderId1 = key.options;
    uint8_t shaderInputMapping[2][7] = { { 0 } };
    bool usedTextures[2]{};
    for (uint32_t i = 0; i < 2 && (i == 0 || is2Cyc); i++) {
        uint32_t rgbA = (key.combine_mode >> (i * 28)) & 0xf;
        uint32_t rgbB = (key.combine_mode >> (i * 28 + 4)) & 0xf;
        uint32_t rgbC = (key.combine_mode >> (i * 28 + 8)) & 0x1f;
        uint32_t rgbD = (key.combine_mode >> (i * 28 + 13)) & 7;
        uint32_t alphaA = (key.combine_mode >> (i * 28 + 16)) & 7;
        uint32_t alphaB = (key.combine_mode >> (i * 28 + 16 + 3)) & 7;
        uint32_t alphaC = (key.combine_mode >> (i * 28 + 16 + 6)) & 7;
        uint32_t alphaD = (key.combine_mode >> (i * 28 + 16 + 9)) & 7;

        if (rgbA >= 8) {
            rgbA = G_CCMUX_0;
        }
        if (rgbB >= 8) {
            rgbB = G_CCMUX_0;
        }
        if (rgbC >= 16) {
            rgbC = G_CCMUX_0;
        }
        if (rgbD == 7) {
            rgbD = G_CCMUX_0;
        }

        if (rgbA == rgbB || rgbC == G_CCMUX_0) {
            // Normalize
            rgbA = G_CCMUX_0;
            rgbB = G_CCMUX_0;
            rgbC = G_CCMUX_0;
        }
        if (alphaA == alphaB || alphaC == G_ACMUX_0) {
            // Normalize
            alphaA = G_ACMUX_0;
            alphaB = G_ACMUX_0;
            alphaC = G_ACMUX_0;
        }
        if (i == 1) {
            if (rgbA != G_CCMUX_COMBINED && rgbB != G_CCMUX_COMBINED && rgbC != G_CCMUX_COMBINED &&
                rgbD != G_CCMUX_COMBINED) {
                // First cycle RGB not used, so clear it away
                c[0][0][0] = c[0][0][1] = c[0][0][2] = c[0][0][3] = G_CCMUX_0;
            }
            if (rgbC != G_CCMUX_COMBINED_ALPHA && alphaA != G_ACMUX_COMBINED && alphaB != G_ACMUX_COMBINED &&
                alphaD != G_ACMUX_COMBINED) {
                // First cycle ALPHA not used, so clear it away
                c[0][1][0] = c[0][1][1] = c[0][1][2] = c[0][1][3] = G_ACMUX_0;
            }
        }

        c[i][0][0] = rgbA;
        c[i][0][1] = rgbB;
        c[i][0][2] = rgbC;
        c[i][0][3] = rgbD;
        c[i][1][0] = alphaA;
        c[i][1][1] = alphaB;
        c[i][1][2] = alphaC;
        c[i][1][3] = alphaD;
    }
    if (!is2Cyc) {
        for (uint32_t i = 0; i < 2; i++) {
            for (uint32_t k = 0; k < 4; k++) {
                c[1][i][k] = i == 0 ? G_CCMUX_0 : G_ACMUX_0;
            }
        }

        // In 1-cycle mode, TEXEL1 returns the same value as TEXEL0.
        // Remap combiner inputs so the shader samples from the correct slot.
        // Ex: TEXEL1/TEXEL1_ALPHA → TEXEL0/TEXEL0_ALPHA
        for (uint32_t k = 0; k < 4; k++) {
            if (c[0][0][k] == G_CCMUX_TEXEL1)
                c[0][0][k] = G_CCMUX_TEXEL0;
            if (c[0][0][k] == G_CCMUX_TEXEL1_ALPHA)
                c[0][0][k] = G_CCMUX_TEXEL0_ALPHA;
            if (c[0][1][k] == G_ACMUX_TEXEL1)
                c[0][1][k] = G_ACMUX_TEXEL0;
        }
    }
    {
        uint8_t inputNumber[32] = { 0 };
        uint32_t nextInputNumber = SHADER_INPUT_1;
        for (uint32_t i = 0; i < 2 && (i == 0 || is2Cyc); i++) {
            for (uint32_t j = 0; j < 4; j++) {
                // Mux values 6/7/15 are overloaded by slot. Only B (value 6 = CENTER, 7 = K4)
                // and C (value 6 = SCALE, 15 = K5) carry chroma-key/convert inputs; A and D
                // reuse those values for unrelated constants.
                if (j == 1 && c[i][0][j] == G_CCMUX_CENTER) {
                    c[i][0][j] = G_CCMUX_KEY_CENTER;
                } else if (j == 1 && c[i][0][j] == G_CCMUX_K4) {
                    c[i][0][j] = G_CCMUX_CONVERT_K4;
                } else if (j == 2 && c[i][0][j] == G_CCMUX_SCALE) {
                    c[i][0][j] = G_CCMUX_KEY_SCALE;
                } else if (j == 2 && c[i][0][j] == G_CCMUX_K5) {
                    c[i][0][j] = G_CCMUX_CONVERT_K5;
                }
                uint32_t val = 0;
                switch (c[i][0][j]) {
                    case G_CCMUX_0:
                        val = SHADER_0;
                        break;
                    case G_CCMUX_1:
                        val = SHADER_1;
                        break;
                    case G_CCMUX_TEXEL0:
                        val = SHADER_TEXEL0;
                        // Set the opposite texture when reading from the second cycle color options
                        if (i == 0) {
                            usedTextures[0] = true;
                        } else {
                            usedTextures[1] = true;
                        }
                        break;
                    case G_CCMUX_TEXEL1:
                        val = SHADER_TEXEL1;
                        if (i == 0) {
                            usedTextures[1] = true;
                        } else {
                            usedTextures[0] = true;
                        }
                        break;
                    case G_CCMUX_TEXEL0_ALPHA:
                        val = SHADER_TEXEL0A;
                        if (i == 0) {
                            usedTextures[0] = true;
                        } else {
                            usedTextures[1] = true;
                        }
                        break;
                    case G_CCMUX_TEXEL1_ALPHA:
                        val = SHADER_TEXEL1A;
                        if (i == 0) {
                            usedTextures[1] = true;
                        } else {
                            usedTextures[0] = true;
                        }
                        break;
                    case G_CCMUX_NOISE:
                        val = SHADER_NOISE;
                        break;
                    case G_CCMUX_PRIMITIVE:
                    case G_CCMUX_PRIMITIVE_ALPHA:
                    case G_CCMUX_PRIM_LOD_FRAC:
                    case G_CCMUX_SHADE:
                    case G_CCMUX_ENVIRONMENT:
                    case G_CCMUX_ENV_ALPHA:
                    case G_CCMUX_LOD_FRACTION:
                    case G_CCMUX_KEY_CENTER:
                    case G_CCMUX_KEY_SCALE:
                    case G_CCMUX_CONVERT_K4:
                    case G_CCMUX_CONVERT_K5:
                        if (inputNumber[c[i][0][j]] == 0) {
                            shaderInputMapping[0][nextInputNumber - 1] = c[i][0][j];
                            inputNumber[c[i][0][j]] = nextInputNumber++;
                        }
                        val = inputNumber[c[i][0][j]];
                        break;
                    case G_CCMUX_COMBINED:
                        val = SHADER_COMBINED;
                        break;
                    default:
                        fprintf(stderr, "Unsupported ccmux: %d\n", c[i][0][j]);
                        break;
                }
                shaderId0 |= (uint64_t)val << (i * 32 + j * 4);
            }
        }
    }
    {
        uint8_t inputNumber[16] = { 0 };
        uint32_t nextInputNumber = SHADER_INPUT_1;
        for (uint32_t i = 0; i < 2; i++) {
            for (uint32_t j = 0; j < 4; j++) {
                uint32_t val = 0;
                switch (c[i][1][j]) {
                    case G_ACMUX_0:
                        val = SHADER_0;
                        break;
                    case G_ACMUX_TEXEL0:
                        val = SHADER_TEXEL0;
                        // Set the opposite texture when reading from the second cycle color options
                        if (i == 0) {
                            usedTextures[0] = true;
                        } else {
                            usedTextures[1] = true;
                        }
                        break;
                    case G_ACMUX_TEXEL1:
                        val = SHADER_TEXEL1;
                        if (i == 0) {
                            usedTextures[1] = true;
                        } else {
                            usedTextures[0] = true;
                        }
                        break;
                    case G_ACMUX_LOD_FRACTION:
                        // case G_ACMUX_COMBINED: same numerical value
                        if (j != 2) {
                            val = SHADER_COMBINED;
                            break;
                        }
                        c[i][1][j] = G_CCMUX_LOD_FRACTION;
                        [[fallthrough]]; // for G_ACMUX_LOD_FRACTION
                    case G_ACMUX_1:
                        // case G_ACMUX_PRIM_LOD_FRAC: same numerical value
                        if (j != 2) {
                            val = SHADER_1;
                            break;
                        }
                        [[fallthrough]]; // for G_ACMUX_PRIM_LOD_FRAC
                    case G_ACMUX_PRIMITIVE:
                    case G_ACMUX_SHADE:
                    case G_ACMUX_ENVIRONMENT:
                        if (inputNumber[c[i][1][j]] == 0) {
                            shaderInputMapping[1][nextInputNumber - 1] = c[i][1][j];
                            inputNumber[c[i][1][j]] = nextInputNumber++;
                        }
                        val = inputNumber[c[i][1][j]];
                        break;
                }
                shaderId0 |= (uint64_t)val << (i * 32 + 16 + j * 4);
            }
        }
    }
    comb->shader_id0 = shaderId0;
    comb->shader_id1 = shaderId1;
    comb->usedTextures[0] = usedTextures[0];
    comb->usedTextures[1] = usedTextures[1];
    // comb->prg = gfx_lookup_or_create_mShaderProgram(shader_id0, shader_id1);
    memcpy(comb->shader_input_mapping, shaderInputMapping, sizeof(shaderInputMapping));
}

ColorCombiner* Interpreter::LookupOrCreateColorCombiner(const ColorCombinerKey& key) {
    if (mPrevCombiner != mColorCombinerPool.end() && mPrevCombiner->first == key) {
        return &mPrevCombiner->second;
    }
    mPrevCombiner = mColorCombinerPool.find(key);
    if (mPrevCombiner != mColorCombinerPool.end()) {
        return &mPrevCombiner->second;
    }
    Flush();
    mPrevCombiner = mColorCombinerPool.insert(std::make_pair(key, ColorCombiner())).first;
    GenerateCC(&mPrevCombiner->second, key);
    return &mPrevCombiner->second;
}

void Interpreter::SetResolvedResourceCacheEnabled(bool enabled) {
    mResolvedResourceCacheEnabled = enabled;
    if (!enabled) {
        mResolvedResourceCache.clear();
    }
}

// Texture binds resolve the same paths every frame; skip the resource
// manager's string/hash/mutex work by memoizing on the pointer.
std::shared_ptr<Ship::IResource> Interpreter::ResolveResourceCached(const char* path) {
    if (path == nullptr) {
        return nullptr;
    }
    if (!mResolvedResourceCacheEnabled) {
        return Ship::Context::GetRawInstance()->GetResourceManager()->LoadResourceProcess(path);
    }
    auto it = mResolvedResourceCache.find(path);
    if (it != mResolvedResourceCache.end()) {
        return it->second;
    }
    auto res = Ship::Context::GetRawInstance()->GetResourceManager()->LoadResourceProcess(path);
    // Only memoize a hit. The resource manager caches its own misses, so re-asking
    // for one is cheap, and CacheExternalResource can turn a path that missed into a
    // valid resource at runtime. A memoized null would outlive the resource itself.
    if (res != nullptr) {
        mResolvedResourceCache[path] = res;
    }
    return res;
}

void Interpreter::TextureCacheClear() {
    ++mDiagnosticCacheClears;
    for (const auto& entry : mTextureCache.map) {
        mTextureCache.free_texture_ids.push_back(entry.second.texture_id);
    }
    mTextureCache.map.clear();
    mTextureCache.lru.clear();
    mResolvedResourceCache.clear();
    // Pre-allocate buckets so the map never rehashes during normal operation.
    // Rehashing invalidates all iterators, including those stored in LRU entries.
    mTextureCache.map.reserve(TEXTURE_CACHE_MAX_SIZE);
    // Null rendering-state pointers — they pointed into map nodes that are now freed.
    std::fill(std::begin(mRenderingState.mTextures), std::end(mRenderingState.mTextures), nullptr);
}

void Interpreter::ShaderCacheClear() {
    mRapi->ClearShaderCache();
}

bool Interpreter::TextureCacheLookup(int i, const TextureCacheKey& key) {
    TextureCacheMap::iterator it = mTextureCache.map.find(key);
    TextureCacheNode** n = &mRenderingState.mTextures[i];

    if (it != mTextureCache.map.end()) {
        if (mRenderCost.Active()) {
            ++mRenderCost.MutableReport().cacheHits;
        }
        mRapi->SelectTexture(i, it->second.texture_id);
        *n = &*it;
        mTextureCache.lru.splice(mTextureCache.lru.end(), mTextureCache.lru,
                                 it->second.lru_location); // move to back
        return true;
    }

    if (mRenderCost.Active()) {
        ++mRenderCost.MutableReport().cacheMisses;
    }
    if (mTextureCache.map.size() >= TEXTURE_CACHE_MAX_SIZE) {
        if (mRenderCost.Active()) {
            ++mRenderCost.MutableReport().cacheEvictions;
        }
        // Remove the texture that was least recently used
        it = mTextureCache.lru.front().it;
        mTextureCache.free_texture_ids.push_back(it->second.texture_id);
        for (int j = 0; j < SHADER_MAX_TEXTURES; j++) {
            if (mRenderingState.mTextures[j] == &*it)
                mRenderingState.mTextures[j] = nullptr;
        }
        mTextureCache.map.erase(it);
        mTextureCache.lru.pop_front();
    }

    uint32_t texture_id;
    if (!mTextureCache.free_texture_ids.empty()) {
        texture_id = mTextureCache.free_texture_ids.back();
        mTextureCache.free_texture_ids.pop_back();
    } else {
        texture_id = mRapi->NewTexture();
    }

    it = mTextureCache.map.insert(std::make_pair(key, TextureCacheValue())).first;
    TextureCacheNode* node = &*it;
    node->second.texture_id = texture_id;
    node->second.lru_location = mTextureCache.lru.insert(mTextureCache.lru.end(), { it });

    mRapi->SelectTexture(i, texture_id);
    mRapi->SetSamplerParameters(i, false, 0, 0);
    *n = node;
    return false;
}

bool Interpreter::TryReusePreludeMaterialBinding(int i, uint32_t tile, const bool usedTextures[2]) {
    if (!mPreludeMaterialBindingReuseEnabled || i < 0 || i >= 2 || tile != static_cast<uint32_t>(i) ||
        mRdp->first_tile_index != 0 || !usedTextures[i] || mFbActive ||
        (mRdp->other_mode_l & G_ZS_PRIM) != 0 ||
        (usedTextures[0] && usedTextures[1] && mRenderingState.mTextures[0] == mRenderingState.mTextures[1])) {
        return false;
    }

    // Segment/material animation can dirty a binding while only its UVs move.
    // Validate the used resources, independent of scene or filename. Palette,
    // partial-load, replacement and framebuffer paths retain ordinary imports.
    for (int j = 0; j < 2; ++j) {
        if (!usedTextures[j]) {
            continue;
        }
        const auto& textureTile = mRdp->texture_tile[j];
        const bool supportedFormat =
            (textureTile.fmt == G_IM_FMT_RGBA &&
             (textureTile.siz == G_IM_SIZ_16b || textureTile.siz == G_IM_SIZ_32b)) ||
            (textureTile.fmt == G_IM_FMT_IA &&
             (textureTile.siz == G_IM_SIZ_4b || textureTile.siz == G_IM_SIZ_8b || textureTile.siz == G_IM_SIZ_16b)) ||
            (textureTile.fmt == G_IM_FMT_I &&
             (textureTile.siz == G_IM_SIZ_4b || textureTile.siz == G_IM_SIZ_8b));
        if (textureTile.tmem_index != j || !supportedFormat || textureTile.line_size_bytes == 0) {
            return false;
        }
        const auto& loaded = mRdp->loaded_texture[j];
        const auto& resource = loaded.raw_tex_metadata.resource;
        if (loaded.masked || loaded.blended || !resource || loaded.addr == nullptr ||
            loaded.addr != resource->ImageData || loaded.size_bytes == 0 || loaded.orig_size_bytes == 0 ||
            loaded.size_bytes > resource->ImageDataSize ||
            loaded.raw_tex_metadata.type == TextureType::Palette4bpp ||
            loaded.raw_tex_metadata.type == TextureType::Palette8bpp) {
            return false;
        }
        const auto init = resource->GetInitData();
        if (!init) {
            return false;
        }
        const auto path = GetBaseTexturePath(init->Path);
        if (mMaskedTextures.contains(path) || mFbTextures.contains(reinterpret_cast<uintptr_t>(loaded.addr))) {
            return false;
        }
    }

    const auto& textureTile = mRdp->texture_tile[tile];
    const auto& loaded = mRdp->loaded_texture[textureTile.tmem_index];
    if (mPreludeMaterialBoundResources[i] != loaded.raw_tex_metadata.resource.get()) {
        return false;
    }
    const TextureCacheKey key = { loaded.addr, {}, textureTile.fmt, textureTile.siz, textureTile.palette,
                                  loaded.orig_size_bytes };
    // Do not inspect mTextures[i] before finding a live map node. Clear,
    // deletion and eviction can retire nodes; a remembered pointer is not a hit.
    const auto it = mTextureCache.map.find(key);
    if (it == mTextureCache.map.end() || mRenderingState.mTextures[i] != &*it) {
        return false;
    }
    mTextureCache.lru.splice(mTextureCache.lru.end(), mTextureCache.lru, it->second.lru_location);
    if (mRenderCost.Active()) {
        ++mRenderCost.MutableReport().cacheHits;
    }
    return true;
}

std::string_view Interpreter::GetBaseTexturePath(std::string_view path) {
    if (path.starts_with(Ship::IResource::gAltAssetPrefix)) {
        return path.substr(Ship::IResource::gAltAssetPrefix.length());
    }

    return path;
}

void Interpreter::TextureCacheDelete(const uint8_t* origAddr) {
    ++mDiagnosticCacheDeletes;
    while (mTextureCache.map.bucket_count() > 0) {
        TextureCacheKey key = { origAddr, { 0 }, 0, 0, 0 }; // bucket index only depends on the address
        size_t bucket = mTextureCache.map.bucket(key);
        bool again = false;
        for (auto it = mTextureCache.map.begin(bucket); it != mTextureCache.map.end(bucket); ++it) {
            if (it->first.texture_addr == origAddr) {
                for (int j = 0; j < SHADER_MAX_TEXTURES; j++) {
                    if (mRenderingState.mTextures[j] == &*it)
                        mRenderingState.mTextures[j] = nullptr;
                }
                mTextureCache.lru.erase(it->second.lru_location);
                mTextureCache.free_texture_ids.push_back(it->second.texture_id);
                mTextureCache.map.erase(it->first);
                again = true;
                break;
            }
        }
        if (!again) {
            break;
        }
    }
}

void Interpreter::TextureCacheDeleteByPalette(const uint8_t* paletteAddr, size_t paletteSize) {
    ++mDiagnosticCacheDeletes;
    if (paletteAddr == nullptr || paletteSize == 0) {
        return;
    }

    // CI8 cache keys can reference the second half of the source TLUT. Match
    // the whole source range, rather than just the palette's base pointer.
    const uintptr_t begin = reinterpret_cast<uintptr_t>(paletteAddr);
    const auto usesPalette = [begin, paletteSize](const uint8_t* address) {
        const uintptr_t value = reinterpret_cast<uintptr_t>(address);
        return address != nullptr && value >= begin && value - begin < paletteSize;
    };
    for (auto it = mTextureCache.map.begin(); it != mTextureCache.map.end();) {
        if (!usesPalette(it->first.palette_addrs[0]) && !usesPalette(it->first.palette_addrs[1])) {
            ++it;
            continue;
        }
        for (int j = 0; j < SHADER_MAX_TEXTURES; j++) {
            if (mRenderingState.mTextures[j] == &*it) {
                mRenderingState.mTextures[j] = nullptr;
            }
        }
        mTextureCache.lru.erase(it->second.lru_location);
        mTextureCache.free_texture_ids.push_back(it->second.texture_id);
        it = mTextureCache.map.erase(it);
    }
}

// Pick the per-line byte width for texture decode. Prefer the DRAM stride from
// loaded_texture when it looks like real per-line info (differs from total size).
// Fall back to the TMEM tile stride when loaded sizes match total (LoadBlock with
// width=1, where line_size == full_image_line_size == size).
static uint32_t GetEffectiveLineSize(uint32_t lineSizeBytes, uint32_t fullImageLineSizeBytes, uint32_t sizeBytes,
                                     uint32_t tileLineSizeBytes) {
    if ((lineSizeBytes != sizeBytes || fullImageLineSizeBytes != sizeBytes) && lineSizeBytes > 0) {
        return lineSizeBytes;
    }
    return tileLineSizeBytes;
}

static uint32_t GetTileSizeFromCoordinates(float low, float high) {
    // An unset tile (high <= low) defines no region; return 0 so callers skip the tile-region clamp
    // instead of collapsing the texture to the phantom 1-texel size the +4 formula would yield.
    if (high <= low) {
        return 0;
    }
    return static_cast<uint32_t>(lroundf((high - low + 4.0f) / 4.0f));
}

// Loaded size is HD-scaled but the tile region is raw N64 texels; normalize before comparing.
static int32_t GetRepeatPeriodFromTile(const RDP* rdp, uint8_t tile, bool isS, uint32_t tileSize) {
    const auto& textureTile = rdp->texture_tile[tile];
    const uint8_t mask = isS ? textureTile.masks : textureTile.maskt;
    const uint8_t mode = isS ? textureTile.cms : textureTile.cmt;
    const uint8_t shift = isS ? textureTile.shifts : textureTile.shiftt;

    uint32_t period = tileSize;
    if (mask != 0) {
        period = 1u << mask;
    }
    if ((mode & G_TX_MIRROR) != 0) {
        period *= 2;
    }

    int32_t shiftedPeriod = static_cast<int32_t>(period) << 2;
    if (shift != 0) {
        if (shift <= 10) {
            shiftedPeriod <<= shift;
        } else {
            shiftedPeriod >>= (16 - shift);
            if (shiftedPeriod <= 0) {
                shiftedPeriod = 1;
            }
        }
    }

    return shiftedPeriod;
}

static float WrapScrollCoordinate(int64_t value, int32_t period) {
    if (period <= 0) {
        return 0.0f;
    }

    int32_t wrapped = value % period;
    if (wrapped < 0) {
        wrapped += period;
    }

    return static_cast<float>(wrapped);
}

static bool IsPyramidLike(uint32_t width, uint32_t height, uint32_t tileW, uint32_t tileH, float hByteScale,
                          float vPixelScale) {
    const float hs = hByteScale > 0.0f ? hByteScale : 1.0f;
    const float vs = vPixelScale > 0.0f ? vPixelScale : 1.0f;
    const uint32_t loadedPixels = static_cast<uint32_t>(width / hs) * static_cast<uint32_t>(height / vs);
    const uint32_t renderedPixels = tileW * tileH;
    return renderedPixels > 0 && loadedPixels > renderedPixels && loadedPixels * 8 < renderedPixels * 13; // < 1.625x
}

void Interpreter::ImportTextureRgba16(int tile, bool importReplacement) {
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureRgba16: null texture address for tile {}", tile);
        return;
    }

    uint32_t sizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
    uint32_t fullImageLineSizeBytes =
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
    uint32_t line_size_bytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;

    uint32_t widthBytes = GetEffectiveLineSize(line_size_bytes, fullImageLineSizeBytes, sizeBytes,
                                               mRdp->texture_tile[tile].line_size_bytes);
    uint32_t width = widthBytes / 2;
    uint32_t height = widthBytes > 0 ? sizeBytes / widthBytes : 0;

    // Clamp to the rendered region only when the loaded buffer is ~1.33x of it (mipmap
    // pyramid signature). Window-scrolling tiles have loaded ≈ rendered or loaded >> rendered;
    // skip both. CLAMP wrap mode always opts in.
    uint32_t tile_w = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].uls, mRdp->texture_tile[tile].lrs);
    uint32_t tile_h = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].ult, mRdp->texture_tile[tile].lrt);
    bool pyramidLike = IsPyramidLike(width, height, tile_w, tile_h, metadata->h_byte_scale, metadata->v_pixel_scale);
    bool clampS = (mRdp->texture_tile[tile].cms & G_TX_CLAMP) != 0;
    bool clampT = (mRdp->texture_tile[tile].cmt & G_TX_CLAMP) != 0;
    // A masked axis wraps every 2^mask texels, so trim an over-loaded texture back to that.
    // Skip a mask smaller than the tile region though - that's stale tile state, not a real load.
    uint32_t maskW = mRdp->texture_tile[tile].masks;
    uint32_t maskH = mRdp->texture_tile[tile].maskt;
    if (maskW != 0 && (1u << maskW) >= tile_w && (1u << maskW) < width) {
        width = 1u << maskW;
    }
    if (maskH != 0 && (1u << maskH) >= tile_h && (1u << maskH) < height) {
        height = 1u << maskH;
    }
    if ((pyramidLike || clampS) && tile_w > 0 && tile_w < width) {
        width = tile_w;
    }
    if ((pyramidLike || clampT) && tile_h > 0 && tile_h < height) {
        height = tile_h;
    }

    // A single line of pixels should not equal the entire image (height == 1 non-withstanding)
    if (fullImageLineSizeBytes == sizeBytes) {
        fullImageLineSizeBytes = width * 2;
    }

    // Mod display lists can request a larger tile than the replacement resource contains.
    // Check the actual strided read, including the source offset of a LoadTile.
    const auto& resource = metadata->resource;
    if (!importReplacement && resource && width > 0 && height > 0) {
        const uintptr_t base = reinterpret_cast<uintptr_t>(resource->ImageData);
        const uintptr_t source = reinterpret_cast<uintptr_t>(addr);
        size_t payloadBytes = resource->ImageDataSize;
        if (resource->mImageBuffer) {
            const uintptr_t buffer = reinterpret_cast<uintptr_t>(resource->mImageBuffer->data());
            const size_t bufferSize = resource->mImageBuffer->size();
            payloadBytes = base >= buffer && base - buffer <= bufferSize
                               ? std::min(payloadBytes, bufferSize - (base - buffer))
                               : 0;
        }
        const uint64_t neededBytes =
            static_cast<uint64_t>(height - 1) * (fullImageLineSizeBytes & ~1u) + static_cast<uint64_t>(width) * 2;
        if (base == 0 || source < base || source - base > payloadBytes ||
            neededBytes > payloadBytes - (source - base)) {
            const auto initData = resource->GetInitData();
            SPDLOG_WARN("ImportTextureRgba16: '{}' requested {}x{} with stride {} from a {}x{} texture ({} bytes)",
                        initData ? initData->Path.c_str() : "<runtime>", width, height, fullImageLineSizeBytes,
                        resource->Width, resource->Height, payloadBytes);

            // When the command starts at the image origin, use the complete native image.
            // A partial load with an invalid offset cannot be mapped back safely.
            const uint64_t nativeBytes = static_cast<uint64_t>(resource->Width) * resource->Height * 2;
            if (source == base && resource->Type == Fast::TextureType::RGBA16bpp && nativeBytes > 0 &&
                nativeBytes <= payloadBytes) {
                width = resource->Width;
                height = resource->Height;
                fullImageLineSizeBytes = width * 2;
            } else {
                static constexpr uint8_t transparentPixel[4] = {};
                UploadTextureMeasured(transparentPixel, 1, 1);
                return;
            }
        }
    }

    uint32_t i = 0;

    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint32_t clrIdx = (y * (fullImageLineSizeBytes / 2)) + (x);

            uint16_t col16 = (addr[2 * clrIdx] << 8) | addr[2 * clrIdx + 1];
            uint8_t a = col16 & 1;
            uint8_t r = col16 >> 11;
            uint8_t g = (col16 >> 6) & 0x1f;
            uint8_t b = (col16 >> 1) & 0x1f;
            mTexUploadBuffer[4 * i + 0] = SCALE_5_8(r);
            mTexUploadBuffer[4 * i + 1] = SCALE_5_8(g);
            mTexUploadBuffer[4 * i + 2] = SCALE_5_8(b);
            mTexUploadBuffer[4 * i + 3] = a ? 255 : 0;

            i++;
        }
    }

    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::ImportTextureRgba32(int tile, bool importReplacement) {
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureRgba32: null texture address for tile {}", tile);
        return;
    }

    uint32_t size_bytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
    uint32_t full_image_line_size_bytes =
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
    uint32_t line_size_bytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;

    uint32_t widthBytes = GetEffectiveLineSize(line_size_bytes, full_image_line_size_bytes, size_bytes,
                                               mRdp->texture_tile[tile].line_size_bytes * 2);
    uint32_t width = widthBytes / 4;
    uint32_t height = widthBytes > 0 ? size_bytes / widthBytes : 0;

    // Clamp to the rendered region only when the loaded buffer is ~1.33x of it (mipmap
    // pyramid signature). Window-scrolling tiles have loaded ≈ rendered or loaded >> rendered;
    // skip both. CLAMP wrap mode always opts in.
    uint32_t tile_w = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].uls, mRdp->texture_tile[tile].lrs);
    uint32_t tile_h = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].ult, mRdp->texture_tile[tile].lrt);
    bool pyramidLike = IsPyramidLike(width, height, tile_w, tile_h, metadata->h_byte_scale, metadata->v_pixel_scale);
    bool clampS = (mRdp->texture_tile[tile].cms & G_TX_CLAMP) != 0;
    bool clampT = (mRdp->texture_tile[tile].cmt & G_TX_CLAMP) != 0;
    // A masked axis wraps every 2^mask texels, so trim an over-loaded texture back to that.
    // Skip a mask smaller than the tile region though - that's stale tile state, not a real load.
    uint32_t maskW = mRdp->texture_tile[tile].masks;
    uint32_t maskH = mRdp->texture_tile[tile].maskt;
    if (maskW != 0 && (1u << maskW) >= tile_w && (1u << maskW) < width) {
        width = 1u << maskW;
    }
    if (maskH != 0 && (1u << maskH) >= tile_h && (1u << maskH) < height) {
        height = 1u << maskH;
    }
    if ((pyramidLike || clampS) && tile_w > 0 && tile_w < width) {
        width = tile_w;
    }
    if ((pyramidLike || clampT) && tile_h > 0 && tile_h < height) {
        height = tile_h;
    }

    if (full_image_line_size_bytes == size_bytes) {
        full_image_line_size_bytes = width * 4;
    }

    // Copy pixel by pixel, respecting full image stride (handles sub-tile loads)
    uint32_t fullImageStridePixels = full_image_line_size_bytes / 4;
    uint32_t i = 0;
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint32_t srcIdx = y * fullImageStridePixels + x;
            mTexUploadBuffer[4 * i + 0] = addr[4 * srcIdx + 0];
            mTexUploadBuffer[4 * i + 1] = addr[4 * srcIdx + 1];
            mTexUploadBuffer[4 * i + 2] = addr[4 * srcIdx + 2];
            mTexUploadBuffer[4 * i + 3] = addr[4 * srcIdx + 3];
            i++;
        }
    }
    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::ImportTextureIA4(int tile, bool importReplacement) {
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureIA4: null texture address for tile {}", tile);
        return;
    }

    uint32_t sizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
    uint32_t fullImageLineSizeBytes =
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
    uint32_t lineSizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;

    uint32_t widthBytes = GetEffectiveLineSize(lineSizeBytes, fullImageLineSizeBytes, sizeBytes,
                                               mRdp->texture_tile[tile].line_size_bytes);
    uint32_t width = widthBytes * 2;
    uint32_t height = widthBytes > 0 ? sizeBytes / widthBytes : 0;

    if (fullImageLineSizeBytes == sizeBytes) {
        fullImageLineSizeBytes = widthBytes;
    }

    uint32_t i = 0;
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint32_t srcPixelIdx = y * (fullImageLineSizeBytes * 2) + x;
            uint8_t byte = addr[srcPixelIdx / 2];
            uint8_t part = (byte >> (4 - (srcPixelIdx % 2) * 4)) & 0xf;
            uint8_t intensity = part >> 1;
            uint8_t alpha = part & 1;
            mTexUploadBuffer[4 * i + 0] = SCALE_3_8(intensity);
            mTexUploadBuffer[4 * i + 1] = SCALE_3_8(intensity);
            mTexUploadBuffer[4 * i + 2] = SCALE_3_8(intensity);
            mTexUploadBuffer[4 * i + 3] = alpha ? 255 : 0;
            i++;
        }
    }

    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::ImportTextureIA8(int tile, bool importReplacement) {
    const auto& tileState = mRdp->texture_tile[tile];
    const auto& loaded = mRdp->loaded_texture[tileState.tmem_index];
    const RawTexMetadata* metadata = &loaded.raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : loaded.addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureIA8: null texture address for tile {}", tile);
        return;
    }

    uint32_t sizeBytes = loaded.size_bytes;
    uint32_t fullImageLineSizeBytes = loaded.full_image_line_size_bytes;

    uint32_t width = GetEffectiveLineSize(loaded.line_size_bytes, fullImageLineSizeBytes, sizeBytes,
                                          tileState.line_size_bytes);
    uint32_t height = width > 0 ? sizeBytes / width : 0;

    if (fullImageLineSizeBytes == sizeBytes) {
        fullImageLineSizeBytes = width;
    }

    // Decode packed HD quest icons at their physical size, keeping the logical tile for UVs.
    if (!importReplacement && metadata->resource && addr == metadata->resource->ImageData &&
        metadata->type == TextureType::GrayscaleAlpha8bpp) {
        const auto init = metadata->resource->GetInitData();
        if (init) {
            const auto path = GetBaseTexturePath(init->Path);
            const bool songNote = init->ResourceVersion == 0 && width == 16 && height == 24 &&
                                  path == "textures/icon_item_static/gSongNoteTex";
            constexpr std::string_view heartPieces[] = {
                "icon_item_static_yar/gItemIconHeartPiece1Tex", "textures/icon_item_static/gHeartPieceIcon1Tex",
                "icon_item_static_yar/gItemIconHeartPiece2Tex", "textures/icon_item_static/gHeartPieceIcon2Tex",
                "icon_item_static_yar/gItemIconHeartPiece3Tex", "textures/icon_item_static/gHeartPieceIcon3Tex",
            };
            const bool heartPiece =
                tileState.line_size_bytes == 48 && loaded.orig_size_bytes == 48 * 48 &&
                std::find(std::begin(heartPieces), std::end(heartPieces), path) != std::end(heartPieces);
            const uint32_t imageWidth = metadata->width;
            const uint32_t imageHeight = metadata->height;
            const uint32_t logicalWidth = heartPiece ? 48 : width;
            const uint32_t logicalHeight = heartPiece ? 48 : height;
            if ((songNote || heartPiece) && imageWidth >= logicalWidth && imageHeight >= logicalHeight &&
                (imageWidth > logicalWidth || imageHeight > logicalHeight)) {
                const uint32_t maxSize = std::min(8192, mRapi->GetMaxTextureSize());
                if (imageWidth <= maxSize && imageHeight <= maxSize &&
                    imageWidth * imageHeight == metadata->resource->GetPointerSize()) {
                    width = fullImageLineSizeBytes = imageWidth;
                    height = imageHeight;
                }
            }
        }
    }

    uint32_t i = 0;
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint32_t srcIdx = y * fullImageLineSizeBytes + x;
            uint8_t intensity = addr[srcIdx] >> 4;
            uint8_t alpha = addr[srcIdx] & 0xf;
            mTexUploadBuffer[4 * i + 0] = SCALE_4_8(intensity);
            mTexUploadBuffer[4 * i + 1] = SCALE_4_8(intensity);
            mTexUploadBuffer[4 * i + 2] = SCALE_4_8(intensity);
            mTexUploadBuffer[4 * i + 3] = SCALE_4_8(alpha);
            i++;
        }
    }

    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::ImportTextureIA16(int tile, bool importReplacement) {
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureIA16: null texture address for tile {}", tile);
        return;
    }

    uint32_t size_bytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
    uint32_t full_image_line_size_bytes =
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
    uint32_t line_size_bytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;

    uint32_t widthBytes = GetEffectiveLineSize(line_size_bytes, full_image_line_size_bytes, size_bytes,
                                               mRdp->texture_tile[tile].line_size_bytes);
    uint32_t width = widthBytes / 2;
    uint32_t height = widthBytes > 0 ? size_bytes / widthBytes : 0;

    // A single line of pixels should not equal the entire image (height == 1 non-withstanding)
    if (full_image_line_size_bytes == size_bytes) {
        full_image_line_size_bytes = width * 2;
    }

    uint32_t i = 0;

    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint32_t clrIdx = (y * (full_image_line_size_bytes / 2)) + (x);

            uint8_t intensity = addr[2 * clrIdx];
            uint8_t alpha = addr[2 * clrIdx + 1];
            uint8_t r = intensity;
            uint8_t g = intensity;
            uint8_t b = intensity;
            mTexUploadBuffer[4 * i + 0] = r;
            mTexUploadBuffer[4 * i + 1] = g;
            mTexUploadBuffer[4 * i + 2] = b;
            mTexUploadBuffer[4 * i + 3] = alpha;

            i++;
        }
    }

    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::ImportTextureI4(int tile, bool importReplacement) {
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureI4: null texture address for tile {}", tile);
        return;
    }

    uint32_t sizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
    uint32_t fullImageLineSizeBytes =
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
    uint32_t lineSizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;

    uint32_t widthBytes = GetEffectiveLineSize(lineSizeBytes, fullImageLineSizeBytes, sizeBytes,
                                               mRdp->texture_tile[tile].line_size_bytes);
    uint32_t width = widthBytes * 2;
    uint32_t height = widthBytes > 0 ? sizeBytes / widthBytes : 0;

    // A single line of pixels should not equal the entire image (height == 1 non-withstanding)
    if (fullImageLineSizeBytes == sizeBytes) {
        fullImageLineSizeBytes = width / 2;
    }

    uint32_t i = 0;

    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint32_t clrIdx = (y * (fullImageLineSizeBytes * 2)) + (x);

            uint8_t byte = addr[clrIdx / 2];
            uint8_t part = (byte >> (4 - (clrIdx % 2) * 4)) & 0xf;
            uint8_t intensity = part;
            uint8_t r = intensity;
            uint8_t g = intensity;
            uint8_t b = intensity;
            uint8_t a = intensity;
            mTexUploadBuffer[4 * i + 0] = SCALE_4_8(r);
            mTexUploadBuffer[4 * i + 1] = SCALE_4_8(g);
            mTexUploadBuffer[4 * i + 2] = SCALE_4_8(b);
            mTexUploadBuffer[4 * i + 3] = SCALE_4_8(a);

            i++;
        }
    }

    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::ImportTextureI8(int tile, bool importReplacement) {
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureI8: null texture address for tile {}", tile);
        return;
    }

    uint32_t sizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
    uint32_t fullImageLineSizeBytes =
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
    uint32_t lineSizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;

    uint32_t width = GetEffectiveLineSize(lineSizeBytes, fullImageLineSizeBytes, sizeBytes,
                                          mRdp->texture_tile[tile].line_size_bytes);
    uint32_t height = width > 0 ? sizeBytes / width : 0;

    if (fullImageLineSizeBytes == sizeBytes) {
        fullImageLineSizeBytes = width;
    }

    uint32_t i = 0;
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint8_t intensity = addr[y * fullImageLineSizeBytes + x];
            mTexUploadBuffer[4 * i + 0] = intensity;
            mTexUploadBuffer[4 * i + 1] = intensity;
            mTexUploadBuffer[4 * i + 2] = intensity;
            mTexUploadBuffer[4 * i + 3] = intensity;
            i++;
        }
    }

    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::ImportTextureCi4(int tile, bool importReplacement) {
    uint32_t fullImageLineSizeBytes =
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureCi4: null texture address for tile {}", tile);
        return;
    }

    uint32_t sizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
    uint32_t lineSizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;
    uint32_t palIdx = mRdp->texture_tile[tile].palette; // 0-15

    const uint8_t* palette;

    if (mRdp->palettes[palIdx / 8] == nullptr) {
        // As in the CI8 path: a silent return leaves a stale GPU texture. Log once per address.
        static std::unordered_set<const void*> sReportedNullPalettes4;
        if (sReportedNullPalettes4.insert((const void*)addr).second) {
            SPDLOG_ERROR("CI4: null palette slot {} for palIdx={}", palIdx / 8, palIdx);
        }
        return;
    }
    palette = mRdp->palettes[palIdx / 8] + (palIdx % 8) * 16 * 2;

    uint32_t baseLineSizeBytes = GetEffectiveLineSize(lineSizeBytes, fullImageLineSizeBytes, sizeBytes,
                                                      mRdp->texture_tile[tile].line_size_bytes);
    uint32_t resultLineSizeBytes = baseLineSizeBytes;

    if (metadata->h_byte_scale != 1) {
        resultLineSizeBytes *= metadata->h_byte_scale;
    }

    // CI4: 2 pixels per byte
    uint32_t width = resultLineSizeBytes * 2;
    uint32_t height = resultLineSizeBytes > 0 ? sizeBytes / resultLineSizeBytes : 0;

    // Clamp to the rendered region only when the loaded buffer is ~1.33x of it (mipmap
    // pyramid signature). Window-scrolling tiles have loaded ≈ rendered or loaded >> rendered;
    // skip both. CLAMP wrap mode always opts in.
    uint32_t tile_w = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].uls, mRdp->texture_tile[tile].lrs);
    uint32_t tile_h = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].ult, mRdp->texture_tile[tile].lrt);
    bool pyramidLike = IsPyramidLike(width, height, tile_w, tile_h, metadata->h_byte_scale, metadata->v_pixel_scale);
    bool clampS = (mRdp->texture_tile[tile].cms & G_TX_CLAMP) != 0;
    bool clampT = (mRdp->texture_tile[tile].cmt & G_TX_CLAMP) != 0;
    // A masked axis wraps every 2^mask texels, so trim an over-loaded texture back to that.
    // Skip a mask smaller than the tile region though - that's stale tile state, not a real load.
    uint32_t maskW = mRdp->texture_tile[tile].masks;
    uint32_t maskH = mRdp->texture_tile[tile].maskt;
    if (maskW != 0 && (1u << maskW) >= tile_w && (1u << maskW) < width) {
        width = 1u << maskW;
    }
    if (maskH != 0 && (1u << maskH) >= tile_h && (1u << maskH) < height) {
        height = 1u << maskH;
    }
    if ((pyramidLike || clampS) && tile_w > 0 && tile_w < width) {
        width = tile_w;
    }
    if ((pyramidLike || clampT) && tile_h > 0 && tile_h < height) {
        height = tile_h;
    }

    if (fullImageLineSizeBytes == sizeBytes) {
        fullImageLineSizeBytes = resultLineSizeBytes;
    }

    uint32_t i = 0;
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint32_t srcPixelIdx = y * (fullImageLineSizeBytes * 2) + x;
            uint8_t byte = addr[srcPixelIdx / 2];
            uint8_t idx = (byte >> (4 - (srcPixelIdx % 2) * 4)) & 0xf;
            uint16_t col16 = (palette[idx * 2] << 8) | palette[idx * 2 + 1]; // Big endian load
            uint8_t a = col16 & 1;
            uint8_t r = col16 >> 11;
            uint8_t g = (col16 >> 6) & 0x1f;
            uint8_t b = (col16 >> 1) & 0x1f;
            mTexUploadBuffer[4 * i + 0] = SCALE_5_8(r);
            mTexUploadBuffer[4 * i + 1] = SCALE_5_8(g);
            mTexUploadBuffer[4 * i + 2] = SCALE_5_8(b);
            mTexUploadBuffer[4 * i + 3] = a ? 255 : 0;
            i++;
        }
    }

    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::ImportTextureCi8(int tile, bool importReplacement) {
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureCi8: null texture address for tile {}", tile);
        return;
    }

    uint32_t sizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
    uint32_t fullImageLineSizeBytes =
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
    uint32_t lineSizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;

    if (mRdp->palettes[0] == nullptr || mRdp->palettes[1] == nullptr) {
        // Returning here leaves the GPU texture holding whatever was in it — visible as noise on an
        // otherwise correct model, so say so loudly (once per address, this runs per frame).
        static std::unordered_set<const void*> sReportedNullPalettes;
        if (sReportedNullPalettes.insert((const void*)addr).second) {
            SPDLOG_ERROR("CI8: null palette (pal0={}, pal1={})", static_cast<const void*>(mRdp->palettes[0]),
                         static_cast<const void*>(mRdp->palettes[1]));
        }
        return;
    }

    for (uint32_t i = 0, j = 0; i < sizeBytes; j += fullImageLineSizeBytes - lineSizeBytes) {
        for (uint32_t k = 0; k < lineSizeBytes; i++, k++, j++) {
            uint8_t idx = addr[j];
            uint16_t col16 = (mRdp->palettes[idx / 128][(idx % 128) * 2] << 8) |
                             mRdp->palettes[idx / 128][(idx % 128) * 2 + 1]; // Big endian load
            uint8_t a = col16 & 1;
            uint8_t r = col16 >> 11;
            uint8_t g = (col16 >> 6) & 0x1f;
            uint8_t b = (col16 >> 1) & 0x1f;
            mTexUploadBuffer[4 * i + 0] = SCALE_5_8(r);
            mTexUploadBuffer[4 * i + 1] = SCALE_5_8(g);
            mTexUploadBuffer[4 * i + 2] = SCALE_5_8(b);
            mTexUploadBuffer[4 * i + 3] = a ? 255 : 0;
        }
    }

    uint32_t baseLineSizeBytes = GetEffectiveLineSize(lineSizeBytes, fullImageLineSizeBytes, sizeBytes,
                                                      mRdp->texture_tile[tile].line_size_bytes);
    uint32_t resultLineSizeBytes = baseLineSizeBytes;
    if (metadata->h_byte_scale != 1) {
        resultLineSizeBytes *= metadata->h_byte_scale;
    }

    uint32_t width = resultLineSizeBytes;
    uint32_t height = resultLineSizeBytes > 0 ? sizeBytes / resultLineSizeBytes : 0;

    // Clamp to the rendered region only when the loaded buffer is ~1.33x of it (mipmap
    // pyramid signature). Window-scrolling tiles have loaded ≈ rendered or loaded >> rendered;
    // skip both. CLAMP wrap mode always opts in.
    uint32_t tile_w = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].uls, mRdp->texture_tile[tile].lrs);
    uint32_t tile_h = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].ult, mRdp->texture_tile[tile].lrt);
    bool pyramidLike = IsPyramidLike(width, height, tile_w, tile_h, metadata->h_byte_scale, metadata->v_pixel_scale);
    bool clampS = (mRdp->texture_tile[tile].cms & G_TX_CLAMP) != 0;
    bool clampT = (mRdp->texture_tile[tile].cmt & G_TX_CLAMP) != 0;
    // A masked axis wraps every 2^mask texels, so trim an over-loaded texture back to that.
    // Skip a mask smaller than the tile region though - that's stale tile state, not a real load.
    uint32_t maskW = mRdp->texture_tile[tile].masks;
    uint32_t maskH = mRdp->texture_tile[tile].maskt;
    if (maskW != 0 && (1u << maskW) >= tile_w && (1u << maskW) < width) {
        width = 1u << maskW;
    }
    if (maskH != 0 && (1u << maskH) >= tile_h && (1u << maskH) < height) {
        height = 1u << maskH;
    }
    if ((pyramidLike || clampS) && tile_w > 0 && tile_w < width) {
        width = tile_w;
    }
    if ((pyramidLike || clampT) && tile_h > 0 && tile_h < height) {
        height = tile_h;
    }

    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::ImportTextureImg(int tile, bool importReplacement) {
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureImg: null texture address for tile {}", tile);
        return;
    }

    uint16_t width = metadata->width;
    uint16_t height = metadata->height;
    UploadTextureMeasured(addr, width, height);
}

void Interpreter::ImportTextureRaw(int tile, bool importReplacement) {
    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* addr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr;

    if (addr == nullptr) {
        SPDLOG_ERROR("ImportTextureRaw: null texture address for tile {}", tile);
        return;
    }

    uint16_t width = metadata->width;
    uint16_t height = metadata->height;
    Fast::TextureType type = metadata->type;
    std::shared_ptr<Fast::Texture> resource = metadata->resource;

    // if texture type is CI4 or CI8 we need to apply tlut to it
    switch (type) {
        case Fast::TextureType::Palette4bpp:
            ImportTextureCi4(tile, importReplacement);
            return;
        case Fast::TextureType::Palette8bpp:
            ImportTextureCi8(tile, importReplacement);
            return;
        default:
            break;
    }

    uint32_t numLoadedBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
    uint32_t numOriginallyLoadedBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].orig_size_bytes;

    uint32_t resultOrigLineSize = mRdp->texture_tile[tile].line_size_bytes;
    switch (mRdp->texture_tile[tile].siz) {
        case G_IM_SIZ_32b:
            resultOrigLineSize *= 2;
            break;
    }
    uint32_t resultOrigHeight = numOriginallyLoadedBytes / resultOrigLineSize;
    uint32_t resultNewLineSize = resultOrigLineSize * metadata->h_byte_scale;
    uint32_t resultNewHeight = resultOrigHeight * metadata->v_pixel_scale;

    if (resultNewLineSize == 4 * width && resultNewHeight == height) {
        // Can use the texture directly since it has the correct dimensions
        UploadTextureMeasured(addr, width, height);
        return;
    }

    uint32_t fullImageLineSizeBytes =
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
    uint32_t line_size_bytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;

    // Get the resource's true image size
    uint32_t resourceImageSizeBytes = resource->ImageDataSize;
    uint32_t safeFullImageLineSizeBytes = fullImageLineSizeBytes;
    uint32_t safeLineSizeBytes = line_size_bytes;
    uint32_t safeLoadedBytes = numLoadedBytes;

    // Sometimes the texture load commands will specify a size larger than the authentic texture
    // Normally the OOB info is read as garbage, but will cause a crash on some platforms
    // Restrict the bytes to a safe amount
    if (numLoadedBytes > resourceImageSizeBytes) {
        safeLoadedBytes = resourceImageSizeBytes;
        safeLineSizeBytes = resourceImageSizeBytes;
        safeFullImageLineSizeBytes = resourceImageSizeBytes;
    }

    // Safely only copy the amount of bytes the resource can allow
    for (uint32_t i = 0, j = 0; i < safeLoadedBytes; i += safeLineSizeBytes, j += safeFullImageLineSizeBytes) {
        memcpy(mTexUploadBuffer + i, addr + j, safeLineSizeBytes);
    }

    // Set the remaining bytes to load as 0
    if (numLoadedBytes > resourceImageSizeBytes) {
        memset(mTexUploadBuffer + resourceImageSizeBytes, 0, numLoadedBytes - resourceImageSizeBytes);
    }

    // Describe the buffer by what was actually packed (the loaded HD stride)
    uint32_t uploadWidth = safeLineSizeBytes / 4;
    uint32_t uploadHeight = safeLineSizeBytes > 0 ? safeLoadedBytes / safeLineSizeBytes : 0;
    const bool singleLineLoad = uploadHeight <= 1 && resultNewLineSize != 0 && resultNewLineSize < safeLineSizeBytes;
    if (uploadWidth > (uint32_t)mRapi->GetMaxTextureSize() || singleLineLoad) {
        if (safeLoadedBytes == (uint64_t)width * height * 4) {
            // buffer holds the full image, use its real dimensions
            uploadWidth = width;
            uploadHeight = height;
        } else {
            // partial load, fall back to the tile-derived dimensions
            uploadWidth = resultNewLineSize / 4;
            uploadHeight = resultNewHeight;
        }
    }
    UploadTextureMeasured(mTexUploadBuffer, uploadWidth, uploadHeight);
}

void Interpreter::UploadTextureMeasured(const uint8_t* rgba32, uint32_t width, uint32_t height) {
    const bool sampled = mRenderCost.Active();
    const uint64_t start = sampled ? RenderCostNow() : 0;
    mRapi->UploadTexture(rgba32, width, height);
    if (sampled) {
        mRenderCost.AddUpload(static_cast<uint64_t>(width) * height * 4, RenderCostNow() - start, width, height);
    }
}

void Interpreter::ImportTexture(int i, int tile, bool importReplacement) {
    RenderOperationScope timing(&mRenderCost, RenderCostOperation::TextureImport);
    uint8_t fmt = mRdp->texture_tile[tile].fmt;
    uint8_t siz = mRdp->texture_tile[tile].siz;
    uint32_t texFlags = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].tex_flags;
    uint32_t tmemIdex = mRdp->texture_tile[tile].tmem_index;
    uint8_t paletteIndex = mRdp->texture_tile[tile].palette;
    uint32_t origSizeBytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].orig_size_bytes;

    const RawTexMetadata* metadata = &mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
    const uint8_t* origAddr =
        importReplacement && (metadata->resource != nullptr)
            ? mMaskedTextures.find(GetBaseTexturePath(metadata->resource->GetInitData()->Path))->second.replacementData
            : mRdp->loaded_texture[tmemIdex].addr;

    // Check if this texture address is a registered GPU framebuffer mirror.
    // If so, bind the GPU FB directly — full resolution, no CPU readback needed.
    if (origAddr != nullptr && !importReplacement) {
        auto fbIt = mFbTextures.find((uintptr_t)origAddr);
        if (fbIt != mFbTextures.end()) {
            Flush();
            mRapi->SelectTextureFb(fbIt->second);
            std::fill(std::begin(mPreludeMaterialBoundResources), std::end(mPreludeMaterialBoundResources), nullptr);
            mRdp->textures_changed[i] = false;
            return;
        }
    }

    if (origAddr == nullptr) {
        // Try the other TMEM slot -- some multi-tile setups only load one slot
        // and expect both tiles to reference it.
        uint32_t otherTmem = tmemIdex ^ 1;
        origAddr = mRdp->loaded_texture[otherTmem].addr;
        if (origAddr == nullptr) {
            SPDLOG_WARN("ImportTexture: null texture address for tile {} (both TMEM slots empty)", tile);
            return;
        }
        SPDLOG_WARN("ImportTexture: tile {} TMEM slot {} empty, falling back to slot {}", tile, tmemIdex, otherTmem);
        tmemIdex = otherTmem;
        origSizeBytes = mRdp->loaded_texture[otherTmem].orig_size_bytes;
        texFlags = mRdp->loaded_texture[otherTmem].tex_flags;
    }

    const auto& textureResource = mRdp->loaded_texture[tmemIdex].raw_tex_metadata.resource;
    RenderTextureScope texture(mRenderCost.Active() ? &mRenderCost : nullptr, mRenderCost.Active() && textureResource
                                                                                  ? textureResource->GetInitData()->Path
                                                                                  : "<native>");
    if (mRenderCost.Active() && textureResource) {
        mRenderCost.DescribeTexture(textureResource->Width, textureResource->Height,
                                   static_cast<uint32_t>(textureResource->Type), textureResource->Flags,
                                   textureResource->ImageDataSize,
                                   textureResource->mImageBuffer ? textureResource->mImageBuffer->size() : 0,
                                   static_cast<bool>(textureResource->mImageBuffer));
    }

    // Use palette_dram_addr (the original DRAM source) instead of palettes[]
    // (which always points to the staging buffer) so the same texture drawn
    // with different palettes gets distinct cache entries.
    TextureCacheKey key;
    if (fmt == G_IM_FMT_CI) {
        if (siz == G_IM_SIZ_4b) {
            uint8_t palSlot = paletteIndex / 8;
            key = { origAddr,
                    { palSlot == 0 ? mRdp->palette_dram_addr[0] : nullptr,
                      palSlot == 1 ? mRdp->palette_dram_addr[1] : nullptr },
                    fmt,
                    siz,
                    paletteIndex,
                    origSizeBytes };
        } else {
            // CI8 uses both palette halves
            key = { origAddr,     { mRdp->palette_dram_addr[0], mRdp->palette_dram_addr[1] }, fmt, siz, paletteIndex,
                    origSizeBytes };
        }
    } else {
        key = { origAddr, {}, fmt, siz, paletteIndex, origSizeBytes };
    }

    const bool cached = TextureCacheLookup(i, key);
    if (mRenderCost.Active()) {
        mRenderCost.NoteTextureCache(cached);
    }
    if (mPreludeMaterialBindingReuseEnabled && i >= 0 && i < 2) {
        mPreludeMaterialBoundResources[i] = textureResource.get();
    }
    if (cached) {
        return;
    }

    // Guard against zero-sized textures that would cause divide-by-zero
    // or GPU API errors in UploadTexture.
    if (mRdp->texture_tile[tile].line_size_bytes == 0 || mRdp->loaded_texture[tmemIdex].size_bytes == 0 ||
        origAddr == nullptr) {
        return;
    }

    if ((texFlags & TEX_FLAG_LOAD_AS_IMG) != 0) {
        ImportTextureImg(tile, importReplacement);
        return;
    }

    // if load as raw is set then we load_raw();
    if ((texFlags & TEX_FLAG_LOAD_AS_RAW) != 0) {
        ImportTextureRaw(tile, importReplacement);
        return;
    }

    switch (fmt) {
        case G_IM_FMT_RGBA:
            if (siz == G_IM_SIZ_16b) {
                ImportTextureRgba16(tile, importReplacement);
            } else if (siz == G_IM_SIZ_32b) {
                ImportTextureRgba32(tile, importReplacement);
            } else {
                SPDLOG_ERROR("RGBA Texture that isn't 16 or 32 bit. Size = {}", siz);
                // OTRTODO: Sometimes, seemingly randomly, we end up here. Could be a bad dlist, could be
                // something F3D does not have supported. Further investigation is needed.
            }
            break;
        case G_IM_FMT_IA:
            if (siz == G_IM_SIZ_4b) {
                ImportTextureIA4(tile, importReplacement);
            } else if (siz == G_IM_SIZ_8b) {
                ImportTextureIA8(tile, importReplacement);
            } else if (siz == G_IM_SIZ_16b) {
                ImportTextureIA16(tile, importReplacement);
            } else {
                SPDLOG_ERROR("IA Texture that isn't 4, 8, or 16 bit. Size = {}", siz);
                ;
            }
            break;
        case G_IM_FMT_CI:
            if (siz == G_IM_SIZ_4b) {
                ImportTextureCi4(tile, importReplacement);
            } else if (siz == G_IM_SIZ_8b) {
                ImportTextureCi8(tile, importReplacement);
            } else if (siz == G_IM_SIZ_16b) {
                // CI+16b is hardware-invalid on N64. The tile's fmt is likely
                // stale from a prior draw. Decode as RGBA16 instead.
                ImportTextureRgba16(tile, importReplacement);
            } else if (siz == G_IM_SIZ_32b) {
                ImportTextureRgba32(tile, importReplacement);
            } else {
                SPDLOG_ERROR("CI Texture with unexpected size = {}", siz);
            }
            break;
        case G_IM_FMT_I:
            if (siz == G_IM_SIZ_4b) {
                ImportTextureI4(tile, importReplacement);
            } else if (siz == G_IM_SIZ_8b) {
                ImportTextureI8(tile, importReplacement);
            } else {
                SPDLOG_ERROR("I Texture that isn't 4 or 8 bit. Size = {}", siz);
            }
            break;
        case G_IM_FMT_YUV:
            SPDLOG_ERROR("YUV Textures not supported");
            break;
        default:
            SPDLOG_ERROR("Invalid texture format. Fmt = {}", fmt);
            break;
    }
}

void Interpreter::ImportTextureMask(int i, int tile) {
    uint32_t tmemIndex = mRdp->texture_tile[tile].tmem_index;
    RawTexMetadata metadata = mRdp->loaded_texture[tmemIndex].raw_tex_metadata;

    if (metadata.resource == nullptr) {
        return;
    }

    auto maskIter = mMaskedTextures.find(GetBaseTexturePath(metadata.resource->GetInitData()->Path));
    if (maskIter == mMaskedTextures.end()) {
        return;
    }

    const uint8_t* orig_addr = maskIter->second.mask;

    if (orig_addr == nullptr) {
        return;
    }

    TextureCacheKey key = { orig_addr, {}, 0, 0, 0, 0 };

    if (TextureCacheLookup(i, key)) {
        return;
    }

    uint32_t width = mRdp->texture_tile[tile].line_size_bytes;
    uint32_t height = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].orig_size_bytes /
                      mRdp->texture_tile[tile].line_size_bytes;
    switch (mRdp->texture_tile[tile].siz) {
        case G_IM_SIZ_4b:
            width *= 2;
            break;
        case G_IM_SIZ_8b:
        default:
            break;
        case G_IM_SIZ_16b:
            width /= 2;
            break;
        case G_IM_SIZ_32b:
            width /= 4;
            break;
    }

    for (uint32_t texIndex = 0; texIndex < width * height; texIndex++) {
        uint8_t masked = orig_addr[texIndex];
        if (masked) {
            mTexUploadBuffer[4 * texIndex + 0] = 0;
            mTexUploadBuffer[4 * texIndex + 1] = 0;
            mTexUploadBuffer[4 * texIndex + 2] = 0;
            mTexUploadBuffer[4 * texIndex + 3] = 0xFF;
        } else {
            mTexUploadBuffer[4 * texIndex + 0] = 0;
            mTexUploadBuffer[4 * texIndex + 1] = 0;
            mTexUploadBuffer[4 * texIndex + 2] = 0;
            mTexUploadBuffer[4 * texIndex + 3] = 0;
        }
    }

    UploadTextureMeasured(mTexUploadBuffer, width, height);
}

void Interpreter::NormalizeVector(float v[3]) {
    float s = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= s;
    v[1] /= s;
    v[2] /= s;
}

void Interpreter::TransposedMatrixMul(float res[3], const float a[3], const float b[4][4]) {
    res[0] = a[0] * b[0][0] + a[1] * b[0][1] + a[2] * b[0][2];
    res[1] = a[0] * b[1][0] + a[1] * b[1][1] + a[2] * b[1][2];
    res[2] = a[0] * b[2][0] + a[1] * b[2][1] + a[2] * b[2][2];
}

void Interpreter::MatrixMul(float res[4][4], const float a[4][4], const float b[4][4]) {
    float tmp[4][4];
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            tmp[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j];
        }
    }
    memcpy(res, tmp, sizeof(tmp));
}

void Interpreter::CalculateNormalDir(const F3DLight_t* light, float coeffs[3]) {
    float light_dir[3] = { light->dir[0] / 127.0f, light->dir[1] / 127.0f, light->dir[2] / 127.0f };

    Interpreter::TransposedMatrixMul(coeffs, light_dir,
                                     mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1]);
    Interpreter::NormalizeVector(coeffs);
}

// SOH [Enhancement] Resolve the single effective light for the current object's toon shading:
// ambient from the binding's ambient light, and the key direction/colour from the application-supplied
// gSPToonKey (defaulting to a straight-on white key if none was provided this batch). The application
// chooses and eases the key; the renderer just consumes it.
void Interpreter::SelectToonLight() {
    int amb_idx = mRsp->current_num_lights - 1;
    if (amb_idx < 0) {
        amb_idx = 0;
    }
    mRsp->toon_ambient[0] = mRsp->current_lights[amb_idx].l.col[0] / 255.0f;
    mRsp->toon_ambient[1] = mRsp->current_lights[amb_idx].l.col[1] / 255.0f;
    mRsp->toon_ambient[2] = mRsp->current_lights[amb_idx].l.col[2] / 255.0f;

    // SOH [Enhancement] The game supplies one world-space key light per object via gSPToonKey. The
    // forwarded normals are world-space too (see GfxSpVertex), so the key is used as-is — no
    // object-space transform (which would only be correct for one limb of a batched skeletal actor,
    // but they share a single light uniform). The game drives a single Wind Waker-style key (sun by
    // day, animating to torches at night).
    if (!mRsp->toon_key_valid) {
        // A toon batch reached here with no key supplied. Not expected in normal use — the game emits
        // gSPToonKey before every object's geometry — so default to a straight-on white key that at
        // least lights the object evenly rather than leaving the shade undefined.
        mRsp->toon_light_dir[0] = 0.0f;
        mRsp->toon_light_dir[1] = 0.0f;
        mRsp->toon_light_dir[2] = 1.0f;
        mRsp->toon_light_color[0] = 1.0f;
        mRsp->toon_light_color[1] = 1.0f;
        mRsp->toon_light_color[2] = 1.0f;
        return;
    }

    mRsp->toon_light_dir[0] = mRsp->toon_key_dir[0];
    mRsp->toon_light_dir[1] = mRsp->toon_key_dir[1];
    mRsp->toon_light_dir[2] = mRsp->toon_key_dir[2];
    // Guard a zero-length key (s8 quantization can collapse a small direction) so NormalizeVector
    // doesn't divide by zero and produce NaNs — fall back to straight-on.
    float key_len2 = mRsp->toon_light_dir[0] * mRsp->toon_light_dir[0] +
                     mRsp->toon_light_dir[1] * mRsp->toon_light_dir[1] +
                     mRsp->toon_light_dir[2] * mRsp->toon_light_dir[2];
    if (key_len2 < 1e-8f) {
        mRsp->toon_light_dir[0] = 0.0f;
        mRsp->toon_light_dir[1] = 0.0f;
        mRsp->toon_light_dir[2] = 1.0f;
    } else {
        NormalizeVector(mRsp->toon_light_dir);
    }
    mRsp->toon_light_color[0] = mRsp->toon_key_color[0];
    mRsp->toon_light_color[1] = mRsp->toon_key_color[1];
    mRsp->toon_light_color[2] = mRsp->toon_key_color[2];
}

void Interpreter::GfxSpMatrix(uint8_t parameters, const int32_t* addr) {
    float matrix[4][4];

    if (auto it = mCurMtxReplacements->find((Mtx*)addr); it != mCurMtxReplacements->end()) {
#if defined(GBI_FLOATS) || defined(GBI_FLOAT_MTX)
        // Float matrices: no fixed-point quantisation (the int cast below overflows past +/-32767).
        memcpy(matrix, it->second.mf, sizeof(matrix));
#else
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j++) {
                float v = it->second.mf[i][j];
                int as_int = (int)(v * 65536.0f);
                matrix[i][j] = as_int * (1.0f / 65536.0f);
            }
        }
#endif
    } else {
#if defined(GBI_FLOATS) || defined(GBI_FLOAT_MTX)
        // For a modified GBI where fixed point values are replaced with floats
        memcpy(matrix, addr, sizeof(matrix));
#else
        // Original GBI where fixed point matrices are used
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j += 2) {
                int32_t int_part = addr[i * 2 + j / 2];
                uint32_t frac_part = addr[8 + i * 2 + j / 2];
                matrix[i][j] = (int32_t)((int_part & 0xffff0000) | (frac_part >> 16)) / 65536.0f;
                matrix[i][j + 1] = (int32_t)((int_part << 16) | (frac_part & 0xffff)) / 65536.0f;
            }
        }
#endif
    }

    const int8_t mtx_projection = get_attr(MTX_PROJECTION);
    const int8_t mtx_load = get_attr(MTX_LOAD);
    const int8_t mtx_push = get_attr(MTX_PUSH);

    if (parameters & mtx_projection) {
        if (parameters & mtx_load) {
            memcpy(mRsp->P_matrix, matrix, sizeof(matrix));
        } else {
            MatrixMul(mRsp->P_matrix, matrix, mRsp->P_matrix);
        }
    } else { // G_MTX_MODELVIEW
        if ((parameters & mtx_push) && mRsp->modelview_matrix_stack_size < 11) {
            ++mRsp->modelview_matrix_stack_size;
            memcpy(mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1],
                   mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 2], sizeof(matrix));
        }
        if (parameters & mtx_load) {
            if (mRsp->modelview_matrix_stack_size == 0)
                ++mRsp->modelview_matrix_stack_size;
            memcpy(mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1], matrix, sizeof(matrix));
        } else {
            MatrixMul(mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1], matrix,
                      mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1]);
        }
        mRsp->lights_changed = 1;
    }
    MatrixMul(mRsp->MP_matrix, mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1], mRsp->P_matrix);
}

void Interpreter::GfxSpPopMatrix(uint32_t count) {
    while (count--) {
        if (mRsp->modelview_matrix_stack_size > 0) {
            --mRsp->modelview_matrix_stack_size;
            if (mRsp->modelview_matrix_stack_size > 0) {
                MatrixMul(mRsp->MP_matrix, mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1],
                          mRsp->P_matrix);
            }
        }
    }
    mRsp->lights_changed = true;
}

float Interpreter::AdjXForAspectRatio(float x) const {
    // Skip widescreen adjustment for fixed-size off-screen FBs (HUD elements,
    // small capture buffers), or those which specify a fixed aspect ratio.
    if (mFbActive && mActiveFrameBuffer != mFrameBuffers.end() &&
        (!mActiveFrameBuffer->second.resize || mActiveFrameBuffer->second.forceFixedAspect)) {
        return x;
    } else {
        return x * (4.0f / 3.0f) / ((float)mCurDimensions.width / (float)mCurDimensions.height);
    }
}

// Scale the width and height value based on the ratio of the viewport to the native size
void Interpreter::AdjustWidthHeightForScale(uint32_t& width, uint32_t& height, uint32_t nativeWidth,
                                            uint32_t nativeHeight) const {
    width = round(width * (mCurDimensions.width / (2.0f * (nativeWidth / 2))));
    height = round(height * (mCurDimensions.height / (2.0f * (nativeHeight / 2))));

    if (width == 0) {
        width = 1;
    }
    if (height == 0) {
        height = 1;
    }
}

void Interpreter::GfxSpVertex(size_t n_vertices, size_t dest_index, const F3DVtx* vertices) {
    if (mFieldWater.active) mFieldWater.Mark(dest_index, n_vertices, false);
    if (!mVertexInterpolation.empty()) {
        vertices = static_cast<const F3DVtx*>(ResolveInterpolatedVertices(vertices, mVertexInterpolation));
    }
    if (mRenderCost.Active()) {
        mRenderCost.MutableReport().vertices += n_vertices;
    }
    // Lighting and generated UVs depend only on the normal within a directional
    // batch. Retain one result for adjacent shared normals; positional lights
    // still evaluate every position. Nothing survives this vertex command.
    const bool reuseNormal = (mRsp->geometry_mode & (G_LIGHTING | G_LIGHTING_POSITIONAL)) == G_LIGHTING &&
                             (mRsp->current_num_lights > 1 || (mRsp->geometry_mode & G_TEXTURE_GEN));
    const bool shadowLit = !mModelTint.empty() && mModelTint.back().a != 0 && mShaderStack.empty() &&
                           (mRsp->geometry_mode & G_LIGHTING) != 0;
    // The command cannot change matrix or capture scopes between its vertices.
    const bool positional = (mRsp->geometry_mode & G_LIGHTING_POSITIONAL) != 0;
    const bool toonLit = (mRsp->geometry_mode & G_LIGHTING) && (mRdp->toon || mRdp->toon_shadow);
    const bool captureWorld = mRsp->modelview_matrix_stack_size &&
                              (toonLit || mFieldGrass.active || mFieldWater.active || mFieldWetness.open ||
                               mFieldFog.NeedsGeometry() || (mHydromancerMode && mHydromancerMode != 9));
    const bool captureNormal = mRsp->modelview_matrix_stack_size &&
                               (toonLit || ((mRsp->geometry_mode & G_LIGHTING) && (shadowLit || mHydromancerMode)));
    for (size_t i = 0; i < n_vertices; i++, dest_index++) {
        const F3DVtx_t* v = &vertices[i].v;
        const F3DVtx_tn* vn = &vertices[i].n;
        struct LoadedVertex* d = &mRsp->loaded_vertices[dest_index];

        if (v == nullptr) {
            return;
        }

        float x = v->ob[0] * mRsp->MP_matrix[0][0] + v->ob[1] * mRsp->MP_matrix[1][0] +
                  v->ob[2] * mRsp->MP_matrix[2][0] + mRsp->MP_matrix[3][0];
        float y = v->ob[0] * mRsp->MP_matrix[0][1] + v->ob[1] * mRsp->MP_matrix[1][1] +
                  v->ob[2] * mRsp->MP_matrix[2][1] + mRsp->MP_matrix[3][1];
        float z = v->ob[0] * mRsp->MP_matrix[0][2] + v->ob[1] * mRsp->MP_matrix[1][2] +
                  v->ob[2] * mRsp->MP_matrix[2][2] + mRsp->MP_matrix[3][2];
        float w = v->ob[0] * mRsp->MP_matrix[0][3] + v->ob[1] * mRsp->MP_matrix[1][3] +
                  v->ob[2] * mRsp->MP_matrix[2][3] + mRsp->MP_matrix[3][3];

        float world_pos[3] = { 0.0 };
        if ((positional || captureWorld) && mRsp->modelview_matrix_stack_size) {
            float(*mtx)[4] = mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1];
            world_pos[0] = v->ob[0] * mtx[0][0] + v->ob[1] * mtx[1][0] + v->ob[2] * mtx[2][0] + mtx[3][0];
            world_pos[1] = v->ob[0] * mtx[0][1] + v->ob[1] * mtx[1][1] + v->ob[2] * mtx[2][1] + mtx[3][1];
            world_pos[2] = v->ob[0] * mtx[0][2] + v->ob[1] * mtx[1][2] + v->ob[2] * mtx[2][2] + mtx[3][2];
        }

        x = AdjXForAspectRatio(x);

        short U = v->tc[0] * mRsp->texture_scaling_factor.s >> 16;
        short V = v->tc[1] * mRsp->texture_scaling_factor.t >> 16;

        if (mRsp->geometry_mode & G_LIGHTING) {
            if (mRsp->lights_changed) {
                for (int i = 0; i < mRsp->current_num_lights - 1; i++) {
                    CalculateNormalDir(&mRsp->current_lights[i].l, mRsp->current_lights_coeffs[i]);
                }
                /*static const Light_t lookat_x = {{0, 0, 0}, 0, {0, 0, 0}, 0, {127, 0, 0}, 0};
                static const Light_t lookat_y = {{0, 0, 0}, 0, {0, 0, 0}, 0, {0, 127, 0}, 0};*/
                CalculateNormalDir(&mRsp->lookat[0], mRsp->current_lookat_coeffs[0]);
                CalculateNormalDir(&mRsp->lookat[1], mRsp->current_lookat_coeffs[1]);
                if (mRdp->toon) { // SOH [Enhancement] toon lighting: cache the dominant light
                    SelectToonLight();
                }
                mRsp->lights_changed = false;
            }

            if (reuseNormal && i != 0 && vn->n[0] == vertices[i - 1].n.n[0] &&
                vn->n[1] == vertices[i - 1].n.n[1] && vn->n[2] == vertices[i - 1].n.n[2]) {
                d->color.r = d[-1].color.r;
                d->color.g = d[-1].color.g;
                d->color.b = d[-1].color.b;
                if (mRsp->geometry_mode & G_TEXTURE_GEN) {
                    U = d[-1].u;
                    V = d[-1].v;
                }
            } else {
                int r = mRsp->current_lights[mRsp->current_num_lights - 1].l.col[0];
                int g = mRsp->current_lights[mRsp->current_num_lights - 1].l.col[1];
                int b = mRsp->current_lights[mRsp->current_num_lights - 1].l.col[2];

                for (int i = 0; i < mRsp->current_num_lights - 1; i++) {
                    float intensity = 0;
                    if ((mRsp->geometry_mode & G_LIGHTING_POSITIONAL) && (mRsp->current_lights[i].p.unk3 != 0)) {
                        // Calculate distance from the light to the vertex
                        float dist_vec[3] = { mRsp->current_lights[i].p.pos[0] - world_pos[0],
                                              mRsp->current_lights[i].p.pos[1] - world_pos[1],
                                              mRsp->current_lights[i].p.pos[2] - world_pos[2] };
                        float dist_sq =
                            dist_vec[0] * dist_vec[0] + dist_vec[1] * dist_vec[1] +
                            dist_vec[2] * dist_vec[2] * 2; // The *2 comes from GLideN64, unsure of why it does it
                        float dist = sqrt(dist_sq);

                        // Transform distance vector (which acts as a direction light vector) into model's space
                        float light_model[3];
                        TransposedMatrixMul(light_model, dist_vec,
                                            mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1]);

                        // Calculate intensity for each axis using standard formula for intensity
                        float light_intensity[3];
                        for (int light_i = 0; light_i < 3; light_i++) {
                            light_intensity[light_i] = 4.0f * light_model[light_i] / dist_sq;
                            light_intensity[light_i] = std::clamp(light_intensity[light_i], -1.0f, 1.0f);
                        }

                        // Adjust intensity based on surface normal and sum up total
                        float total_intensity =
                            light_intensity[0] * vn->n[0] + light_intensity[1] * vn->n[1] + light_intensity[2] * vn->n[2];
                        total_intensity = std::clamp(total_intensity, -1.0f, 1.0f);

                        // Attenuate intensity based on attenuation values.
                        // Example formula found at https://ogldev.org/www/tutorial20/tutorial20.html
                        // Specific coefficients for MM's microcode sourced from GLideN64
                        // https://github.com/gonetz/GLideN64/blob/3b43a13a80dfc2eb6357673440b335e54eaa3896/src/gSP.cpp#L636
                        float distf = floorf(dist);
                        float attenuation = (distf * mRsp->current_lights[i].p.unk7 * 2.0f +
                                             distf * distf * mRsp->current_lights[i].p.unkE / 8.0f) /
                                                (float)0xFFFF +
                                            1.0f;
                        intensity = total_intensity / attenuation;
                    } else {
                        intensity += vn->n[0] * mRsp->current_lights_coeffs[i][0];
                        intensity += vn->n[1] * mRsp->current_lights_coeffs[i][1];
                        intensity += vn->n[2] * mRsp->current_lights_coeffs[i][2];
                        intensity /= 127.0f;
                    }
                    if (intensity > 0.0f) {
                        r += intensity * mRsp->current_lights[i].l.col[0];
                        g += intensity * mRsp->current_lights[i].l.col[1];
                        b += intensity * mRsp->current_lights[i].l.col[2];
                    }
                }

                d->color.r = r > 255 ? 255 : r;
                d->color.g = g > 255 ? 255 : g;
                d->color.b = b > 255 ? 255 : b;

                if (mRsp->geometry_mode & G_TEXTURE_GEN) {
                    float dotx = 0, doty = 0;
                    dotx += vn->n[0] * mRsp->current_lookat_coeffs[0][0];
                    dotx += vn->n[1] * mRsp->current_lookat_coeffs[0][1];
                    dotx += vn->n[2] * mRsp->current_lookat_coeffs[0][2];
                    doty += vn->n[0] * mRsp->current_lookat_coeffs[1][0];
                    doty += vn->n[1] * mRsp->current_lookat_coeffs[1][1];
                    doty += vn->n[2] * mRsp->current_lookat_coeffs[1][2];

                    dotx /= 127.0f;
                    doty /= 127.0f;

                    dotx = Ship::Math::clamp(dotx, -1.0f, 1.0f);
                    doty = Ship::Math::clamp(doty, -1.0f, 1.0f);

                    if (mRsp->geometry_mode & G_TEXTURE_GEN_LINEAR) {
                        // Not sure exactly what formula we should use to get accurate values
                        /*dotx = (2.906921f * dotx * dotx + 1.36114f) * dotx;
                        doty = (2.906921f * doty * doty + 1.36114f) * doty;
                        dotx = (dotx + 1.0f) / 4.0f;
                        doty = (doty + 1.0f) / 4.0f;*/
                        dotx = acosf(-dotx) /* M_PI */ * 0.159155f;
                        doty = acosf(-doty) /* M_PI */ * 0.159155f;
                    } else {
                        dotx = (dotx + 1.0f) / 4.0f;
                        doty = (doty + 1.0f) / 4.0f;
                    }

                    U = (int32_t)(dotx * mRsp->texture_scaling_factor.s);
                    V = (int32_t)(doty * mRsp->texture_scaling_factor.t);
                }
            }
        } else {
            d->color.r = v->cn[0];
            d->color.g = v->cn[1];
            d->color.b = v->cn[2];
        }

        if (captureWorld) {
            d->wx = world_pos[0];
            d->wy = world_pos[1];
            d->wz = world_pos[2];
        }
        if (captureNormal) {
            const auto* mv = mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1];
            d->nx = vn->n[0] * mv[0][0] + vn->n[1] * mv[1][0] + vn->n[2] * mv[2][0];
            d->ny = vn->n[0] * mv[0][1] + vn->n[1] * mv[1][1] + vn->n[2] * mv[2][1];
            d->nz = vn->n[0] * mv[0][2] + vn->n[1] * mv[1][2] + vn->n[2] * mv[2][2];
        }
        d->shadowLight = 0.5f;
        if (shadowLit) {
            const float length = std::sqrt(d->nx * d->nx + d->ny * d->ny + d->nz * d->nz);
            if (length > 0.0f) {
                const float facing = (-0.36f * d->nx + 0.86f * d->ny + 0.36f * d->nz) / length;
                d->shadowLight = std::clamp(0.5f + 0.5f * facing, 0.0f, 1.0f);
            }
        }

        d->u = U;
        d->v = V;

        // trivial clip rejection
        d->clip_rej = 0;
        if (x < -w) {
            d->clip_rej |= 1; // CLIP_LEFT
        }
        if (x > w) {
            d->clip_rej |= 2; // CLIP_RIGHT
        }
        if (y < -w) {
            d->clip_rej |= 4; // CLIP_BOTTOM
        }
        if (y > w) {
            d->clip_rej |= 8; // CLIP_TOP
        }
        // if (z < -w) d->clip_rej |= 16; // CLIP_NEAR
        if (z > w) {
            d->clip_rej |= 32; // CLIP_FAR
        }

        d->x = x;
        d->y = y;
        d->z = z;
        d->w = w;

        if (mRsp->geometry_mode & G_FOG) {
            if (fabsf(w) < 0.001f) {
                // To avoid division by zero
                w = 0.001f;
            }

            float winv = 1.0f / w;
            if (winv < 0.0f) {
                winv = std::numeric_limits<int16_t>::max();
            }

            float fog_z = z * winv * mRsp->fog_mul + mRsp->fog_offset;
            fog_z = Ship::Math::clamp(fog_z, 0.0f, 255.0f);
            // Preserve a fraction of distant native texture contrast where
            // the legacy fog ramp saturates before the far shoreline.
            if (mRoomHaze && fog_z > 140.f)
                fog_z = 140.f + (fog_z - 140.f) * .51f;
            d->color.a = fog_z; // Use alpha variable to store fog factor
        } else {
            d->color.a = v->cn[3];
        }
    }
}

void Interpreter::GfxSpModifyVertex(uint16_t vtx_idx, uint8_t where, uint32_t val) {
    SUPPORT_CHECK(where == G_MWO_POINT_ST);

    int16_t s = (int16_t)(val >> 16);
    int16_t t = (int16_t)val;

    LoadedVertex* v = &mRsp->loaded_vertices[vtx_idx];
    v->u = s;
    v->v = t;
}

static uint8_t AutumnForestLayer(std::string_view path) {
    if (path.starts_with("__OTR__"))
        path.remove_prefix(7);
    if (path.starts_with("@mm:"))
        path.remove_prefix(4);
    if (path.starts_with("alt/"))
        path.remove_prefix(4);
    constexpr std::string_view base = "scenes/nonmq/Z2_00KEIKOKU/";
    constexpr std::string_view scene = "scenes/nonmq/Z2_00KEIKOKU_scene/";
    if (path.starts_with(base))
        path.remove_prefix(base.size());
    else if (path.starts_with(scene))
        path.remove_prefix(scene.size());
    else
        return 0;
    return path == "Z2_00KEIKOKUTex_034098" ? 1 : path == "Z2_00KEIKOKUTex_037098" ? 2 : 0;
}

// Observe the two Termina forest layers after shader selection, rather than
// assuming that a bound seasonal display-list wrapper reached the actual draw.
static void TraceAutumnForestDraw(const RawTexMetadata& metadata, const RDP& rdp, bool vertexGray, uint64_t shader0,
                                  uint64_t shader1, uint32_t tile, GfxRenderingAPI* backend) {
    if (!metadata.resource)
        return;
    const auto init = metadata.resource->GetInitData();
    if (!init)
        return;
    const auto identity = metadata.autumnForestLayer ? metadata.autumnForestLayer : AutumnForestLayer(init->Path);
    if (identity == 0 || identity > 2)
        return;
    const auto layer = identity - 1;
    struct Sample {
        std::string path;
        std::array<uint64_t, 7> state{};
        unsigned count = 0;
    };
    static std::array<Sample, 2> previous;
    auto& sample = previous[layer];
    if (sample.count >= 16)
        return;
    const auto& color = rdp.grayscale_color;
    const uint32_t rgba = uint32_t(color.r) << 24 | uint32_t(color.g) << 16 | uint32_t(color.b) << 8 | color.a;
    const bool shaderGray = (shader1 & SHADER_OPT(GRAYSCALE)) != 0;
    const auto& texture = *metadata.resource;
    const unsigned tmem = rdp.texture_tile[tile].tmem_index;
    const std::array<uint64_t, 7> state = { uint64_t(rdp.grayscale) | uint64_t(vertexGray) << 1,
                                            // An unused palette can change during unrelated draws while tint is Off.
                                            rdp.grayscale || vertexGray || shaderGray ? rgba : 0, shader0, shader1,
                                            uint64_t(tile) | uint64_t(tmem) << 32,
                                            uint64_t(texture.Type) | uint64_t(texture.Width) << 16 |
                                                uint64_t(texture.Height) << 32,
                                            reinterpret_cast<uintptr_t>(metadata.resource.get()) };
    if (sample.count && sample.path == init->Path && sample.state == state)
        return;
    auto owner = init->Parent;
    if (!owner)
        owner = ActiveResMgr()->GetArchiveManager()->GetArchiveFromFile(init->Path);
    static const std::string noArchive = "<unknown>";
    const auto& archive = owner ? owner->GetPath() : noArchive;
    sample.path = init->Path;
    sample.state = state;
    ++sample.count;
    SPDLOG_INFO(
        "[AutumnForestDraw] layer={} texture={} path_owner_archive={} format={} dimensions={}x{} tile={} tmem={} "
        "rdp_gray={} vertex_gray={} rgba={:08X} shader_gray={} shader0={:016X} shader1={:016X} "
        "backend={} sample={}/16",
        layer == 0 ? "wallpaper" : "canopy", init->Path, archive, int(texture.Type), texture.Width, texture.Height,
        tile, tmem, rdp.grayscale, vertexGray, rgba, shaderGray, shader0, shader1, backend->GetName(), sample.count);
}

static uint8_t ZoraCosmeticLayer(std::string_view path) {
    if (path.find("objects/object_link_zora") == std::string_view::npos)
        return 0;
    return path.find("Eyes") != std::string_view::npos ? 1 : 2;
}

// Bounded runtime evidence for the Zora pack's cosmetic targets. Only drawn
// Zora textures reach this probe; shader IDs/colors and the selected archive
// distinguish a correct source overlay from a different runtime resource.
static void TraceZoraCosmeticDraw(const RawTexMetadata& metadata, const RDP& rdp, bool vertexGray,
                                  uint64_t shader0, uint64_t shader1, uint32_t tile) {
    if (!metadata.zoraCosmeticLayer || !metadata.resource)
        return;
    const auto init = metadata.resource->GetInitData();
    if (!init)
        return;
    struct Sample {
        std::string path;
        std::array<uint64_t, 7> state{};
        unsigned count = 0, zeroAlpha = 0, partialAlpha = 0, pixels = 0;
    };
    static std::array<Sample, 2> previous;
    static std::set<std::pair<std::string, std::array<uint64_t, 7>>> seen;
    auto& sample = previous[metadata.zoraCosmeticLayer - 1];
    if (sample.count >= 64)
        return;
    const auto rgba = [](const auto& color) {
        return uint32_t(color.r) << 24 | uint32_t(color.g) << 16 | uint32_t(color.b) << 8 | color.a;
    };
    const auto pointer = reinterpret_cast<uintptr_t>(metadata.resource.get());
    const std::array<uint64_t, 7> state = { shader0, shader1, rgba(rdp.prim_color), rgba(rdp.env_color), pointer,
                                            uint64_t(tile) | uint64_t(rdp.texture_tile[tile].tmem_index) << 32,
                                            uint64_t(rdp.grayscale) | uint64_t(vertexGray) << 1 |
                                                uint64_t(ActiveResMgr()->IsAltAssetsEnabled()) << 2 };
    if (!seen.emplace(init->Path, state).second)
        return;
    const auto& texture = *metadata.resource;
    if (!sample.count || sample.path != init->Path || sample.state[4] != pointer) {
        sample.zeroAlpha = sample.partialAlpha = sample.pixels = 0;
        if (texture.Type == TextureType::RGBA32bpp && texture.ImageData) {
            sample.pixels = texture.ImageDataSize / 4;
            for (size_t i = 3; i < texture.ImageDataSize; i += 4) {
                sample.zeroAlpha += texture.ImageData[i] == 0;
                sample.partialAlpha += texture.ImageData[i] > 0 && texture.ImageData[i] < 255;
            }
        }
    }
    auto owner = init->Parent;
    auto archives = ActiveResMgr()->GetArchiveManager();
    if (!owner && archives->HasFile(init->Path))
        owner = archives->GetArchiveFromFile(init->Path);
    sample.path = init->Path;
    sample.state = state;
    ++sample.count;
    SPDLOG_INFO(
        "[ZoraCosmeticDraw] layer={} texture={} archive={} pointer={:X} alt={} format={} dimensions={}x{} "
        "scale={}x{} flags={} alpha_zero={} alpha_partial={} pixels={} prim={:08X} env={:08X} "
        "gray={} vertex_gray={} shader0={:016X} shader1={:016X} tile={} sample={}/64",
        metadata.zoraCosmeticLayer == 1 ? "eyes" : "model", init->Path,
        owner ? owner->GetPath() : "<unknown>", pointer, ActiveResMgr()->IsAltAssetsEnabled(), int(texture.Type),
        texture.Width, texture.Height, texture.HByteScale, texture.VPixelScale, texture.Flags, sample.zeroAlpha,
        sample.partialAlpha, sample.pixels, rgba(rdp.prim_color), rgba(rdp.env_color), rdp.grayscale, vertexGray,
        shader0, shader1, tile, sample.count);
}

void Interpreter::GfxSpTri1(uint8_t vtx1_idx, uint8_t vtx2_idx, uint8_t vtx3_idx, bool is_rect) {
    if (mTriangleStateReuseAllowed) {
        if (!mTriangleState.valid || mTriangleState.reusePackedVertices) {
            GfxSpTri1Impl<true, true>(vtx1_idx, vtx2_idx, vtx3_idx, is_rect);
        } else {
            GfxSpTri1Impl<true, false>(vtx1_idx, vtx2_idx, vtx3_idx, is_rect);
        }
    } else {
        GfxSpTri1Impl<false, false>(vtx1_idx, vtx2_idx, vtx3_idx, is_rect);
    }
}

template <bool ReuseState, bool PackVertices>
void Interpreter::GfxSpTri1Impl(uint8_t vtx1_idx, uint8_t vtx2_idx, uint8_t vtx3_idx, bool is_rect) {
    // Nightstalker's exact Ambush transfer frame submits no local model
    // triangles. This also covers custom sub-materials and shadow capture:
    // no hidden fragments can write color or depth on any graphics backend.
    // The paired material pop restores ordinary submission; UI rectangles
    // remain outside this world-geometry effect.
    if (mHydromancerMode == 9 && !is_rect) return;
    if (mRenderCost.Active()) {
        ++mRenderCost.MutableReport().triangles;
    }
    struct LoadedVertex* v1 = &mRsp->loaded_vertices[vtx1_idx];
    struct LoadedVertex* v2 = &mRsp->loaded_vertices[vtx2_idx];
    struct LoadedVertex* v3 = &mRsp->loaded_vertices[vtx3_idx];
    struct LoadedVertex* v_arr[3] = { v1, v2, v3 };

    // SOH [Enhancement] Actor shadow: while the shadow pass is armed for this object, record its world-space
    // triangles here (before any culling, so the whole silhouette is captured). FlushToonShadow drains them
    // at the object boundary. is_rect screen-space quads (UI) have no world position, so skip them. The
    // replayed shadow geometry itself runs with toon_shadow cleared, so it is never re-captured. NOTE: this
    // is gated on toon_shadow only (NOT mRdp->toon), so shadows work even when the cel relight is disabled.
    if (mRdp->toon_shadow && !is_rect && (mRsp->geometry_mode & G_LIGHTING)) {
        for (int si = 0; si < 3; si++) {
            mShadowVerts.push_back(v_arr[si]->wx);
            mShadowVerts.push_back(v_arr[si]->wy);
            mShadowVerts.push_back(v_arr[si]->wz);
        }
    }

    // Roof edges remain physical runoff sources even when the roof's
    // upper face is hidden by backface/frustum culling in third person.
    // Capture only depth-writing static room geometry; never replay the
    // culled triangles themselves or change their native culling.
    auto captureCulledEave = [&]() {
        if (!mFieldWetness.WantsEaves() || mFbActive || is_rect || mHydromancerMode ||
            !mShaderStack.empty() || !mRsp->modelview_matrix_stack_size ||
            !(mRsp->geometry_mode & G_ZBUFFER) ||
            (!mModelOpacity.empty() && mModelOpacity.back()<1.f)) return;
        const uint32_t mode=mRdp->other_mode_l;
        const bool blended=((mode & (3U<<20))==(G_BL_CLR_MEM<<20) && (mode & (3U<<16))==(G_BL_1MA<<16)) ||
                           ((mode & (3U<<22))==(G_BL_CLR_MEM<<22) && (mode & (3U<<18))==(G_BL_1MA<<18));
        const bool invisible=(mode & (3U<<24))==(G_BL_0<<24) && (mode & (3U<<20))==(G_BL_CLR_MEM<<20);
        if (blended || invisible || (mode & (Z_CMP|Z_UPD))!=(Z_CMP|Z_UPD) ||
            (mode & (G_ZS_PRIM|CVG_X_ALPHA)) || (mode & (3U<<G_MDSFT_ALPHACOMPARE)) ||
            (mode & ZMODE_DEC)==ZMODE_DEC) return;
        auto& meta=mRdp->loaded_texture[mRdp->texture_tile[mRdp->first_tile_index].tmem_index].raw_tex_metadata;
        const unsigned family = mFieldWetness.MaterialFamily();
        if (meta.wetSurfaceFamily!=family) {
            const auto init=meta.resource ? meta.resource->GetInitData() : nullptr;
            meta.wetSurfaceMaterial =
                init ? FieldWetness::Material(init->Path, mFieldWetness.materialMode, mFieldWetness.ExtendedBuildings(),
                                              mFieldWetness.ExposedGround())
                     : 0;
            meta.wetSurfaceFamily=family;
        }
        const auto material=meta.wetSurfaceMaterial;
        FieldWetness::Capture::Receiver surface;
        if (!material || !mFieldWetness.Eligible(*v1,*v2,*v3,material,&surface) ||
            surface.kind!=FieldWetness::RoofFilm ||
            !mFieldWetness.Camera(mRsp->P_matrix,AdjXForAspectRatio(1.f),mRdp->viewport,mRdp->fog_color)) return;
        const auto& scissor=mRdp->scissor;
        const auto clip=mRapi->GetClipParameters();
        mFieldWetness.RecordEave(*v1,*v2,*v3,material,clip.invertY,clip.z_is_from_0_to_1,
                                {int(scissor.x),int(scissor.y),int(scissor.width),int(scissor.height)}, &surface);
    };

    // if (rand()%2) return;

    if (v1->clip_rej & v2->clip_rej & v3->clip_rej) {
        // Offscreen ground can still support visible air near the player.
        // Capture only plausible opaque terrain; the fog receiver bounds
        // the extra work to the player-local grid (the native draw is culled).
        const uint32_t mode = mRdp->other_mode_l;
        const bool blended = ((mode & (3U << 20)) == (G_BL_CLR_MEM << 20) &&
                              (mode & (3U << 16)) == (G_BL_1MA << 16)) ||
                             ((mode & (3U << 22)) == (G_BL_CLR_MEM << 22) &&
                              (mode & (3U << 18)) == (G_BL_1MA << 18));
        const bool invisible = (mode & (3U << 24)) == (G_BL_0 << 24) && (mode & (3U << 20)) == (G_BL_CLR_MEM << 20);
        if (mFieldFog.NeedsGeometry() && !mFbActive && !is_rect && !blended && !invisible &&
            (mModelOpacity.empty() || mModelOpacity.back() >= 1.f) && !mHydromancerMode && mShaderStack.empty() &&
            mRsp->modelview_matrix_stack_size && (mRsp->geometry_mode & G_ZBUFFER) &&
            (mode & (Z_CMP | Z_UPD)) == (Z_CMP | Z_UPD) && !(mode & (G_ZS_PRIM | CVG_X_ALPHA)) &&
            !(mode & (3U << G_MDSFT_ALPHACOMPARE)) && (mode & ZMODE_DEC) != ZMODE_DEC &&
            mFieldFog.Camera(mRsp->P_matrix, AdjXForAspectRatio(1.f), mRdp->viewport, mRdp->fog_color)) {
            mFieldFog.AddNear(*v1, *v2, *v3);
        }
        captureCulledEave();
        return;
    }

    const uint32_t cull_both = get_attr(CULL_BOTH);
    const uint32_t cull_front = get_attr(CULL_FRONT);
    const uint32_t cull_back = get_attr(CULL_BACK);

    if ((mRsp->geometry_mode & cull_both) != 0) {
        float dx1 = v1->x / (v1->w) - v2->x / (v2->w);
        float dy1 = v1->y / (v1->w) - v2->y / (v2->w);
        float dx2 = v3->x / (v3->w) - v2->x / (v2->w);
        float dy2 = v3->y / (v3->w) - v2->y / (v2->w);
        float cross = dx1 * dy2 - dy1 * dx2;

        if ((v1->w < 0) ^ (v2->w < 0) ^ (v3->w < 0)) {
            // If one vertex lies behind the eye, negating cross will give the correct result.
            // If all vertices lie behind the eye, the triangle will be rejected anyway.
            cross = -cross;
        }

        // G_EX_INVERT_CULLING is a LUS extension, not tied to a specific ucode,
        // so apply it regardless of the active microcode handler.
        if ((mRsp->extra_geometry_mode & G_EX_INVERT_CULLING) != 0) {
            cross = -cross;
        }

        auto cull_type = mRsp->geometry_mode & cull_both;

        if (cull_type == cull_front) {
            if (cross <= 0) {
                captureCulledEave();
                return;
            }
        } else if (cull_type == cull_back) {
            if (cross >= 0) {
                captureCulledEave();
                return;
            }
        } else if (cull_type == cull_both) {
            // Why is this even an option?
            return;
        }
    }

    // A runtime terrain copy can request neutral shading. Consult the primary
    // render tile rather than the last loaded image (which may be a palette or
    // detail map). Screen rectangles and unused/stale texture slots opt out.
    const auto& primaryTexture =
        mRdp->loaded_texture[mRdp->texture_tile[mRdp->first_tile_index].tmem_index].raw_tex_metadata.resource;
    bool neutralizeShading = !is_rect && primaryTexture && primaryTexture->NeutralizeShading;

    // Keep the disabled specialization's working values local, as in the
    // original path; only the enabled specialization reads/writes cached state.
    ColorCombiner* comb;
    bool use_alpha, use_blend_color, use_fog, use_grayscale, use_toon;
    const bool useModelOpacity = !mModelOpacity.empty() && !is_rect && mShaderStack.empty() &&
                                 mModelOpacity.back() < 1.0f;
    const bool useModelTint = !mModelTint.empty() && mModelTint.back().a != 0 && !is_rect && mShaderStack.empty();
    // Lit form draws use the normal lane followed by a player-relative position.
    const bool useWater = mHydromancerMode == 1 && !is_rect &&
                          (mRsp->geometry_mode & G_LIGHTING) && mShaderStack.empty() &&
                          !useModelTint && !useModelOpacity;
    // Luminary's echo uses the same gold material with plain model opacity
    // (never shadow tint). Non-lit details still receive the gold palette.
    const bool useLight = mHydromancerMode == 2 && !is_rect && mShaderStack.empty() && !useModelTint;
    // Soulweaver uses the same view-normal lane and packed eye aperture. The
    // echo selects a distinct copper palette, not a separate shader override.
    const bool useSoul = (mHydromancerMode == 3 || mHydromancerMode == 4) &&
                         !is_rect && mShaderStack.empty() && !useModelTint;
    // Zephyr's mint wind highlights reuse the same material/normal lane.
    // Protect explicit shaders, tinted passes and rectangles as for the other forms.
    const bool useWind = mHydromancerMode == 5 && !is_rect && mShaderStack.empty() && !useModelTint;
    // Independent shadow form; never inherit the older graphics-only tint.
    const bool useNight = mHydromancerMode >= 6 && mHydromancerMode <= 8 &&
                          !is_rect && mShaderStack.empty() && !useModelTint;
    // Pyreborn's molten outfit uses existing transformed mesh normals,
    // preserving native materials, depth and custom sub-material boundaries.
    const bool useFire = mHydromancerMode == 10 && !is_rect && mShaderStack.empty() && !useModelTint;
    const bool useFormNormals =
        useWater || ((useLight || useSoul || useWind || useNight || useFire) && (mRsp->geometry_mode & G_LIGHTING));
    uint32_t tm = 0;
    uint32_t tex_width[2]{}, tex_height[2]{}, tex_width2[2]{}, tex_height2[2]{}, effective_tile[2];
    uint8_t numInputs;
    bool usedTextures[2];
    GfxClipParameters clip_parameters;
    if (ReuseState && mTriangleState.valid) {
        const auto& state = mTriangleState;
        comb = state.comb;
        use_alpha = state.use_alpha;
        use_blend_color = state.use_blend_color;
        use_fog = state.use_fog;
        use_grayscale = state.use_grayscale;
        use_toon = state.use_toon;
        tm = state.tm;
        for (int i = 0; i < 2; ++i) {
            tex_width[i] = state.tex_width[i];
            tex_height[i] = state.tex_height[i];
            tex_width2[i] = state.tex_width2[i];
            tex_height2[i] = state.tex_height2[i];
            effective_tile[i] = state.effective_tile[i];
            usedTextures[i] = state.usedTextures[i];
        }
        numInputs = state.numInputs;
        clip_parameters = state.clip_parameters;
    } else {
        // depth_test is set when the fragment has a depth value to compare (either from vertex Z via
        // RSP G_ZBUFFER, or from the prim-depth register via G_ZS_PRIM) and Z_CMP is requested.
        bool zbuffer_enabled = (mRsp->geometry_mode & G_ZBUFFER) == G_ZBUFFER;
        bool prim_depth_enabled = (mRdp->other_mode_l & G_ZS_PRIM) != 0;
        bool depth_test = (zbuffer_enabled || prim_depth_enabled) && (mRdp->other_mode_l & Z_CMP) == Z_CMP;
        // The Shadow Player tint keeps native material depth writes so rear hair and
        // facial layers cannot blend over the front eye surface out of draw order.
        bool depth_mask = (!useModelOpacity || useModelTint) && (mRdp->other_mode_l & Z_UPD) == Z_UPD;
        uint8_t depth_test_and_mask = (depth_test ? 1 : 0) | (depth_mask ? 2 : 0);
        if (depth_test_and_mask != mRenderingState.depth_test_and_mask) {
            Flush();
            mRapi->SetDepthTestAndMask(depth_test, depth_mask);
            mRenderingState.depth_test_and_mask = depth_test_and_mask;
        }

        bool zmode_decal = (mRdp->other_mode_l & ZMODE_DEC) == ZMODE_DEC;
        if (zmode_decal != mRenderingState.decal_mode) {
            Flush();
            mRapi->SetZmodeDecal(zmode_decal);
            mRenderingState.decal_mode = zmode_decal;
        }

        if (mRdp->viewport_or_scissor_changed) {
            if (memcmp(&mRdp->viewport, &mRenderingState.viewport, sizeof(mRdp->viewport)) != 0) {
                Flush();
                mRapi->SetViewport(mRdp->viewport.x, mRdp->viewport.y, mRdp->viewport.width, mRdp->viewport.height);
                mRenderingState.viewport = mRdp->viewport;
            }
            if (memcmp(&mRdp->scissor, &mRenderingState.scissor, sizeof(mRdp->scissor)) != 0) {
                Flush();
                mRapi->SetScissor(mRdp->scissor.x, mRdp->scissor.y, mRdp->scissor.width, mRdp->scissor.height);
                mRenderingState.scissor = mRdp->scissor;
            }
            mRdp->viewport_or_scissor_changed = false;
        }

        uint64_t cc_options = 0;
        use_alpha = ((mRdp->other_mode_l & (3 << 20)) == (G_BL_CLR_MEM << 20) &&
                          (mRdp->other_mode_l & (3 << 16)) == (G_BL_1MA << 16)) ||
                         ((mRdp->other_mode_l & (3 << 22)) == (G_BL_CLR_MEM << 22) &&
                          (mRdp->other_mode_l & (3 << 18)) == (G_BL_1MA << 18));
        uint8_t blend_src = mRdp->other_mode_l >> 30;
        use_blend_color = blend_src == G_BL_CLR_BL;
        use_fog = blend_src == G_BL_CLR_FOG || use_blend_color;
        bool texture_edge = (mRdp->other_mode_l & CVG_X_ALPHA) == CVG_X_ALPHA;
        bool use_noise = (mRdp->other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) == G_AC_DITHER;
        bool use_2cyc = (mRdp->other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE;
        bool alpha_threshold = (mRdp->other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) == G_AC_THRESHOLD;
        bool invisible =
            (mRdp->other_mode_l & (3 << 24)) == (G_BL_0 << 24) && (mRdp->other_mode_l & (3 << 20)) == (G_BL_CLR_MEM << 20);
        use_grayscale = !useWater && !useLight && !useSoul && !useWind && !useNight && !useFire && (useModelTint || mRdp->grayscale);
        bool use_prim_depth = (mRdp->other_mode_l & G_ZS_PRIM) != 0;
        // Existing explicit Prism materials retain their original shaded inputs.
        // Their templates may not implement cel relighting.
        use_toon = useFormNormals || (mRdp->toon && (mRsp->geometry_mode & G_LIGHTING) && !is_rect && mShaderStack.empty());

        if (texture_edge) {
            if (use_alpha) {
                alpha_threshold = true;
                texture_edge = false;
            }
            use_alpha = true;
        }

        if (use_alpha) {
            cc_options |= SHADER_OPT(ALPHA);
        }
        if (use_fog) {
            cc_options |= SHADER_OPT(FOG);
        }
        if (texture_edge) {
            cc_options |= SHADER_OPT(TEXTURE_EDGE);
        }
        if (use_noise) {
            cc_options |= SHADER_OPT(NOISE);
        }
        if (use_2cyc) {
            cc_options |= SHADER_OPT(_2CYC);
        }
        if (alpha_threshold) {
            cc_options |= SHADER_OPT(ALPHA_THRESHOLD);
        }
        if (invisible) {
            cc_options |= SHADER_OPT(INVISIBLE);
        }
        if (use_grayscale) {
            cc_options |= SHADER_OPT(GRAYSCALE);
        }
        if (use_prim_depth) {
            cc_options |= SHADER_OPT(PRIM_DEPTH);
        }

        if (use_toon) {
            cc_options |= SHADER_OPT(TOON);
        }
        if (useWater) {
            cc_options |= SHADER_OPT(HYDROMANCER);
        }
        if (useLight) {
            cc_options |= SHADER_OPT(LUMINARY);
        }
        if (useSoul) {
            cc_options |= SHADER_OPT(SOULWEAVER);
            if (mHydromancerMode == 4) cc_options |= SHADER_OPT(SOULWEAVER_ECHO);
        }
        if (useWind) {
            cc_options |= SHADER_OPT(ZEPHYR);
        }
        if (useNight) {
            cc_options |= SHADER_OPT(NIGHTSTALKER);
            if (mHydromancerMode == 7) cc_options |= SHADER_OPT(NIGHTSTALKER_VEIL);
            if (mHydromancerMode == 8) cc_options |= SHADER_OPT(NIGHTSTALKER_BLINK);
        }
        if (useFire) {
            cc_options |= SHADER_OPT(PYREBORN);
        }
        // Project moving caustics on the existing lit mesh; preserve its
        // ordinary or medallion shader, alpha, geometry and texture choices.
        if (mSpiritualStoneCaustics && !is_rect && (mRsp->geometry_mode & G_LIGHTING) &&
            mShaderStack.empty() && !useModelTint && !useModelOpacity) {
            cc_options |= SHADER_OPT(SPIRITUAL_CAUSTIC);
        }
        if (useModelOpacity) {
            cc_options |= SHADER_OPT(MODEL_OPACITY);
        }
        if (useModelTint) {
            cc_options |= SHADER_OPT(SHADOW_SURFACE);
        }
        cc_options |= ShaderIdMask(mShaderStack.empty() ? -1 : static_cast<int16_t>(mShaderStack.top()));

        if (mRdp->loaded_texture[0].masked) {
            cc_options |= SHADER_OPT(TEXEL0_MASK);
        }
        if (mRdp->loaded_texture[1].masked) {
            cc_options |= SHADER_OPT(TEXEL1_MASK);
        }
        if (mRdp->loaded_texture[0].blended) {
            cc_options |= SHADER_OPT(TEXEL0_BLEND);
        }
        if (mRdp->loaded_texture[1].blended) {
            cc_options |= SHADER_OPT(TEXEL1_BLEND);
        }

        ColorCombinerKey key{};
        key.combine_mode = mRdp->combine_mode;
        key.options = cc_options;

        comb = LookupOrCreateColorCombiner(key);
        neutralizeShading = !useWater && !useLight && !useSoul && !useWind && !useNight && !useFire && !useModelTint && neutralizeShading && comb->usedTextures[0];
        if (mHydromancerMode && !is_rect && !useModelTint && (!useModelOpacity || useLight || useSoul || useWind || useNight || useFire) &&
            mShaderStack.empty() && comb->usedTextures[0] && primaryTexture && primaryTexture->HasHydromancerEyeMask) {
            if (useFire) {
                key.options |= SHADER_OPT(PYREBORN_EYE);
            } else if (useNight) {
                key.options |= SHADER_OPT(NIGHTSTALKER_EYE);
            } else if (useWind) {
                key.options |= SHADER_OPT(ZEPHYR_EYE);
            } else if (useSoul) {
                key.options |= SHADER_OPT(SOULWEAVER_EYE);
            } else {
                key.options |= useLight ? SHADER_OPT(LUMINARY_EYE) : SHADER_OPT(HYDROMANCER_EYE);
            }
            // Eye overlays can be unlit. Only the body path needs normals.
            neutralizeShading = false;
            if (use_grayscale) {
                use_grayscale = false;
                key.options &= ~SHADER_OPT(GRAYSCALE);
            }
            comb = LookupOrCreateColorCombiner(key);
        }
        if ((useNight || useFire) && comb->usedTextures[0]) {
            const auto& texture = mRdp->loaded_texture[mRdp->texture_tile[mRdp->first_tile_index].tmem_index]
                                      .raw_tex_metadata;
            const std::string_view path =
                texture.resource ? std::string_view(texture.resource->GetInitData()->Path) : std::string_view{};
            if (texture.shadowOriginal && texture.resource->HasBaselineShadowHair) {
                key.options |= useFire ? (SHADER_OPT(PYREBORN_HAIR) | SHADER_OPT(PYREBORN_HAIR_MASK)) :
                                         (SHADER_OPT(NIGHTSTALKER_HAIR) | SHADER_OPT(NIGHTSTALKER_HAIR_MASK));
            } else if (texture.resource && !texture.resource->HasBaselineShadowHair &&
                       !texture.resource->HasHydromancerEyeMask && IsDedicatedDinHairTexture(path)) {
                key.options |= useFire ? SHADER_OPT(PYREBORN_HAIR) : SHADER_OPT(NIGHTSTALKER_HAIR);
            }
            // Unknown shared head atlases retain the base form material; never infer coverage from color.
            if (key.options != cc_options) comb = LookupOrCreateColorCombiner(key);
        }
        if (useModelTint && comb->usedTextures[0]) {
            const auto& texture = mRdp->loaded_texture[mRdp->texture_tile[mRdp->first_tile_index].tmem_index]
                                      .raw_tex_metadata;
            const std::string_view path =
                texture.resource ? std::string_view(texture.resource->GetInitData()->Path) : std::string_view{};
            if (texture.playerEyeSegment || IsPlayerEyeTexture(path)) {
                key.options |= SHADER_OPT(SHADOW_EYE);
                if (texture.resource && texture.resource->HasShadowIrisAlpha) {
                    key.options |= SHADER_OPT(SHADOW_IRIS_ALPHA);
                } else if (texture.shadowOriginal) {
                    key.options |= SHADER_OPT(SHADOW_EYE_APERTURE);
                }
                // Adult eye atlases also draw the opaque face. Only clip the
                // alpha overlay, or the independent Young Din eye sprite.
                if (texture.shadowOriginal && texture.resource->HasShadowEyeCutout &&
                    (use_alpha || texture.resource->HasShadowIrisAlpha)) {
                    key.options |= SHADER_OPT(SHADOW_EYE_CUTOUT);
                }
            } else if (texture.shadowOriginal && texture.resource->HasBaselineShadowHair) {
                key.options |= SHADER_OPT(SHADOW_HAIR) | SHADER_OPT(SHADOW_HAIR_MASK);
            } else if (IsDedicatedDinHairTexture(path)) {
                key.options |= SHADER_OPT(SHADOW_HAIR);
            }
            if (key.options != cc_options) {
                comb = LookupOrCreateColorCombiner(key);
            }
        }
        if (neutralizeShading && !use_grayscale) {
            // Local shader selection only: never alter persistent RDP grayscale
            // state or the colors that a following actor/water draw inherits.
            use_grayscale = true;
            key.options |= SHADER_OPT(GRAYSCALE);
            comb = LookupOrCreateColorCombiner(key);
        }


        for (int i = 0; i < 2; i++) {
            uint32_t tile = mRdp->first_tile_index + i;

            // No LOD support: force both slots to the base mip level.
            if (i == 1 && mRdp->first_tile_index >= 2) {
                tile = mRdp->first_tile_index;
            }
            effective_tile[i] = tile;

            if (comb->usedTextures[i]) {
                if (mRdp->textures_changed[i]) {
                    if (!mPreludeMaterialBindingReuseEnabled || is_rect ||
                        !TryReusePreludeMaterialBinding(i, tile, comb->usedTextures)) {
                        Flush();
                        ImportTexture(i, tile, false);
                        if (mRdp->loaded_texture[i].masked) {
                            ImportTextureMask(SHADER_FIRST_MASK_TEXTURE + i, tile);
                        }
                        if (mRdp->loaded_texture[i].blended) {
                            ImportTexture(SHADER_FIRST_REPLACEMENT_TEXTURE + i, tile, true);
                        }
                    }
                    mRdp->textures_changed[i] = false;
                }

                uint8_t cms = mRdp->texture_tile[tile].cms;
                uint8_t cmt = mRdp->texture_tile[tile].cmt;

                uint32_t loaded_line_size = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes;
                uint32_t loaded_size = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes;
                uint32_t loaded_full_line =
                    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes;
                uint32_t tex_size_bytes;
                uint32_t line_size;
                if ((loaded_line_size != loaded_size || loaded_full_line != loaded_size) && loaded_line_size > 0) {
                    line_size = loaded_line_size;
                    tex_size_bytes = loaded_size;
                } else {
                    line_size = mRdp->texture_tile[tile].line_size_bytes;
                    tex_size_bytes = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].orig_size_bytes;
                    // RGBA32: texture_tile stores TMEM-interleaved stride (half of actual DRAM stride).
                    if (mRdp->texture_tile[tile].siz == G_IM_SIZ_32b) {
                        line_size *= 2;
                    }
                }

                if (line_size == 0) {
                    line_size = 1;
                }

                tex_height[i] = tex_size_bytes / line_size;
                switch (mRdp->texture_tile[tile].siz) {
                    case G_IM_SIZ_4b:
                        line_size <<= 1;
                        break;
                    case G_IM_SIZ_8b:
                        break;
                    case G_IM_SIZ_16b:
                        line_size /= G_IM_SIZ_16b_LINE_BYTES;
                        break;
                    case G_IM_SIZ_32b:
                        line_size /= 4; // RGBA32: 4 bytes per pixel (line_size is now actual DRAM stride)
                        break;
                }
                tex_width[i] = line_size;

                tex_width2[i] = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].uls, mRdp->texture_tile[tile].lrs);
                tex_height2[i] = GetTileSizeFromCoordinates(mRdp->texture_tile[tile].ult, mRdp->texture_tile[tile].lrt);

                // Same pyramid-like ratio gate as ImportTexture: only clamp when loaded pixels
                // are close to rendered pixels (mipmap), not when much bigger (window scroll).
                const RawTexMetadata& triMeta =
                    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata;
                bool pyrLike = IsPyramidLike(tex_width[i], tex_height[i], tex_width2[i], tex_height2[i],
                                             triMeta.h_byte_scale, triMeta.v_pixel_scale);
                // Same wrap-period trim as the import paths. The >= tex_width2 guard skips a stale
                // mask left by an FB blit (the pause background), which would otherwise tile the FB.
                uint32_t maskW = mRdp->texture_tile[tile].masks;
                uint32_t maskH = mRdp->texture_tile[tile].maskt;
                if (maskW != 0 && (1u << maskW) >= tex_width2[i] && (1u << maskW) < tex_width[i]) {
                    tex_width[i] = 1u << maskW;
                }
                if (maskH != 0 && (1u << maskH) >= tex_height2[i] && (1u << maskH) < tex_height[i]) {
                    tex_height[i] = 1u << maskH;
                }
                if ((pyrLike || (cms & G_TX_CLAMP)) && tex_width2[i] > 0 && tex_width2[i] < tex_width[i]) {
                    tex_width[i] = tex_width2[i];
                }
                if ((pyrLike || (cmt & G_TX_CLAMP)) && tex_height2[i] > 0 && tex_height2[i] < tex_height[i]) {
                    tex_height[i] = tex_height2[i];
                }

                uint32_t tex_width1 = tex_width[i] << (cms & G_TX_MIRROR);
                uint32_t tex_height1 = tex_height[i] << (cmt & G_TX_MIRROR);

                if ((cms & G_TX_CLAMP) && ((cms & G_TX_MIRROR) || tex_width1 != tex_width2[i])) {
                    tm |= 1 << 2 * i;
                    cms &= ~G_TX_CLAMP;
                }
                if ((cmt & G_TX_CLAMP) && ((cmt & G_TX_MIRROR) || tex_height1 != tex_height2[i])) {
                    tm |= 1 << 2 * i + 1;
                    cmt &= ~G_TX_CLAMP;
                }

                if (mRenderingState.mTextures[i] == nullptr) {
                    continue;
                }

                bool linear_filter = (mRdp->other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT;
                if (linear_filter != mRenderingState.mTextures[i]->second.linear_filter ||
                    cms != mRenderingState.mTextures[i]->second.cms || cmt != mRenderingState.mTextures[i]->second.cmt) {
                    Flush();

                    // Set the same sampler params on the blended texture. Needed for opengl.
                    if (mRdp->loaded_texture[i].blended) {
                        mRapi->SetSamplerParameters(SHADER_FIRST_REPLACEMENT_TEXTURE + i, linear_filter, cms, cmt);
                    }

                    mRapi->SetSamplerParameters(i, linear_filter, cms, cmt);
                    mRenderingState.mTextures[i]->second.linear_filter = linear_filter;
                    mRenderingState.mTextures[i]->second.cms = cms;
                    mRenderingState.mTextures[i]->second.cmt = cmt;
                }
            }
        }

        struct ShaderProgram* prg = comb->prg[tm];
        if (prg == NULL) {
            comb->prg[tm] = prg =
                LookupOrCreateShaderProgram(comb->shader_id0, comb->shader_id1 | tm * SHADER_OPT(TEXEL0_CLAMP_S));
        }
        if (prg != mRenderingState.mShaderProgram) {
            Flush();
            mRapi->UnloadShader(mRenderingState.mShaderProgram);
            mRapi->LoadShader(prg);
            mRenderingState.mShaderProgram = prg;
        }
        const bool blend = use_alpha || useModelOpacity;
        if (blend != mRenderingState.alpha_blend) {
            Flush();
            mRapi->SetUseAlpha(blend);
            mRenderingState.alpha_blend = blend;
        }

        mRapi->ShaderGetInfo(prg, &numInputs, usedTextures);

        clip_parameters = mRapi->GetClipParameters();

        if constexpr (ReuseState) {
            // A shared texture cache node can change sampler state during
            // preparation. Keep the original updates/flushes for this case.
            const bool reusable = !(usedTextures[0] && usedTextures[1] &&
                                    mRenderingState.mTextures[0] == mRenderingState.mTextures[1]);
            mTriangleState = { reusable, comb, use_alpha, use_fog, use_blend_color, use_grayscale, use_toon, tm,
                               { tex_width[0], tex_width[1] }, { tex_height[0], tex_height[1] },
                               { tex_width2[0], tex_width2[1] }, { tex_height2[0], tex_height2[1] },
                               { effective_tile[0], effective_tile[1] }, numInputs,
                               { usedTextures[0], usedTextures[1] }, clip_parameters,
                               reusable && !is_rect && (numInputs > 1 || usedTextures[1]) &&
                                   !(mRdp->other_mode_l & G_TL_LOD) };
        }
    }

    neutralizeShading = neutralizeShading && usedTextures[0];

    if (usedTextures[0]) {
        const auto tile = effective_tile[0];
        TraceAutumnForestDraw(mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata, *mRdp,
                              use_grayscale, comb->shader_id0, comb->shader_id1 | tm * SHADER_OPT(TEXEL0_CLAMP_S), tile,
                              mRapi);
        TraceZoraCosmeticDraw(mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata, *mRdp,
                              use_grayscale, comb->shader_id0, comb->shader_id1 | tm * SHADER_OPT(TEXEL0_CLAMP_S), tile);
    }

    if (mFieldGrass.active && mRsp->modelview_matrix_stack_size && !is_rect && usedTextures[0] && primaryTexture) {
        auto& metadata=mRdp->loaded_texture[mRdp->texture_tile[effective_tile[0]].tmem_index].raw_tex_metadata;
        const bool mm=mFieldGrass.IsMM();
        const unsigned family=mm ? 2 : 1;
        // A texture often binds before the room marker. Resolve its material
        // once on first use in this game, including negative matches.
        if ((metadata.fieldGrassFamily & 3u)!=family) {
            const auto init=metadata.resource ? metadata.resource->GetInitData() : nullptr;
            metadata.fieldGrass=init && FieldGrass::IsGround(init->Path,mm);
            metadata.fieldGrassRoad=!mm && (metadata.fieldGrassRoad || (init && FieldGrass::IsKokiriRoad(init->Path)));
            metadata.fieldGrassFamily=family | ((init && FieldGrass::IsGroundCover(init->Path,mm)) ? 4u : 0u) |
                ((mm && init && FieldGrass::MMSharedCanopyTile(init->Path)) ? 8u : 0u);
        }
        const bool validSurface=!mm || (!use_alpha && !useModelOpacity && !mHydromancerMode &&
            !mFbActive && (mRsp->geometry_mode & G_ZBUFFER) &&
            (mRdp->other_mode_l & (Z_CMP | Z_UPD)) == (Z_CMP | Z_UPD) &&
            !(mRdp->other_mode_l & (G_ZS_PRIM | CVG_X_ALPHA)) &&
            !(mRdp->other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)));
        const bool road = mFieldGrass.RoadReceiver(metadata.fieldGrassRoad, (mRdp->other_mode_l & Z_CMP) != 0,
                                                  useModelOpacity, mFbActive,
                                                  (mRdp->other_mode_l & G_ZS_PRIM) != 0);
        const bool turf = !mFieldGrass.roadOnly && metadata.fieldGrass && !metadata.fieldGrassRoad &&
            (!(metadata.fieldGrassFamily & 8u) || FieldGrass::UpwardGround(*v1, *v2, *v3));
        // Opaque paving can hide a turf underlay. Capture its actual footprint
        // independently of submission order. Only static scene room geometry
        // with a real depth write qualifies, and GroundGrid rejects walls.
        const bool paving = !road && !turf && !mFieldGrass.roadOnly && (metadata.fieldGrassFamily & 4u) &&
            !use_alpha && !useModelOpacity && !mHydromancerMode && !mFbActive &&
            (mRsp->geometry_mode & G_ZBUFFER) &&
            (mRdp->other_mode_l & (Z_CMP | Z_UPD)) == (Z_CMP | Z_UPD) &&
            !(mRdp->other_mode_l & (G_ZS_PRIM | CVG_X_ALPHA)) &&
            !(mRdp->other_mode_l & (3U << G_MDSFT_ALPHACOMPARE));
        if (validSurface && (road || turf || paving)) {
            auto world=[](const LoadedVertex* v) {
                return FieldGrass::V{v->wx,v->wy,v->wz}*(1.f/60);
            };
            if (road || paving) {
                mFieldGrass.AddKokiriRoad(world(v1),world(v2),world(v3));
            } else {
                mFieldGrass.AddGround(world(v1),world(v2),world(v3));
            }
        }
    }

    // Capture only static, real-depth opaque terrain. Draw normal material first;
    // the later private pass samples the completed opaque frame, including actors.
    if (mFieldWetness.open && !mFbActive && !is_rect && (!use_alpha || mFieldWetness.materialMode == 4) &&
        !useModelOpacity && !mHydromancerMode && mShaderStack.empty() && mRsp->modelview_matrix_stack_size &&
        (mRsp->geometry_mode & G_ZBUFFER) && (mRdp->other_mode_l & (Z_CMP | Z_UPD)) == (Z_CMP | Z_UPD) &&
        !(mRdp->other_mode_l & (G_ZS_PRIM | CVG_X_ALPHA)) && !(mRdp->other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) &&
        (mRdp->other_mode_l & ZMODE_DEC) != ZMODE_DEC && usedTextures[0] && primaryTexture) {
        auto& meta = mRdp->loaded_texture[mRdp->texture_tile[effective_tile[0]].tmem_index].raw_tex_metadata;
        const unsigned family = mFieldWetness.MaterialFamily();
        if (meta.wetSurfaceFamily!=family) {
            const auto init=meta.resource ? meta.resource->GetInitData() : nullptr;
            meta.wetSurfaceMaterial =
                init ? FieldWetness::Material(init->Path, mFieldWetness.materialMode, mFieldWetness.ExtendedBuildings(),
                                              mFieldWetness.ExposedGround())
                     : 0;
            meta.wetSurfaceFamily = family;
        }
        unsigned material = meta.wetSurfaceMaterial;
        if (!material && mFieldWetness.materialMode == 4 && usedTextures[1]) {
            const auto& second = mRdp->texture_tile[effective_tile[1]];
            const auto& tex = mRdp->loaded_texture[second.tmem_index].raw_tex_metadata.resource;
            const auto resource = tex ? tex->GetInitData() : nullptr;
            if (resource)
                material = FieldWetness::Material(resource->Path, 4);
        }
        if (!material && mFieldWetness.materialMode == 4 && FieldWetness::CavernFloor(*v1, *v2, *v3))
            material = 6;
        FieldWetness::Capture::Receiver surface;
        if (mFieldWetness.Eligible(*v1, *v2, *v3, material, &surface) &&
            mFieldWetness.Camera(mRsp->P_matrix, AdjXForAspectRatio(1.f), mRdp->viewport, mRdp->fog_color)) {
            auto& batch = mFieldWetness.batch;
            const size_t first = batch.vertices.size();
            const auto& scissor=mRenderingState.scissor;
            mFieldWetness.Add(*v1,*v2,*v3,material,clip_parameters.invertY,clip_parameters.z_is_from_0_to_1,
                              {int(scissor.x),int(scissor.y),int(scissor.width),int(scissor.height)}, &surface);
            batch.RecordReceiverScissor(first, mRenderingState.scissor);
        }
    }

    // The fog map is independent of grass and wetness toggles. Capture only
    // the bracketed, opaque, actual-depth room geometry (not actors, UI,
    // geometry with synthetic depth, or translucent sky/foliage overlays).
    if (mFieldFog.NeedsCameraOrGeometry() && !mFbActive && !is_rect && !use_alpha && !useModelOpacity &&
        !mHydromancerMode && mShaderStack.empty() && mRsp->modelview_matrix_stack_size &&
        (mRsp->geometry_mode & G_ZBUFFER) && (mRdp->other_mode_l & (Z_CMP | Z_UPD)) == (Z_CMP | Z_UPD) &&
        !(mRdp->other_mode_l & (G_ZS_PRIM | CVG_X_ALPHA)) && !(mRdp->other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) &&
        (mRdp->other_mode_l & ZMODE_DEC) != ZMODE_DEC &&
        mFieldFog.Camera(mRsp->P_matrix, AdjXForAspectRatio(1.f), mRdp->viewport, mRdp->fog_color)) {
        mFieldFog.Add(*v1,*v2,*v3);
    }

    // Capture ONLY recognized aperture triangles with the same UV coordinates
    // as the normal shader. This does not substitute eye geometry or textures.
    if (mMedallionEyeStream && !is_rect && usedTextures[0] && primaryTexture &&
        primaryTexture->HasHydromancerEyeMask &&
        (comb->shader_id1 & (SHADER_OPT(HYDROMANCER_EYE) | SHADER_OPT(LUMINARY_EYE) |
            SHADER_OPT(SOULWEAVER_EYE) | SHADER_OPT(ZEPHYR_EYE) | SHADER_OPT(NIGHTSTALKER_EYE) |
            SHADER_OPT(PYREBORN_EYE))) && mShaderStack.empty() && !useModelTint &&
        tex_width[0] && tex_height[0]) {
        const auto& tile = mRdp->texture_tile[effective_tile[0]];
        std::array<MedallionEyes::SampleVertex,3> samples{};
        auto coord = [](float raw, unsigned shift, unsigned start, unsigned width, bool linear) {
            float f=raw/32.0f;
            if (shift && shift<=10) f/=1<<shift;
            else if (shift>10 && shift<16) f*=1<<(16-shift);
            return (f-start/4.0f+(linear?0.5f:0.0f))/width;
        };
        const bool linear = (mRdp->other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT;
        for (int i=0;i<3;++i) {
            samples[i]={{v_arr[i]->wx,v_arr[i]->wy,v_arr[i]->wz},
                        coord(v_arr[i]->u,tile.shifts,tile.uls,tex_width[0],linear),
                        coord(v_arr[i]->v,tile.shiftt,tile.ult,tex_height[0],linear)};
        }
        MedallionEyes::CaptureTriangle(mMedallionEyeCapture,samples, primaryTexture->ImageData,
            primaryTexture->ImageDataSize,primaryTexture->Width,primaryTexture->Height,CurrentModelOpacity());
    }

    // Within a pure triangle run a loaded vertex's expanded attributes are
    // unchanged. LOD fraction can depend on this triangle's FIRST vertex, so
    // conservatively retain the original packing whenever that mode is enabled.
    // Cheap layouts use the separate PackVertices=false specialization.
    const bool indexable = mIndexedTrianglesEnabled && !is_rect && vtx1_idx < MAX_VERTICES &&
                         vtx2_idx < MAX_VERTICES && vtx3_idx < MAX_VERTICES &&
                         !(mRdp->other_mode_l & G_TL_LOD) &&
                         !(usedTextures[0] && usedTextures[1] &&
                           mRenderingState.mTextures[0] == mRenderingState.mTextures[1]);
    if (mBufVboLen != 0 && indexable != mBufIndexable) Flush();
    if (mFieldWater.active) {
        // Keep the stock records in the same batch for unsupported backends,
        // changed packs, invalid camera state and views from underneath.
        const auto init = primaryTexture ? primaryTexture->GetInitData() : nullptr;
        uint8_t regionalPool = 0;
        if (mFieldWater.policy & FIELD_ROOM_SWAMP) {
            for (int slot = 0; slot < 2 && !regionalPool; ++slot) {
                if (usedTextures[slot]) {
                    const auto& tile = mRdp->texture_tile[effective_tile[slot]];
                    regionalPool = mRdp->loaded_texture[tile.tmem_index].raw_tex_metadata.fieldRegionalPool;
                }
            }
        }
        float material =
            !is_rect && mRsp->modelview_matrix_stack_size
                ? mFieldWater.Material(*v1, *v2, *v3, mFieldWater.Match(vtx1_idx, vtx2_idx, vtx3_idx),
                                       usedTextures[0] || usedTextures[1],
                                       init ? std::string_view(init->Path) : std::string_view{}, !use_alpha, regionalPool)
                : -1.f;
        if (mFieldWater.policy & FIELD_CAVERN_SHEETS) {
            material = -1.f;
            if (!is_rect && mRsp->modelview_matrix_stack_size && mFieldWater.ice) {
                if ((usedTextures[0] || usedTextures[1]) && FieldWetness::CavernFloor(*v1, *v2, *v3))
                    material = (mRdp->other_mode_l & Z_UPD) ? 6.f : 4.f;
                for (int slot = 0; slot < 2 && material < 0.f; ++slot) {
                    if (!usedTextures[slot])
                        continue;
                    const auto& tile = mRdp->texture_tile[effective_tile[slot]];
                    const auto& texture = mRdp->loaded_texture[tile.tmem_index].raw_tex_metadata.resource;
                    const auto info = texture ? texture->GetInitData() : nullptr;
                    if (info && FieldWetness::CavernSheet(*v1, *v2, *v3, info->Path)) {
                        material = (mRdp->other_mode_l & Z_UPD) ? 6.f : 4.f;
                        break;
                    }
                }
            }
        }
        // Seasonal omission is independent of enhanced rendering support.
        // Do not suppress unrelated framebuffer, UI, or non-room triangles.
        if (material == -2.f) {
            if (!mFbActive && !useModelOpacity && !mHydromancerMode && mShaderStack.empty() &&
                (mRsp->geometry_mode & G_ZBUFFER) && (mRdp->other_mode_l & Z_CMP)) return;
            material = -1.f;
        }
        // Overlays are restricted to actual scene depth, with no procedural
        // alpha-test holes, player material override, or synthetic prim depth.
        if (material > 3.5f &&
            (mFbActive || useModelOpacity || mHydromancerMode || !mShaderStack.empty() ||
             !(mRsp->geometry_mode & G_ZBUFFER) || !(mRdp->other_mode_l & Z_CMP) ||
             (mRdp->other_mode_l & (G_ZS_PRIM | CVG_X_ALPHA)) ||
             (mRdp->other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) ||
             (mRdp->other_mode_l & ZMODE_DEC) == ZMODE_DEC ||
             (material > 5.5f && !(mRdp->other_mode_l & Z_UPD)))) material = -1.f;
        if (material >= 0.f && mFieldWater.vertices.empty() &&
            !mFieldWater.Camera(mRsp->P_matrix, AdjXForAspectRatio(1.f), mRdp->viewport, mRdp->fog_color)) material = -1.f;
        if (material == 0.f && !(mFieldWater.params.eyeTime[2] * 60.f > (v1->wy + v2->wy + v3->wy) / 3.f))
            material = -1.f;
        FieldWater::Cascade cascade{};
        if (material == 5.f || material == 5.125f) {
            const auto& mv = mRsp->modelview_matrix_stack[mRsp->modelview_matrix_stack_size - 1];
            cascade =
                FieldWater::CascadeFor(mFieldWater, init ? std::string_view(init->Path) : std::string_view{},
                                       (v1->wy + v2->wy + v3->wy) / 3.f, (v1->wz + v2->wz + v3->wz) / 3.f, mv[3][1]);
        }
        // The three Valley tiers share a display list and material code.
        if (mBufVboLen &&
            ((material >= 0.f) != !mFieldWater.vertices.empty() ||
             (material >= 0.f && (!mFieldWater.SameMaterial(material) ||
                                  !std::equal(cascade.begin(), cascade.end(), mFieldWater.shelter.origin)))))
            Flush();
        if (material >= 0.f) {
            if (cascade[2] < 0.f && mFieldWater.vertices.empty()) {
                std::copy(cascade.begin(), cascade.end(), mFieldWater.shelter.origin);
            }
            // Standard fog occupies the shade alpha byte. Never interpret it as transparency.
            const bool maskFall = material >= 5.f && material <= 5.25f && !(mRsp->geometry_mode & G_FOG);
            for (auto* v : v_arr) {
                const float mask = maskFall ? (255.f - v->color.a) / (255.f * 64.f) : 0.f;
                mFieldWater.Add(*v, clip_parameters.invertY, clip_parameters.z_is_from_0_to_1, material + mask);
            }
        }
    }
    mBufIndexable = indexable;
    const uint64_t triangleMask = indexable ? (uint64_t{1} << vtx1_idx) | (uint64_t{1} << vtx2_idx) |
                                                (uint64_t{1} << vtx3_idx) : 0;
    // Start with the ordinary stream. Promote only after an actual shared
    // reference appears; old records already have identity indices, so no
    // vertex copy or additional draw is needed to change representation.
    if (indexable && !mBufUsesIndices && (mIndexedVertexMask & triangleMask)) {
        const size_t previousVertices = mBufVboNumTris * 3;
        assert(mBufVertexStride != 0 && mBufVboLen == previousVertices * mBufVertexStride);
        for (size_t i = 0; i < previousVertices; ++i) mBufIndices[i] = static_cast<uint16_t>(i);
        mBufIndexLen = mBufIndexedVertices = previousVertices;
        mBufUsesIndices = true;
    }
    const bool indexed = indexable && mBufUsesIndices;
    const bool reuseVertices = !indexed && PackVertices && mTriangleState.valid &&
                               mTriangleState.reusePackedVertices && !is_rect;
    const uint8_t vertexIndices[3] = { vtx1_idx, vtx2_idx, vtx3_idx };
    const size_t triangleStart = mBufVboLen;
    for (int i = 0; i < 3; i++) {
        const auto index = vertexIndices[i];
        if (indexed && index < MAX_VERTICES && (mIndexedVertexMask & (uint64_t{1} << index))) {
            mBufIndices[mBufIndexLen++] = mIndexedVertexIds[index];
            continue;
        }
        if (reuseVertices && index < MAX_VERTICES && (mTriangleState.packedVertexMask & (uint64_t{1} << index))) {
            const auto& packed = mPackedTriangleVertices[index];
            memcpy(mBufVbo + mBufVboLen, mBufVbo + packed.offset, packed.count * sizeof(float));
            mBufVboLen += packed.count;
            continue;
        }
        const auto vertexStart = mBufVboLen;
        float z = v_arr[i]->z, w = v_arr[i]->w;
        if (clip_parameters.z_is_from_0_to_1) {
            z = (z + w) / 2.0f;
        }

        mBufVbo[mBufVboLen++] = v_arr[i]->x;
        mBufVbo[mBufVboLen++] = clip_parameters.invertY ? -v_arr[i]->y : v_arr[i]->y;
        mBufVbo[mBufVboLen++] = z;
        mBufVbo[mBufVboLen++] = w;

        for (int t = 0; t < 2; t++) {
            if (!usedTextures[t]) {
                continue;
            }
            float u = v_arr[i]->u / 32.0f;
            float v = v_arr[i]->v / 32.0f;

            uint32_t uv_tile = effective_tile[t];
            int shifts = mRdp->texture_tile[uv_tile].shifts;
            int shiftt = mRdp->texture_tile[uv_tile].shiftt;
            if (shifts != 0) {
                if (shifts <= 10) {
                    u /= 1 << shifts;
                } else {
                    u *= 1 << (16 - shifts);
                }
            }
            if (shiftt != 0) {
                if (shiftt <= 10) {
                    v /= 1 << shiftt;
                } else {
                    v *= 1 << (16 - shiftt);
                }
            }

            u -= mRdp->texture_tile[uv_tile].uls / 4.0f;
            v -= mRdp->texture_tile[uv_tile].ult / 4.0f;

            if ((mRdp->other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT) {
                // Linear filter adds 0.5f to the coordinates
                if (!is_rect) {
                    u += 0.5f;
                    v += 0.5f;
                }
            }

            mBufVbo[mBufVboLen++] = u / tex_width[t];
            mBufVbo[mBufVboLen++] = v / tex_height[t];

            bool clampS = tm & (1 << 2 * t);
            bool clampT = tm & (1 << 2 * t + 1);

            if (clampS) {
                mBufVbo[mBufVboLen++] = (tex_width2[t] - 0.5f) / tex_width[t];
            }

            if (clampT) {
                mBufVbo[mBufVboLen++] = (tex_height2[t] - 0.5f) / tex_height[t];
            }
        }

        if (use_fog) {
            if (use_blend_color) {
                // Shroud/blend mode: blend toward blend_color using fog alpha as factor
                mBufVbo[mBufVboLen++] = mRdp->blend_color.r / 255.0f;
                mBufVbo[mBufVboLen++] = mRdp->blend_color.g / 255.0f;
                mBufVbo[mBufVboLen++] = mRdp->blend_color.b / 255.0f;
                mBufVbo[mBufVboLen++] = mRdp->fog_color.a / 255.0f;
            } else {
                mBufVbo[mBufVboLen++] = mRdp->fog_color.r / 255.0f;
                mBufVbo[mBufVboLen++] = mRdp->fog_color.g / 255.0f;
                mBufVbo[mBufVboLen++] = mRdp->fog_color.b / 255.0f;
                mBufVbo[mBufVboLen++] = v_arr[i]->color.a / 255.0f; // fog factor (not alpha)
            }
        }

        if (use_grayscale) {
            auto color = neutralizeShading ? RGBA{ 255, 255, 255, 255 } : mRdp->grayscale_color;
            if (useModelTint) {
                color = mModelTint.back();
            }
            const unsigned sum = unsigned(color.r) + color.g + color.b;
            // All backends multiply mean texel RGB by these float attributes.
            // Mode 2 retains that mean; mode 3 lifts it for snow on dark foliage.
            // Preserve legacy mode's exact arithmetic and texture/fragment alpha.
            const float scale = sum != 0 ? (mRdp->grayscale_frost ? 5.4f : 3.0f) / sum : 0.0f;
            const bool normalize = !useModelTint && !neutralizeShading && mRdp->grayscale_normalize;
            mBufVbo[mBufVboLen++] = normalize ? color.r * scale : color.r / 255.0f;
            mBufVbo[mBufVboLen++] = normalize ? color.g * scale : color.g / 255.0f;
            mBufVbo[mBufVboLen++] = normalize ? color.b * scale : color.b / 255.0f;
            // Shadow shading uses this lane for vertex lighting. Other grayscale
            // materials retain their existing interpolation factor.
            mBufVbo[mBufVboLen++] = useModelTint ? v_arr[i]->shadowLight : color.a / 255.0f;
        }

        // SOH [Enhancement] Toon lighting: world-space normal (aNormal). The dominant light/ambient
        // are sent as uniforms (per draw), not per-vertex, to stay within the vertex-attribute limit.
        if (use_toon) {
            if (useFormNormals) {
                // World-space toon normals become view-space form normals.
                const auto* vertex = v_arr[i];
                const auto& frame = mFormFrame;
                const bool anchored = frame.inverseHeight > 0.0f;
                for (int j = 0; j < 3; ++j) {
                    const auto& axis = mHydromancerView[j];
                    // Clip W points away from the camera. R3 uses positive Z toward it.
                    const float dot = vertex->nx * axis[0] + vertex->ny * axis[1] + vertex->nz * axis[2];
                    mBufVbo[mBufVboLen++] = anchored && j == 2 ? -dot : dot;
                }
                // The review mesh is Z-up and faces -Y. The sentinel selects the
                // existing surface for unanchored draws such as the copper echo.
                const float dx = anchored ? vertex->wx - frame.x : 0.0f;
                const float dz = anchored ? vertex->wz - frame.z : 0.0f;
                mBufVbo[mBufVboLen++] = dx * frame.rightX + dz * frame.rightZ;
                mBufVbo[mBufVboLen++] = dx * frame.rightZ - dz * frame.rightX;
                mBufVbo[mBufVboLen++] = anchored ? (vertex->wy - frame.y) * frame.inverseHeight : -5000.0f;
            } else {
                mBufVbo[mBufVboLen++] = v_arr[i]->nx;
                mBufVbo[mBufVboLen++] = v_arr[i]->ny;
                mBufVbo[mBufVboLen++] = v_arr[i]->nz;
            }
        }

        for (int j = 0; j < numInputs; j++) {
            RGBA* color;
            RGBA tmp;
            for (int k = 0; k < 1 + (use_alpha ? 1 : 0); k++) {
                switch (comb->shader_input_mapping[k][j]) {
                        // Note: CCMUX constants and ACMUX constants used here have same value, which is why this works
                        // (except LOD fraction).
                    case G_CCMUX_PRIMITIVE:
                        color = &mRdp->prim_color;
                        break;
                    case G_CCMUX_SHADE:
                        if (use_toon && k == 0) {
                            tmp = v_arr[i]->color;
                            tmp.r = tmp.g = tmp.b = 255;
                            color = &tmp;
                        } else {
                            color = &v_arr[i]->color;
                        }
                        break;
                    case G_CCMUX_ENVIRONMENT:
                        color = &mRdp->env_color;
                        break;
                    case G_CCMUX_PRIMITIVE_ALPHA: {
                        tmp.r = tmp.g = tmp.b = mRdp->prim_color.a;
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_ENV_ALPHA: {
                        tmp.r = tmp.g = tmp.b = mRdp->env_color.a;
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_PRIM_LOD_FRAC: {
                        tmp.r = tmp.g = tmp.b = mRdp->prim_lod_fraction;
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_LOD_FRACTION: {
                        if (mRdp->other_mode_l & G_TL_LOD) {
                            // "Hack" that works for Bowser - Peach painting
                            float distance_frac = (v1->w - 3000.0f) / 3000.0f;
                            if (distance_frac < 0.0f) {
                                distance_frac = 0.0f;
                            }
                            if (distance_frac > 1.0f) {
                                distance_frac = 1.0f;
                            }
                            tmp.r = tmp.g = tmp.b = tmp.a = distance_frac * 255.0f;
                        } else {
                            tmp.r = tmp.g = tmp.b = tmp.a = 255.0f;
                        }
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_KEY_CENTER:
                        color = &mRdp->key_center;
                        break;
                    case G_CCMUX_KEY_SCALE:
                        color = &mRdp->key_scale;
                        break;
                    case G_CCMUX_CONVERT_K4: {
                        tmp.r = tmp.g = tmp.b = mRdp->convert_k[4];
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_CONVERT_K5: {
                        tmp.r = tmp.g = tmp.b = mRdp->convert_k[5];
                        color = &tmp;
                        break;
                    }
                    case G_ACMUX_PRIM_LOD_FRAC:
                        tmp.a = mRdp->prim_lod_fraction;
                        color = &tmp;
                        break;
                    default:
                        memset(&tmp, 0, sizeof(tmp));
                        color = &tmp;
                        break;
                }
                if (k == 0) {
                    mBufVbo[mBufVboLen++] = color->r / 255.0f;
                    mBufVbo[mBufVboLen++] = color->g / 255.0f;
                    mBufVbo[mBufVboLen++] = color->b / 255.0f;
                } else {
                    if (use_fog && !use_blend_color && color == &v_arr[i]->color) {
                        // Shade alpha is 100% for standard fog, blend color mode preserves
                        // it since fog alpha is the blend factor
                        mBufVbo[mBufVboLen++] = 1.0f;
                    } else {
                        mBufVbo[mBufVboLen++] = color->a / 255.0f;
                    }
                }
            }
        }

        if (indexed) {
            const auto count = mBufVboLen - vertexStart;
            assert(mBufVertexStride == 0 || mBufVertexStride == count);
            mBufVertexStride = count;
            const auto emitted = static_cast<uint16_t>(mBufIndexedVertices++);
            mBufIndices[mBufIndexLen++] = emitted;
            if (index < MAX_VERTICES) {
                mIndexedVertexIds[index] = emitted;
                mIndexedVertexMask |= uint64_t{1} << index;
            }
        } else if (reuseVertices && index < MAX_VERTICES) {
            auto& packed = mPackedTriangleVertices[index];
            const auto count = mBufVboLen - vertexStart;
            if (count <= std::numeric_limits<uint8_t>::max()) {
                packed.count = static_cast<uint8_t>(count);
                packed.offset = vertexStart;
                mTriangleState.packedVertexMask |= uint64_t{1} << index;
            }
        }
    }

    if (indexable && !indexed) {
        mBufVertexStride = (mBufVboLen - triangleStart) / 3;
        const size_t first = mBufVboNumTris * 3;
        for (unsigned i = 0; i < 3; ++i) mIndexedVertexIds[vertexIndices[i]] = static_cast<uint16_t>(first + i);
        mIndexedVertexMask |= triangleMask;
    }

    if (++mBufVboNumTris == MAX_TRI_BUFFER) {
        // if (++mBufVbo_num_tris == 1) {
        Flush();
    }
}

void Interpreter::GfxSpGeometryMode(uint32_t clear, uint32_t set) {
    mRsp->geometry_mode &= ~clear;
    mRsp->geometry_mode |= set;
}

void Interpreter::GfxSpExtraGeometryMode(uint32_t clear, uint32_t set) {
    mRsp->extra_geometry_mode &= ~clear;
    mRsp->extra_geometry_mode |= set;
}

void Interpreter::AdjustVIewportOrScissor(XYWidthHeight* area) {
    if (!mFbActive) {
        // Adjust the y origin based on the y-inversion for the active framebuffer
        GfxClipParameters clipParameters = mRapi->GetClipParameters();
        if (clipParameters.invertY) {
            area->y -= area->height;
        } else {
            area->y = mNativeDimensions.height - area->y;
        }

        area->width *= RATIO_X(mActiveFrameBuffer, mCurDimensions);
        area->height *= RATIO_Y(mActiveFrameBuffer, mCurDimensions);
        area->x *= RATIO_X(mActiveFrameBuffer, mCurDimensions);
        area->y *= RATIO_Y(mActiveFrameBuffer, mCurDimensions);

        if (!mRendersToFb || (mMsaaLevel > 1 && mCurDimensions.width == mGameWindowViewport.width &&
                              mCurDimensions.height == mGameWindowViewport.height)) {
            area->x += mGameWindowViewport.x;
            area->y += mGfxCurrentWindowDimensions.height - (mGameWindowViewport.y + mGameWindowViewport.height);
        }
    } else {
        area->y = mActiveFrameBuffer->second.orig_height - area->y;

        if (mActiveFrameBuffer->second.resize) {
            area->width *= RATIO_X(mActiveFrameBuffer, mCurDimensions);
            area->height *= RATIO_Y(mActiveFrameBuffer, mCurDimensions);
            area->x *= RATIO_X(mActiveFrameBuffer, mCurDimensions);
            area->y *= RATIO_Y(mActiveFrameBuffer, mCurDimensions);
        }
    }
}

void Interpreter::CalcAndSetViewport(const F3DVp_t* viewport) {
    // 2 bits fraction
    float width = 2.0f * viewport->vscale[0] / 4.0f;
    float height = 2.0f * viewport->vscale[1] / 4.0f;
    float x = (viewport->vtrans[0] / 4.0f) - width / 2.0f;
    float y = ((viewport->vtrans[1] / 4.0f) + height / 2.0f);

    mRdp->viewport.x = x;
    mRdp->viewport.y = y;
    mRdp->viewport.width = width;
    mRdp->viewport.height = height;

    AdjustVIewportOrScissor(&mRdp->viewport);

    mRdp->viewport_or_scissor_changed = true;
}

void Interpreter::GfxSpMovememF3dex2(uint8_t index, uint8_t offset, const void* data) {
    switch (index) {
        case F3DEX2_G_MV_VIEWPORT:
            CalcAndSetViewport((const F3DVp_t*)data);
            break;
        case F3DEX2_G_MV_LIGHT: {
            int lightidx = offset / 24 - 2;
            if (lightidx >= 0 && lightidx <= MAX_LIGHTS) { // skip lookat
                // NOTE: reads out of bounds if it is an ambient light
                memcpy(mRsp->current_lights + lightidx, data, sizeof(F3DLight));
            } else if (lightidx < 0) {
                memcpy(mRsp->lookat + offset / 24, data, sizeof(F3DLight_t)); // TODO Light?
            }
            break;
        }
    }
}

void Interpreter::GfxSpMovememF3d(uint8_t index, uint8_t offset, const void* data) {
    switch (index) {
        case F3DEX_G_MV_VIEWPORT:
            CalcAndSetViewport((const F3DVp_t*)data);
            break;
        case F3DEX_G_MV_LOOKATY:
        case F3DEX_G_MV_LOOKATX:
            memcpy(mRsp->lookat + (index - F3DEX_G_MV_LOOKATY) / 2, data, sizeof(F3DLight_t));
            break;
        case F3DEX_G_MV_L0:
        case F3DEX_G_MV_L1:
        case F3DEX_G_MV_L2:
        case F3DEX_G_MV_L3:
        case F3DEX_G_MV_L4:
        case F3DEX_G_MV_L5:
        case F3DEX_G_MV_L6:
        case F3DEX_G_MV_L7:
            // NOTE: reads out of bounds if it is an ambient light
            memcpy(mRsp->current_lights + (index - F3DEX_G_MV_L0) / 2, data, sizeof(F3DLight_t));
            break;
    }
}

void Interpreter::GfxSpMovewordF3dex2(uint8_t index, uint16_t offset, uintptr_t data) {
    switch (index) {
        case G_MW_NUMLIGHT:
            mRsp->current_num_lights = data / 24 + 1; // add ambient light
            mRsp->lights_changed = true;
            break;
        case G_MW_FOG:
            mRsp->fog_mul = (int16_t)(data >> 16);
            mRsp->fog_offset = (int16_t)data;
            break;
        case G_MW_SEGMENT: {
            int segNumber = offset / 4;
            mSegmentPointers[segNumber] = data;
        } break;
        case G_MW_SEGMENT_INTERP: {
            int segNumber = offset % 16;
            int segIndex = offset / 16;

            if (segIndex == mInterpolationIndex)
                mSegmentPointers[segNumber] = data;
        } break;
    }
}

void Interpreter::GfxSpMovewordF3d(uint8_t index, uint16_t offset, uintptr_t data) {
    switch (index) {
        case G_MW_NUMLIGHT:
            // Ambient light is included
            // The 31st bit is a flag that lights should be recalculated
            mRsp->current_num_lights = (data - 0x80000000U) / 32;
            mRsp->lights_changed = true;
            break;
        case G_MW_FOG:
            mRsp->fog_mul = (int16_t)(data >> 16);
            mRsp->fog_offset = (int16_t)data;
            break;
        case G_MW_SEGMENT: {
            int segNumber = offset / 4;
            mSegmentPointers[segNumber] = data;
        } break;
        case G_MW_SEGMENT_INTERP: {
            int segNumber = offset % 16;
            int segIndex = offset / 16;

            if (segIndex == mInterpolationIndex)
                mSegmentPointers[segNumber] = data;
        } break;
    }
}

void Interpreter::GfxSpTexture(uint16_t sc, uint16_t tc, uint8_t level, uint8_t tile, uint8_t on) {
    mRsp->texture_scaling_factor.s = sc;
    mRsp->texture_scaling_factor.t = tc;
    if (mRdp->first_tile_index != tile) {
        mRdp->textures_changed[0] = true;
        mRdp->textures_changed[1] = true;
    }

    mRdp->first_tile_index = tile;
}

void Interpreter::GfxDpSetScissor(uint32_t mode, uint32_t ulx, uint32_t uly, uint32_t lrx, uint32_t lry) {
    float x = ulx / 4.0f;
    float y = lry / 4.0f;
    float width = (lrx - ulx) / 4.0f;
    float height = (lry - uly) / 4.0f;

    mRdp->scissor.x = x;
    mRdp->scissor.y = y;
    mRdp->scissor.width = width;
    mRdp->scissor.height = height;

    AdjustVIewportOrScissor(&mRdp->scissor);

    mRdp->viewport_or_scissor_changed = true;
}

void Interpreter::GfxDpSetTextureImage(uint32_t format, uint32_t size, uint32_t width, const char* texPath,
                                       uint32_t texFlags, RawTexMetadata rawTexMetdata, const void* addr) {
    // fprintf(stderr, "GfxDpSetTextureImage: %s (width=%d; size=0x%X)\n",
    //         rawTexMetdata.resource ? rawTexMetdata.resource->GetInitData()->Path.c_str() : nullptr, width, size);
    const bool shadowMaterial = !mModelTint.empty() && mModelTint.back().a != 0;
    if (mHydromancerMode != 9 && (mHydromancerMode || shadowMaterial) && mShaderStack.empty() && rawTexMetdata.resource &&
        !rawTexMetdata.shadowOriginal) {
        auto& original = *rawTexMetdata.resource;
        if (!mMaskedTextures.contains(GetBaseTexturePath(original.GetInitData()->Path))) {
            // Known shared hair atlases use the approved packed coverage and
            // ear charts; Nightstalker and Pyreborn recolor the same mask
            // independently. Do not replace externally masked/cosmetic maps.
            const bool formHair = ((mHydromancerMode >= 6 && mHydromancerMode <= 8) ||
                                   mHydromancerMode == 10) && original.HasBaselineShadowHair;
            auto variant = mHydromancerMode && !formHair ? original.GetHydromancerEyeVariant() :
                                                          original.GetShadowVariant();
            if (variant) {
                addr = variant->ImageData;
                rawTexMetdata.shadowOriginal = rawTexMetdata.resource;
                rawTexMetdata.resource = std::move(variant);
            }
        }
    }
    mRdp->texture_to_load.addr = (const uint8_t*)addr;
    mRdp->texture_to_load.siz = size;
    mRdp->texture_to_load.width = width;
    mRdp->texture_to_load.tex_flags = texFlags;
    rawTexMetdata.fieldGrassFamily = mFieldGrass.active && rawTexMetdata.resource && texPath ?
                                    (mFieldGrass.IsMM() ? 2 : 1) : 0;
    rawTexMetdata.fieldGrass = rawTexMetdata.fieldGrassFamily && FieldGrass::IsGround(texPath,mFieldGrass.IsMM());
    rawTexMetdata.fieldGrassRoad = false;
    rawTexMetdata.fieldRegionalPool = texPath ? FieldWater::RegionalPoolCode(texPath) : 0;
    if (rawTexMetdata.resource && texPath) {
        const auto init=rawTexMetdata.resource->GetInitData();
        // Prefer the authored request identity, even if a replacement resolves
        // to a resource whose InitData path is a different physical image.
        rawTexMetdata.fieldGrassRoad=FieldGrass::IsKokiriRoad(texPath) ||
                                     (init && FieldGrass::IsKokiriRoad(init->Path));
        // Bit 2 caches the negative/positive paving classification alongside
        // the game family, avoiding per-triangle resource/path inspection.
        if (rawTexMetdata.fieldGrassFamily && init && FieldGrass::IsGroundCover(init->Path,mFieldGrass.IsMM()))
            rawTexMetdata.fieldGrassFamily |= 4u;
        if (mFieldGrass.IsMM() && rawTexMetdata.fieldGrassFamily &&
            (FieldGrass::MMSharedCanopyTile(texPath) || (init && FieldGrass::MMSharedCanopyTile(init->Path))))
            rawTexMetdata.fieldGrassFamily |= 8u;
        if (!rawTexMetdata.fieldRegionalPool && init)
            rawTexMetdata.fieldRegionalPool = FieldWater::RegionalPoolCode(init->Path);
    }
    rawTexMetdata.wetSurfaceFamily =
        (mFieldWetness.open && rawTexMetdata.resource && texPath) ? (mFieldWetness.MaterialFamily()) : 0;
    rawTexMetdata.wetSurfaceMaterial =
        rawTexMetdata.wetSurfaceFamily
            ? FieldWetness::Material(texPath, mFieldWetness.materialMode, mFieldWetness.ExtendedBuildings(),
                                     mFieldWetness.ExposedGround())
            : 0;
    rawTexMetdata.autumnForestLayer = rawTexMetdata.resource && texPath ? AutumnForestLayer(texPath) : 0;
    rawTexMetdata.zoraCosmeticLayer = rawTexMetdata.resource && texPath ? ZoraCosmeticLayer(texPath) : 0;
    mRdp->texture_to_load.raw_tex_metadata = rawTexMetdata;
}

void Interpreter::GfxDpSetTile(uint8_t fmt, uint32_t siz, uint32_t line, uint32_t tmem, uint8_t tile, uint32_t palette,
                               uint32_t cmt, uint32_t maskt, uint32_t shiftt, uint32_t cms, uint32_t masks,
                               uint32_t shifts) {
    // OTRTODO:
    // SUPPORT_CHECK(tmem == 0 || tmem == 256);

    if (cms == G_TX_WRAP && masks == G_TX_NOMASK) {
        cms = G_TX_CLAMP;
    }
    if (cmt == G_TX_WRAP && maskt == G_TX_NOMASK) {
        cmt = G_TX_CLAMP;
    }

    mRdp->texture_tile[tile].palette = palette; // palette should set upper 4 bits of color index in 4b mode
    mRdp->texture_tile[tile].fmt = fmt;
    mRdp->texture_tile[tile].siz = siz;
    mRdp->texture_tile[tile].cms = cms;
    mRdp->texture_tile[tile].cmt = cmt;
    mRdp->texture_tile[tile].masks = masks;
    mRdp->texture_tile[tile].maskt = maskt;
    mRdp->texture_tile[tile].shifts = shifts;
    mRdp->texture_tile[tile].shiftt = shiftt;
    mRdp->texture_tile[tile].line_size_bytes = line * 8;

    mRdp->texture_tile[tile].tmem = tmem;
    // mRdp->texture_tile[tile].tmem_index = tmem / 256; // tmem is the 64-bit word offset, so 256 words means 2 kB

    mRdp->texture_tile[tile].tmem_index =
        tmem != 0; // assume one texture is loaded at address 0 and another texture at any other address

    mRdp->textures_changed[0] = true;
    mRdp->textures_changed[1] = true;
}

void Interpreter::GfxDpSetTileSize(uint8_t tile, uint16_t uls, uint16_t ult, uint16_t lrs, uint16_t lrt) {
    mRdp->texture_tile[tile].uls = uls;
    mRdp->texture_tile[tile].ult = ult;
    mRdp->texture_tile[tile].lrs = lrs;
    mRdp->texture_tile[tile].lrt = lrt;
    mRdp->textures_changed[0] = true;
    mRdp->textures_changed[1] = true;
}

void Interpreter::GfxDpLoadTlut(uint8_t tile, uint32_t high_index) {
    SUPPORT_CHECK(mRdp->texture_to_load.siz == G_IM_SIZ_16b);

    uint16_t tmem = mRdp->texture_tile[tile].tmem;
    const uint8_t* src = mRdp->texture_to_load.addr;
    uint32_t entryCount = high_index + 1;
    uint32_t byteCount = entryCount * 2;

    if (tmem >= 256) {
        // N64 TMEM palette area starts at tmem word 256. Each CI4 palette = 16 entries = 16 tmem words.
        uint32_t paletteByteOffset = (tmem - 256) * 2;

        if (high_index == 255 && paletteByteOffset == 0) {
            // CI8: full 256-entry palette spanning both halves
            memcpy(mRdp->palette_staging[0], src, 256);
            memcpy(mRdp->palette_staging[1], src + 256, 256);
            mRdp->palettes[0] = mRdp->palette_staging[0];
            mRdp->palettes[1] = mRdp->palette_staging[1];
            mRdp->palette_dram_addr[0] = src;
            mRdp->palette_dram_addr[1] = src + 256;
        } else if (paletteByteOffset < 256) {
            // Palettes 0-7 range
            uint32_t copyLen = (paletteByteOffset + byteCount <= 256) ? byteCount : (256 - paletteByteOffset);
            memcpy(mRdp->palette_staging[0] + paletteByteOffset, src, copyLen);
            mRdp->palettes[0] = mRdp->palette_staging[0];
            mRdp->palette_dram_addr[0] = src;
            // Partial CI8 TLUTs can span both banks too (Saria uses 252
            // eye colors and 232 mouth colors). Keep their upper colors;
            // the small CI4 uploads above still touch only their own bank.
            if (byteCount > copyLen) {
                uint32_t remaining = std::min(byteCount - copyLen, uint32_t(256));
                memcpy(mRdp->palette_staging[1], src + copyLen, remaining);
                mRdp->palettes[1] = mRdp->palette_staging[1];
                mRdp->palette_dram_addr[1] = src + copyLen;
            }
        } else {
            // Palettes 8-15 range
            uint32_t offset = paletteByteOffset - 256;
            uint32_t copyLen = (offset + byteCount <= 256) ? byteCount : (256 - offset);
            memcpy(mRdp->palette_staging[1] + offset, src, copyLen);
            mRdp->palettes[1] = mRdp->palette_staging[1];
            mRdp->palette_dram_addr[1] = src;
        }
    } else {
        // tmem < 256: non-standard location, fall back to direct pointer
        mRdp->palettes[1] = src;
        mRdp->palette_dram_addr[1] = src;
    }
}

void Interpreter::GfxDpLoadBlock(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t dxt) {
    SUPPORT_CHECK(uls == 0);
    SUPPORT_CHECK(ult == 0);

    // The lrs field rather seems to be number of pixels to load
    uint32_t word_size_shift = 0;
    switch (mRdp->texture_to_load.siz) {
        case G_IM_SIZ_4b:
            word_size_shift = -1;
            break;
        case G_IM_SIZ_8b:
            word_size_shift = 0;
            break;
        case G_IM_SIZ_16b:
            word_size_shift = 1;
            break;
        case G_IM_SIZ_32b:
            word_size_shift = 2;
            break;
    }
    uint32_t orig_size_bytes =
        word_size_shift > 0 ? (lrs + 1) << word_size_shift : (lrs + 1) >> (-(int64_t)word_size_shift);
    uint32_t size_bytes = orig_size_bytes;
    if (mRdp->texture_to_load.raw_tex_metadata.h_byte_scale != 1 ||
        mRdp->texture_to_load.raw_tex_metadata.v_pixel_scale != 1) {
        size_bytes *= mRdp->texture_to_load.raw_tex_metadata.h_byte_scale;
        size_bytes *= mRdp->texture_to_load.raw_tex_metadata.v_pixel_scale;
    }
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].orig_size_bytes = orig_size_bytes;
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes = size_bytes;
    // Compute actual per-line DRAM stride from SetTextureImage width when available.
    // The standard gDPLoadTextureBlock macro sets width=1, but manually-built DL
    // commands may set the real pixel width.
    uint32_t actual_line_bytes = size_bytes;
    const RawTexMetadata& blkMeta = mRdp->texture_to_load.raw_tex_metadata;
    bool blkHd = blkMeta.h_byte_scale != 1 || blkMeta.v_pixel_scale != 1;
    if (mRdp->texture_to_load.width > 1 && blkHd && blkMeta.height > 0 && size_bytes % blkMeta.height == 0) {
        // HD-upscaled textures report a sentinel SetTextureImage width, so the per-line stride
        // derived from it is bogus. The resource's stored height is authoritative.
        actual_line_bytes = size_bytes / blkMeta.height;
    } else if (mRdp->texture_to_load.width > 1) {
        uint32_t candidate;
        switch (mRdp->texture_to_load.siz) {
            case G_IM_SIZ_4b:
                candidate = (mRdp->texture_to_load.width + 1) / 2;
                break;
            case G_IM_SIZ_8b:
                candidate = mRdp->texture_to_load.width;
                break;
            case G_IM_SIZ_16b:
                candidate = mRdp->texture_to_load.width * 2;
                break;
            case G_IM_SIZ_32b:
                candidate = mRdp->texture_to_load.width * 4;
                break;
            default:
                candidate = mRdp->texture_to_load.width;
                break;
        }
        if (candidate > 0 && candidate < size_bytes && size_bytes % candidate == 0) {
            actual_line_bytes = candidate;
        }
    }
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes = actual_line_bytes;
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes = actual_line_bytes;
    // assert(size_bytes <= 4096 && "bug: too big texture");
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].tex_flags = mRdp->texture_to_load.tex_flags;
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata = mRdp->texture_to_load.raw_tex_metadata;
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr = mRdp->texture_to_load.addr;
    // fprintf(stderr, "GfxDpLoadBlock: line_size = 0x%x; orig = 0x%x; bpp=%d; lrs=%d\n", size_bytes,
    // orig_size_bytes,
    //         mRdp->texture_to_load.siz, lrs);

    const std::string_view texPath =
        mRdp->texture_to_load.raw_tex_metadata.resource != nullptr
            ? GetBaseTexturePath(mRdp->texture_to_load.raw_tex_metadata.resource->GetInitData()->Path)
            : std::string_view{};
    auto maskedTextureIter = mMaskedTextures.find(texPath);
    if (maskedTextureIter != mMaskedTextures.end()) {
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].masked = true;
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].blended =
            maskedTextureIter->second.replacementData != nullptr;
    } else {
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].masked = false;
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].blended = false;
    }

    mRdp->textures_changed[mRdp->texture_tile[tile].tmem_index] = true;
}

void Interpreter::GfxDpLoadTile(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t lrt) {
    SUPPORT_CHECK(tile == G_TX_LOADTILE);

    uint32_t word_size_shift = 0;
    switch (mRdp->texture_to_load.siz) {
        case G_IM_SIZ_4b:
            word_size_shift = 0;
            break;
        case G_IM_SIZ_8b:
            word_size_shift = 0;
            break;
        case G_IM_SIZ_16b:
            word_size_shift = 1;
            break;
        case G_IM_SIZ_32b:
            word_size_shift = 2;
            break;
    }

    uint32_t offset_x = uls >> G_TEXTURE_IMAGE_FRAC;
    uint32_t offset_y = ult >> G_TEXTURE_IMAGE_FRAC;
    uint32_t tile_width = ((lrs - uls) >> G_TEXTURE_IMAGE_FRAC) + 1;
    uint32_t tile_height = ((lrt - ult) >> G_TEXTURE_IMAGE_FRAC) + 1;
    uint32_t full_image_width = mRdp->texture_to_load.width;

    uint32_t offset_x_in_bytes = offset_x << word_size_shift;
    uint32_t tile_line_size_bytes = tile_width << word_size_shift;
    uint32_t full_image_line_size_bytes = full_image_width << word_size_shift;

    uint32_t orig_size_bytes = tile_line_size_bytes * tile_height;
    uint32_t size_bytes = orig_size_bytes;
    uint32_t start_offset_bytes = full_image_line_size_bytes * offset_y + offset_x_in_bytes;

    float h_byte_scale = mRdp->texture_to_load.raw_tex_metadata.h_byte_scale;
    float v_pixel_scale = mRdp->texture_to_load.raw_tex_metadata.v_pixel_scale;

    if (h_byte_scale != 1 || v_pixel_scale != 1) {
        start_offset_bytes = h_byte_scale * (v_pixel_scale * offset_y * full_image_line_size_bytes + offset_x_in_bytes);
        size_bytes *= h_byte_scale * v_pixel_scale;
        full_image_line_size_bytes *= h_byte_scale;
        tile_line_size_bytes *= h_byte_scale;
    }

    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].orig_size_bytes = orig_size_bytes;
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].size_bytes = size_bytes;
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].full_image_line_size_bytes = full_image_line_size_bytes;
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].line_size_bytes = tile_line_size_bytes;

    //    assert(size_bytes <= 4096 && "bug: too big texture");
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].tex_flags = mRdp->texture_to_load.tex_flags;
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].raw_tex_metadata = mRdp->texture_to_load.raw_tex_metadata;
    mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].addr = mRdp->texture_to_load.addr + start_offset_bytes;

    const std::string_view texPath =
        mRdp->texture_to_load.raw_tex_metadata.resource != nullptr
            ? GetBaseTexturePath(mRdp->texture_to_load.raw_tex_metadata.resource->GetInitData()->Path)
            : std::string_view{};
    auto maskedTextureIter = mMaskedTextures.find(texPath);
    if (maskedTextureIter != mMaskedTextures.end()) {
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].masked = true;
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].blended =
            maskedTextureIter->second.replacementData != nullptr;
    } else {
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].masked = false;
        mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index].blended = false;
    }

    mRdp->texture_tile[tile].uls = uls;
    mRdp->texture_tile[tile].ult = ult;
    mRdp->texture_tile[tile].lrs = lrs;
    mRdp->texture_tile[tile].lrt = lrt;

    mRdp->textures_changed[mRdp->texture_tile[tile].tmem_index] = true;
}

/*static uint8_t color_comb_component(uint32_t v) {
    switch (v) {
        case G_CCMUX_TEXEL0:
            return CC_TEXEL0;
        case G_CCMUX_TEXEL1:
            return CC_TEXEL1;
        case G_CCMUX_PRIMITIVE:
            return CC_PRIM;
        case G_CCMUX_SHADE:
            return CC_SHADE;
        case G_CCMUX_ENVIRONMENT:
            return CC_ENV;
        case G_CCMUX_TEXEL0_ALPHA:
            return CC_TEXEL0A;
        case G_CCMUX_LOD_FRACTION:
            return CC_LOD;
        default:
            return CC_0;
    }
}

static inline uint32_t color_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return color_comb_component(a) |
           (color_comb_component(b) << 3) |
           (color_comb_component(c) << 6) |
           (color_comb_component(d) << 9);
}

static void GfxDpSetCombineMode(uint32_t rgb, uint32_t alpha) {
    mRdp->combine_mode = rgb | (alpha << 12);
}*/

void Interpreter::GfxDpSetCombineMode(uint32_t rgb, uint32_t alpha, uint32_t rgb_cyc2, uint32_t alpha_cyc2) {
    mRdp->combine_mode = rgb | (alpha << 16) | ((uint64_t)rgb_cyc2 << 28) | ((uint64_t)alpha_cyc2 << 44);
}

static inline uint32_t color_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return (a & 0xf) | ((b & 0xf) << 4) | ((c & 0x1f) << 8) | ((d & 7) << 13);
}

static inline uint32_t alpha_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return (a & 7) | ((b & 7) << 3) | ((c & 7) << 6) | ((d & 7) << 9);
}

// Sign-extend a 9-bit value (used for G_SETCONVERT K0..K5).
static inline int16_t sign_extend_9(uint32_t v) {
    return (int16_t)((v & 0x100) ? (int32_t)(v | 0xFFFFFE00u) : (int32_t)v);
}

// SOH [Enhancement] Actor shadow: footprint-grid tuning (see FlushToonShadow). Boxes are emitted on a
// kShadowGridSize² grid (128 cells resolve a Link-sized footprint to ~0.5 world units); occupancy is
// rasterized at 2× that (kShadowRasterSize), so each output cell carries a 0–4 sub-cell coverage count that
// drives the anti-aliased edge bands. Rows are bitmasks of kShadow*Words uint64_t words.
static constexpr int kShadowGridSize = 128;
static constexpr int kShadowGridWords = kShadowGridSize / 64;
static constexpr int kShadowRasterSize = kShadowGridSize * 2;
static constexpr int kShadowRasterWords = kShadowRasterSize / 64;
static_assert(kShadowGridSize % 64 == 0 && kShadowRasterSize % 64 == 0, "rows are whole uint64_t words");
// Per-frame volume accumulator budget. Once a frame's volumes exceed it, later objects skip their shadow
// (drop the newest, keep what's built) rather than growing unbounded.
static constexpr size_t kShadowAccumBudgetFloats = 8u * 1024u * 1024u;

// SOH [Enhancement] Actor shadow: BUILD this object's shadow volume and accumulate it for the frame. It is
// NOT drawn here — all the frame's volumes are rendered together by RenderShadowVolumes() at the pre-actor
// hook, so the shadow lands only on the environment (the room is in the depth buffer but actors are not yet),
// exactly like the Wind Waker light pools. That means no self-shadow and no shadowing of other actors, at the
// cost of one frame of lag in the shadow's position (imperceptible for a ground shadow).
//
// The volume is a thin SLAB at the feet: the captured silhouette projected along the cel key-light direction
// onto the feet level, then extruded from slabTop (above the feet, catches uphill ground) to slabBottom
// (below the feet, catches downhill ground / cliffs). The stencil z-fail pass conforms it to the real ground.
//
// The slab is built from the FOOTPRINT, not from the triangles: the projected triangles are rasterized into
// an occupancy grid over the footprint bounds, and the volume is one box per run of occupied cells. This
// keeps the stencil counts small by construction. The obvious alternative — one closed prism per projected
// triangle — breaks on anything denser than a vanilla N64 mesh: every prism overlapping a ground pixel
// z-fail-increments the same 8-bit stencil (and at low camera pitch the view ray's underground segment
// crosses hundreds more prism walls), so past 255 the increment clamps, the decrement pass walks it to 0, and
// the shadow shows angle-dependent holes. A ~2k-triangle replacement model is already far past that limit;
// the grid never gets near it — box walls are only emitted along each band region's OUTLINE (interior walls
// between abutting boxes are skipped), so pass-1 increments scale with the silhouette's boundary crossings,
// a handful even on a grazing ray.
//
// The raster runs at twice the output resolution, so every output cell gets a 0–4 coverage count from its
// 2×2 sub-cells. EdgeSoftness turns that into anti-aliased opacity bands: fully-covered cells form the core
// and partially-covered edge cells render at lighter steps (see pass 3), which smooths the staircase the
// grid would otherwise show along the silhouette.
void Interpreter::FlushToonShadow() {
    const float coreAlpha = std::clamp(mToonShadowAlpha, 0.0f, 1.0f);
    if (mShadowVerts.size() < 9 || coreAlpha <= 0.0f) {
        mShadowVerts.clear();
        return;
    }

    // Eased size scale (0..1) the game pushes per object, so the shadow grows in / shrinks out instead of
    // popping. At ~0 there's nothing to draw.
    const float sizeScale = std::clamp(mRsp->toon_shadow_size, 0.0f, 1.0f);
    if (sizeScale <= 0.01f) {
        mShadowVerts.clear();
        return;
    }

    // Frame budget: once the accumulated volumes exceed it, drop THIS object's shadow (the newest) and keep
    // everything already built — one missing shadow, not a whole-frame blink of all of them.
    size_t accumTotal = 0;
    for (int b = 0; b < kShadowBands; b++) {
        accumTotal += mShadowVolumeAccum[b].size();
    }
    if (accumTotal > kShadowAccumBudgetFloats) {
        mShadowVerts.clear();
        return;
    }

    const size_t floatCount = mShadowVerts.size();

    // Feet level = the lowest captured vertex (the real rendered feet, not the unreliable collision floor); the
    // XZ centroid is the point the footprint shrinks toward when sizeScale < 1.
    float minY = 1e30f, sumX = 0.0f, sumZ = 0.0f;
    size_t vertN = 0;
    for (size_t i = 0; i + 3 <= floatCount; i += 3) {
        sumX += mShadowVerts[i], minY = std::min(minY, mShadowVerts[i + 1]), sumZ += mShadowVerts[i + 2];
        vertN++;
    }
    const float cenX = sumX / (float)vertN, cenZ = sumZ / (float)vertN;
    // Feet level, optionally raised UP to the floor Y the game passed: a model whose geometry dips far below
    // the floor (a signpost's buried post) would otherwise build the whole slab below ground and cast nothing.
    // Clamp only ever LIFTS the feet (max), so an actor standing on/above the floor is unaffected.
    float feetY = minY;
    if (mRsp->toon_shadow_clamp_feet) {
        feetY = std::max(minY, mRsp->toon_shadow_feet_clamp_y);
    }
    const float slabTop = feetY + mShadowSlabRise;                     // above the feet (uphill ground)
    const float slabBottom = feetY - std::max(5.0f, mShadowSlabDepth); // below the feet (downhill / cliffs)

    // Cast direction from the cel key light (toward-light dir snapshotted at arm time), elevation-remapped
    // against world up so a low light still casts a short shadow (Length slider drives minElev).
    float lx = mRsp->toon_shadow_dir[0], ly = mRsp->toon_shadow_dir[1], lz = mRsp->toon_shadow_dir[2];
    const float llen = sqrtf((lx * lx) + (ly * ly) + (lz * lz));
    float dirX, dirY, dirZ;
    const float minElev = std::clamp(mToonShadowMinElevation, 0.05f, 0.99f);
    if (llen < 0.001f) {
        dirX = 0.0f, dirY = -1.0f, dirZ = 0.0f;
    } else {
        lx /= llen, ly /= llen, lz /= llen;
        const float lUp = ly < 0.0f ? 0.0f : ly;
        const float elev = minElev + ((1.0f - minElev) * lUp);
        const float hLen = sqrtf((lx * lx) + (lz * lz));
        if (hLen < 0.001f) {
            dirX = 0.0f, dirY = -1.0f, dirZ = 0.0f;
        } else {
            const float hScale = sqrtf(std::max(0.0f, 1.0f - (elev * elev))) / hLen;
            dirX = -hScale * lx, dirY = -elev, dirZ = -hScale * lz;
        }
    }
    const float descend = -dirY;

    auto projectXZ = [&](float vx, float vy, float vz, float& ox, float& oz) {
        float t = (descend > 0.001f) ? ((vy - slabTop) / descend) : 0.0f;
        if (t < 0.0f) {
            t = 0.0f;
        }
        ox = vx + (dirX * t);
        oz = vz + (dirZ * t);
    };

    // Append one outward-wound world-space triangle to a band's frame accumulator, tagged cap(0) / wall(1).
    auto pushTri = [&](int band, const float* p0, const float* p1, const float* p2, float ccx, float ccy, float ccz,
                       uint8_t kind) {
        const float ux = p1[0] - p0[0], uy = p1[1] - p0[1], uz = p1[2] - p0[2];
        const float vx = p2[0] - p0[0], vy = p2[1] - p0[1], vz = p2[2] - p0[2];
        const float nX = (uy * vz) - (uz * vy), nY = (uz * vx) - (ux * vz), nZ = (ux * vy) - (uy * vx);
        const float fx = ((p0[0] + p1[0] + p2[0]) / 3.0f) - ccx;
        const float fy = ((p0[1] + p1[1] + p2[1]) / 3.0f) - ccy;
        const float fz = ((p0[2] + p1[2] + p2[2]) / 3.0f) - ccz;
        const bool outward = ((nX * fx) + (nY * fy) + (nZ * fz)) >= 0.0f;
        const float* q1 = outward ? p1 : p2;
        const float* q2 = outward ? p2 : p1;
        std::vector<float>& acc = mShadowVolumeAccum[band];
        acc.push_back(p0[0]), acc.push_back(p0[1]), acc.push_back(p0[2]);
        acc.push_back(q1[0]), acc.push_back(q1[1]), acc.push_back(q1[2]);
        acc.push_back(q2[0]), acc.push_back(q2[1]), acc.push_back(q2[2]);
        if (mShadowShowVolume) { // cap/wall tag is only read by the debug overlay
            mShadowVolumeKind[band].push_back(kind);
        }
    };

    // Rasterize the projected triangles into an occupancy grid over the footprint bounds, then rebuild the
    // volume as one box per horizontal run of occupied cells. Boxes never overlap and abutting boxes share
    // exactly-coincident, oppositely-wound walls (identical float coordinates → identical rasterization), so
    // their z-fail counts cancel and the union reads as one seamless footprint with stencil overlap 1.
    auto shrink = [&](float& x, float& z) {
        if (sizeScale < 1.0f) {
            x = cenX + (x - cenX) * sizeScale;
            z = cenZ + (z - cenZ) * sizeScale;
        }
    };
    // Pass 1: bounds of the projected (shrunk) footprint.
    float minX = 1e30f, maxX = -1e30f, minZ = 1e30f, maxZ = -1e30f;
    for (size_t i = 0; i + 3 <= floatCount; i += 3) {
        float px, pz;
        projectXZ(mShadowVerts[i], mShadowVerts[i + 1], mShadowVerts[i + 2], px, pz);
        shrink(px, pz);
        minX = std::min(minX, px), maxX = std::max(maxX, px);
        minZ = std::min(minZ, pz), maxZ = std::max(maxZ, pz);
    }
    const float cellW = (maxX - minX) / kShadowGridSize;
    const float cellH = (maxZ - minZ) / kShadowGridSize;
    if (cellW < 1e-4f || cellH < 1e-4f) { // footprint degenerate (a line/point) — nothing worth casting
        mShadowVerts.clear();
        return;
    }
    // Pass 2: rasterize, conservatively. Mark each triangle's three vertex cells (so sub-cell triangles
    // still register) plus every cell in its bounding box whose CENTRE lies within half a cell-diagonal
    // of the triangle (signed edge distance ≥ −margin). The margin matters: a centre exactly on the
    // crack between two adjacent triangles can be float-marginally outside BOTH, and an exact
    // centre-in-triangle test then leaves a pinhole. The margin closes cracks by construction, at the
    // cost of dilating the footprint by up to half a cell.
    //
    // Resolution: the 2× raster only exists to give each output cell a 0–4 sub-cell coverage count for
    // the soft-edge bands. EdgeSoftness 0 (hard edge) needs no counts — any hit is core — so it
    // rasterizes at the output resolution directly, a quarter of the cell tests.
    const int softness = std::clamp(mShadowEdgeSoftness, 0, kShadowBands - 1);
    const int rScale = (softness == 0) ? 1 : 2;
    const int rSize = kShadowGridSize * rScale;
    const float rCellW = cellW / (float)rScale, rCellH = cellH / (float)rScale;
    const float margin = 0.5f * sqrtf((rCellW * rCellW) + (rCellH * rCellH));
    auto rCellX = [&](float x) { return std::clamp((int)((x - minX) / rCellW), 0, rSize - 1); };
    auto rCellZ = [&](float z) { return std::clamp((int)((z - minZ) / rCellH), 0, rSize - 1); };
    uint64_t raster[kShadowRasterSize][kShadowRasterWords] = {}; // sized for 2×; hard edge uses a quarter
    auto rasterSet = [&](int gz, int gx) { raster[gz][gx >> 6] |= 1ull << (gx & 63); };
    for (size_t base = 0; base + 9 <= floatCount; base += 9) {
        float ax, az, bx, bz, cx, cz;
        projectXZ(mShadowVerts[base + 0], mShadowVerts[base + 1], mShadowVerts[base + 2], ax, az);
        projectXZ(mShadowVerts[base + 3], mShadowVerts[base + 4], mShadowVerts[base + 5], bx, bz);
        projectXZ(mShadowVerts[base + 6], mShadowVerts[base + 7], mShadowVerts[base + 8], cx, cz);
        shrink(ax, az), shrink(bx, bz), shrink(cx, cz);
        const int axi = rCellX(ax), azi = rCellZ(az);
        const int bxi = rCellX(bx), bzi = rCellZ(bz);
        const int cxi = rCellX(cx), czi = rCellZ(cz);
        rasterSet(azi, axi);
        rasterSet(bzi, bxi);
        rasterSet(czi, cxi);
        const float area2 = ((bx - ax) * (cz - az)) - ((cx - ax) * (bz - az));
        if (fabsf(area2) < 1e-6f) {
            continue; // sliver — the vertex sub-cells above are all it gets
        }
        // Signed edge distances need a consistent orientation and per-edge length scaling (the raw edge
        // function is distance × edge length).
        const float sgn = (area2 >= 0.0f) ? 1.0f : -1.0f;
        const float len0 = sqrtf(((bx - ax) * (bx - ax)) + ((bz - az) * (bz - az)));
        const float len1 = sqrtf(((cx - bx) * (cx - bx)) + ((cz - bz) * (cz - bz)));
        const float len2 = sqrtf(((ax - cx) * (ax - cx)) + ((az - cz) * (az - cz)));
        const float m0 = -margin * len0, m1 = -margin * len1, m2 = -margin * len2;
        const int x0 = std::min({ axi, bxi, cxi }), x1 = std::max({ axi, bxi, cxi });
        const int z0 = std::min({ azi, bzi, czi }), z1 = std::max({ azi, bzi, czi });
        for (int gz = z0; gz <= z1; gz++) {
            const float pz = minZ + ((gz + 0.5f) * rCellH);
            for (int gx = x0; gx <= x1; gx++) {
                const float px = minX + ((gx + 0.5f) * rCellW);
                const float e0 = sgn * (((bx - ax) * (pz - az)) - ((bz - az) * (px - ax)));
                const float e1 = sgn * (((cx - bx) * (pz - bz)) - ((cz - bz) * (px - bx)));
                const float e2 = sgn * (((ax - cx) * (pz - cz)) - ((az - cz) * (px - cx)));
                if (e0 >= m0 && e1 >= m1 && e2 >= m2) {
                    rasterSet(gz, gx);
                }
            }
        }
    }

    // Pass 3: downsample each output cell's 2×2 sub-cells to a coverage count (0–4) and assign disjoint
    // opacity bands (band alphas step down in RenderShadowVolumes; nothing double-darkens):
    //   EdgeSoftness 0: any coverage → full opacity (hard edge) — raster is already at output
    //                   resolution, so its rows ARE the core band, no downsample.
    //   EdgeSoftness 1: full coverage → core; partial coverage → half opacity. The partially-covered cells
    //                   are exactly the silhouette's staircase, so this reads as an anti-aliased edge.
    //   EdgeSoftness 2: full → core; 2–3 sub-cells → 2/3; 1 sub-cell → 1/3, plus a one-cell halo outside
    //                   the footprint at 1/3 — a finer ramp and a slightly wider fringe.
    uint64_t bandRows[kShadowBands][kShadowGridSize][kShadowGridWords] = {};
    uint64_t occupied[kShadowGridSize][kShadowGridWords] = {};
    if (rScale == 1) {
        for (int gz = 0; gz < kShadowGridSize; gz++) {
            for (int i = 0; i < kShadowGridWords; i++) {
                occupied[gz][i] = raster[gz][i];
                bandRows[0][gz][i] = raster[gz][i];
            }
        }
    } else {
        for (int gz = 0; gz < kShadowGridSize; gz++) {
            const uint64_t* r0 = raster[gz * 2];
            const uint64_t* r1 = raster[(gz * 2) + 1];
            for (int gx = 0; gx < kShadowGridSize; gx++) {
                const int sx = gx * 2;
                const int cov = (int)((r0[sx >> 6] >> (sx & 63)) & 1ull) + (int)((r0[(sx + 1) >> 6] >> ((sx + 1) & 63)) & 1ull) +
                                (int)((r1[sx >> 6] >> (sx & 63)) & 1ull) + (int)((r1[(sx + 1) >> 6] >> ((sx + 1) & 63)) & 1ull);
                if (cov == 0) {
                    continue;
                }
                occupied[gz][gx >> 6] |= 1ull << (gx & 63);
                int band = 0;
                if (softness == 1) {
                    band = (cov == 4) ? 0 : 1;
                } else if (softness >= 2) {
                    band = (cov == 4) ? 0 : ((cov >= 2) ? 1 : 2);
                }
                bandRows[band][gz][gx >> 6] |= 1ull << (gx & 63);
            }
        }
    }
    if (softness >= 2) {
        // Halo: one output cell outside the occupied footprint, at the lightest band.
        static constexpr uint64_t kZeroRow[kShadowGridWords] = {};
        for (int gz = 0; gz < kShadowGridSize; gz++) {
            const uint64_t* cur = occupied[gz];
            const uint64_t* up = (gz > 0) ? occupied[gz - 1] : kZeroRow;
            const uint64_t* down = (gz + 1 < kShadowGridSize) ? occupied[gz + 1] : kZeroRow;
            for (int i = 0; i < kShadowGridWords; i++) {
                const uint64_t left = (cur[i] << 1) | ((i > 0) ? (cur[i - 1] >> 63) : 0);
                const uint64_t right = (cur[i] >> 1) | ((i + 1 < kShadowGridWords) ? (cur[i + 1] << 63) : 0);
                bandRows[2][gz][i] |= (cur[i] | left | right | up[i] | down[i]) & ~cur[i];
            }
        }
    }

    // Pass 4: one box (2 caps + 4 wall quads) per maximal RECTANGLE of occupied cells, per band. A
    // rectangle is a maximal horizontal run repeated IDENTICALLY across consecutive rows. Identical-run
    // merging preserves the invariant the x walls rely on (nothing in any merged row abuts the run's
    // ends — an abutting cell would have made that row's maximal run differ, stopping the merge) while
    // cutting the emitted triangles several-fold on typical blob footprints: a silhouette's edge slope
    // is below one cell per row for most rows, so those rows carry identical runs and merge.
    auto bandTest = [&](int band, int gz, int gx) -> bool {
        return ((bandRows[band][gz][gx >> 6] >> (gx & 63)) & 1ull) != 0;
    };
    // Consumption tracker: a rectangle removes each claimed run WHOLE, so `rem` always holds a subset
    // of the original maximal runs, intact — which is what makes the exact-run test below sound. The
    // z-wall neighbour tests keep consulting bandRows (the full occupancy), not rem.
    uint64_t rem[kShadowGridSize][kShadowGridWords];
    for (int band = 0; band < kShadowBands; band++) {
        memcpy(rem, bandRows[band], sizeof(rem));
        auto remTest = [&](int gz, int gx) -> bool { return ((rem[gz][gx >> 6] >> (gx & 63)) & 1ull) != 0; };
        auto remClearRun = [&](int gz, int x0, int x1) {
            for (int gx = x0; gx < x1; gx++) {
                rem[gz][gx >> 6] &= ~(1ull << (gx & 63));
            }
        };
        // Does row gz still contain EXACTLY the maximal run [x0,x1)?
        auto rowRunMatches = [&](int gz, int x0, int x1) -> bool {
            if ((x0 > 0 && remTest(gz, x0 - 1)) || (x1 < kShadowGridSize && remTest(gz, x1))) {
                return false; // longer run here — not identical
            }
            for (int gx = x0; gx < x1; gx++) {
                if (!remTest(gz, gx)) {
                    return false;
                }
            }
            return true;
        };
        for (int gz = 0; gz < kShadowGridSize; gz++) {
            int gx = 0;
            while (gx < kShadowGridSize) {
                if (!remTest(gz, gx)) {
                    gx++;
                    continue;
                }
                const int runStart = gx;
                while (gx < kShadowGridSize && remTest(gz, gx)) {
                    gx++;
                }
                remClearRun(gz, runStart, gx);
                // Grow the rectangle downward while the run repeats exactly, consuming as it goes.
                int zEnd = gz + 1;
                while (zEnd < kShadowGridSize && rowRunMatches(zEnd, runStart, gx)) {
                    remClearRun(zEnd, runStart, gx);
                    zEnd++;
                }
                const float x0 = minX + (runStart * cellW), x1 = minX + (gx * cellW);
                const float z0 = minZ + (gz * cellH), z1 = minZ + (zEnd * cellH);
                const float ccx = (x0 + x1) * 0.5f, ccy = (slabTop + slabBottom) * 0.5f, ccz = (z0 + z1) * 0.5f;
                auto quad = [&](const float* a, const float* b, const float* c, const float* d, uint8_t kind) {
                    pushTri(band, a, b, c, ccx, ccy, ccz, kind), pushTri(band, a, c, d, ccx, ccy, ccz, kind);
                };
                const float t00[3] = { x0, slabTop, z0 }, t10[3] = { x1, slabTop, z0 };
                const float t11[3] = { x1, slabTop, z1 }, t01[3] = { x0, slabTop, z1 };
                const float b00[3] = { x0, slabBottom, z0 }, b10[3] = { x1, slabBottom, z0 };
                const float b11[3] = { x1, slabBottom, z1 }, b01[3] = { x0, slabBottom, z1 };
                quad(t00, t10, t11, t01, 0); // top cap
                quad(b00, b10, b11, b01, 0); // bottom cap
                quad(t01, t00, b00, b01, 1); // wall x0 (nothing abuts the run ends in any merged row)
                quad(t10, t11, b11, b10, 1); // wall x1
                // z walls at the rectangle's first/last row only: the segments where the neighbouring
                // row's cell (in the SAME band) is unoccupied. Abutting geometry's coincident opposite
                // walls would cancel in the final stencil count anyway, but they still pile up in the
                // increment pass before the decrements land — emitting only outline segments keeps
                // pass-1 peaks proportional to the region's OUTLINE crossings.
                auto zWallSegments = [&](int neighborGz, float zw) {
                    const bool haveNeighbor = (neighborGz >= 0) && (neighborGz < kShadowGridSize);
                    int sx = runStart;
                    while (sx < gx) {
                        if (haveNeighbor && bandTest(band, neighborGz, sx)) {
                            sx++;
                            continue;
                        }
                        const int s0 = sx;
                        while (sx < gx && !(haveNeighbor && bandTest(band, neighborGz, sx))) {
                            sx++;
                        }
                        const float wx0 = minX + (s0 * cellW), wx1 = minX + (sx * cellW);
                        const float ta[3] = { wx0, slabTop, zw }, tb[3] = { wx1, slabTop, zw };
                        const float ba[3] = { wx0, slabBottom, zw }, bb[3] = { wx1, slabBottom, zw };
                        quad(ta, tb, bb, ba, 1);
                    }
                };
                zWallSegments(gz - 1, z0);
                zWallSegments(zEnd, z1);
            }
        }
    }
    mShadowVerts.clear();
}

// SOH [Enhancement] Actor shadow: render every shadow volume accumulated since the last call, then clear the
// accumulators. Each opacity band (the core, then the penumbra rings — disjoint footprint regions built in
// FlushToonShadow) gets its own batched z-fail stencil pass pair + one self-clearing composite at the band's
// stepped-down alpha; the steps read as a small soft edge. Called once per frame at the pre-actor hook
// (after the room is drawn) so the shadows fall only on the environment.
void Interpreter::RenderShadowVolumes() {
    const float coreAlpha = std::clamp(mToonShadowAlpha, 0.0f, 1.0f);
    auto clearAccums = [this] {
        for (int b = 0; b < kShadowBands; b++) {
            mShadowVolumeAccum[b].clear();
            mShadowVolumeKind[b].clear();
        }
    };
    size_t accumTotal = 0;
    for (int b = 0; b < kShadowBands; b++) {
        accumTotal += mShadowVolumeAccum[b].size();
    }
    if (accumTotal < 9 || coreAlpha <= 0.0f) {
        clearAccums();
        return;
    }

    Flush();
    const bool savedReuse = mTriangleStateReuseAllowed;
    mTriangleStateReuseAllowed = false;
    mTriangleState.valid = false;
    mIndexedVertexMask = 0;
    decltype(mShaderStack) savedShaders;
    savedShaders.swap(mShaderStack);

    const uint64_t savedCombine = mRdp->combine_mode;
    const uint32_t savedOtherL = mRdp->other_mode_l;
    const uint32_t savedOtherH = mRdp->other_mode_h;
    const uint32_t savedGeo = mRsp->geometry_mode;
    const bool savedToon = mRdp->toon;
    const bool savedToonShadow = mRdp->toon_shadow;
    const bool savedGray = mRdp->grayscale;
    const struct RGBA savedPrim = mRdp->prim_color;

    mRdp->toon = false;
    mRdp->toon_shadow = false; // the volume geometry must not be re-captured
    mRdp->grayscale = false;
    mRdp->other_mode_h = (savedOtherH & ~(3U << G_MDSFT_CYCLETYPE)) | G_CYC_1CYCLE;
    GfxDpSetCombineMode(color_comb(0, 0, 0, G_CCMUX_PRIMITIVE), alpha_comb(0, 0, 0, G_ACMUX_PRIMITIVE), 0, 0);

    const uint32_t cullFront = get_attr(CULL_FRONT);
    const uint32_t cullBack = get_attr(CULL_BACK);
    const uint32_t cullBoth = get_attr(CULL_BOTH);
    const GfxClipParameters clip = mRapi->GetClipParameters();
    // How many opacity steps the soft edge uses (EdgeSoftness rings + the core). Leftover ring geometry from
    // a mid-frame softness change draws at the lightest step rather than being dropped.
    const int bandsTotal = std::clamp(mShadowEdgeSoftness, 0, kShadowBands - 1) + 1;

    // Copy triangle t's three cached verts into the scratch slots GfxSpTri1 reads.
    auto loadTri = [&](size_t t) {
        mRsp->loaded_vertices[MAX_VERTICES + 0] = mShadowXform[t * 3 + 0];
        mRsp->loaded_vertices[MAX_VERTICES + 1] = mShadowXform[t * 3 + 1];
        mRsp->loaded_vertices[MAX_VERTICES + 2] = mShadowXform[t * 3 + 2];
    };
    size_t triTotal = 0; // triangles of the band currently staged in mShadowXform

    // SOH [Enhancement] Actor shadow: batched volume submission. The volume is thousands of identical-state
    // triangles; routing each through GfxSpTri1 repays the full combiner/shader/mode resolution per triangle —
    // the measured CPU bottleneck. Instead, resolve+load all render state ONCE per band (draw a single triangle
    // through the normal path with culling off, then discard it — nothing is submitted because its state-change
    // Flushes fire on an empty buffer and we zero the buffer afterward), learn the exact per-vertex VBO layout
    // from what it wrote, and fill the vertex buffer directly for the rest. The z-fail pass is two-sided
    // (no culling — the GPU's facing picks increment vs decrement per triangle), so the software cull
    // below only fires for geometry modes that carry cull bits. The capture must rerun each band
    // because the band's composite re-resolves the pipeline with its own state. mBufVbo is backend-agnostic,
    // so this single interpreter-side change is correct on all three backends.
    size_t shadowStride = 0;                           // floats per vertex (0 = layout unexpected -> fallback)
    float shadowColorBlock[VBO_MAX_FLOATS_PER_VERTEX]; // constant non-position vertex data (the flat prim color)

    auto appendShadowVert = [&](const LoadedVertex& v) {
        float z = v.z;
        if (clip.z_is_from_0_to_1) {
            z = (z + v.w) / 2.0f;
        }
        mBufVbo[mBufVboLen++] = v.x;
        mBufVbo[mBufVboLen++] = clip.invertY ? -v.y : v.y;
        mBufVbo[mBufVboLen++] = z;
        mBufVbo[mBufVboLen++] = v.w;
        for (size_t f = 4; f < shadowStride; f++) {
            mBufVbo[mBufVboLen++] = shadowColorBlock[f];
        }
    };
    // Software backface cull, identical to GfxSpTri1's, so each pass keeps the same faces it did per-triangle.
    auto faceCulled = [&](const LoadedVertex& v1, const LoadedVertex& v2, const LoadedVertex& v3) -> bool {
        const uint32_t cullType = mRsp->geometry_mode & cullBoth;
        if (cullType == 0) {
            return false;
        }
        const float dx1 = (v1.x / v1.w) - (v2.x / v2.w), dy1 = (v1.y / v1.w) - (v2.y / v2.w);
        const float dx2 = (v3.x / v3.w) - (v2.x / v2.w), dy2 = (v3.y / v3.w) - (v2.y / v2.w);
        float cross = (dx1 * dy2) - (dy1 * dx2);
        if ((v1.w < 0) ^ (v2.w < 0) ^ (v3.w < 0)) {
            cross = -cross;
        }
        if ((mRsp->extra_geometry_mode & G_EX_INVERT_CULLING) != 0) {
            cross = -cross;
        }
        if (cullType == cullFront) {
            return cross <= 0;
        }
        if (cullType == cullBack) {
            return cross >= 0;
        }
        return true; // cull_both
    };
    // Fill + submit the whole volume for the current pass: fast direct-write path, or the per-triangle GfxSpTri1
    // fallback if the captured layout was unexpected (shadowStride == 0).
    auto drawVolume = [&]() {
        if (shadowStride == 0) {
            for (size_t t = 0; t < triTotal; t++) {
                loadTri(t);
                GfxSpTri1(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 2, false);
            }
        } else {
            for (size_t t = 0; t < triTotal; t++) {
                const LoadedVertex& a = mShadowXform[t * 3 + 0];
                const LoadedVertex& b = mShadowXform[t * 3 + 1];
                const LoadedVertex& c = mShadowXform[t * 3 + 2];
                if (faceCulled(a, b, c)) {
                    continue;
                }
                appendShadowVert(a), appendShadowVert(b), appendShadowVert(c);
                if (++mBufVboNumTris == MAX_TRI_BUFFER) {
                    Flush();
                }
            }
        }
        Flush();
    };

    for (int band = 0; band < kShadowBands; band++) {
        const std::vector<float>& vol = mShadowVolumeAccum[band];
        if (vol.size() < 9) {
            continue;
        }
        // Band alpha: full-opacity core, one step lighter per ring.
        const int step = std::min(band, bandsTotal - 1);
        const uint8_t bandA =
            (uint8_t)(coreAlpha * ((float)(bandsTotal - step) / (float)bandsTotal) * 255.0f);
        if (bandA == 0) {
            continue;
        }

        // Transform the band to clip space ONCE; the two stencil passes and the debug overlay reuse it
        // instead of re-projecting every vertex per pass. Vertex color is left undefined: the combine outputs
        // PRIMITIVE (set per pass via prim_color), so the per-vertex shade color is never used.
        const size_t vertCount = vol.size() / 3;
        mShadowXform.resize(vertCount);
        for (size_t vi = 0; vi < vertCount; vi++) {
            const float wx = vol[vi * 3 + 0], wy = vol[vi * 3 + 1], wz = vol[vi * 3 + 2];
            LoadedVertex& d = mShadowXform[vi];
            d.x = AdjXForAspectRatio((wx * mRsp->P_matrix[0][0]) + (wy * mRsp->P_matrix[1][0]) +
                                     (wz * mRsp->P_matrix[2][0]) + mRsp->P_matrix[3][0]);
            d.y = (wx * mRsp->P_matrix[0][1]) + (wy * mRsp->P_matrix[1][1]) + (wz * mRsp->P_matrix[2][1]) +
                  mRsp->P_matrix[3][1];
            d.z = (wx * mRsp->P_matrix[0][2]) + (wy * mRsp->P_matrix[1][2]) + (wz * mRsp->P_matrix[2][2]) +
                  mRsp->P_matrix[3][2];
            d.w = (wx * mRsp->P_matrix[0][3]) + (wy * mRsp->P_matrix[1][3]) + (wz * mRsp->P_matrix[2][3]) +
                  mRsp->P_matrix[3][3];
            d.u = d.v = 0;
            d.clip_rej = 0;
        }
        triTotal = vertCount / 3;

        // Shared mask render state (both z-fail passes): flat transparent black, depth-tested XLU. Then
        // resolve it into the pipeline and learn the VBO layout via the discarded setup triangle (see the
        // batched-submission note above) — required per band, since the previous band's composite re-resolved
        // the pipeline with its own state.
        mRdp->prim_color = { 0, 0, 0, 0 };
        mRdp->other_mode_l = G_RM_AA_ZB_XLU_SURF | G_RM_AA_ZB_XLU_SURF2;
        shadowStride = 0;
        {
            const uint32_t geoSaved = mRsp->geometry_mode;
            mRsp->geometry_mode = G_ZBUFFER; // no cull -> GfxSpTri1 runs its full setup for this triangle
            Flush();
            loadTri(0);
            GfxSpTri1(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 2, false);
            mRsp->geometry_mode = geoSaved;
            const size_t stride = (mBufVboNumTris > 0) ? (mBufVboLen / 3) : 0;
            if (stride > 4 && stride <= VBO_MAX_FLOATS_PER_VERTEX) {
                for (size_t f = 4; f < stride; f++) {
                    shadowColorBlock[f] = mBufVbo[f]; // vertex 0's data past the 4 position floats (x,y,z,w)
                }
                shadowStride = stride;
            }
            mBufVboLen = 0, mBufVboNumTris = 0; // discard the setup triangle (re-drawn, culled, in the passes)
        }

        // z-fail mask, ONE two-sided pass: the GPU's facing picks the op per triangle (wrap-increment
        // one facing, wrap-decrement the other), so the volume is submitted once with culling off
        // instead of as a cull-front/cull-back pass pair — half the iteration, VBO fill and draw
        // calls. Wrap ops + the composite's nonzero test make primitive order and facing polarity
        // irrelevant; only "opposite ops per facing" matters (see StencilMode::VolumeIncrDecr).
        mRsp->geometry_mode = G_ZBUFFER;
        Flush();
        mRapi->SetStencilMode((int)StencilMode::VolumeIncrDecr);
        drawVolume();

        // composite (self-clearing); full-screen clip-space quad, no depth test.
        mRdp->prim_color = { 0, 0, 0, bandA };
        mRdp->other_mode_l = G_RM_AA_XLU_SURF | G_RM_AA_XLU_SURF2;
        mRsp->geometry_mode = 0;
        mRapi->SetStencilMode((int)StencilMode::Composite);
        {
            const float qx[4] = { -1.0f, 1.0f, 1.0f, -1.0f }, qy[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
            for (int k = 0; k < 4; k++) {
                LoadedVertex* d = &mRsp->loaded_vertices[MAX_VERTICES + k];
                d->x = qx[k], d->y = qy[k], d->z = 0.0f, d->w = 1.0f;
                d->u = d->v = 0;
                d->color = mRdp->prim_color;
                d->clip_rej = 0;
            }
            GfxSpTri1(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 2, false);
            GfxSpTri1(MAX_VERTICES + 0, MAX_VERTICES + 2, MAX_VERTICES + 3, false);
        }
        Flush();

        // debug overlay: draw this band's volumes translucently (black caps, blue walls), no stencil/depth.
        if (mShadowShowVolume) {
            mRapi->SetStencilMode((int)StencilMode::Off);
            mRsp->geometry_mode = cullBack;
            mRdp->other_mode_l = G_RM_AA_XLU_SURF | G_RM_AA_XLU_SURF2;
            const std::vector<uint8_t>& kinds = mShadowVolumeKind[band];
            for (int batch = 0; batch < 2; batch++) {
                mRdp->prim_color = (batch == 0) ? RGBA{ 0, 0, 0, 128 } : RGBA{ 40, 90, 255, 128 };
                for (size_t t = 0; (t * 3) + 3 <= vertCount; t++) {
                    const bool isCap = t < kinds.size() && kinds[t] == 0;
                    if (isCap != (batch == 0)) {
                        continue;
                    }
                    loadTri(t);
                    GfxSpTri1(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 2, false);
                }
                Flush();
            }
        }
    }

    mRapi->SetStencilMode((int)StencilMode::Off);
    mRdp->prim_color = savedPrim;
    mRdp->combine_mode = savedCombine;
    mRdp->other_mode_l = savedOtherL;
    mRdp->other_mode_h = savedOtherH;
    mRsp->geometry_mode = savedGeo;
    mRdp->toon = savedToon;
    mRdp->toon_shadow = savedToonShadow;
    mRdp->grayscale = savedGray;
    savedShaders.swap(mShaderStack);
    mTriangleStateReuseAllowed = savedReuse;
    mTriangleState.valid = false;
    mIndexedVertexMask = 0;

    clearAccums();
}

void Interpreter::GfxDpSetGrayscaleColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    mRdp->grayscale_color.r = r;
    mRdp->grayscale_color.g = g;
    mRdp->grayscale_color.b = b;
    mRdp->grayscale_color.a = a;
}

void Interpreter::GfxDpSetEnvColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    mRdp->env_color.r = r;
    mRdp->env_color.g = g;
    mRdp->env_color.b = b;
    mRdp->env_color.a = a;
}

void Interpreter::GfxDpSetPrimColor(uint8_t m, uint8_t l, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    mRdp->prim_lod_fraction = l;
    mRdp->prim_color.r = r;
    mRdp->prim_color.g = g;
    mRdp->prim_color.b = b;
    mRdp->prim_color.a = a;
}

void Interpreter::GfxDpSetFogColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    mRdp->fog_color.r = r;
    mRdp->fog_color.g = g;
    mRdp->fog_color.b = b;
    mRdp->fog_color.a = a;
}

void Interpreter::GfxDpSetBlendColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    mRdp->blend_color.r = r;
    mRdp->blend_color.g = g;
    mRdp->blend_color.b = b;
    mRdp->blend_color.a = a;
}

void Interpreter::GfxDpSetFillColor(uint32_t packed_color) {
    uint16_t col16 = (uint16_t)packed_color;
    uint32_t r = col16 >> 11;
    uint32_t g = (col16 >> 6) & 0x1f;
    uint32_t b = (col16 >> 1) & 0x1f;
    uint32_t a = col16 & 1;
    mRdp->fill_color.r = SCALE_5_8(r);
    mRdp->fill_color.g = SCALE_5_8(g);
    mRdp->fill_color.b = SCALE_5_8(b);
    mRdp->fill_color.a = a * 255;
}

void Interpreter::GfxDrawRectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    uint32_t saved_other_mode_h = mRdp->other_mode_h;
    uint32_t cycle_type = (mRdp->other_mode_h & (3U << G_MDSFT_CYCLETYPE));

    if (cycle_type == G_CYC_COPY) {
        mRdp->other_mode_h = (mRdp->other_mode_h & ~(3U << G_MDSFT_TEXTFILT)) | G_TF_POINT;
    }

    // U10.2 coordinates
    float ulxf = ulx;
    float ulyf = uly;
    float lrxf = lrx;
    float lryf = lry;

    ulxf = ulxf / (4.0f * HALF_SCREEN_WIDTH(mActiveFrameBuffer)) - 1.0f;
    ulyf = -(ulyf / (4.0f * HALF_SCREEN_HEIGHT(mActiveFrameBuffer))) + 1.0f;
    lrxf = lrxf / (4.0f * HALF_SCREEN_WIDTH(mActiveFrameBuffer)) - 1.0f;
    lryf = -(lryf / (4.0f * HALF_SCREEN_HEIGHT(mActiveFrameBuffer))) + 1.0f;

    ulxf = AdjXForAspectRatio(ulxf);
    lrxf = AdjXForAspectRatio(lrxf);

    struct LoadedVertex* ul = &mRsp->loaded_vertices[MAX_VERTICES + 0];
    struct LoadedVertex* ll = &mRsp->loaded_vertices[MAX_VERTICES + 1];
    struct LoadedVertex* lr = &mRsp->loaded_vertices[MAX_VERTICES + 2];
    struct LoadedVertex* ur = &mRsp->loaded_vertices[MAX_VERTICES + 3];

    ul->x = ulxf;
    ul->y = ulyf;
    ul->z = -1.0f;
    ul->w = 1.0f;

    ll->x = ulxf;
    ll->y = lryf;
    ll->z = -1.0f;
    ll->w = 1.0f;

    lr->x = lrxf;
    lr->y = lryf;
    lr->z = -1.0f;
    lr->w = 1.0f;

    ur->x = lrxf;
    ur->y = ulyf;
    ur->z = -1.0f;
    ur->w = 1.0f;

    // The coordinates for texture rectangle shall bypass the viewport setting
    struct XYWidthHeight default_viewport;
    if (!mFbActive) {
        default_viewport = { 0, (int16_t)mNativeDimensions.height, mNativeDimensions.width, mNativeDimensions.height };
    } else {
        default_viewport = { 0, (int16_t)mActiveFrameBuffer->second.orig_height, mActiveFrameBuffer->second.orig_width,
                             mActiveFrameBuffer->second.orig_height };
    }

    struct XYWidthHeight viewport_saved = mRdp->viewport;
    uint32_t geometry_mode_saved = mRsp->geometry_mode;

    AdjustVIewportOrScissor(&default_viewport);

    mRdp->viewport = default_viewport;
    mRdp->viewport_or_scissor_changed = true;
    mRsp->geometry_mode = 0;

    GfxSpTri1(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 3, true);
    GfxSpTri1(MAX_VERTICES + 1, MAX_VERTICES + 2, MAX_VERTICES + 3, true);

    mRsp->geometry_mode = geometry_mode_saved;
    mRdp->viewport = viewport_saved;
    mRdp->viewport_or_scissor_changed = true;

    if (cycle_type == G_CYC_COPY) {
        mRdp->other_mode_h = saved_other_mode_h;
    }
}

void Interpreter::GfxDpTextureRectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, uint8_t tile, int16_t uls,
                                        int16_t ult, int16_t dsdx, int16_t dtdy, bool flip) {
    // printf("render %d at %d\n", tile, lrx);
    uint64_t saved_combine_mode = mRdp->combine_mode;
    if ((mRdp->other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_COPY) {
        // Per RDP Command Summary Set Tile's shift s and this dsdx should be set to 4 texels
        // Divide by 4 to get 1 instead
        dsdx >>= 2;

        // Color combiner is turned off in copy mode
        GfxDpSetCombineMode(color_comb(0, 0, 0, G_CCMUX_TEXEL0), alpha_comb(0, 0, 0, G_ACMUX_TEXEL0), 0, 0);

        // Per documentation one extra pixel is added in this modes to each edge
        lrx += 1 << 2;
        lry += 1 << 2;
    }

    // uls and ult are S10.5
    // dsdx and dtdy are S5.10
    // lrx, lry, ulx, uly are U10.2
    // lrs, lrt are S10.5
    if (flip) {
        dsdx = -dsdx;
        dtdy = -dtdy;
    }
    int16_t width = !flip ? lrx - ulx : lry - uly;
    int16_t height = !flip ? lry - uly : lrx - ulx;
    float lrs = ((uls << 7) + dsdx * width) >> 7;
    float lrt = ((ult << 7) + dtdy * height) >> 7;

    LoadedVertex* ul = &mRsp->loaded_vertices[MAX_VERTICES + 0];
    LoadedVertex* ll = &mRsp->loaded_vertices[MAX_VERTICES + 1];
    LoadedVertex* lr = &mRsp->loaded_vertices[MAX_VERTICES + 2];
    LoadedVertex* ur = &mRsp->loaded_vertices[MAX_VERTICES + 3];
    ul->u = uls;
    ul->v = ult;
    lr->u = lrs;
    lr->v = lrt;
    if (!flip) {
        ll->u = uls;
        ll->v = lrt;
        ur->u = lrs;
        ur->v = ult;
    } else {
        ll->u = lrs;
        ll->v = ult;
        ur->u = uls;
        ur->v = lrt;
    }

    uint8_t saved_tile = mRdp->first_tile_index;
    if (saved_tile != tile) {
        mRdp->textures_changed[0] = true;
        mRdp->textures_changed[1] = true;
    }
    mRdp->first_tile_index = tile;

    GfxDrawRectangle(ulx, uly, lrx, lry);
    if (saved_tile != tile) {
        mRdp->textures_changed[0] = true;
        mRdp->textures_changed[1] = true;
    }
    mRdp->first_tile_index = saved_tile;
    mRdp->combine_mode = saved_combine_mode;
}

void Interpreter::GfxDpImageRectangle(int32_t tile, int32_t w, int32_t h, int32_t ulx, int32_t uly, int16_t uls,
                                      int16_t ult, int32_t lrx, int32_t lry, int16_t lrs, int16_t lrt) {

    LoadedVertex* ul = &mRsp->loaded_vertices[MAX_VERTICES + 0];
    LoadedVertex* ll = &mRsp->loaded_vertices[MAX_VERTICES + 1];
    LoadedVertex* lr = &mRsp->loaded_vertices[MAX_VERTICES + 2];
    LoadedVertex* ur = &mRsp->loaded_vertices[MAX_VERTICES + 3];
    ul->u = uls * 32;
    ul->v = ult * 32;
    lr->u = lrs * 32;
    lr->v = lrt * 32;
    ll->u = uls * 32;
    ll->v = lrt * 32;
    ur->u = lrs * 32;
    ur->v = ult * 32;

    // ensure we have the correct texture size, format and starting position
    mRdp->texture_tile[tile].siz = G_IM_SIZ_8b;
    mRdp->texture_tile[tile].fmt = G_IM_FMT_RGBA;
    mRdp->texture_tile[tile].cms = 0;
    mRdp->texture_tile[tile].cmt = 0;
    mRdp->texture_tile[tile].shifts = 0;
    mRdp->texture_tile[tile].shiftt = 0;
    mRdp->texture_tile[tile].uls = 0 * 4;
    mRdp->texture_tile[tile].ult = 0 * 4;
    mRdp->texture_tile[tile].lrs = w * 4;
    mRdp->texture_tile[tile].lrt = h * 4;
    mRdp->texture_tile[tile].line_size_bytes = w << (mRdp->texture_tile[tile].siz >> 1);

    auto& loadtex = mRdp->loaded_texture[mRdp->texture_tile[tile].tmem_index];
    loadtex.full_image_line_size_bytes = loadtex.line_size_bytes = mRdp->texture_tile[tile].line_size_bytes;
    loadtex.size_bytes = loadtex.orig_size_bytes = loadtex.line_size_bytes * h;

    uint8_t saved_tile = mRdp->first_tile_index;
    if (saved_tile != tile) {
        mRdp->textures_changed[0] = true;
        mRdp->textures_changed[1] = true;
    }
    mRdp->first_tile_index = tile;

    GfxDrawRectangle(ulx, uly, lrx, lry);
    if (saved_tile != tile) {
        mRdp->textures_changed[0] = true;
        mRdp->textures_changed[1] = true;
    }
    mRdp->first_tile_index = saved_tile;
}

void Interpreter::GfxDpFillRectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    if (mRdp->color_image_address == mRdp->z_buf_address) {
        // Fullscreen Z clears are redundant — already done by glClear at frame start.
        bool isFullScreen = (ulx <= 0 && uly <= 0 && lrx >= (int32_t)(mNativeDimensions.width - 1) * 4 &&
                             lry >= (int32_t)(mNativeDimensions.height - 1) * 4);
        if (isFullScreen) {
            return;
        }

        // Partial depth clear (e.g. HUD model regions): clear the actual depth buffer
        // via a scissored depth clear instead of drawing a colored rect to the color buffer.
        Flush();

        // Convert U10.2 coords to pixel coords and add +1 pixel for fill mode
        int32_t expanded_lrx = lrx + (1 << 2);
        int32_t expanded_lry = lry + (1 << 2);
        float x = ulx / 4.0f;
        float y = expanded_lry / 4.0f;
        float w = (expanded_lrx - ulx) / 4.0f;
        float h = (expanded_lry - uly) / 4.0f;
        float halfNativeWidth = (float)HALF_SCREEN_WIDTH(mActiveFrameBuffer);
        x = halfNativeWidth + AdjXForAspectRatio(x - halfNativeWidth);
        w = AdjXForAspectRatio(w);

        struct XYWidthHeight area;
        area.x = (int16_t)x;
        area.y = (int16_t)y;
        area.width = (uint32_t)w;
        area.height = (uint32_t)h;
        AdjustVIewportOrScissor(&area);

        mRapi->ClearDepthRegion(area.x, area.y, area.width, area.height);
        return;
    }
    uint32_t mode = (mRdp->other_mode_h & (3U << G_MDSFT_CYCLETYPE));

    // A full transparent-black fill of a separate render target (such as the
    // equipment preview) must write alpha zero. The opaque fill shader emits
    // alpha one, so clear the target directly and keep the current depth.
    if (mode == G_CYC_FILL && mFbActive && mActiveFrameBuffer != mFrameBuffers.end() && mRdp->fill_color.r == 0 &&
        mRdp->fill_color.g == 0 && mRdp->fill_color.b == 0 && mRdp->fill_color.a == 0 && ulx == 0 && uly == 0 &&
        lrx == (static_cast<int32_t>(mActiveFrameBuffer->second.orig_width) - 1) * 4 &&
        lry == (static_cast<int32_t>(mActiveFrameBuffer->second.orig_height) - 1) * 4) {
        Flush();
        mRapi->ClearFramebuffer(true, false, 0.0f);
        return;
    }

    // Expand fullscreen fill rects to cover widescreen viewports.
    // Without this, screen clears and fades only cover the native 4:3 area.
    if (ulx == 0 && uly == 0) {
        bool isFullScreen = (lrx == ((int32_t)(mNativeDimensions.width - 1) * 4) &&
                             lry == ((int32_t)(mNativeDimensions.height - 1) * 4));
        if (isFullScreen) {
            ulx = -1024;
            uly = -1024;
            lrx = 2048;
            lry = 2048;
        }
    }

    if (mode == G_CYC_COPY || mode == G_CYC_FILL) {
        // Per documentation one extra pixel is added in this modes to each edge
        lrx += 1 << 2;
        lry += 1 << 2;
    }

    for (int i = MAX_VERTICES; i < MAX_VERTICES + 4; i++) {
        LoadedVertex* v = &mRsp->loaded_vertices[i];
        v->color = mRdp->fill_color;
    }

    uint64_t saved_combine_mode = mRdp->combine_mode;

    if (mode == G_CYC_FILL) {
        GfxDpSetCombineMode(color_comb(0, 0, 0, G_CCMUX_SHADE), alpha_comb(0, 0, 0, G_ACMUX_SHADE), 0, 0);
    }

    GfxDrawRectangle(ulx, uly, lrx, lry);
    mRdp->combine_mode = saved_combine_mode;
}

void Interpreter::GfxDpSetZImage(void* zBufAddr) {
    mRdp->z_buf_address = zBufAddr;
}

void Interpreter::GfxDpSetColorImage(uint32_t format, uint32_t size, uint32_t width, void* address) {
    mRdp->color_image_address = address;
}

void Interpreter::GfxSpSetOtherMode(uint32_t shift, uint32_t num_bits, uint64_t mode) {
    uint64_t mask = (((uint64_t)1 << num_bits) - 1) << shift;
    uint64_t om = mRdp->other_mode_l | ((uint64_t)mRdp->other_mode_h << 32);
    om = (om & ~mask) | mode;
    mRdp->other_mode_l = (uint32_t)om;
    mRdp->other_mode_h = (uint32_t)(om >> 32);
}

void Interpreter::GfxDpSetOtherMode(uint32_t h, uint32_t l) {
    mRdp->other_mode_h = h;
    mRdp->other_mode_l = l;
}

void Interpreter::Gfxs2dexBgCopy(F3DuObjBg* bg) {
    /*
    bg->b.imageX = 0;
    bg->b.imageW = width * 4;
    bg->b.frameX = frameX * 4;
    bg->b.imageY = 0;
    bg->b.imageH = height * 4;
    bg->b.frameY = frameY * 4;
    bg->b.imagePtr = source;
    bg->b.imageLoad = G_BGLT_LOADTILE;
    bg->b.imageFmt = fmt;
    bg->b.imageSiz = siz;
    bg->b.imagePal = 0;
    bg->b.imageFlip = 0;
    */

    uintptr_t data = (uintptr_t)bg->b.imagePtr;

    uint32_t texFlags = 0;
    RawTexMetadata rawTexMetadata = {};

    if ((bool)gfx_check_image_signature((char*)data)) {
        std::shared_ptr<Fast::Texture> tex = std::static_pointer_cast<Fast::Texture>(
            ActiveResMgr()->LoadResourceProcess((char*)data));
        texFlags = tex->Flags;
        rawTexMetadata.width = tex->Width;
        rawTexMetadata.height = tex->Height;
        rawTexMetadata.h_byte_scale = tex->HByteScale;
        rawTexMetadata.v_pixel_scale = tex->VPixelScale;
        rawTexMetadata.type = tex->Type;
        rawTexMetadata.resource = tex;
        data = (uintptr_t) reinterpret_cast<char*>(tex->ImageData);
    }

    s16 dsdx = 4 << 10;
    s16 uls = bg->b.imageX << 3;
    // Flip flag only flips horizontally
    if (bg->b.imageFlip == G_BG_FLAG_FLIPS) {
        dsdx = -dsdx;
        uls = (bg->b.imageW - bg->b.imageX) << 3;
    }

    SUPPORT_CHECK(bg->b.imageSiz == G_IM_SIZ_16b);
    GfxDpSetTextureImage(G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, nullptr, texFlags, rawTexMetadata, (void*)data);
    GfxDpSetTile(G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    GfxDpLoadBlock(G_TX_LOADTILE, 0, 0, (bg->b.imageW * bg->b.imageH >> 4) - 1, 0);
    GfxDpSetTile(bg->b.imageFmt, G_IM_SIZ_16b, bg->b.imageW >> 4, 0, G_TX_RENDERTILE, bg->b.imagePal, 0, 0, 0, 0, 0, 0);
    GfxDpSetTileSize(G_TX_RENDERTILE, 0, 0, bg->b.imageW, bg->b.imageH);
    GfxDpTextureRectangle(bg->b.frameX, bg->b.frameY, bg->b.frameX + bg->b.imageW - 4, bg->b.frameY + bg->b.imageH - 4,
                          G_TX_RENDERTILE, uls, bg->b.imageY << 3, dsdx, 1 << 10, false);
}

void Interpreter::Gfxs2dexBg1cyc(F3DuObjBg* bg) {
    uintptr_t data = (uintptr_t)bg->b.imagePtr;

    uint32_t texFlags = 0;
    RawTexMetadata rawTexMetadata = {};

    if ((bool)gfx_check_image_signature((char*)data)) {
        std::shared_ptr<Fast::Texture> tex = std::static_pointer_cast<Fast::Texture>(
            ActiveResMgr()->LoadResourceProcess((char*)data));
        texFlags = tex->Flags;
        rawTexMetadata.width = tex->Width;
        rawTexMetadata.height = tex->Height;
        rawTexMetadata.h_byte_scale = tex->HByteScale;
        rawTexMetadata.v_pixel_scale = tex->VPixelScale;
        rawTexMetadata.type = tex->Type;
        rawTexMetadata.resource = tex;
        data = (uintptr_t) reinterpret_cast<char*>(tex->ImageData);
    }

    // TODO: Implement bg scaling correctly
    s16 uls = bg->b.imageX >> 2;
    s16 lrs = bg->b.imageW >> 2;

    s16 dsdxRect = 1 << 10;
    s16 ulsRect = bg->b.imageX << 3;
    // Flip flag only flips horizontally
    if (bg->b.imageFlip == G_BG_FLAG_FLIPS) {
        dsdxRect = -dsdxRect;
        ulsRect = (bg->b.imageW - bg->b.imageX) << 3;
    }

    GfxDpSetTextureImage(bg->b.imageFmt, bg->b.imageSiz, bg->b.imageW >> 2, nullptr, texFlags, rawTexMetadata,
                         (void*)data);
    GfxDpSetTile(bg->b.imageFmt, bg->b.imageSiz, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    GfxDpLoadBlock(G_TX_LOADTILE, 0, 0, (bg->b.imageW * bg->b.imageH >> 4) - 1, 0);
    GfxDpSetTile(bg->b.imageFmt, bg->b.imageSiz, (((lrs - uls) * bg->b.imageSiz) + 7) >> 3, 0, G_TX_RENDERTILE,
                 bg->b.imagePal, 0, 0, 0, 0, 0, 0);
    GfxDpSetTileSize(G_TX_RENDERTILE, 0, 0, bg->b.imageW, bg->b.imageH);

    GfxDpTextureRectangle(bg->b.frameX, bg->b.frameY, bg->b.frameW, bg->b.frameH, G_TX_RENDERTILE, ulsRect,
                          bg->b.imageY << 3, dsdxRect, 1 << 10, false);
}

void Interpreter::Gfxs2dexRecyCopy(F3DuObjSprite* spr) {
    s16 dsdx = 4 << 10;
    [[maybe_unused]] s16 uls = spr->s.objX << 3;
    // Flip flag only flips horizontally
    if (spr->s.imageFlags == G_BG_FLAG_FLIPS) {
        dsdx = -dsdx;
        uls = (spr->s.imageW - spr->s.objX) << 3;
    }

    int realX = spr->s.objX >> 2;
    int realY = spr->s.objY >> 2;
    int realW = (((spr->s.imageW)) >> 5);
    int realH = (((spr->s.imageH)) >> 5);
    float realSW = spr->s.scaleW / 1024.0f;
    float realSH = spr->s.scaleH / 1024.0f;

    int testX = (realX + (realW / realSW));
    int testY = (realY + (realH / realSH));

    GfxDpTextureRectangle(realX << 2, realY << 2, testX << 2, testY << 2, G_TX_RENDERTILE,
                          (s32)mRdp->texture_tile[0].uls << 3, (s32)mRdp->texture_tile[0].ult << 3,
                          (float)(1 << 10) * realSW, (float)(1 << 10) * realSH, false);
}

void* Interpreter::SegAddr(uintptr_t w1) {
    // Segmented?
    if (w1 & 1) {
        uint32_t segNum = (uint32_t)(w1 >> 24);

        uint32_t offset = w1 & 0x00FFFFFE;

        if (mSegmentPointers[segNum] != 0) {
            return (void*)(mSegmentPointers[segNum] + offset);
        } else {
            return (void*)w1;
        }
    } else {
        return (void*)w1;
    }
}

// Vertices reached through a segment (a runtime vertex buffer, e.g. the Skin system's segment 8) are addressed
// by a BYTE offset that was encoded when a vertex was 16 bytes. sizeof(F3DVtx) is larger under GBI_S32_VTX,
// so the offset must be converted to an element index and re-scaled, or every vertex past the first is
// misaligned. Identical to SegAddr when the two sizes agree.
// Only correct for offsets authored in 16-byte units, i.e. every ROM-exported display list. A runtime-built
// segmented address computed with sizeof(Vtx) (e.g. the unused z_fbdemo.c TransitionTile) would be rescaled
// wrongly; such code must reference its vertices by raw pointer instead.
F3DVtx* Interpreter::SegAddrVtx(uintptr_t w1) {
    if (w1 & 1) {
        uint32_t segNum = (uint32_t)(w1 >> 24);

        uint32_t offset = w1 & 0x00FFFFFE;

        if (mSegmentPointers[segNum] != 0) {
            return (F3DVtx*)(mSegmentPointers[segNum] +
                             (size_t)(offset / OTR_EXPORTED_VTX_SIZE) * sizeof(F3DVtx));
        }
    }
    return (F3DVtx*)w1;
}

#define C0(pos, width) ((cmd->words.w0 >> (pos)) & ((1U << width) - 1))
#define C1(pos, width) ((cmd->words.w1 >> (pos)) & ((1U << width) - 1))

void GfxExecStack::start(F3DGfx* dlist) {
    while (!cmd_stack.empty())
        cmd_stack.pop();
    gfx_path.clear();
    cmd_stack.push(dlist);
    disp_stack.clear();
    // ComboShip: a fresh run must never inherit cross-RM overrides (e.g. after a debugger break
    // left the previous run's stack unpopped). Same for the bracket skip counter.
    g_crossRMStack.clear();
    g_skippedBracketPushes = 0;
}

void GfxExecStack::stop() {
    while (!cmd_stack.empty())
        cmd_stack.pop();
    gfx_path.clear();
    g_crossRMStack.clear(); // ComboShip: see start()
    g_skippedBracketPushes = 0;
}

F3DGfx*& GfxExecStack::currCmd() {
    return cmd_stack.top();
}

void GfxExecStack::openDisp(const char* file, int line) {
    disp_stack.push_back({ file, line });
}
void GfxExecStack::closeDisp() {
    disp_stack.pop_back();
}
const std::vector<GfxExecStack::CodeDisp>& GfxExecStack::getDisp() const {
    return disp_stack;
}

void GfxExecStack::branch(F3DGfx* caller) {
    F3DGfx* old = cmd_stack.top();
    cmd_stack.pop();
    cmd_stack.push(nullptr);
    cmd_stack.push(old);

    gfx_path.push_back(caller);
}

void GfxExecStack::call(F3DGfx* caller, F3DGfx* callee) {
    cmd_stack.push(callee);
    gfx_path.push_back(caller);
}

F3DGfx* GfxExecStack::ret() {
    F3DGfx* cmd = cmd_stack.top();

    cmd_stack.pop();
    if (!gfx_path.empty()) {
        gfx_path.pop_back();
    }

    while (cmd_stack.size() > 0 && cmd_stack.top() == nullptr) {
        cmd_stack.pop();
        if (!gfx_path.empty()) {
            gfx_path.pop_back();
        }
    }
    return cmd;
}

void gfx_set_framebuffer(int fb, float noise_scale);
void gfx_reset_framebuffer();
void gfx_copy_framebuffer(int fb_dst_id, int fb_src_id, bool copyOnce, bool* hasCopiedPtr);

// The main type of the handler function. These function will take a pointer to a pointer to a Gfx. It needs to be a
// double pointer because we sometimes need to increment and decrement the underlying pointer Returns false if the
// current opcode should be incremented after the handler ends.
// The command loop already owns the executing interpreter. Borrow it for each
// synchronous handler instead of reacquiring the global weak pointer per opcode.
typedef bool (*GfxOpcodeHandlerFunc)(Interpreter* gfx, F3DGfx** cmd);

bool gfx_load_ucode_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd) {
    gfx->mRsp->fog_mul = 0;
    gfx->mRsp->fog_offset = 0;
    return false;
}

bool gfx_cull_dl_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd) {
    // TODO:
    return false;
}

bool gfx_marker_handler_otr(Interpreter* gfx, F3DGfx** cmd0) {
    (*cmd0)++;
    F3DGfx* cmd = (*cmd0);
    gfx->mMarkerOn = true;
    return false;
}

bool gfx_invalidate_tex_cache_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd) {
    const uintptr_t texAddr = (*cmd)->words.w1;

    if (texAddr == 0) {
        gfx->TextureCacheClear();
    } else {
        gfx->TextureCacheDelete((const uint8_t*)texAddr);
    }
    return false;
}

bool gfx_noop_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    const char* filename = (const char*)(cmd)->words.w1;
    uint32_t p = C0(16, 8);
    uint32_t l = C0(0, 16);
    if (p == 7) {
        g_exec_stack.openDisp(filename, l);
    } else if (p == 8) {
        if (g_exec_stack.disp_stack.size() == 0) {
            SPDLOG_WARN("CLOSE_DISPS without matching open {}:{}", p, l);
        } else {
            g_exec_stack.closeDisp();
        }
    }
    return false;
}

bool gfx_mtx_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    uintptr_t mtxAddr = cmd->words.w1;

    gfx->GfxSpMatrix(C0(0, 8) ^ F3DEX2_G_MTX_PUSH, (const int32_t*)gfx->SegAddr(mtxAddr));
    return false;
}
// Seems to be the same for all other non F3DEX2 microcodes...
bool gfx_mtx_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    uintptr_t mtxAddr = cmd->words.w1;

    gfx->GfxSpMatrix(C0(16, 8), (const int32_t*)gfx->SegAddr(cmd->words.w1));
    return false;
}

bool gfx_mtx_otr_filepath_handler_custom_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    const char* fileName = (const char*)cmd->words.w1;
    const int32_t* mtx = (const int32_t*)ActiveResMgr()->GetResourceRawPointer(
        (const char*)fileName);

    if (mtx != NULL) {
        gfx->GfxSpMatrix(C0(0, 8) ^ F3DEX2_G_MTX_PUSH, mtx);
    }

    return false;
}

bool gfx_mtx_otr_filepath_handler_custom_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    const char* fileName = (const char*)cmd->words.w1;
    const int32_t* mtx = (const int32_t*)ActiveResMgr()->GetResourceRawPointer(
        (const char*)fileName);

    if (mtx != NULL) {
        gfx->GfxSpMatrix(C0(16, 8), mtx);
    }

    return false;
}

bool gfx_mtx_otr_filepath_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    if (ucode_handler_index == ucode_f3dex2) {
        return gfx_mtx_otr_filepath_handler_custom_f3dex2(gfx, cmd0);
    } else {
        return gfx_mtx_otr_filepath_handler_custom_f3d(gfx, cmd0);
    }
}

bool gfx_mtx_otr_handler_custom_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    (*cmd0)++;
    F3DGfx* cmd = *cmd0;

    const uint64_t hash = ((uint64_t)cmd->words.w0 << 32) + cmd->words.w1;
    const int32_t* mtx =
        (const int32_t*)ActiveResMgr()->GetResourceRawPointer(hash);

    if (mtx != NULL) {

        cmd--;
        gfx->GfxSpMatrix(C0(0, 8) ^ F3DEX2_G_MTX_PUSH, mtx);
        cmd++;
    }

    return false;
}

bool gfx_mtx_otr_handler_custom_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    (*cmd0)++;
    F3DGfx* cmd = *cmd0;

    const uint64_t hash = ((uint64_t)cmd->words.w0 << 32) + cmd->words.w1;
    const int32_t* mtx =
        (const int32_t*)ActiveResMgr()->GetResourceRawPointer(hash);
    if (mtx != nullptr) {
        cmd--;
        gfx->GfxSpMatrix(C0(16, 8), mtx);
        cmd++;
    }
    return false;
}

bool gfx_mtx_otr_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    if (ucode_handler_index == ucode_f3dex2) {
        return gfx_mtx_otr_handler_custom_f3dex2(gfx, cmd0);
    } else {
        return gfx_mtx_otr_handler_custom_f3d(gfx, cmd0);
    }
}

bool gfx_pop_mtx_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpPopMatrix((uint32_t)(cmd->words.w1 / 64));

    return false;
}

bool gfx_pop_mtx_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpPopMatrix(1);

    return false;
}

bool gfx_movemem_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpMovememF3dex2(C0(0, 8), C0(8, 8) * 8, gfx->SegAddr(cmd->words.w1));

    return false;
}

bool gfx_movemem_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpMovememF3d(C0(16, 8), 0, gfx->SegAddr(cmd->words.w1));

    return false;
}

bool gfx_movemem_handler_otr(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    const uint8_t index = C1(24, 8);
    const uint8_t offset = C1(16, 8);
    const uint8_t hasOffset = C1(8, 8);

    (*cmd0)++;

    const uint64_t hash = ((uint64_t)(*cmd0)->words.w0 << 32) + (*cmd0)->words.w1;

    if (ucode_handler_index == ucode_f3dex2) {
        gfx->GfxSpMovememF3dex2(index, offset,
                                ActiveResMgr()->GetResourceRawPointer(hash));
    } else {
        auto light = (Fast::LightEntry*)ActiveResMgr()->GetResourceRawPointer(hash);
        uintptr_t data = (uintptr_t)&light->Ambient;
        gfx->GfxSpMovememF3d(index, offset, (void*)(data + (hasOffset == 1 ? 0x8 : 0)));
    }
    return false;
}

bool gfx_push_shader(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    const char* path = (const char*)gfx->SegAddr(cmd->words.w1);

    if (path == nullptr || !gfx_check_image_signature(path) || path[7] == '\0') {
        SPDLOG_ERROR("G_PUSH_SHADER: Shader is not a valid OTR resource name, unable to register push shader");
        return false;
    }

    path = &path[7];

    size_t shaderId = static_cast<size_t>(-1);
    for (const auto& shader : gfx->mShaders) {
        if (shader.second == path) {
            shaderId = shader.first;
            break;
        }
    }

    if (shaderId == static_cast<size_t>(-1)) {
        shaderId = gfx->mShadersIndex;
        // This registry survives display-list/resource teardown. Keep its own
        // path rather than retaining the command's display-list-owned string.
        gfx->mShaders.emplace(shaderId, path);
        ++gfx->mShadersIndex;
    }

    gfx->mShaderStack.push(shaderId);

    return false;
}

bool gfx_pop_shader(Interpreter* gfx, F3DGfx** cmd0) {
    if (!gfx->mShaderStack.empty()) {
        gfx->mShaderStack.pop();
    }

    return false;
}

const char* gfx_get_shader(int16_t id) {
    auto gfx = mInstance.lock();
    if (gfx == nullptr || id < 0) {
        return nullptr;
    }

    const auto shader = gfx->mShaders.find(static_cast<size_t>(id));
    return shader != gfx->mShaders.end() ? shader->second.c_str() : nullptr;
}

bool gfx_moveword_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpMovewordF3dex2(C0(16, 8), C0(0, 16), cmd->words.w1);

    return false;
}

bool gfx_moveword_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpMovewordF3d(C0(0, 8), C0(8, 16), cmd->words.w1);

    return false;
}

bool gfx_texture_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpTexture(C1(16, 16), C1(0, 16), C0(11, 3), C0(8, 3), C0(1, 7));

    return false;
}

// Seems to be the same for all other non F3DEX2 microcodes...
bool gfx_texture_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpTexture(C1(16, 16), C1(0, 16), C0(11, 3), C0(8, 3), C0(0, 8));

    return false;
}

// Almost all versions of the microcode have their own version of this opcode
bool gfx_vtx_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpVertex(C0(12, 8), C0(1, 7) - C0(12, 8), gfx->SegAddrVtx(cmd->words.w1));

    return false;
}

bool gfx_vtx_handler_f3dex(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    gfx->GfxSpVertex(C0(10, 6), C0(17, 7), gfx->SegAddrVtx(cmd->words.w1));

    return false;
}

bool gfx_vtx_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    // The packed length is a byte count over the archive's vertex size, not the runtime struct's.
    gfx->GfxSpVertex((C0(0, 16)) / OTR_EXPORTED_VTX_SIZE, C0(16, 4), gfx->SegAddrVtx(cmd->words.w1));

    return false;
}

bool gfx_vtx_hash_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    const uintptr_t offset = cmd->words.w1;
    const uint32_t count = C0(12, 8);
    const uint32_t end = C0(1, 7);
    // Archive packets store w1 as u32. Consume their hash word on every path.
    (*cmd0)++;
    const uint64_t hash = (static_cast<uint64_t>((*cmd0)->words.w0) << 32) |
                          static_cast<uint32_t>((*cmd0)->words.w1);
    if (count == 0 || end < count || end > MAX_VERTICES) {
        return false;
    }

    // This is always a serialized byte offset. Resolve through the current
    // owner's normal resource cache each execution, including after Alt changes.
    if (offset > UINT32_MAX) {
        return false;
    }
    auto resourceMgr = ActiveResMgr();
    if (resourceMgr == nullptr) {
        return false;
    }
    auto resource = resourceMgr->LoadResource(hash);
    auto* vertexSource = dynamic_cast<Fast::IVertexSource*>(resource.get());
    if (vertexSource == nullptr) {
        return false;
    }
    const uint32_t recordSize = vertexSource->GetVertexRecordSize();
    if ((recordSize != 16 && recordSize != 22) || offset % recordSize != 0) {
        return false;
    }
    const size_t bytes = resource->GetPointerSize();
    const size_t vertexCount = bytes / sizeof(F3DVtx);
    const size_t index = offset / recordSize;
    if (bytes % sizeof(F3DVtx) != 0 || index > vertexCount || count > vertexCount - index) {
        return false;
    }
    auto* vertices = reinterpret_cast<F3DVtx*>(resourceMgr->GetResourceRawPointer(resource));
    if (vertices == nullptr) {
        return false;
    }
    gfx->GfxSpVertex(count, end - count, vertices + index);
    if (hash == FieldWater::SurfaceHash) gfx->mFieldWater.Mark(end - count, count, true);
    return false;
}

bool gfx_vtx_otr_filepath_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    char* fileName = (char*)cmd->words.w1;
    (*cmd0)++;
    cmd = *cmd0;
    size_t vtxCnt = cmd->words.w0;
    size_t vtxIdxOff = cmd->words.w1 >> 16;
    size_t vtxDataOff = cmd->words.w1 & 0xFFFF;
    auto resource = LoadRenderResource(*ActiveResMgr(), fileName, gfx->mAltRenderLookup,
                                      gfx->mRenderCost.Active() ? &gfx->mRenderCost.MutableReport().vertexLookups : nullptr);
    F3DVtx* vtx = resource != nullptr ? (F3DVtx*)resource->GetRawPointer() : nullptr;
    vtx += vtxDataOff;

    gfx->GfxSpVertex(vtxCnt, vtxIdxOff, vtx);
    return false;
}

bool gfx_dl_otr_filepath_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    char* fileName = (char*)cmd->words.w1;

    // ComboShip: "__OTR__@<game>:<path>" routes this DL — and everything it references — to the
    // named game's ResourceManager (see g_crossRMStack at the top of this file).
    std::shared_ptr<Ship::ResourceManager> routedRM = nullptr;
    bool hasRouteMarker = false;
    static constexpr char kOtrPrefix[] = "__OTR__";
    if (strncmp(fileName, kOtrPrefix, sizeof(kOtrPrefix) - 1) == 0 && fileName[sizeof(kOtrPrefix) - 1] == '@') {
        const char* gameStart = fileName + sizeof(kOtrPrefix); // past '@'
        const char* colon = strchr(gameStart, ':');
        if (colon != nullptr) {
            hasRouteMarker = true;
            std::string gameName(gameStart, colon - gameStart);
            routedRM = Ship::CrossRMRegistry::Get(gameName);
            if (routedRM != nullptr) {
                // Rebuild the real path: "__OTR__" + path-after-colon. Heap-intern it: the
                // interpreter may stash/re-walk command words across frames, so the stripped
                // string must outlive this call.
                // Bounded: one entry per unique routed DL path ever submitted — O(foreign item
                // types across both games), a few hundred max; never grows per-frame.
                static std::unordered_set<std::string> sInternedStrippedPaths;
                const std::string& stripped =
                    *sInternedStrippedPaths.insert(std::string(kOtrPrefix) + (colon + 1)).first;
                fileName = const_cast<char*>(stripped.c_str());
            }
        }
    }

    auto resource = LoadRenderResource(*(routedRM != nullptr ? routedRM : ActiveResMgr()), fileName,
                                      gfx->mAltRenderLookup,
                                      gfx->mRenderCost.Active() ? &gfx->mRenderCost.MutableReport().displayListLookups : nullptr);
    F3DGfx* nDL = resource != nullptr ? (F3DGfx*)resource->GetRawPointer() : nullptr;
    if (gfx->mRenderCost.Active()) gfx->mRenderCost.PrepareResource(nDL, fileName);

    if (hasRouteMarker && nDL == nullptr) {
        // ComboShip: a bad route (unknown game or missing resource) must not crash the game —
        // log once per path and skip this command. Without this, the null-DL path below asserts.
        // Bounded: one entry per unique bad route; stays empty in a working build.
        static std::unordered_set<std::string> sReportedBadRoutes;
        if (sReportedBadRoutes.insert((const char*)cmd->words.w1).second) {
            SPDLOG_ERROR("G_DL_OTR_FILEPATH: routed DL '{}' failed to resolve ({}); skipping",
                         (const char*)cmd->words.w1,
                         routedRM == nullptr ? "no ResourceManager registered for that game" : "resource not found");
        }
        return false;
    }

    if (C0(16, 1) == 0 && nDL != nullptr) {
        if (routedRM != nullptr) {
            // Depth BEFORE the call: while the routed DL runs, depth > this; once the exec stack
            // unwinds back to/below it, the routed DL (and any DL it branched to) is done.
            g_crossRMStack.push_back({ routedRM, g_exec_stack.cmd_stack.size() });
        }
        g_exec_stack.call(*cmd0, nDL);
    } else {
        if (nDL != nullptr) {
            if (routedRM != nullptr) {
                g_crossRMStack.push_back({ routedRM, g_exec_stack.cmd_stack.size() });
            }
            (*cmd0) = nDL;
            g_exec_stack.branch(cmd);
            return true; // shortcut cmd increment
        } else {
            assert(0 && "???");
            // gfx_path.pop_back();
            // cmd = cmd_stack.top();
            // cmd_stack.pop();
        }
    }
    return false;
}

// The original F3D microcode doesn't seem to have this opcode. Glide handles it as part of moveword
bool gfx_modify_vtx_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    gfx->GfxSpModifyVertex(C0(1, 15), C0(16, 8), (uint32_t)cmd->words.w1);
    return false;
}

#ifdef COMBO_BUILD
// ComboShip: a resolved raw-DL target still in the N64 segmented range means SegAddr couldn't
// resolve it (the segment isn't bound) — branching/calling there executes garbage as GBI. Cross-game
// foreign draws can submit a DL that references a segment the host game never set up (e.g. an MM
// item's animated-material segment). Mirrors gfx_set_timg_handler_rdp's timg validation.
static bool ComboIsUnresolvedSegmentTarget(const void* p) {
    uintptr_t i = (uintptr_t)p;
    if (i == 0 || i > 0x0FFFFFFF) {
        return i == 0; // null: reject; high address: a real pointer, accept
    }
#ifdef _WIN32
    // Low addresses can be legitimate DLL-mapped memory on Windows; only reject if not a module addr.
    HMODULE module = nullptr;
    return !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCSTR>(i), &module);
#else
    return true;
#endif
}

static F3DGfx* ComboResolveDisplayListTarget(uintptr_t address, F3DGfx* target) {
    const uintptr_t offset = (address & 1) ? (address & 0x00FFFFFE) : 0;
    const char* path = reinterpret_cast<const char*>(reinterpret_cast<uintptr_t>(target) - offset);
    if (!gfx_check_image_signature(path)) {
        return target;
    }

    // Player eye/mouth segments may carry OTR names. An Alt model can call
    // these as display lists even when the host's cached lookup saw the vanilla
    // texture. Resolve the current asset before dispatch, never execute its name
    // (or a texture's pixels) as GBI. LoadResourceProcess checks Alt before cache.
    auto resource = std::dynamic_pointer_cast<Fast::DisplayList>(ActiveResMgr()->LoadResourceProcess(path));
    // Resolve the segment base first: applying an index to the OTR name would
    // hide its signature and execute a suffix of the string as commands.
    if (resource == nullptr || offset % sizeof(F3DGfx) != 0 ||
        offset / sizeof(F3DGfx) >= resource->Instructions.size()) {
        return nullptr;
    }
    return reinterpret_cast<F3DGfx*>(resource->Instructions.data()) + offset / sizeof(F3DGfx);
}
#endif

// F3D, F3DEX, and F3DEX2 do the same thing but F3DEX2 has its own opcode number
bool gfx_dl_handler_common(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    F3DGfx* subGFX = (F3DGfx*)gfx->SegAddr(cmd->words.w1);
#ifdef COMBO_BUILD
    if (ComboIsUnresolvedSegmentTarget(subGFX)) {
        static std::unordered_set<uintptr_t> sReported; // bounded: one entry per unique bad target
        if (sReported.insert((uintptr_t)subGFX).second) {
            SPDLOG_ERROR("gfx_dl_handler_common: unresolved segment DL target {}; skipping", (void*)subGFX);
        }
        return false; // skip this DL; the main loop advances to the next command (see OTR-filepath skip)
    }
    subGFX = ComboResolveDisplayListTarget(cmd->words.w1, subGFX);
    if (subGFX == nullptr) {
        return false;
    }
#endif
    if (C0(16, 1) == 0) {
        // Push return address
        if (subGFX != nullptr) {
            g_exec_stack.call(*cmd0, subGFX);
        }
    } else {
        (*cmd0) = subGFX;
        g_exec_stack.branch(cmd);
        return true; // shortcut cmd increment
    }
    return false;
}

bool gfx_dl_otr_hash_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    if (C0(16, 1) == 0) {
        // Push return address
        (*cmd0)++;

        uint64_t hash = ((uint64_t)(*cmd0)->words.w0 << 32) + (*cmd0)->words.w1;

        F3DGfx* gfx = (F3DGfx*)ActiveResMgr()->GetResourceRawPointer(hash);

        if (gfx != 0) {
            g_exec_stack.call(cmd, gfx);
        }
    } else {

        assert(0 && "????");
        (*cmd0) = (F3DGfx*)gfx->SegAddr((*cmd0)->words.w1);
        return true;
    }
    return false;
}
bool gfx_dl_index_handler(Interpreter* gfx, F3DGfx** cmd0) {
    // Compute seg addr by converting an index value to a offset value
    // handling 32 vs 64 bit size differences for Gfx
    // adding 1 to trigger the segaddr flow

    F3DGfx* cmd = (*cmd0);
    uint8_t segNum = (uint8_t)(cmd->words.w1 >> 24);
    uint32_t index = (uint32_t)(cmd->words.w1 & 0x00FFFFFF);
    uintptr_t segAddr = (segNum << 24) | (index * sizeof(F3DGfx)) + 1;

    F3DGfx* subGFX = (F3DGfx*)gfx->SegAddr(segAddr);
#ifdef COMBO_BUILD
    if (ComboIsUnresolvedSegmentTarget(subGFX)) { // same unbound-segment guard as gfx_dl_handler_common
        static std::unordered_set<uintptr_t> sReported;
        if (sReported.insert((uintptr_t)subGFX).second) {
            SPDLOG_ERROR("gfx_dl_index_handler: unresolved segment DL target {}; skipping", (void*)subGFX);
        }
        return false;
    }
    subGFX = ComboResolveDisplayListTarget(segAddr, subGFX);
    if (subGFX == nullptr) {
        return false;
    }
#endif
    if (C0(16, 1) == 0) {
        // Push return address
        if (subGFX != nullptr) {
            g_exec_stack.call((*cmd0), subGFX);
        }
    } else {
        (*cmd0) = subGFX;
        g_exec_stack.branch(cmd);
        return true; // shortcut cmd increment
    }
    return false;
}

static void RestoreShadowTextures(RDP& rdp);

// Paired native OPA/XLU material scopes. Opaque eye triangles can be
// collected without blend or draw-order changes; draw once after the
// corresponding translucent model scope, when hair/scene depth is ready.
void Interpreter::MedallionEyeScope(uint32_t encodedMode) {
    const uint32_t tag=encodedMode&0x300u;
    const uint8_t next=encodedMode&0xffu;
    if ((encodedMode&~0x3ffu) || (tag!=0x100u && tag!=0x200u) || next>10) {
        mMedallionEyeStream=0; mMedallionEyeCapture={}; return;
    }
    if (next) {
        mMedallionEyeStream=static_cast<uint16_t>(tag);
        mMedallionEyeCapture={};
        mMedallionEyeCapture.mode=next;
        if (tag==0x200u && mMedallionEyeRead<mMedallionEyeWrite) {
            const auto& pending=mMedallionEyePending[mMedallionEyeRead++];
            if (pending.mode==next) mMedallionEyeCapture=pending;
        }
    } else {
        if (mMedallionEyeStream==tag && mMedallionEyeCapture.mode) {
            if (tag==0x100u && mMedallionEyeWrite<mMedallionEyePending.size()) {
                mMedallionEyePending[mMedallionEyeWrite++]=mMedallionEyeCapture;
            } else if (tag==0x200u) DrawMedallionEyeFlames();
        }
        mMedallionEyeStream=0;
        mMedallionEyeCapture={};
    }
}

void Interpreter::DrawFieldGrass() {
    using FieldGrass::V;
    const auto& p=mRsp->P_matrix;
    auto axis=[&](int i) { return V{p[0][i],p[1][i],p[2][i]}; };
    const float aspect=AdjXForAspectRatio(1.f);
    const float sx=std::sqrt(FieldGrass::Sq(axis(0)))*aspect;
    const float sy=std::sqrt(FieldGrass::Sq(axis(1)));
    const float sw=std::sqrt(FieldGrass::Sq(axis(3)));
    if (!(sx>0 && sy>0 && sw>0 && std::isfinite(sx+sy+sw))) return;
    const FieldGrass::Camera camera{Unit(axis(0)),Unit(axis(1)),Unit(axis(3)),sw/sx,sw/sy};
    const auto clip=mRapi->GetClipParameters();
    // One RGB input, no textures. Reuse the existing float allocation after
    // flushing, including on D3D11 where the dynamic VB has a fixed byte limit.
    constexpr size_t stride=7;
    constexpr size_t capacity=MAX_TRI_BUFFER*3*VBO_MAX_FLOATS_PER_VERTEX;
    size_t len=0;
    bool started=false;
    auto submit=[&]() {
        if (!len) return;
        if (!started) {
            auto* program=LookupOrCreateShaderProgram(uint64_t(SHADER_INPUT_1)<<12,0);
            if (program!=mRenderingState.mShaderProgram) {
                mRapi->UnloadShader(mRenderingState.mShaderProgram);
                mRapi->LoadShader(program);
                mRenderingState.mShaderProgram=program;
            }
            mRapi->SetDepthTestAndMask(true,true);
            mRenderingState.depth_test_and_mask=3;
            mRapi->SetZmodeDecal(false);
            mRenderingState.decal_mode=false;
            mRapi->SetUseAlpha(false);
            mRenderingState.alpha_blend=false;
            if (mRdp->viewport_or_scissor_changed) {
                const auto& v=mRdp->viewport;
                const auto& r=mRdp->scissor;
                mRapi->SetViewport(v.x,v.y,v.width,v.height);
                mRapi->SetScissor(r.x,r.y,r.width,r.height);
                mRenderingState.viewport=v;
                mRenderingState.scissor=r;
                mRdp->viewport_or_scissor_changed=false;
            }
            started=true;
        }
        size_t count=len/(3*stride);
        if (mRenderCost.Active()) mRenderCost.MutableReport().submittedTriangles+=count;
        mRapi->DrawTriangles(mBufVbo,len,count);
        len=0;
    };
    const bool fogLighting=mFieldFog.HasLights();
    auto pack=[&](const FieldGrass::Vertex& v) {
        V pos=v.p*60.f;
        auto transform=[&](int i) { return Dot(pos,axis(i))+p[3][i]; };
        float x=transform(0), y=transform(1), z=transform(2), w=transform(3);
        float fog=w>0 ? FieldGrass::Sat((z/w*mRsp->fog_mul+mRsp->fog_offset)/255.f) : 0.f;
        const auto& fc=mRdp->fog_color;
        V lit=v.color;
        if (fogLighting) {
            const auto c=mFieldFog.VertexLight({v.p.x,-v.p.z,v.p.y});
            lit.x=FieldGrass::Sat(lit.x*(1.f+c.r)+c.r*.09f);
            lit.y=FieldGrass::Sat(lit.y*(1.f+c.g)+c.g*.09f);
            lit.z=FieldGrass::Sat(lit.z*(1.f+c.b)+c.b*.09f);
        }
        V color=Mix(lit,V{float(fc.r),float(fc.g),float(fc.b)}*(1.f/255),fog);
        mBufVbo[len++]=x*aspect;
        mBufVbo[len++]=clip.invertY ? -y : y;
        mBufVbo[len++]=clip.z_is_from_0_to_1 ? (z+w)*.5f : z;
        mBufVbo[len++]=w;
        mBufVbo[len++]=color.x;
        mBufVbo[len++]=color.y;
        mBufVbo[len++]=color.z;
    };
    Flush();
    mTriangleState.valid=false;
    const bool measuring=mFieldProbe.Measuring();
    const uint64_t grassStart=measuring ? RenderCostNow() : 0;
    const int generated=mFieldGrass.Draw(camera,mInterpolationT,[&](const auto& a,const auto& b,const auto& c) {
        if (len+3*stride>capacity) submit();
        pack(a);
        pack(b);
        pack(c);
    });
    submit();
    if (measuring) mFieldProbe.Note(0,RenderCostNow()-grassStart,generated);
    if (started)
        mFieldProbe.grass = true;
}

// Preserve the recording backend's injection point without depending on
// whichever game currently owns the resource manager.
static std::shared_ptr<const FieldWater::IceLayers> CavernIceLayers() {
    return FieldWater::PreviewStrata();
}

bool gfx_field_grass_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    const auto& w = (*cmd0)->words;
    const unsigned field = (w.w0 >> 16) & 255;
    if (field == FIELD_SKY_NATIVE_MOON || field == FIELD_SKY_NATIVE_FILTER || field == FIELD_SKY_NATIVE_STARS) {
        const bool skip = field == FIELD_SKY_NATIVE_MOON     ? gfx->mFieldSkyMoon.Consume()
                          : field == FIELD_SKY_NATIVE_FILTER ? gfx->mFieldSkyMoon.ConsumeFilter()
                                                             : gfx->mFieldSkyMoon.ConsumeStars();
        if (skip) {
            const auto next = (*(cmd0) + 1)->words.w0;
            const auto op = uint8_t(next >> 24);
            // One immediate pushed native display list or OoT's fog fill rectangle.
            // Never consume a branch, story filter, or any other rendering command.
            const bool pushed =
                (op == uint8_t(F3DEX2_G_DL) || op == uint8_t(F3DEX_G_DL)) && ((next >> 16) & 255u) == 0u;
            if (pushed || (field == FIELD_SKY_NATIVE_FILTER && op == uint8_t(RDP_G_FILLRECT)))
                ++(*cmd0);
        }
        return false;
    }
    if (field == FIELD_SKY_DRAW) {
        gfx->mFieldSkyMoon.Record(false, false);
        gfx->mWaterSky = {};
        const auto flags = uint16_t(w.w0);
        const auto frame = uint32_t(w.w1);
        // Second inline packet is part of the same display-list command.
        const auto& color = (*(cmd0) + 1)->words;
        if (((color.w0 >> 24) & 255u) != ((w.w0 >> 24) & 255u) || ((color.w0 >> 16) & 255u) != FIELD_SKY_COLOR) {
            return false;
        }
        ++(*cmd0);
        if (gfx->mFbActive) {
            return false;
        }
        FieldWater::Batch batch;
        if (batch.Camera(gfx->mRsp->P_matrix, gfx->AdjXForAspectRatio(1.f), gfx->mRdp->viewport,
                         gfx->mRdp->fog_color)) {
            const auto clip = gfx->mRapi->GetClipParameters();
            const int clouds = CVarGetInteger(FIELD_SKY_CLOUD_STRENGTH, 100);
            const int stars = CVarGetInteger(FIELD_SKY_STAR_STRENGTH, 100);
            FieldSky::Build(batch, flags, frame, uint16_t(color.w0), uint32_t(color.w1), clip.invertY,
                            clip.z_is_from_0_to_1, clouds, stars);
            if (!batch.vertices.empty()) {
                // The sky covers the native camera viewport, not the last
                // skybox tile's scissor left by a replacement display list.
                batch.RecordReceiverScissor(0, gfx->mRdp->viewport);
                gfx->Flush();
                if (gfx->mRdp->viewport_or_scissor_changed) {
                    const auto& v = gfx->mRdp->viewport;
                    const auto& r = gfx->mRdp->scissor;
                    gfx->mRapi->SetViewport(v.x, v.y, v.width, v.height);
                    gfx->mRapi->SetScissor(r.x, r.y, r.width, r.height);
                    gfx->mRenderingState.viewport = v;
                    gfx->mRenderingState.scissor = r;
                    gfx->mRdp->viewport_or_scissor_changed = false;
                }
                const bool drawn = gfx->mRapi->DrawFieldWater(batch);
                gfx->mFieldSkyMoon.Record((flags & (1u << 10)) != 0, drawn, clouds > 0, stars > 0);
                if (drawn && CVarGetInteger("gEnhancements.Graphics.CelestialWaters", 1))
                    gfx->mWaterSky.Capture(batch.params, uint32_t(color.w1));
            }
        }
        return false;
    }
    if (field >= FIELD_DYNAMIC_RAIN_BEGIN && field <= FIELD_DYNAMIC_RAIN_DRAW) {
        auto& rain = gfx->mDynamicRain;
        if (field == FIELD_DYNAMIC_RAIN_BEGIN)
            rain.Begin(uint16_t(w.w0), uint32_t(w.w1));
        else if (field == FIELD_DYNAMIC_RAIN_COLUMN)
            rain.Add(uint16_t(w.w0), uint32_t(w.w1));
        else if (!gfx->mFbActive && rain.active) {
            auto& b = rain.batch;
            b.lightMode = true;
            b.rainOverlay = true;
            gfx->mFieldFog.IlluminateRain(rain);
            gfx->mFieldFog.WeatherWind(int16_t(w.w1 >> 16), int16_t(w.w1));
            b.seconds = (float(rain.tick % 240000u) + std::clamp(gfx->mInterpolationT, 0.f, 1.f)) * .05f;
            if (gfx->mFieldWetness.frameRain > 0.f) {
                b.seconds = gfx->mFieldWetness.frameRainSeconds;
                rain.rain = gfx->mFieldWetness.frameRain;
            }
            const auto& v = gfx->mRdp->viewport;
            const auto& r = gfx->mRdp->scissor;
            if (b.Camera(gfx->mRsp->P_matrix, gfx->AdjXForAspectRatio(1.f), v, gfx->mRdp->fog_color)) {
                const auto clip = gfx->mRapi->GetClipParameters();
                const bool measuring = gfx->mFieldProbe.Measuring();
                const uint64_t start = measuring ? RenderCostNow() : 0;
                rain.Build(float(int16_t(w.w1 >> 16)), float(int16_t(w.w1)), clip.invertY, clip.z_is_from_0_to_1,
                           { int(r.x), int(r.y), int(r.width), int(r.height) });
                if (!b.vertices.empty()) {
                    gfx->Flush();
                    gfx->mRapi->DrawFieldWater(b);
                }
                if (measuring) gfx->mFieldProbe.Note(4,RenderCostNow()-start,b.vertices.size()/3);
            }
        }
        return false;
    }
    if (field >= FIELD_EMITTER_FROM && field <= FIELD_EMITTER_COLOR) {
        if (!gfx->mFbActive)
            gfx->mFieldFog.Emitter(field, uint16_t(w.w0), uint32_t(w.w1), gfx->mInterpolationT);
        return false;
    }
    if (field == FIELD_ENVIRONMENT) {
        gfx->mFieldFog.Environment(uint16_t(w.w0), uint32_t(w.w1));
        std::array<float, 16> gains{};
        for (unsigned i = 0; i < FieldEnvironment::StrengthKeys.size(); ++i)
            gains[i] = FieldEnvironment::Gain(CVarGetInteger(FieldEnvironment::StrengthKeys[i], 100));
        // The last vector component is reserved for AO quality, not a strength slider.
        static_assert(FieldEnvironment::StrengthKeys.size() == 15);
        gains[15] = CVarGetInteger(FIELD_ENV_CVAR("Occlusion.Light"), 0) ? 0.f : 1.f;
        gfx->mFieldFog.SetEffectStrength(gains);
        return false;
    }
    if (field == FIELD_ROOM_HAZE) {
        gfx->mRoomHaze = (w.w0 & 1u) != 0;
        return false;
    }
    if (field == FIELD_COVER_GRID || field == FIELD_COVER_HEIGHT) {
        auto& wet = gfx->mFieldWetness;
        if (wet.closed && wet.materialMode != 4) {
            if (field == FIELD_COVER_GRID)
                wet.batch.shelter.Begin(int16_t(w.w1 >> 16), int16_t(w.w1));
            else
                wet.batch.shelter.Column(uint16_t(w.w0), int16_t(w.w1));
        }
        return false;
    }
    if (field == FIELD_RAIN_LENS) {
        if (!gfx->mFbActive && (w.w0 & 255u)) {
            const auto& r = gfx->mRenderingState.viewport;
            const auto clip = gfx->mRapi->GetClipParameters();
            const bool measuring = gfx->mFieldProbe.Measuring();
            const uint64_t start = measuring ? RenderCostNow() : 0;
            auto batch = FieldRain::Lens({ int(r.x), int(r.y), int(r.width), int(r.height) },
                                         gfx->mDynamicRain.LensRain(uint32_t(w.w1), float(w.w0 & 255u) / 255.f),
                                         float(uint32_t(w.w1) % 240000u) * .05f, clip.invertY, clip.z_is_from_0_to_1,
                                         gfx->mDynamicRain.LensCutoff(uint32_t(w.w1)));
            if (!batch.vertices.empty()) {
                gfx->Flush();
                gfx->mRapi->DrawFieldWater(batch);
            }
            if (measuring) gfx->mFieldProbe.Note(5,RenderCostNow()-start,batch.vertices.size()/3);
        }
        return false;
    }
    if (field == 39) {
        gfx->mFieldWetness.Contact(uint16_t(w.w0),uint32_t(w.w1));
        return false;
    }
    if (field == 42) {
        gfx->mFieldWetness.ContactHeight(uint16_t(w.w0),int32_t(w.w1));
        return false;
    }
    if (field == FIELD_WATER_ACTOR_STYLE) {
        gfx->Flush();
        gfx->mFieldWater.ActorStyle(uint16_t(w.w0));
        return false;
    }
    if (field == 40) {
        gfx->mFieldWater.Cove();
        return false;
    }
    if (field == FIELD_SURFACE_POLICY) {
        gfx->Flush();
        gfx->mFieldWater.Policy(uint16_t(w.w0));
        return false;
    }
    if (field >= 26 && field <= 37) {
        auto& fog = gfx->mFieldFog;
        const auto flags=uint16_t(w.w0);
        const auto value=uint32_t(w.w1);
        if (field==26) fog.Begin(flags,value);
        else if (field==27) fog.Player(flags,value);
        else if (field==28) fog.Context(flags,value);
        else if (field==29) {
            const bool measuring = gfx->mFieldProbe.Measuring();
            const uint64_t start = measuring ? RenderCostNow() : 0;
            fog.Close();
            if (measuring) gfx->mFieldProbe.Note(3,RenderCostNow()-start,0);
        }
        else if (field==30) {
            if (fog.Ready() && !gfx->mFbActive && fog.Viewport(gfx->mRdp->viewport) &&
                fog.Viewport(gfx->mRenderingState.viewport)) {
                gfx->Flush();
                const bool measuring = gfx->mFieldProbe.Measuring();
                const uint64_t start = measuring ? RenderCostNow() : 0;
                gfx->mRapi->DrawFieldWater(fog.batch);
                if (measuring) gfx->mFieldProbe.Note(3,RenderCostNow()-start,fog.batch.vertices.size()/3);
            }
            fog.closed=false;
            fog.batch.fogGrid.clear();
            fog.batch.vertices.clear();
            // Keep the scoped point lights for actor water lists later in XLU.
            // ResetScope clears them on the next capture or frame reset.
        } else if (field>=31 && field<=33) fog.Light(field,flags,value);
        else if (field>=34 && field<=36) fog.WaterBounds(field,flags,int32_t(value));
        else if (field==37) fog.MagicPulse(flags,value);
        return false;
    }
    if (field >= 13 && field <= 19) {
        auto& wet = gfx->mFieldWetness;
        if (field == 13) {
            wet.Begin(uint16_t(w.w0), uint32_t(w.w1));
            // Integrate once for both the opaque rings and subsequent rain.
            if (wet.frameRain > 0.f) {
                wet.batch.seconds += std::clamp(gfx->mInterpolationT, 0.f, 1.f) * .05f;
                wet.frameRainSeconds = wet.batch.seconds;
            }
        } else if (field >= 14 && field <= 16)
            wet.Light(field, uint16_t(w.w0), uint32_t(w.w1));
        else if (field == 17)
            wet.End();
        else if (field == 19)
            wet.Floor(uint16_t(w.w0), int32_t(w.w1));
        else if (field == 18) {
            // Flush pending opaque actor triangles before taking the one snapshot.
            if (wet.Ready() && !gfx->mFbActive && wet.Viewport(gfx->mRdp->viewport) &&
                wet.Viewport(gfx->mRenderingState.viewport)) {
                gfx->Flush();
                const bool measuring = gfx->mFieldProbe.Measuring();
                const uint64_t start = measuring ? RenderCostNow() : 0;
                if (wet.materialMode == 4) {
                    wet.batch.iceLayers = CavernIceLayers();
                    wet.batch.params.wetness[2] = 3.f;
                }
                gfx->mRapi->DrawFieldWater(wet.batch);
                if (measuring)
                    gfx->mFieldProbe.Note(2, RenderCostNow() - start, wet.batch.vertices.size() / 3);
            }
            if (!gfx->mFbActive && wet.Viewport(gfx->mRdp->viewport) && wet.Viewport(gfx->mRenderingState.viewport) &&
                wet.RunoffReady()) {
                gfx->Flush();
                const bool measuring = gfx->mFieldProbe.Measuring();
                const uint64_t start = measuring ? RenderCostNow() : 0;
                gfx->mRapi->DrawFieldWater(wet.runoff);
                if (measuring) gfx->mFieldProbe.Note(5,RenderCostNow()-start,wet.runoff.vertices.size()/3);
            }
            gfx->mDynamicRain.Lamps(wet.batch.params, wet.lightFields, wet.batch.light);
            wet.ResetScope(); // Keep frame rain for subsequent translucent water.
        }
        return false;
    }
    if (field == 9) {
        gfx->mFieldProbe.mode = (w.w0 & 65535) | (uint32_t(w.w1) << 16);
        return false;
    }
    if (field >= 10 && field <= 12) {
        gfx->mFieldWater.Bounds(field, uint16_t(w.w0), int32_t(w.w1));
        return false;
    }
    if (field == 7 || field == 8) {
        gfx->Flush();
        gfx->mTriangleState.valid = false;
        if (field == 7) {
            gfx->mFieldWater.Begin(w.w0 & 65535, uint32_t(w.w1), gfx->mInterpolationT);
            gfx->mFieldFog.CopyLights(gfx->mFieldWater.params);
            gfx->mFieldWetness.CopyRain(gfx->mFieldWater);
            if (!gfx->mFbActive)
                gfx->mWaterSky.Apply(gfx->mFieldWater);
            if (gfx->mFieldWater.ice) {
                gfx->mFieldWater.iceLayers = CavernIceLayers();
                gfx->mFieldWater.params.wetness[2] = 3.f;
            }
        } else
            gfx->mFieldWater.Reset();
        return false;
    }
    if (gfx->mFieldGrass.Command(uint32_t(w.w0),uint32_t(w.w1))) gfx->DrawFieldGrass();
    return false;
}

void Interpreter::DrawMedallionEyeFlames() {
    using namespace MedallionEyes;
    std::array<float,MaxTriangles*3*8> buffer{};
    size_t len=0;
    const auto clip=mRapi->GetClipParameters();
    auto project=[&](const MedallionEyes::Vertex& v, float* dst) {
        const auto& p=mRsp->P_matrix;
        const auto [x,y,z]=v.pos;
        const float w=x*p[0][3]+y*p[1][3]+z*p[2][3]+p[3][3];
        if (!std::isfinite(w) || w<=0.0001f) return false;
        dst[0]=AdjXForAspectRatio(x*p[0][0]+y*p[1][0]+z*p[2][0]+p[3][0]);
        const float cy=x*p[0][1]+y*p[1][1]+z*p[2][1]+p[3][1];
        const float cz=x*p[0][2]+y*p[1][2]+z*p[2][2]+p[3][2];
        dst[1]=clip.invertY?-cy:cy; dst[2]=clip.z_is_from_0_to_1?(cz+w)*0.5f:cz; dst[3]=w;
        dst[4]=v.color.r; dst[5]=v.color.g; dst[6]=v.color.b; dst[7]=v.color.a;
        return std::isfinite(dst[0]) && std::isfinite(dst[1]) && std::isfinite(dst[2]);
    };
    const float t=(float(mGameTick%1200)+std::clamp(mInterpolationT,0.0f,1.0f))/20.0f;
    BuildFlames(mMedallionEyeCapture,
        {mHydromancerView[0][0],mHydromancerView[0][1],mHydromancerView[0][2]},
        {mHydromancerView[1][0],mHydromancerView[1][1],mHydromancerView[1][2]},
        {-mHydromancerView[2][0],-mHydromancerView[2][1],-mHydromancerView[2][2]},t,
        [&](const MedallionEyes::Vertex& a,const MedallionEyes::Vertex& b,const MedallionEyes::Vertex& c) {
            if (len+24>buffer.size()) return;
            // Keep near-plane triangles conservative. The game never needs a
            // first-person or hidden-form eye overlay behind the camera.
            if (project(a,buffer.data()+len) && project(b,buffer.data()+len+8) &&
                project(c,buffer.data()+len+16)) len+=24;
        });
    if (!len) return;
    Flush();
    // Existing cross-backend untextured shade RGBA program (one input lane),
    // no new native shader options, resources, vertex format or texture binds.
    constexpr uint64_t shader0=(uint64_t(SHADER_INPUT_1)<<12)|(uint64_t(SHADER_INPUT_1)<<28);
    auto* prg=LookupOrCreateShaderProgram(shader0,SHADER_OPT(ALPHA));
    if (prg!=mRenderingState.mShaderProgram) {
        mRapi->UnloadShader(mRenderingState.mShaderProgram);
        mRapi->LoadShader(prg);
        mRenderingState.mShaderProgram=prg;
    }
    if (mRenderingState.depth_test_and_mask!=1) {
        mRapi->SetDepthTestAndMask(true,false);
        mRenderingState.depth_test_and_mask=1;
    }
    if (mRenderingState.decal_mode) {
        mRapi->SetZmodeDecal(false);
        mRenderingState.decal_mode=false;
    }
    if (!mRenderingState.alpha_blend) {
        mRapi->SetUseAlpha(true);
        mRenderingState.alpha_blend=true;
    }
    if (mRdp->viewport_or_scissor_changed) {
        mRapi->SetViewport(mRdp->viewport.x,mRdp->viewport.y,mRdp->viewport.width,mRdp->viewport.height);
        mRapi->SetScissor(mRdp->scissor.x,mRdp->scissor.y,mRdp->scissor.width,mRdp->scissor.height);
        mRenderingState.viewport=mRdp->viewport;
        mRenderingState.scissor=mRdp->scissor;
        mRdp->viewport_or_scissor_changed=false;
    }
    const size_t triangles=len/24;
    if (mRenderCost.Active()) mRenderCost.MutableReport().submittedTriangles+=triangles;
    mRapi->DrawTriangles(buffer.data(),len,triangles);
    // Cache mirrors real device state so the next ordinary triangle restores
    // its own pipeline. No mutation of RDP material/texture or mesh state.
    mTriangleState.valid=false;
}

// Water/light/spirit/wind/shadow/fire form material scope; flush the previous batch before switching.
bool gfx_hydromancer_material_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    gfx->Flush();
    gfx->mTriangleState.valid = false;
    const uint32_t encodedMode = static_cast<uint32_t>((*cmd0)->words.w1);
    if (encodedMode == 0x400u || encodedMode == 0x401u) {
        gfx->mSpiritualStoneCaustics = (encodedMode & 1u) != 0;
        return false;
    }
    if (encodedMode == 0x800u) {
        gfx->mPendingFormFrame = {};
        const auto depth = gfx->mRsp->modelview_matrix_stack_size;
        if (depth) {
            const auto& frame = gfx->mRsp->modelview_matrix_stack[depth - 1];
            const float height = frame[1][1];
            const float x = frame[0][0], z = frame[0][2];
            const float width = std::sqrt(x * x + z * z);
            if (height > 1.0f && width > 0.001f) {
                // Normalize yaw again after interpolation to avoid scale pulsing.
                gfx->mPendingFormFrame = { frame[3][0], frame[3][1], frame[3][2], x / width / height,
                                           z / width / height, 1.0f / height };
            }
        }
        return false;
    }
    gfx->MedallionEyeScope(encodedMode);
    const auto tag = encodedMode & 0x300u;
    const auto mode = ((encodedMode & ~0x3ffu) || tag==0x300u) ? 0u : (encodedMode & 0xffu);
    const uint8_t nextMode = mode >= 1 && mode <= 10 ? static_cast<uint8_t>(mode) : 0;
    if (gfx->mHydromancerMode && nextMode != gfx->mHydromancerMode) {
        RestoreShadowTextures(*gfx->mRdp);
    }
    gfx->mFormFrame = gfx->mPendingFormFrame;
    gfx->mPendingFormFrame = {};
    gfx->mHydromancerMode = nextMode;
    if (gfx->mHydromancerMode != 0 && gfx->mHydromancerMode != 9) {
        // The Zelda view is baked into P_matrix, while the modelview matrix is
        // object-to-world. Normalize the clip x/y/w basis; orthographic uses z.
        const auto& p = gfx->mRsp->P_matrix;
        for (int i = 0; i < 3; ++i) {
            int col = i == 2 ? 3 : i;
            float len = std::sqrt(p[0][col]*p[0][col] + p[1][col]*p[1][col] + p[2][col]*p[2][col]);
            if (len < 1e-6f && i == 2) {
                col = 2;
                len = std::sqrt(p[0][col]*p[0][col] + p[1][col]*p[1][col] + p[2][col]*p[2][col]);
            }
            for (int j = 0; j < 3; ++j) {
                gfx->mHydromancerView[i][j] = len > 1e-6f ? p[j][col] / len : (i == j ? 1.0f : 0.0f);
            }
        }
    }
    return false;
}

// TODO handle special OTR opcodes later...
bool gfx_pushcd_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    gfx_push_current_dir((char*)(*cmd0)->words.w1);
    return false;
}

// ComboShip: G_COMBO_RM_PUSH — w1 is an interned game-name string (e.g. "mm"). Pushes a bracket
// override (sentinel depth) so subsequent RAW Gfx* submissions resolve against that game's RM
// until the matching G_COMBO_RM_POP. See kBracketSentinel above for semantics + assumptions.
bool gfx_combo_rm_push_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    const char* gameName = (const char*)(*cmd0)->words.w1;
    std::shared_ptr<Ship::ResourceManager> rm = Ship::CrossRMRegistry::Get(gameName);
    if (rm != nullptr) {
        g_crossRMStack.push_back({ rm, kBracketSentinel });
    } else {
        // Unknown game: log once per name, push nothing, and record the skip so the matching
        // POP stays balanced. Bounded: one entry per unique bad name; empty in a working build.
        static std::unordered_set<std::string> sReportedBadBracketGames;
        if (sReportedBadBracketGames.insert(gameName).second) {
            SPDLOG_ERROR("G_COMBO_RM_PUSH: no ResourceManager registered for game '{}'; ignoring bracket", gameName);
        }
        g_skippedBracketPushes++;
    }
    return false;
}

// ComboShip: G_COMBO_RM_POP — pops the top bracket entry. Tolerates a PUSH that was skipped
// (unknown game) via g_skippedBracketPushes; logs once and ignores a truly unbalanced POP.
bool gfx_combo_rm_pop_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    if (g_skippedBracketPushes > 0) {
        g_skippedBracketPushes--;
        return false;
    }
    if (!g_crossRMStack.empty() && g_crossRMStack.back().execDepthAtPush == kBracketSentinel) {
        g_crossRMStack.pop_back();
        return false;
    }
    static bool sReportedUnbalancedPop = false;
    if (!sReportedUnbalancedPop) {
        sReportedUnbalancedPop = true;
        SPDLOG_ERROR("unbalanced G_COMBO_RM_POP (no bracket entry on the cross-RM stack); ignoring");
    }
    return false;
}

bool gfx_model_opacity_push_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    gfx->Flush();
    gfx->mTriangleState.valid = false;
    const auto packed = (*cmd0)->words.w1;
    const float factor = (packed & 255) / 255.0f;
    RGBA tint = gfx->mModelTint.empty() ? RGBA{} : gfx->mModelTint.back();
    if ((*cmd0)->words.w0 & 1) {
        tint = { static_cast<uint8_t>(packed >> 24), static_cast<uint8_t>(packed >> 16),
                 static_cast<uint8_t>(packed >> 8), 255 };
    }
    gfx->mModelTint.push_back(tint);
    gfx->mModelOpacity.push_back(gfx->CurrentModelOpacity() * factor);
    return false;
}

static void RestoreShadowTextures(RDP& rdp) {
    const auto restore = [](auto& texture) {
        auto& metadata = texture.raw_tex_metadata;
        if (!metadata.shadowOriginal) {
            return false;
        }
        const auto offset = texture.addr - metadata.resource->ImageData;
        texture.addr = metadata.shadowOriginal->ImageData + offset;
        metadata.resource = std::move(metadata.shadowOriginal);
        return true;
    };
    restore(rdp.texture_to_load);
    for (size_t i = 0; i < std::size(rdp.loaded_texture); ++i) {
        if (restore(rdp.loaded_texture[i])) {
            rdp.textures_changed[i] = true;
        }
    }
}

bool gfx_model_opacity_pop_handler_custom(Interpreter* gfx, F3DGfx**) {
    if (!gfx->mModelOpacity.empty()) {
        gfx->Flush();
        gfx->mTriangleState.valid = false;
        gfx->mModelOpacity.pop_back();
        gfx->mModelTint.pop_back();
        if (gfx->mModelTint.empty() || gfx->mModelTint.back().a == 0) {
            RestoreShadowTextures(*gfx->mRdp);
        }
    }
    return false;
}

// TODO handle special OTR opcodes later...
bool gfx_branch_z_otr_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    // Push return address

    F3DGfx* cmd = (*cmd0);

    uint8_t vbidx = (uint8_t)((*cmd0)->words.w0 & 0x00000FFF);
    uint32_t zval = (uint32_t)((*cmd0)->words.w1);

    (*cmd0)++;

    if (gfx->mRsp->loaded_vertices[vbidx].z <= zval ||
        (gfx->mRsp->extra_geometry_mode & G_EX_ALWAYS_EXECUTE_BRANCH) != 0) {
        uint64_t hash = ((uint64_t)(*cmd0)->words.w0 << 32) + (*cmd0)->words.w1;

        F3DGfx* gfx = (F3DGfx*)ActiveResMgr()->GetResourceRawPointer(hash);

        if (gfx != 0) {
            (*cmd0) = gfx;
            g_exec_stack.branch(cmd);
            return true; // shortcut cmd increment
        }
    }
    return false;
}

// F3D, F3DEX, and F3DEX2 do the same thing but F3DEX2 has its own opcode number
bool gfx_end_dl_handler_common(Interpreter* gfx, F3DGfx** cmd0) {
    gfx->mMarkerOn = false;
    g_exec_stack.ret();
    // ComboShip: pop cross-RM overrides whose routed DL just returned. ret() may pop multiple stack
    // slots (branch sentinels), so unwind every override at or above the new depth. Bracket entries
    // (execDepthAtPush == kBracketSentinel == SIZE_MAX) must be excluded — `size() <= SIZE_MAX` is
    // always true, so without the check this loop would eat brackets on the first DL return inside
    // their span. Brackets outlive DL returns and are removed only by G_COMBO_RM_POP (or the
    // frame-start clear). Path-routed entries always sit above any bracket (pushed later, popped
    // earlier), so stopping at a bracket never strands a routed entry.
    while (!g_crossRMStack.empty() && g_crossRMStack.back().execDepthAtPush != kBracketSentinel &&
           g_exec_stack.cmd_stack.size() <= g_crossRMStack.back().execDepthAtPush) {
        g_crossRMStack.pop_back();
    }
    return true;
}

bool gfx_set_prim_depth_handler_rdp(Interpreter* gfx, F3DGfx** cmd) {
    uint32_t w1 = (*cmd)->words.w1;
    gfx->mRdp->prim_depth = (uint16_t)((w1 >> 16) & 0x7FFF); // Mask to 15 bits
    return false;
}

// Only on F3DEX2
bool gfx_geometry_mode_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpGeometryMode(~C0(0, 24), (uint32_t)cmd->words.w1);
    return false;
}

// Only on F3DEX and older
bool gfx_set_geometry_mode_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpGeometryMode(0, (uint32_t)cmd->words.w1);
    return false;
}

// Only on F3DEX and older
bool gfx_clear_geometry_mode_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpGeometryMode((uint32_t)cmd->words.w1, 0);
    return false;
}

bool gfx_tri1_otr_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {

    F3DGfx* cmd = *cmd0;
    uint8_t v00 = (uint8_t)(cmd->words.w0 & 0x0000FFFF);
    uint8_t v01 = (uint8_t)(cmd->words.w1 >> 16);
    uint8_t v02 = (uint8_t)(cmd->words.w1 & 0x0000FFFF);
    gfx->GfxSpTri1(v00, v01, v02, false);

    return false;
}

bool gfx_tri1_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpTri1(C0(16, 8) / 2, C0(8, 8) / 2, C0(0, 8) / 2, false);

    return false;
}

bool gfx_tri1_handler_f3dex(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpTri1(C1(17, 7), C1(9, 7), C1(1, 7), false);

    return false;
}

bool gfx_tri1_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpTri1(C1(16, 8) / 10, C1(8, 8) / 10, C1(0, 8) / 10, false);

    return false;
}

// F3DEX, and F3DEX2 share a tri2 function, however F3DEX has a different quad function.
bool gfx_tri2_handler_f3dex(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpTri1(C0(17, 7), C0(9, 7), C0(1, 7), false);
    gfx->GfxSpTri1(C1(17, 7), C1(9, 7), C1(1, 7), false);
    return false;
}

bool gfx_quad_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpTri1(C0(16, 8) / 2, C0(8, 8) / 2, C0(0, 8) / 2, false);
    gfx->GfxSpTri1(C1(16, 8) / 2, C1(8, 8) / 2, C1(0, 8) / 2, false);
    return false;
}

bool gfx_quad_handler_f3dex(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpTri1(C1(16, 8) / 2, C1(8, 8) / 2, C1(0, 8) / 2, false);
    gfx->GfxSpTri1(C1(16, 8) / 2, C1(0, 8) / 2, C1(24, 8) / 2, false);
    return false;
}

bool gfx_othermode_l_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpSetOtherMode(31 - C0(8, 8) - C0(0, 8), C0(0, 8) + 1, cmd->words.w1);

    return false;
}

bool gfx_othermode_l_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpSetOtherMode(C0(8, 8), C0(0, 8), cmd->words.w1);

    return false;
}

bool gfx_othermode_h_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpSetOtherMode(63 - C0(8, 8) - C0(0, 8), C0(0, 8) + 1, (uint64_t)cmd->words.w1 << 32);

    return false;
}

// Only on F3DEX and older
bool gfx_set_geometry_mode_handler_f3dex(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpGeometryMode(0, (uint32_t)cmd->words.w1);
    return false;
}

// Only on F3DEX and older
bool gfx_clear_geometry_mode_handler_f3dex(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpGeometryMode((uint32_t)cmd->words.w1, 0);
    return false;
}

bool gfx_othermode_h_handler_f3d(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxSpSetOtherMode(C0(8, 8) + 32, C0(0, 8), (uint64_t)cmd->words.w1 << 32);

    return false;
}

// A resolved address still in the N64 segmented range (<= 0x0FFFFFFF) usually means SegAddr
// failed to resolve it (segment not set up). Keep it only if it belongs to a loaded module,
// where it's a real low pointer (e.g. a static TLUT) rather than an unresolved segment addr.
static bool IsValidResolvedAddress(uintptr_t addr) {
    if (addr > 0x0FFFFFFF) {
        return true;
    }

    // Still in the N64 segmented range, but might be a false positive (a real low pointer).
#ifdef _WIN32
    // For Windows, check whether the address belongs to a dll.
    HMODULE module = nullptr;
    return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCSTR>(addr), &module) != 0;
#else
    // For non-Windows platforms, check whether the address belongs to a loaded object.
    Dl_info info;
    return dladdr(reinterpret_cast<void*>(addr), &info) != 0;
#endif
}

// A directly submitted foreign texture has no routed parent DL to establish an RM override.
// Resolve the same owner marker as the DL handler, scoped to this lookup so later host icons
// keep using their own RM. A missing/invalid owner must never borrow a same-named host texture.
static std::shared_ptr<Fast::Texture> ComboLoadTextureResource(const char* fileName) {
    constexpr std::string_view pausePageRoute = "__OTR__@pause-page:";
    if (std::string_view(fileName).starts_with(pausePageRoute)) {
        return std::dynamic_pointer_cast<Fast::Texture>(ResourceLoadPausePageTile(fileName));
    }
    auto rm = ActiveResMgr();
    static constexpr char kOtrPrefix[] = "__OTR__";
    if (strncmp(fileName, kOtrPrefix, sizeof(kOtrPrefix) - 1) == 0 && fileName[sizeof(kOtrPrefix) - 1] == '@') {
        const char* gameStart = fileName + sizeof(kOtrPrefix);
        const char* colon = strchr(gameStart, ':');
        if (colon == nullptr || colon == gameStart)
            return nullptr;
        rm = Ship::CrossRMRegistry::Get(std::string(gameStart, colon - gameStart));
        if (rm == nullptr)
            return nullptr;
        const std::string path = std::string(kOtrPrefix) + (colon + 1);
        return std::static_pointer_cast<Fast::Texture>(rm->LoadResourceProcess(path.c_str()));
    }
    return std::static_pointer_cast<Fast::Texture>(rm->LoadResourceProcess(fileName));
}

// Raw/segmented and hash texture commands can fail before reaching the named
// FILEPATH diagnostic. Keep these failures observable without per-frame spam.
// This bounds reporting only: every request still performs its normal lookup.
static void ReportTextureLoadFailure(const char* command, const char* reason, const char* path,
                                     uint64_t source, uintptr_t resolved) {
    struct Context {
        std::string command;
        std::string reason;
        std::string path;
        uint64_t source;
        const Ship::ResourceManager* manager;
        bool alt;
    };
    static std::vector<Context> reported;
    static bool overflowReported = false;
    constexpr size_t kMaxReported = 128;
    const auto manager = ActiveResMgr();
    const bool alt = manager->IsAltAssetsEnabled();
    // A named path is stable even if a caller reallocates the OTR string.
    // Unnamed requests need their address/hash to distinguish failure sites.
    const uint64_t identity = path[0] != '\0' ? 0 : source;
    for (const auto& context : reported) {
        if (context.manager == manager.get() && context.alt == alt && context.source == identity &&
            context.command == command && context.reason == reason && context.path == path) {
            return;
        }
    }
    if (reported.size() < kMaxReported) {
        reported.push_back({ command, reason, path, identity, manager.get(), alt });
        SPDLOG_ERROR("TextureTrace: command={} reason={} path='{}' source=0x{:x} resolved=0x{:x} activeRM={} alt={}",
                     command, reason, path, source, resolved, static_cast<const void*>(manager.get()),
                     static_cast<int>(alt));
    } else if (!overflowReported) {
        overflowReported = true;
        SPDLOG_ERROR("TextureTrace: suppressing additional raw/hash texture diagnostics after 128 contexts");
    }
}

bool gfx_set_timg_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    uintptr_t i = (uintptr_t)gfx->SegAddr(cmd->words.w1);

    // Validate before the OTR signature probe reads this address as a string.
    // An unresolved, untagged segment (e.g. 0x08000000) is even but not readable.
    if (!IsValidResolvedAddress(i)) {
        ReportTextureLoadFailure("G_SETTIMG", "unresolved-address", "", cmd->words.w1, i);
        return false;
    }

    char* imgData = (char*)i;
    uint32_t texFlags = 0;
    RawTexMetadata rawTexMetdata = {};
    // Use the original operand. Once the segment or resource resolves, a raw
    // pointer can no longer tell us which part of the model selected the eye.
    rawTexMetdata.playerEyeSegment = (cmd->words.w1 >> 24) == 8;
    // Default scale factors to 1 for raw N64 textures. OTR textures set these
    // from the resource, but raw textures would leave them at 0.
    rawTexMetdata.h_byte_scale = 1;
    rawTexMetdata.v_pixel_scale = 1;

    if ((i & 1) != 1) {
        if (gfx_check_image_signature(imgData) == 1) {
            std::shared_ptr<Fast::Texture> tex = ComboLoadTextureResource(imgData);

            if (tex == nullptr) {
                ReportTextureLoadFailure("G_SETTIMG", "missing-resource", imgData, cmd->words.w1, i);
                // gfx_step advances this one-word command. Advancing here too
                // discards the next command, which may load vertices or state.
                return false;
            }

            i = (uintptr_t) reinterpret_cast<char*>(tex->ImageData);
            texFlags = tex->Flags;
            rawTexMetdata.width = tex->Width;
            rawTexMetdata.height = tex->Height;
            rawTexMetdata.h_byte_scale = tex->HByteScale;
            rawTexMetdata.v_pixel_scale = tex->VPixelScale;
            rawTexMetdata.type = tex->Type;
            rawTexMetdata.resource = tex;
        }
    }

    if (!IsValidResolvedAddress(i)) {
        ReportTextureLoadFailure("G_SETTIMG", "invalid-image-data", imgData, cmd->words.w1, i);
        return false;
    }

    gfx->GfxDpSetTextureImage(C0(21, 3), C0(19, 2), C0(0, 12) + 1, imgData, texFlags, rawTexMetdata, (void*)i);

    return false;
}

bool gfx_set_timg_otr_hash_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    uintptr_t addr = (*cmd0)->words.w1;
    (*cmd0)++;
    uint64_t hash = ((uint64_t)(*cmd0)->words.w0 << 32) + (uint64_t)(*cmd0)->words.w1;

    const char* fileName = ActiveResMgr()->GetArchiveManager()->HashToCString(hash);
    uint32_t texFlags = 0;
    RawTexMetadata rawTexMetadata = {};

    if (fileName == nullptr) {
        ReportTextureLoadFailure("G_SETTIMG_OTR_HASH", "unknown-hash", "", hash, 0);
        // cmd0 already points at the hash payload. The dispatcher's increment
        // must land on the next command, not skip over it.
        return false;
    }

    std::shared_ptr<Fast::Texture> texture =
        std::static_pointer_cast<Fast::Texture>(ActiveResMgr()->LoadResourceProcess(fileName));
    if (texture != nullptr) {
        texFlags = texture->Flags;
        rawTexMetadata.width = texture->Width;
        rawTexMetadata.height = texture->Height;
        rawTexMetadata.h_byte_scale = texture->HByteScale;
        rawTexMetadata.v_pixel_scale = texture->VPixelScale;
        rawTexMetadata.type = texture->Type;
        rawTexMetadata.resource = texture;

        // OTRTODO: We have disabled caching for now to fix a texture corruption issue with HD texture
        // support. In doing so, there is a potential performance hit since we are not caching lookups. We
        // need to do proper profiling to see whether or not it is worth it to keep the caching system.

        char* tex = reinterpret_cast<char*>(texture->ImageData);

        if (tex != nullptr) {
            (*cmd0)--;
            uintptr_t oldData = (*cmd0)->words.w1;
            // TODO: wtf??
            (*cmd0)->words.w1 = (uintptr_t)tex;

            // if (ourHash != (uint64_t)-1) {
            //     auto res = ResourceLoad(ourHash);
            // }

            (*cmd0)++;
        }

        (*cmd0)--;
        F3DGfx* cmd = (*cmd0);
        uint32_t fmt = C0(21, 3);
        uint32_t size = C0(19, 2);
        uint32_t width = C0(0, 12) + 1;

        if (tex != NULL) {

            gfx->GfxDpSetTextureImage(fmt, size, width, fileName, texFlags, rawTexMetadata, tex);
        } else {
            ReportTextureLoadFailure("G_SETTIMG_OTR_HASH", "invalid-image-data", fileName, hash, 0);
        }
    } else {
        ReportTextureLoadFailure("G_SETTIMG_OTR_HASH", "missing-resource", fileName, hash, 0);
        // The successful branch moves back to the first command word. This
        // failure branch is still on the payload and needs no extra increment.
        return false;
    }

    (*cmd0)++;
    return false;
}

bool gfx_set_timg_otr_filepath_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    const char* fileName = (char*)cmd->words.w1;

    uint32_t texFlags = 0;
    RawTexMetadata rawTexMetadata = {};

    std::shared_ptr<Fast::Texture> texture = ComboLoadTextureResource(fileName);
    if (texture != nullptr) {

        texFlags = texture->Flags;
        rawTexMetadata.width = texture->Width;
        rawTexMetadata.height = texture->Height;
        rawTexMetadata.h_byte_scale = texture->HByteScale;
        rawTexMetadata.v_pixel_scale = texture->VPixelScale;
        rawTexMetadata.type = texture->Type;
        rawTexMetadata.resource = texture;

        uint32_t fmt = C0(21, 3);
        uint32_t size = C0(19, 2);
        uint32_t width = C0(0, 12) + 1;

        gfx->GfxDpSetTextureImage(fmt, size, width, fileName, texFlags, rawTexMetadata,
                                  reinterpret_cast<char*>(texture->ImageData));
    } else {
        // Missing textures can be submitted every frame. Preserve each failed
        // request's active context, without retaining managers or growing with
        // every frame/new bad path. An explicit @owner remains in fileName;
        // activeRM describes the surrounding draw, not that routed owner.
        struct MissingTextureContext {
            std::string path;
            const Ship::ResourceManager* manager;
            bool alt;
        };
        static std::vector<MissingTextureContext> sReported;
        static bool sReportedOverflow = false;
        constexpr size_t kMaxReported = 128;
        auto manager = ActiveResMgr();
        const bool alt = manager->IsAltAssetsEnabled();
        for (const auto& reported : sReported) {
            if (reported.manager == manager.get() && reported.alt == alt && reported.path == fileName) {
                return false;
            }
        }
        if (sReported.size() < kMaxReported) {
            sReported.push_back({ fileName, manager.get(), alt });
            SPDLOG_ERROR("G_SETTIMG_OTR_FILEPATH: Texture is null ('{}'; activeRM={}; alt={})", fileName,
                         static_cast<const void*>(manager.get()), static_cast<int>(alt));
        } else if (!sReportedOverflow) {
            sReportedOverflow = true;
            SPDLOG_ERROR("G_SETTIMG_OTR_FILEPATH: suppressing additional missing-texture diagnostics after 128 "
                         "path/activeRM/Alt contexts");
        }
    }
    return false;
}

bool gfx_set_fb_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->Flush();

    if (cmd->words.w1) {
        gfx->SetFrameBuffer((int32_t)cmd->words.w1, 1.0f);
        gfx->mActiveFrameBuffer = gfx->mFrameBuffers.find((int32_t)cmd->words.w1);
        gfx->mFbActive = true;
    } else {
        gfx->ResetFrameBuffer();
        gfx->mFbActive = false;
        gfx->mActiveFrameBuffer = gfx->mFrameBuffers.end();
    }
    return false;
}

bool gfx_reset_fb_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    gfx->Flush();
    gfx->mFbActive = false;
    gfx->mActiveFrameBuffer = gfx->mFrameBuffers.end();
    gfx->mRapi->StartDrawToFramebuffer(gfx->mRendersToFb ? gfx->mGameFb : 0,
                                       (float)gfx->mCurDimensions.height / gfx->mNativeDimensions.height);
    // Force viewport and scissor to reapply against the main framebuffer, in case a previous smaller
    // framebuffer truncated the values
    gfx->mRdp->viewport_or_scissor_changed = true;
    gfx->mRenderingState.viewport = {};
    gfx->mRenderingState.scissor = {};
    return false;
}

bool gfx_copy_fb_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    bool* hasCopiedPtr = (bool*)cmd->words.w1;

    gfx->Flush();
    gfx->CopyFrameBuffer(C0(11, 11), C0(0, 11), (bool)C0(22, 1), hasCopiedPtr);
    return false;
}

bool gfx_read_fb_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    int32_t width, height;
    [[maybe_unused]] int32_t ulx, uly;
    uint16_t* rgba16Buffer = (uint16_t*)cmd->words.w1;
    int fbId = C0(0, 8);
    bool bswap = C0(8, 1);
    ++(*cmd0);
    cmd = *cmd0;
    // Specifying the upper left origin value is unused and unsupported at the renderer level
    ulx = C0(0, 16);
    uly = C0(16, 16);
    width = C1(0, 16);
    height = C1(16, 16);

    gfx->Flush();
    gfx->mRapi->ReadFramebufferToCPU(fbId, width, height, rgba16Buffer);

#ifndef IS_BIGENDIAN
    // byteswap the output to BE
    if (bswap) {
        for (size_t i = 0; i < (size_t)width * height; i++) {
            rgba16Buffer[i] = BE16SWAP(rgba16Buffer[i]);
        }
    }
#endif

    return false;
}

bool gfx_register_blended_texture_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    // Flush incase we are replacing a previous blended texture that hasn't been finialized to the GPU
    gfx->Flush();

    char* timg = (char*)cmd->words.w1;

    ++(*cmd0);
    cmd = *cmd0;

    uint8_t* mask = (uint8_t*)cmd->words.w0;
    uint8_t* replacementTex = (uint8_t*)cmd->words.w1;

    if (!gfx_check_image_signature(timg)) {
        SPDLOG_ERROR(
            "OTR_G_REGBLENDEDTEX: Texture is not a valid OTR resource name, unable to register blended texture");
        return false;
    }

    // With no mask, we should clear the blended texture
    if (mask == nullptr) {
        gfx->UnregisterBlendedTexture(timg);
    } else {
        gfx->RegisterBlendedTexture(timg, mask, replacementTex);
    }

    return false;
}

bool gfx_set_timg_fb_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->Flush();
    gfx->mRapi->SelectTextureFb((uint32_t)cmd->words.w1);
    std::fill(std::begin(gfx->mPreludeMaterialBoundResources), std::end(gfx->mPreludeMaterialBoundResources), nullptr);
    gfx->mRdp->textures_changed[0] = false;
    gfx->mRdp->textures_changed[1] = false;
    return false;
}

bool gfx_set_grayscale_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->mRdp->grayscale = cmd->words.w1;
    // 0 disables, 1 keeps legacy multiplication, 2 preserves mean intensity,
    // and 3 lifts that mean for winter frost. Every mode change clears old state.
    gfx->mRdp->grayscale_normalize = cmd->words.w1 == 2 || cmd->words.w1 == 3;
    gfx->mRdp->grayscale_frost = cmd->words.w1 == 3;
    return false;
}

// SOH [Enhancement] Toon lighting per-draw marker (mirrors grayscale).
bool gfx_set_toon_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    // SOH [Enhancement] Actor shadow: draw the last object's drop shadow before the bracket toggles, then
    // disarm the shadow pass (each object re-arms via gSPToonShadow). Run on both edges so a stale enable
    // can never leak across the actor-loop boundary.
    gfx->Flush();
    gfx->FlushToonShadow();
    gfx->mRdp->toon_shadow = false;

    gfx->mRdp->toon = cmd->words.w1;
    // A fresh key must be supplied (per object) after each toon-on; clear any stale one.
    gfx->mRsp->toon_key_valid = false;
    return false;
}

// SOH [Enhancement] Per-object toon key light: world-space direction (3x s8 / 127) + color (3x u8 / 255).
bool gfx_set_toon_key_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    const float dir[3] = { int8_t(cmd->words.w0 >> 16) / 127.0f, int8_t(cmd->words.w0 >> 8) / 127.0f,
                           int8_t(cmd->words.w0) / 127.0f };
    const float color[3] = { ((cmd->words.w1 >> 16) & 0xFF) / 255.0f, ((cmd->words.w1 >> 8) & 0xFF) / 255.0f,
                             (cmd->words.w1 & 0xFF) / 255.0f };
    // A valid, unchanged key with no pending light update cannot change this batch.
    // Bracket edges, new ambient lights and changed keys retain their original boundaries.
    if (gfx->mRsp->toon_key_valid && !gfx->mRsp->lights_changed &&
        memcmp(dir, gfx->mRsp->toon_key_dir, sizeof(dir)) == 0 &&
        memcmp(color, gfx->mRsp->toon_key_color, sizeof(color)) == 0) {
        return false;
    }
    gfx->Flush();
    memcpy(gfx->mRsp->toon_key_dir, dir, sizeof(dir));
    memcpy(gfx->mRsp->toon_key_color, color, sizeof(color));
    gfx->mRsp->toon_key_valid = true;
    // The key changes the effective light, so force a recompute on the next vertex.
    gfx->mRsp->lights_changed = true;
    return false;
}

// SOH [Enhancement] Per-object actor shadow marker. The normal bytes are only an arm flag (nonzero = this
// object casts a shadow, zero = it doesn't) — the renderer builds the volume from the captured feet and the
// per-object toon key direction, not from a floor plane. w1 carries the eased 0..1 shadow size. Emitting this
// per object also bounds each object's captured geometry: the previous object's volume is built here before
// the next one arms.
bool gfx_set_toon_shadow_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    // Arm flag: any nonzero normal byte arms the shadow for this object; all-zero disarms it. nx:ny carry an
    // s16 "feet-clamp" world Y (or TOON_SHADOW_NO_CLAMP); nz is the arm marker that keeps the shadow armed even
    // when the clamp bytes happen to be zero.
    uint8_t nx = (cmd->words.w0 >> 16) & 0xFF;
    uint8_t ny = (cmd->words.w0 >> 8) & 0xFF;
    uint8_t nz = (cmd->words.w0 >> 0) & 0xFF;

    float sizeOrSentinel;
    uint32_t w1Bits = (uint32_t)cmd->words.w1;
    memcpy(&sizeOrSentinel, &w1Bits, sizeof(sizeOrSentinel));

    // Sentinel (gSPToonShadowFlush): a zero normal with this magic w1 means "render the frame's accumulated
    // shadow volumes now" (emitted at the pre-actor hook so shadows land only on the environment).
    if ((nx | ny | nz) == 0 && sizeOrSentinel <= -1.0e29f) {
        gfx->RenderShadowVolumes();
        return false;
    }

    gfx->FlushToonShadow(); // build + accumulate the previous object's volume

    gfx->mRsp->toon_shadow_size = sizeOrSentinel;
    gfx->mRdp->toon_shadow = (nx | ny | nz) != 0;
    // Decode the s16 feet clamp packed in nx:ny (TOON_SHADOW_NO_CLAMP = leave the feet at the captured
    // geometry). Set alongside toon_shadow_size so the deferred FlushToonShadow reads this object's value.
    int16_t feetClamp = (int16_t)(((uint16_t)nx << 8) | (uint16_t)ny);
    gfx->mRsp->toon_shadow_clamp_feet = (feetClamp != -32768);
    gfx->mRsp->toon_shadow_feet_clamp_y = (float)feetClamp;
    // Snapshot THIS object's key direction (set by the gSPToonKey just before this command) so its
    // deferred shadow flush uses it, not whatever later object last touched toon_key_dir.
    gfx->mRsp->toon_shadow_dir[0] = gfx->mRsp->toon_key_dir[0];
    gfx->mRsp->toon_shadow_dir[1] = gfx->mRsp->toon_key_dir[1];
    gfx->mRsp->toon_shadow_dir[2] = gfx->mRsp->toon_key_dir[2];
    return false;
}

// SOH [Enhancement] World light casting: set the stencil mode for the stencil light-volume technique.
// Mirrors the toon-key handler's flush-then-set: the mode change must not retroactively apply to already
// batched geometry, so flush the pending tris (under the previous mode) before switching.
bool gfx_set_stencil_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->Flush();
    gfx->mRapi->SetStencilMode((int)cmd->words.w1);
    return false;
}

bool gfx_load_block_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpLoadBlock(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
    return false;
}

bool gfx_load_block_wide_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    uint32_t tile = cmd->words.w0 & 0x7;
    uint32_t lrs = cmd->words.w1;

    (*cmd0)++;
    cmd = *cmd0;

    uint32_t uls = (cmd->words.w0 >> 16) & 0xFFFF;
    uint32_t ult = (cmd->words.w0 >> 0) & 0xFFFF;
    uint32_t dxt = (cmd->words.w1 >> 0) & 0xFFF;

    gfx->GfxDpLoadBlock(tile, uls, ult, lrs, dxt);
    return false;
}

bool gfx_load_tile_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpLoadTile(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
    return false;
}

bool gfx_set_tile_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpSetTile(C0(21, 3), C0(19, 2), C0(9, 9), C0(0, 9), C1(24, 3), C1(20, 4), C1(18, 2), C1(14, 4), C1(10, 4),
                      C1(8, 2), C1(4, 4), C1(0, 4));
    return false;
}

bool gfx_set_tile_size_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpSetTileSize(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
    return false;
}

bool gfx_set_tile_size_interp_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;


    if (gfx->mInterpolationIndex == gfx->mInterpolationIndexTarget) {
        int tile = C1(24, 3);
        gfx->GfxDpSetTileSize(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
        ++(*cmd0);
        memcpy(&gfx->mRdp->texture_tile[tile].uls, &(*cmd0)->words.w0, sizeof(float));
        memcpy(&gfx->mRdp->texture_tile[tile].ult, &(*cmd0)->words.w1, sizeof(float));
        ++(*cmd0);
        memcpy(&gfx->mRdp->texture_tile[tile].lrs, &(*cmd0)->words.w0, sizeof(float));
        memcpy(&gfx->mRdp->texture_tile[tile].lrt, &(*cmd0)->words.w1, sizeof(float));
    } else {
        ++(*cmd0);
        ++(*cmd0);
    }

    return false;
}

bool gfx_set_tile_size_lerp_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;


    int tile = C1(24, 3);
    float coords[8];
    for (int i = 0; i < 8; i += 2) {
        ++(*cmd0);
        memcpy(&coords[i], &(*cmd0)->words.w0, sizeof(float));
        memcpy(&coords[i + 1], &(*cmd0)->words.w1, sizeof(float));
    }

    float t = gfx->mInterpolationT;
    gfx->mRdp->texture_tile[tile].uls = coords[0] + t * (coords[4] - coords[0]);
    gfx->mRdp->texture_tile[tile].ult = coords[1] + t * (coords[5] - coords[1]);
    gfx->mRdp->texture_tile[tile].lrs = coords[2] + t * (coords[6] - coords[2]);
    gfx->mRdp->texture_tile[tile].lrt = coords[3] + t * (coords[7] - coords[3]);
    gfx->mRdp->textures_changed[0] = true;
    gfx->mRdp->textures_changed[1] = true;

    return false;
}

bool gfx_scroll_texture_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    const uint8_t tile = cmd->words.w0 & 0x7;
    const int16_t speedX = static_cast<int16_t>(cmd->words.w1 >> 16);
    const int16_t speedY = static_cast<int16_t>(cmd->words.w1 & 0xFFFF);

    auto& textureTile = gfx->mRdp->texture_tile[tile];
    const uint32_t tileWidth = GetTileSizeFromCoordinates(textureTile.uls, textureTile.lrs);
    const uint32_t tileHeight = GetTileSizeFromCoordinates(textureTile.ult, textureTile.lrt);
    const float tileSpanX = textureTile.lrs - textureTile.uls;
    const float tileSpanY = textureTile.lrt - textureTile.ult;

    const int32_t periodX = GetRepeatPeriodFromTile(gfx->mRdp, tile, true, tileWidth);
    const int32_t periodY = GetRepeatPeriodFromTile(gfx->mRdp, tile, false, tileHeight);
    const int64_t tick = gfx->mGameTick;

    const float uls0 = WrapScrollCoordinate(static_cast<int32_t>(lroundf(textureTile.uls)) + tick * speedX, periodX);
    const float ult0 = WrapScrollCoordinate(static_cast<int32_t>(lroundf(textureTile.ult)) + tick * speedY, periodY);
    const float lrs0 = uls0 + tileSpanX;
    const float lrt0 = ult0 + tileSpanY;

    const float uls1 = uls0 + speedX;
    const float ult1 = ult0 + speedY;
    const float lrs1 = lrs0 + speedX;
    const float lrt1 = lrt0 + speedY;

    const float t = gfx->mInterpolationT;
    textureTile.uls = uls0 + t * (uls1 - uls0);
    textureTile.ult = ult0 + t * (ult1 - ult0);
    textureTile.lrs = lrs0 + t * (lrs1 - lrs0);
    textureTile.lrt = lrt0 + t * (lrt1 - lrt0);
    gfx->mRdp->textures_changed[0] = true;
    gfx->mRdp->textures_changed[1] = true;

    return false;
}

bool gfx_set_interpolation_index_target(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;


    gfx->mInterpolationIndexTarget = cmd->words.w1;
    return false;
}

bool gfx_load_tlut_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpLoadTlut(C1(24, 3), C1(14, 10));
    return false;
}

bool gfx_set_env_color_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpSetEnvColor(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
    return false;
}

bool gfx_set_prim_color_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpSetPrimColor(C0(8, 8), C0(0, 8), C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
    return false;
}

bool gfx_set_fog_color_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpSetFogColor(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
    return false;
}

// CENTER/SCALE and K4/K5 are wired as combiner inputs, so the standard (A-B)*C+D
// shader path covers their common uses. TODO: chroma-key width/threshold
// gating from G_SETKEYR/GB (wR/wG/wB ignored) and the YUV->RGB matrix K0..K3
// applied during texture sampling.
// G_SETKEYR: w1 = [wR:12 | cR:8 | sR:8]
bool gfx_set_key_r_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->mRdp->key_center.r = C1(8, 8);
    gfx->mRdp->key_scale.r = C1(0, 8);
    return false;
}

// G_SETKEYGB: w0 = [op:8 | wG:12 | _:4 | wB:12], w1 = [cG:8 | sG:8 | cB:8 | sB:8]
bool gfx_set_key_gb_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->mRdp->key_center.g = C1(24, 8);
    gfx->mRdp->key_scale.g = C1(16, 8);
    gfx->mRdp->key_center.b = C1(8, 8);
    gfx->mRdp->key_scale.b = C1(0, 8);
    return false;
}

// G_SETCONVERT: w0 = [op:8 | k0:9 | k1:9 | k2_hi:4], w1 = [k2_lo:5 | k3:9 | k4:9 | k5:9]
// K0..K5 are signed 9-bit values; sign-extend after decoding.
bool gfx_set_convert_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->mRdp->convert_k[0] = sign_extend_9(C0(13, 9));
    gfx->mRdp->convert_k[1] = sign_extend_9(C0(4, 9));
    // k2 is split across w0 and w1
    gfx->mRdp->convert_k[2] = sign_extend_9((C0(0, 4) << 5) | C1(27, 5));
    gfx->mRdp->convert_k[3] = sign_extend_9(C1(18, 9));
    gfx->mRdp->convert_k[4] = sign_extend_9(C1(9, 9));
    gfx->mRdp->convert_k[5] = sign_extend_9(C1(0, 9));
    return false;
}

bool gfx_set_blend_color_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpSetBlendColor(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
    return false;
}

bool gfx_set_fill_color_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpSetFillColor((uint32_t)cmd->words.w1);
    return false;
}

bool gfx_set_intensity_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpSetGrayscaleColor(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
    return false;
}

bool gfx_set_combine_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;

    gfx->GfxDpSetCombineMode(
        color_comb(C0(20, 4), C1(28, 4), C0(15, 5), C1(15, 3)), alpha_comb(C0(12, 3), C1(12, 3), C0(9, 3), C1(9, 3)),
        color_comb(C0(5, 4), C1(24, 4), C0(0, 5), C1(6, 3)), alpha_comb(C1(21, 3), C1(3, 3), C1(18, 3), C1(0, 3)));
    return false;
}

bool gfx_tex_rect_and_flip_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    int8_t opcode = (int8_t)(cmd->words.w0 >> 24);
    int32_t lrx, lry, tile, ulx, uly;
    uint32_t uls, ult, dsdx, dtdy;

    lrx = C0(12, 12);
    lry = C0(0, 12);
    tile = C1(24, 3);
    ulx = C1(12, 12);
    uly = C1(0, 12);
    // TODO make sure I don't need to increment cmd0
    ++(*cmd0);
    cmd = *cmd0;
    uls = C1(16, 16);
    ult = C1(0, 16);
    ++(*cmd0);
    cmd = *cmd0;
    dsdx = C1(16, 16);
    dtdy = C1(0, 16);

    gfx->GfxDpTextureRectangle(ulx, uly, lrx, lry, tile, uls, ult, dsdx, dtdy, opcode == RDP_G_TEXRECTFLIP);
    return false;
}

bool gfx_tex_rect_wide_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    int8_t opcode = (int8_t)(cmd->words.w0 >> 24);
    int32_t lrx, lry, tile, ulx, uly;
    uint32_t uls, ult, dsdx, dtdy;

    lrx = static_cast<int32_t>((C0(0, 24) << 8)) >> 8;
    lry = static_cast<int32_t>((C1(0, 24) << 8)) >> 8;
    tile = C1(24, 3);
    ++(*cmd0);
    cmd = *cmd0;
    ulx = static_cast<int32_t>((C0(0, 24) << 8)) >> 8;
    uly = static_cast<int32_t>((C1(0, 24) << 8)) >> 8;
    ++(*cmd0);
    cmd = *cmd0;
    uls = C0(16, 16);
    ult = C0(0, 16);
    dsdx = C1(16, 16);
    dtdy = C1(0, 16);
    gfx->GfxDpTextureRectangle(ulx, uly, lrx, lry, tile, uls, ult, dsdx, dtdy, opcode == RDP_G_TEXRECTFLIP);
    return false;
}

bool gfx_image_rect_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *cmd0;
    int16_t tile, iw, ih;
    int16_t x0, y0, s0, t0;
    int16_t x1, y1, s1, t1;
    tile = C0(0, 3);
    iw = C1(16, 16);
    ih = C1(0, 16);
    cmd = ++(*cmd0);
    x0 = C0(16, 16);
    y0 = C0(0, 16);
    s0 = C1(16, 16);
    t0 = C1(0, 16);
    cmd = ++(*cmd0);
    x1 = C0(16, 16);
    y1 = C0(0, 16);
    s1 = C1(16, 16);
    t1 = C1(0, 16);
    gfx->GfxDpImageRectangle(tile, iw, ih, x0, y0, s0, t0, x1, y1, s1, t1);

    return false;
}

bool gfx_fill_rect_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);

    gfx->GfxDpFillRectangle(C1(12, 12), C1(0, 12), C0(12, 12), C0(0, 12));
    return false;
}

bool gfx_fill_wide_rect_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);
    int32_t lrx, lry, ulx, uly;

    lrx = (int32_t)(C0(0, 24) << 8) >> 8;
    lry = (int32_t)(C1(0, 24) << 8) >> 8;
    cmd = ++(*cmd0);
    ulx = (int32_t)(C0(0, 24) << 8) >> 8;
    uly = (int32_t)(C1(0, 24) << 8) >> 8;
    gfx->GfxDpFillRectangle(ulx, uly, lrx, lry);

    return false;
}

bool gfx_SetScissor_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);

    gfx->GfxDpSetScissor(C1(24, 2), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
    return false;
}

bool gfx_set_z_img_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);

    gfx->GfxDpSetZImage(gfx->SegAddr(cmd->words.w1));
    return false;
}

bool gfx_set_c_img_handler_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);

    gfx->GfxDpSetColorImage(C0(21, 3), C0(19, 2), C0(0, 11), gfx->SegAddr(cmd->words.w1));
    return false;
}

bool gfx_rdp_set_other_mode_rdp(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);

    gfx->GfxDpSetOtherMode(C0(0, 24), (uint32_t)cmd->words.w1);
    return false;
}

bool gfx_bg_copy_handler_s2dex(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);

    if (!gfx->mMarkerOn) {
        gfx->Gfxs2dexBgCopy((F3DuObjBg*)cmd->words.w1); // not gfx->SegAddr here it seems
    }
    return false;
}

bool gfx_bg_1cyc_handler_s2dex(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);

    gfx->Gfxs2dexBg1cyc((F3DuObjBg*)cmd->words.w1);
    return false;
}

bool gfx_obj_rectangle_handler_s2dex(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);

    if (!gfx->mMarkerOn) {
        gfx->Gfxs2dexRecyCopy((F3DuObjSprite*)cmd->words.w1); // not gfx->SegAddr here it seems
    }
    return false;
}

bool gfx_extra_geometry_mode_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);

    gfx->GfxSpExtraGeometryMode(~C0(0, 24), (uint32_t)cmd->words.w1);
    return false;
}

// SOH [Unbound] OTR_G_FOGF: fog factor as two floats (w1 points at { mul, offset }). Same math as G_MW_FOG
// (fog = ndcZ * mul + offset, 0..255) without the s16 packing, which capped where fog could start.
bool gfx_fog_factor_float_handler_custom(Interpreter* gfx, F3DGfx** cmd0) {
    F3DGfx* cmd = *(cmd0);
    const float* f = (const float*)gfx->SegAddr(cmd->words.w1);

    if (f != nullptr) {
        gfx->mRsp->fog_mul = f[0];
        gfx->mRsp->fog_offset = f[1];
    }
    return false;
}

bool gfx_stubbed_command_handler(Interpreter* gfx, F3DGfx** cmd0) {
    return false;
}

bool gfx_spnoop_command_handler_f3dex2(Interpreter* gfx, F3DGfx** cmd0) {
    return false;
}

class UcodeHandler {
  public:
    inline constexpr UcodeHandler(
        std::initializer_list<std::pair<int8_t, std::pair<const char*, GfxOpcodeHandlerFunc>>> initializer) {
        std::fill(std::begin(mHandlers), std::end(mHandlers),
                  std::pair<const char*, GfxOpcodeHandlerFunc>(nullptr, nullptr));

        for (const auto& [opcode, handler] : initializer) {
            mHandlers[static_cast<uint8_t>(opcode)] = handler;
            const auto fn = handler.second;
            mTriangleHandlers[static_cast<uint8_t>(opcode)] =
                fn == gfx_tri1_otr_handler_f3dex2 || fn == gfx_tri1_handler_f3dex2 ||
                fn == gfx_tri1_handler_f3dex || fn == gfx_tri1_handler_f3d ||
                fn == gfx_tri2_handler_f3dex || fn == gfx_quad_handler_f3dex2 || fn == gfx_quad_handler_f3dex;
        }
    }

    inline bool contains(int8_t opcode) const {
        return mHandlers[static_cast<uint8_t>(opcode)].first != nullptr;
    }

    inline std::pair<const char*, GfxOpcodeHandlerFunc> at(int8_t opcode) const {
        return mHandlers[static_cast<uint8_t>(opcode)];
    }

    inline bool invoke(int8_t opcode, F3DGfx** cmd, Interpreter* gfx) const {
        const bool triangle = mTriangleHandlers[static_cast<uint8_t>(opcode)];
        const bool reuse = gfx->mTriangleStateReuseEnabled && triangle;
        if (!triangle) gfx->mIndexedVertexMask = 0;
        gfx->mTriangleStateReuseAllowed = reuse;
        if (!reuse) {
            gfx->mTriangleState.valid = false;
        }
        const bool result = at(opcode).second(gfx, cmd);
        if (!triangle) gfx->mIndexedVertexMask = 0;
        gfx->mTriangleStateReuseAllowed = false;
        // Rectangle and S2DEX handlers can draw with temporary state and then
        // restore it. Never carry their prepared state into the next command.
        if (!reuse) {
            gfx->mTriangleState.valid = false;
        }
        return result;
    }

  private:
    bool mTriangleHandlers[std::numeric_limits<uint8_t>::max() + 1]{};
    std::pair<const char*, GfxOpcodeHandlerFunc> mHandlers[std::numeric_limits<uint8_t>::max() + 1];
};

static constexpr UcodeHandler rdpHandlers = {
    { RDP_G_SETTARGETINTERPINDEX,
      { "G_SETTARGETINTERPINDEX", gfx_set_interpolation_index_target } }, // G_SETTARGETINTERPINDEX
    { RDP_G_SETTILESIZE_INTERP,
      { "G_SETTILESIZE_INTERP", gfx_set_tile_size_interp_handler_rdp } },                     // G_SETTILESIZE_INTERP
    { RDP_G_SETTILESIZE_LERP, { "G_SETTILESIZE_LERP", gfx_set_tile_size_lerp_handler_rdp } }, // G_SETTILESIZE_LERP
    { RDP_G_TEXRECT, { "G_TEXRECT", gfx_tex_rect_and_flip_handler_rdp } },                    // G_TEXRECT (-28)
    { RDP_G_TEXRECTFLIP, { "G_TEXRECTFLIP", gfx_tex_rect_and_flip_handler_rdp } },            // G_TEXRECTFLIP (-27)
    { RDP_G_RDPLOADSYNC, { "mRdpLOADSYNC", gfx_stubbed_command_handler } },                   // mRdpLOADSYNC (-26)
    { RDP_G_RDPPIPESYNC, { "mRdpPIPESYNC", gfx_stubbed_command_handler } },                   // mRdpPIPESYNC (-25)
    { RDP_G_RDPTILESYNC, { "mRdpTILESYNC", gfx_stubbed_command_handler } },                   // mRdpPIPESYNC (-24)
    { RDP_G_RDPFULLSYNC, { "mRdpFULLSYNC", gfx_stubbed_command_handler } },                   // mRdpFULLSYNC (-23)
    { RDP_G_SETKEYGB, { "G_SETKEYGB", gfx_set_key_gb_handler_rdp } },                         // G_SETKEYGB (-22)
    { RDP_G_SETKEYR, { "G_SETKEYR", gfx_set_key_r_handler_rdp } },                            // G_SETKEYR (-21)
    { RDP_G_SETCONVERT, { "G_SETCONVERT", gfx_set_convert_handler_rdp } },                    // G_SETCONVERT (-20)
    { RDP_G_SETSCISSOR, { "G_SETSCISSOR", gfx_SetScissor_handler_rdp } },                     // G_SETSCISSOR (-19)
    { RDP_G_SETPRIMDEPTH, { "G_SETPRIMDEPTH", gfx_set_prim_depth_handler_rdp } },             // G_SETPRIMDEPTH (-18)
    { RDP_G_RDPSETOTHERMODE, { "mRdpSETOTHERMODE", gfx_rdp_set_other_mode_rdp } },            // mRdpSETOTHERMODE (-17)
    { RDP_G_LOADTLUT, { "G_LOADTLUT", gfx_load_tlut_handler_rdp } },                          // G_LOADTLUT (-16)
    { RDP_G_SETTILESIZE, { "G_SETTILESIZE", gfx_set_tile_size_handler_rdp } },                // G_SETTILESIZE (-14)
    { RDP_G_LOADBLOCK, { "G_LOADBLOCK", gfx_load_block_handler_rdp } },                       // G_LOADBLOCK (-13)
    { RDP_G_LOADTILE, { "G_LOADTILE", gfx_load_tile_handler_rdp } },                          // G_LOADTILE (-12)
    { RDP_G_SETTILE, { "G_SETTILE", gfx_set_tile_handler_rdp } },                             // G_SETTILE (-11)
    { RDP_G_FILLRECT, { "G_FILLRECT", gfx_fill_rect_handler_rdp } },                          // G_FILLRECT (-10)
    { RDP_G_SETFILLCOLOR, { "G_SETFILLCOLOR", gfx_set_fill_color_handler_rdp } },             // G_SETFILLCOLOR (-9)
    { RDP_G_SETFOGCOLOR, { "G_SETFOGCOLOR", gfx_set_fog_color_handler_rdp } },                // G_SETFOGCOLOR (-8)
    { RDP_G_SETBLENDCOLOR, { "G_SETBLENDCOLOR", gfx_set_blend_color_handler_rdp } },          // G_SETBLENDCOLOR (-7)
    { RDP_G_SETPRIMCOLOR, { "G_SETPRIMCOLOR", gfx_set_prim_color_handler_rdp } },             // G_SETPRIMCOLOR (-6)
    { RDP_G_SETENVCOLOR, { "G_SETENVCOLOR", gfx_set_env_color_handler_rdp } },                // G_SETENVCOLOR (-5)
    { RDP_G_SETCOMBINE, { "G_SETCOMBINE", gfx_set_combine_handler_rdp } },                    // G_SETCOMBINE (-4)
    { RDP_G_SETTIMG, { "G_SETTIMG", gfx_set_timg_handler_rdp } },                             // G_SETTIMG (-3)
    { RDP_G_SETZIMG, { "G_SETZIMG", gfx_set_z_img_handler_rdp } },                            // G_SETZIMG (-2)
    { RDP_G_SETCIMG, { "G_SETCIMG", gfx_set_c_img_handler_rdp } },                            // G_SETCIMG (-1)
};

static constexpr UcodeHandler otrHandlers = {
    { OTR_G_SETTIMG_OTR_HASH,
      { "G_SETTIMG_OTR_HASH", gfx_set_timg_otr_hash_handler_custom } },       // G_SETTIMG_OTR_HASH (0x20)
    { OTR_G_SETFB, { "G_SETFB", gfx_set_fb_handler_custom } },                // G_SETFB (0x21)
    { OTR_G_RESETFB, { "G_RESETFB", gfx_reset_fb_handler_custom } },          // G_RESETFB (0x22)
    { OTR_G_SETTIMG_FB, { "G_SETTIMG_FB", gfx_set_timg_fb_handler_custom } }, // G_SETTIMG_FB (0x23)
    { OTR_G_VTX_OTR_FILEPATH,
      { "G_VTX_OTR_FILEPATH", gfx_vtx_otr_filepath_handler_custom } }, // G_VTX_OTR_FILEPATH (0x24)
    { OTR_G_SETTIMG_OTR_FILEPATH,
      { "G_SETTIMG_OTR_FILEPATH", gfx_set_timg_otr_filepath_handler_custom } }, // G_SETTIMG_OTR_FILEPATH (0x25)
    { OTR_G_TRI1_OTR, { "G_TRI1_OTR", gfx_tri1_otr_handler_f3dex2 } },          // G_TRI1_OTR (0x26)
    { OTR_G_DL_OTR_FILEPATH, { "G_DL_OTR_FILEPATH", gfx_dl_otr_filepath_handler_custom } }, // G_DL_OTR_FILEPATH (0x27)
    { OTR_G_PUSHCD, { "G_PUSHCD", gfx_pushcd_handler_custom } },                            // G_PUSHCD (0x28)
    { OTR_G_MTX_OTR_FILEPATH,
      { "G_MTX_OTR_FILEPATH", gfx_mtx_otr_filepath_handler_custom } },          // G_MTX_OTR_FILEPATH (0x29)
    { OTR_G_COMBO_RM_PUSH,
      { "G_COMBO_RM_PUSH", gfx_combo_rm_push_handler_custom } },                // G_COMBO_RM_PUSH (0x2a)
    { OTR_G_COMBO_RM_POP, { "G_COMBO_RM_POP", gfx_combo_rm_pop_handler_custom } }, // G_COMBO_RM_POP (0x2b)
    { OTR_G_MODEL_OPACITY_PUSH, { "G_MODEL_OPACITY_PUSH", gfx_model_opacity_push_handler_custom } },
    { OTR_G_MODEL_OPACITY_POP, { "G_MODEL_OPACITY_POP", gfx_model_opacity_pop_handler_custom } },
    { OTR_G_FIELD_GRASS, { "G_FIELD_GRASS", gfx_field_grass_handler_custom } },
    { OTR_G_HYDROMANCER_MATERIAL, { "G_HYDROMANCER_MATERIAL", gfx_hydromancer_material_handler_custom } },
    { OTR_G_DL_OTR_HASH, { "G_DL_OTR_HASH", gfx_dl_otr_hash_handler_custom } }, // G_DL_OTR_HASH (0x31)
    { OTR_G_VTX_OTR_HASH, { "G_VTX_OTR_HASH", gfx_vtx_hash_handler_custom } },  // G_VTX_OTR_HASH (0x32)
    { OTR_G_MARKER, { "G_MARKER", gfx_marker_handler_otr } },                   // G_MARKER (0X33)
    { OTR_G_INVALTEXCACHE, { "G_INVALTEXCACHE", gfx_invalidate_tex_cache_handler_f3dex2 } }, // G_INVALTEXCACHE (0X34)
    { OTR_G_BRANCH_Z_OTR, { "G_BRANCH_Z_OTR", gfx_branch_z_otr_handler_f3dex2 } },           // G_BRANCH_Z_OTR (0x35)
    { OTR_G_MTX_OTR, { "G_MTX_OTR", gfx_mtx_otr_handler_custom } },                          // G_MTX_OTR (0x36)
    { OTR_G_TEXRECT_WIDE, { "G_TEXRECT_WIDE", gfx_tex_rect_wide_handler_custom } },          // G_TEXRECT_WIDE (0x37)
    { OTR_G_FILLWIDERECT, { "G_FILLWIDERECT", gfx_fill_wide_rect_handler_custom } },         // G_FILLWIDERECT (0x38)
    { OTR_G_SETGRAYSCALE, { "G_SETGRAYSCALE", gfx_set_grayscale_handler_custom } },          // G_SETGRAYSCALE (0x39)
    { OTR_G_EXTRAGEOMETRYMODE,
      { "G_EXTRAGEOMETRYMODE", gfx_extra_geometry_mode_handler_custom } }, // G_EXTRAGEOMETRYMODE (0x3a)
    { OTR_G_COPYFB, { "G_COPYFB", gfx_copy_fb_handler_custom } },          // G_COPYFB (0x3b)
    { OTR_G_IMAGERECT, { "G_IMAGERECT", gfx_image_rect_handler_custom } }, // G_IMAGERECT (0x3c)
    { OTR_G_DL_INDEX, { "G_DL_INDEX", gfx_dl_index_handler } },            // G_DL_INDEX (0x3d)
    { OTR_G_READFB, { "G_READFB", gfx_read_fb_handler_custom } },          // G_READFB (0x3e)
    { OTR_G_REGBLENDEDTEX,
      { "G_REGBLENDEDTEX", gfx_register_blended_texture_handler_custom } },         // G_REGBLENDEDTEX (0x3f)
    { OTR_G_SETINTENSITY, { "G_SETINTENSITY", gfx_set_intensity_handler_custom } }, // G_SETINTENSITY (0x40)
    { OTR_G_FOGF, { "G_FOGF", gfx_fog_factor_float_handler_custom } },              // G_FOGF (0x41)
    { OTR_G_SETTOON, { "G_SETTOON", gfx_set_toon_handler_custom } },                // G_SETTOON (0x4c)
    { OTR_G_SETTOONKEY, { "G_SETTOONKEY", gfx_set_toon_key_handler_custom } },      // G_SETTOONKEY (0x4d)
    { OTR_G_SETTOONSHADOW,
      { "G_SETTOONSHADOW", gfx_set_toon_shadow_handler_custom } }, // G_SETTOONSHADOW (0x4e) actor shadow
    { OTR_G_SETSTENCIL, { "G_SETSTENCIL", gfx_set_stencil_handler_custom } }, // G_SETSTENCIL (0x4f)
    { OTR_G_MOVEMEM_HASH, { "OTR_G_MOVEMEM_HASH", gfx_movemem_handler_otr } },      // OTR_G_MOVEMEM_HASH
    { OTR_G_PUSH_SHADER, { "G_PUSH_SHADER", gfx_push_shader } },
    { OTR_G_POP_SHADER, { "G_POP_SHADER", gfx_pop_shader } },
    { OTR_G_SCROLL_TEXTURE, { "G_SCROLL_TEXTURE", gfx_scroll_texture_handler_custom } },
    { RDP_G_LOADBLOCK_WIDE, { "G_LOADBLOCK_WIDE", gfx_load_block_wide_handler_rdp } }, // RDP_G_LOADBLOCK_WIDE (-15)
    { RDP_G_VTX_WIDE, { "G_VTX_WIDE", gfx_vtx_handler_f3dex2 } },                      // RDP_G_VTX_WIDE (-16)
    { RDP_G_TRI1_WIDE, { "G_TRI1_WIDE", gfx_tri1_handler_f3dex2 } },                   // RDP_G_TRI1_WIDE (-17)
};

static constexpr UcodeHandler f3dex2Handlers = {
    { F3DEX2_G_NOOP, { "G_NOOP", gfx_noop_handler_f3dex2 } },
    { F3DEX2_G_SPNOOP, { "G_SPNOOP", gfx_noop_handler_f3dex2 } },
    { F3DEX2_G_CULLDL, { "G_CULLDL", gfx_cull_dl_handler_f3dex2 } },
    { F3DEX2_G_MTX, { "G_MTX", gfx_mtx_handler_f3dex2 } },
    { F3DEX2_G_POPMTX, { "G_POPMTX", gfx_pop_mtx_handler_f3dex2 } },
    { F3DEX2_G_MOVEMEM, { "G_MOVEMEM", gfx_movemem_handler_f3dex2 } },
    { F3DEX2_G_MOVEWORD, { "G_MOVEWORD", gfx_moveword_handler_f3dex2 } },
    { F3DEX2_G_TEXTURE, { "G_TEXTURE", gfx_texture_handler_f3dex2 } },
    { F3DEX2_G_VTX, { "G_VTX", gfx_vtx_handler_f3dex2 } },
    { F3DEX2_G_MODIFYVTX, { "G_MODIFYVTX", gfx_modify_vtx_handler_f3dex2 } },
    { F3DEX2_G_DL, { "G_DL", gfx_dl_handler_common } },
    { F3DEX2_G_ENDDL, { "G_ENDDL", gfx_end_dl_handler_common } },
    { F3DEX2_G_GEOMETRYMODE, { "G_GEOMETRYMODE", gfx_geometry_mode_handler_f3dex2 } },
    { F3DEX2_G_TRI1, { "G_TRI1", gfx_tri1_handler_f3dex2 } },
    { F3DEX2_G_TRI2, { "G_TRI2", gfx_tri2_handler_f3dex } },
    { F3DEX2_G_QUAD, { "G_QUAD", gfx_quad_handler_f3dex2 } },
    { F3DEX2_G_SETOTHERMODE_L, { "G_SETOTHERMODE_L", gfx_othermode_l_handler_f3dex2 } },
    { F3DEX2_G_SETOTHERMODE_H, { "G_SETOTHERMODE_H", gfx_othermode_h_handler_f3dex2 } },
};

static constexpr UcodeHandler f3dexHandlers = {
    { F3DEX_G_NOOP, { "G_NOOP", gfx_noop_handler_f3dex2 } },
    { F3DEX_G_CULLDL, { "G_CULLDL", gfx_cull_dl_handler_f3dex2 } },
    { F3DEX_G_MTX, { "G_MTX", gfx_mtx_handler_f3d } },
    { F3DEX_G_POPMTX, { "G_POPMTX", gfx_pop_mtx_handler_f3d } },
    { F3DEX_G_MOVEMEM, { "G_POPMEM", gfx_movemem_handler_f3d } },
    { F3DEX_G_MOVEWORD, { "G_MOVEWORD", gfx_moveword_handler_f3d } },
    { F3DEX_G_TEXTURE, { "G_TEXTURE", gfx_texture_handler_f3d } },
    { F3DEX_G_SETOTHERMODE_L, { "G_SETOTHERMODE_L", gfx_othermode_l_handler_f3d } },
    { F3DEX_G_SETOTHERMODE_H, { "G_SETOTHERMODE_H", gfx_othermode_h_handler_f3d } },
    { F3DEX_G_SETGEOMETRYMODE, { "G_SETGEOMETRYMODE", gfx_set_geometry_mode_handler_f3dex } },
    { F3DEX_G_CLEARGEOMETRYMODE, { "G_CLEARGEOMETRYMODE", gfx_clear_geometry_mode_handler_f3dex } },
    { F3DEX_G_VTX, { "G_VTX", gfx_vtx_handler_f3dex } },
    { F3DEX_G_TRI1, { "G_TRI1", gfx_tri1_handler_f3dex } },
    { F3DEX_G_MODIFYVTX, { "G_MODIFYVTX", gfx_modify_vtx_handler_f3dex2 } },
    { F3DEX_G_DL, { "G_DL", gfx_dl_handler_common } },
    { F3DEX_G_ENDDL, { "G_ENDDL", gfx_end_dl_handler_common } },
    { F3DEX_G_TRI2, { "G_TRI2", gfx_tri2_handler_f3dex } },
    { F3DEX_G_SPNOOP, { "G_SPNOOP", gfx_spnoop_command_handler_f3dex2 } },
    { F3DEX_G_RDPHALF_1, { "mRdpHALF_1", gfx_stubbed_command_handler } },
    { F3DEX_G_QUAD, { "G_QUAD", gfx_quad_handler_f3dex } },
};

static constexpr UcodeHandler f3dHandlers = {
    { F3DEX_G_NOOP, { "G_NOOP", gfx_noop_handler_f3dex2 } },
    { F3DEX_G_CULLDL, { "G_CULLDL", gfx_cull_dl_handler_f3dex2 } },
    { F3DEX_G_MTX, { "G_MTX", gfx_mtx_handler_f3d } },
    { F3DEX_G_POPMTX, { "G_POPMTX", gfx_pop_mtx_handler_f3d } },
    { F3DEX_G_MOVEMEM, { "G_POPMEM", gfx_movemem_handler_f3d } },
    { F3DEX_G_MOVEWORD, { "G_MOVEWORD", gfx_moveword_handler_f3d } },
    { F3DEX_G_TEXTURE, { "G_TEXTURE", gfx_texture_handler_f3d } },
    { F3DEX_G_SETOTHERMODE_L, { "G_SETOTHERMODE_L", gfx_othermode_l_handler_f3d } },
    { F3DEX_G_SETOTHERMODE_H, { "G_SETOTHERMODE_H", gfx_othermode_h_handler_f3d } },
    { F3DEX_G_SETGEOMETRYMODE, { "G_SETGEOMETRYMODE", gfx_set_geometry_mode_handler_f3dex } },
    { F3DEX_G_CLEARGEOMETRYMODE, { "G_CLEARGEOMETRYMODE", gfx_clear_geometry_mode_handler_f3dex } },
    { F3DEX_G_VTX, { "G_VTX", gfx_vtx_handler_f3d } },
    { F3DEX_G_TRI1, { "G_TRI1", gfx_tri1_handler_f3d } },
    { F3DEX_G_MODIFYVTX, { "G_MODIFYVTX", gfx_modify_vtx_handler_f3dex2 } },
    { F3DEX_G_DL, { "G_DL", gfx_dl_handler_common } },
    { F3DEX_G_ENDDL, { "G_ENDDL", gfx_end_dl_handler_common } },
    { F3DEX_G_TRI2, { "G_TRI2", gfx_tri2_handler_f3dex } },
    { F3DEX_G_SPNOOP, { "G_SPNOOP", gfx_spnoop_command_handler_f3dex2 } },
    { F3DEX_G_RDPHALF_1, { "mRdpHALF_1", gfx_stubbed_command_handler } },
};

// LUSTODO: These S2DEX commands have different opcode numbers on F3DEX2 vs other ucodes. More research needs to be done
// to see if the implementations are different.
static constexpr UcodeHandler s2dexHandlers = {
    { F3DEX2_G_BG_COPY, { "G_BG_COPY", gfx_bg_copy_handler_s2dex } },
    { F3DEX2_G_BG_1CYC, { "G_BG_1CYC", gfx_bg_1cyc_handler_s2dex } },
    { F3DEX2_G_OBJ_RENDERMODE, { "G_OBJ_RENDERMODE", gfx_stubbed_command_handler } },
    { F3DEX2_G_OBJ_RECTANGLE_R, { "G_OBJ_RECTANGLE_R", gfx_stubbed_command_handler } },
    { F3DEX2_G_OBJ_RECTANGLE, { "G_OBJ_RECTANGLE", gfx_obj_rectangle_handler_s2dex } },
    { F3DEX2_G_DL, { "G_DL", gfx_dl_handler_common } },
    { F3DEX2_G_ENDDL, { "G_ENDDL", gfx_end_dl_handler_common } },
};

static constexpr std::array ucode_handlers = {
    &f3dHandlers,    // ucode_f3db
    &f3dHandlers,    // ucode_f3d
    &f3dexHandlers,  // ucode_f3dex
    &f3dexHandlers,  // ucode_f3dexb
    &f3dex2Handlers, // ucode_f3dex2
    &s2dexHandlers,  // ucode_s2dex
};

const char* GfxGetOpcodeName(int8_t opcode) {
    if (otrHandlers.contains(opcode)) {
        return otrHandlers.at(opcode).first;
    }

    if (rdpHandlers.contains(opcode)) {
        return rdpHandlers.at(opcode).first;
    }

    if (ucode_handler_index < ucode_handlers.size()) {
        if (ucode_handlers[ucode_handler_index]->contains(opcode)) {
            return ucode_handlers[ucode_handler_index]->at(opcode).first;
        } else {
            SPDLOG_CRITICAL("Unhandled OP code: 0x{:X}, for loaded ucode: {}", (uint8_t)opcode,
                            (uint32_t)ucode_handler_index);
        }
    } else {
        SPDLOG_CRITICAL("Unhandled OP code: 0x{:X}, invalid ucode: {}", (uint8_t)opcode, (uint32_t)ucode_handler_index);
    }

    return nullptr;
}

// TODO, implement a system where we can get the current opcode handler by writing to the GWords. If the powers that be
// are OK with that...
static void gfx_set_ucode_handler(Interpreter* gfx, UcodeHandlers ucode) {
    // Loaded ucode must be in range of the supported ucode_handlers
    assert(ucode < ucode_max);
    ucode_handler_index = ucode;

    // Reset some RSP state values upon ucode load to deal with hardware quirks discovered by emulators
    switch (ucode) {
        case ucode_f3d:
        case ucode_f3db:
        case ucode_f3dex:
        case ucode_f3dexb:
        case ucode_f3dex2:
            gfx->mRsp->fog_mul = 0;
            gfx->mRsp->fog_offset = 0;
            break;
        default:
            break;
    }
}

// These two commands have fixed headers; all of their operands live in
// w1 or the inline payload. A nonzero reserved word is evidence that the
// interpreter has entered data rather than a valid host display list.
static bool RejectMalformedResourceCommand(Interpreter* gfx, F3DGfx** cmd0) {
    const auto word = (*cmd0)->words.w0;
    const auto opcode = static_cast<uint8_t>(word >> 24);
    if ((opcode != uint8_t(OTR_G_REGBLENDEDTEX) && opcode != uint8_t(OTR_G_PUSH_SHADER)) ||
        word == (uintptr_t(opcode) << 24)) {
        return false;
    }
    // Dec 31 grotto dump: the caller's R14 was w0 >> 24 =
    // 0x800000003f, with w1 = 0x80000000. Do not consume another
    // arbitrary data word as the blend payload or follow more fake opcodes.
    static unsigned reports = 0;
    if (reports < 16) {
        ++reports;
        const auto& path = g_exec_stack.gfx_path;
        const auto* caller = path.empty() ? nullptr : path.back();
        SPDLOG_ERROR("Malformed resource command w0=0x{:x} w1=0x{:x} at {}; caller={}; depth={}; returning from DL",
                     word, (*cmd0)->words.w1, static_cast<void*>(*cmd0), static_cast<const void*>(caller),
                     g_exec_stack.cmd_stack.size());
    }
    gfx->mTriangleState.valid = false;
    gfx->mIndexedVertexMask = 0;
    gfx_end_dl_handler_common(gfx, cmd0);
    return true;
}

static void gfx_step(Interpreter* gfx) {
    auto& cmd = g_exec_stack.currCmd();
    auto cmd0 = cmd;
    int8_t opcode = (int8_t)(cmd->words.w0 >> 24);

    // OoT fills uninitialized and retired scene arenas with 0xAB. Walking this
    // as a display list can reach an unmapped page before an ENDDL is seen.
    constexpr uintptr_t arenaFill = static_cast<uintptr_t>(0xABABABABABABABABull);
    if (cmd->words.w0 == arenaFill && cmd->words.w1 == arenaFill) [[unlikely]] {
        const auto& path = g_exec_stack.gfx_path;
        const auto* caller = path.empty() ? nullptr : path.back();
        SPDLOG_ERROR("Display list entered OoT arena fill at {}; caller={}; depth={}",
                     static_cast<void*>(cmd), static_cast<const void*>(caller), g_exec_stack.cmd_stack.size());
        gfx->mTriangleState.valid = false;
        gfx->mIndexedVertexMask = 0;
        gfx_end_dl_handler_common(gfx, &cmd);
        return;
    }

#ifdef USE_GBI_TRACE
    if (cmd->words.trace.valid &&
        Ship::Context::GetRawInstance()->GetConsoleVariables()->GetInteger("gEnableGFXTrace", 0)) {
#define TRACE                                  \
    "\n====================================\n" \
    " - CMD: {:02X}\n"                         \
    " - Path: {}:{}\n"                         \
    " - W0: {:08X}\n"                          \
    " - W1: {:08X}\n"                          \
    "===================================="
        SPDLOG_INFO(TRACE, (uint8_t)opcode, cmd->words.trace.file, cmd->words.trace.idx, cmd->words.w0, cmd->words.w1);
    }
#endif

    if (opcode == F3DEX2_G_LOAD_UCODE) {
        gfx->mTriangleState.valid = false;
        gfx->mIndexedVertexMask = 0;
        gfx_set_ucode_handler(gfx, (UcodeHandlers)(cmd->words.w0 & 0xFFFFFF));
        ++cmd;
        return;
        // Instead of having a handler for each ucode for switching ucode, just check for it early and return.
    }

    if (RejectMalformedResourceCommand(gfx, &cmd))
        return;

    if (otrHandlers.contains(opcode)) {
        // OTR filepath handlers expect w1 to be a valid string pointer.
        // Guard against null or N64-segment addresses that would crash in strlen/strncmp.
        if (opcode == OTR_G_VTX_OTR_FILEPATH || opcode == OTR_G_SETTIMG_OTR_FILEPATH ||
            opcode == OTR_G_DL_OTR_FILEPATH || opcode == OTR_G_PUSHCD || opcode == OTR_G_MTX_OTR_FILEPATH ||
            opcode == OTR_G_COMBO_RM_PUSH) {
            uintptr_t w1 = (uintptr_t)cmd->words.w1;
            if (w1 < 0x10000
#if UINTPTR_MAX > 0xFFFFFFFFu
                // On 64-bit: filter kernel/sentinel addresses.
                || w1 > 0x0000FFFFFFFFFFFFull
#endif
            ) {
                gfx->mTriangleState.valid = false;
                gfx->mIndexedVertexMask = 0;
                ++g_exec_stack.currCmd();
                return;
            }
        }
        if (otrHandlers.invoke(opcode, &cmd, gfx)) {
            return;
        }
    } else if (rdpHandlers.contains(opcode)) {
        if (rdpHandlers.invoke(opcode, &cmd, gfx)) {
            return;
        }
    } else if (ucode_handler_index < ucode_handlers.size()) {
        if (ucode_handlers[ucode_handler_index]->contains(opcode)) {
            if (ucode_handlers[ucode_handler_index]->invoke(opcode, &cmd, gfx)) {
                return;
            }
        } else {
            gfx->mTriangleState.valid = false;
            gfx->mIndexedVertexMask = 0;
            SPDLOG_CRITICAL("Unhandled OP code: 0x{:X}, for loaded ucode: {}", (uint8_t)opcode,
                            (uint32_t)ucode_handler_index);
        }
    } else {
        gfx->mTriangleState.valid = false;
        gfx->mIndexedVertexMask = 0;
        SPDLOG_CRITICAL("Unhandled OP code: 0x{:X}, invalid ucode: {}", (uint8_t)opcode, (uint32_t)ucode_handler_index);
    }

    ++cmd;
}

void Interpreter::SpReset() {
    mFieldSkyMoon.Record(false, false);
    mWaterSky = {};
    mRoomHaze = false;
    mDynamicRain.ClearLamps();
    mFieldGrass.ResetScope();
    mFieldWater.Reset();
    mFieldWetness.Reset();
    mFieldFog.FrameReset();
    mFieldProbe.Start();
    mTriangleState.valid = false;
    mIndexedVertexMask = 0;
    mTriangleStateReuseAllowed = false;
    mModelOpacity.clear();
    mModelTint.clear();
    mHydromancerMode = 0;
    mPendingFormFrame = {};
    mFormFrame = {};
    mSpiritualStoneCaustics = false;
    mMedallionEyeStream=0;
    mMedallionEyeCapture={};
    mMedallionEyeRead=mMedallionEyeWrite=0;
    RestoreShadowTextures(*mRdp);
    mRdp->toon = false;
    mRdp->toon_shadow = false;
    mRsp->toon_key_valid = false;
    mShadowVerts.clear();
    while (!mShaderStack.empty()) {
        mShaderStack.pop();
    }
    mRsp->modelview_matrix_stack_size = 1;
    mRsp->current_num_lights = 2;
    mRsp->lights_changed = true;
    mRsp->lookat[0].dir[0] = 0;
    mRsp->lookat[0].dir[1] = 127;
    mRsp->lookat[0].dir[2] = 0;
    mRsp->lookat[1].dir[0] = 127;
    mRsp->lookat[1].dir[1] = 0;
    mRsp->lookat[1].dir[2] = 0;
    CalculateNormalDir(&mRsp->lookat[0], mRsp->current_lookat_coeffs[0]);
    CalculateNormalDir(&mRsp->lookat[1], mRsp->current_lookat_coeffs[1]);
}

void Interpreter::RegisterFbTexture(const void* cpuAddr, int fbId) {
    mFbTextures[(uintptr_t)cpuAddr] = fbId;
}

void Interpreter::UnregisterFbTexture(const void* cpuAddr) {
    mFbTextures.erase((uintptr_t)cpuAddr);
}

void Interpreter::GetDimensions(uint32_t* width, uint32_t* height, int32_t* posX, int32_t* posY) {
    mWapi->GetDimensions(width, height, posX, posY);
}

void Interpreter::Init(class GfxWindowBackend* wapi, class GfxRenderingAPI* rapi, const char* game_name,
                       bool start_in_fullscreen, uint32_t width, uint32_t height, uint32_t posX, uint32_t posY) {
    MedallionField::Preload();
    mWapi = wapi;
    mRapi = rapi;
    mWapi->Init(game_name, rapi->GetName(), start_in_fullscreen, width, height, posX, posY);
    mRapi->Init();
    mRapi->UpdateFramebufferParameters(0, width, height, 1, false, true, true, true);
    mCurDimensions.internal_mul =
        Ship::Context::GetRawInstance()->GetConsoleVariables()->GetFloat(CVAR_INTERNAL_RESOLUTION, 1);
    mMsaaLevel = Ship::Context::GetRawInstance()->GetConsoleVariables()->GetInteger(CVAR_MSAA_VALUE, 1);

    mCurDimensions.width = width;
    mCurDimensions.height = height;

    mGameFb = mRapi->CreateFramebuffer();
    mGameFbMsaaResolved = mRapi->CreateFramebuffer();

    mNativeDimensions.width = SCREEN_WIDTH;
    mNativeDimensions.height = SCREEN_HEIGHT;

    for (int i = 0; i < MAX_SEGMENT_POINTERS; i++) {
        mSegmentPointers[i] = 0;
    }

    if (mTexUploadBuffer == nullptr) {
        // We cap texture max to 8k, because why would you need more?
        int max_tex_size = std::min(8192, mRapi->GetMaxTextureSize());
        mTexUploadBuffer = (uint8_t*)malloc(max_tex_size * max_tex_size * 4);
    }

    ucode_handler_index = UcodeHandlers::ucode_f3dex2;

    // Pre-allocate texture cache buckets to prevent rehash-induced iterator invalidation.
    mTextureCache.map.reserve(TEXTURE_CACHE_MAX_SIZE);
}

void Interpreter::Destroy() {
    // TODO: should also destroy rapi, and any other resources acquired in fast3d
    free(mTexUploadBuffer);
    mWapi->Destroy();

    // Texture cache and loaded textures store references to Resources which need to be unreferenced.
    TextureCacheClear();
    mRdp->texture_to_load.raw_tex_metadata.resource = nullptr;
    mRdp->loaded_texture[0].raw_tex_metadata.resource = nullptr;
    mRdp->loaded_texture[1].raw_tex_metadata.resource = nullptr;
}

GfxRenderingAPI* Interpreter::GetCurrentRenderingAPI() {
    return mRapi;
}

void Interpreter::SetGfxDebugger(std::shared_ptr<GfxDebugger> debugger) {
    mGfxDebugger = std::move(debugger);
}

std::shared_ptr<GfxDebugger> Interpreter::GetGfxDebugger() const {
    return mGfxDebugger;
}

void Interpreter::HandleWindowEvents() {
    mWapi->HandleEvents();
}

bool Interpreter::IsFrameReady() {
    return mWapi->IsFrameReady();
}

bool Interpreter::ViewportMatchesRendererResolution() {
#ifdef __APPLE__
    // Always treat the viewport as not matching the render resolution on mac
    // to avoid issues with retina scaling.
    return false;
#else
    if (mCurDimensions.width == mGameWindowViewport.width && mCurDimensions.height == mGameWindowViewport.height) {
        return true;
    }
    return false;
#endif
}

void Interpreter::StartFrame() {
    mWapi->GetDimensions(&mGfxCurrentWindowDimensions.width, &mGfxCurrentWindowDimensions.height, &mCurWindowPosX,
                         &mCurWindowPosY);
    if (mCurDimensions.height == 0) {
        // Avoid division by zero
        mCurDimensions.height = 1;
    }
    mCurDimensions.aspect_ratio = (float)mCurDimensions.width / (float)mCurDimensions.height;

    // Update the framebuffer sizes when the viewport or native dimension changes
    if (mCurDimensions.width != mPrvDimensions.width || mCurDimensions.height != mPrvDimensions.height ||
        mNativeDimensions.width != mPrevNativeDimensions.width ||
        mNativeDimensions.height != mPrevNativeDimensions.height) {

        for (auto& fb : mFrameBuffers) {
            uint32_t width = fb.second.orig_width, height = fb.second.orig_height;
            if (fb.second.resize) {
                AdjustWidthHeightForScale(width, height, fb.second.native_width, fb.second.native_height);
            }
            if (width != fb.second.applied_width || height != fb.second.applied_height) {
                mRapi->UpdateFramebufferParameters(fb.first, width, height, 1, true, true, true, true);
                fb.second.applied_width = width;
                fb.second.applied_height = height;
            }
        }
    }

    mPrvDimensions = mCurDimensions;
    mPrevNativeDimensions = mNativeDimensions;
    if (!ViewportMatchesRendererResolution() || mMsaaLevel > 1) {
        mRendersToFb = true;
        if (!ViewportMatchesRendererResolution()) {
            mRapi->UpdateFramebufferParameters(mGameFb, mCurDimensions.width, mCurDimensions.height, mMsaaLevel, true,
                                               true, true, true);
        } else {
            // MSAA framebuffer needs to be resolved to an equally sized target when complete, which must therefore
            // match the window size
            mRapi->UpdateFramebufferParameters(mGameFb, mGfxCurrentWindowDimensions.width,
                                               mGfxCurrentWindowDimensions.height, mMsaaLevel, false, true, true, true);
        }
        if (mMsaaLevel > 1 && !ViewportMatchesRendererResolution()) {
            mRapi->UpdateFramebufferParameters(mGameFbMsaaResolved, mCurDimensions.width, mCurDimensions.height, 1,
                                               false, false, false, false);
        }
    } else {
        mRendersToFb = false;
    }

    mFbActive = false;
}

GfxExecStack g_exec_stack = {};

void Interpreter::RunGuiOnly() {
    SpReset();

    mGetPixelDepthPending.clear();
    mGetPixelDepthCached.clear();

    mRapi->UpdateFramebufferParameters(0, mGfxCurrentWindowDimensions.width, mGfxCurrentWindowDimensions.height, 1,
                                       false, true, true, !mRendersToFb);
    mRapi->StartFrame();
    mRapi->StartDrawToFramebuffer(mRendersToFb ? mGameFb : 0, (float)mCurDimensions.height / mNativeDimensions.height);
    mRapi->ClearFramebuffer(true, true);
    mRdp->viewport_or_scissor_changed = true;
    mRenderingState.viewport = {};
    mRenderingState.scissor = {};

    Flush();
    mGfxFrameBuffer = 0;

    if (mRendersToFb) {
        mRapi->StartDrawToFramebuffer(0, 1);
        mRapi->ClearFramebuffer(true, true);
        if (mMsaaLevel > 1) {
            if (!ViewportMatchesRendererResolution()) {
                mRapi->ResolveMSAAColorBuffer(mGameFbMsaaResolved, mGameFb);
                mGfxFrameBuffer = (uintptr_t)mRapi->GetFramebufferTextureId(mGameFbMsaaResolved);
            } else {
                mRapi->ResolveMSAAColorBuffer(0, mGameFb);
            }
        } else {
            mGfxFrameBuffer = (uintptr_t)mRapi->GetFramebufferTextureId(mGameFb);
        }
    } else if (mFbActive) {
        // Failsafe reset to main framebuffer to prevent softlocking the renderer
        mFbActive = 0;
        mRapi->StartDrawToFramebuffer(0, 1);

        assert(0 && "active framebuffer was never reset back to original");
    }
}

void Interpreter::Run(Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtx_replacements,
                      std::span<const VertexInterpolationRange> vertexInterpolation) {
    SetIndexedTrianglesEnabled(Ship::Context::GetRawInstance()->GetConsoleVariables()->GetInteger(
        "gEnhancements.IndexedTriangles", 0) != 0);
    mPreludeMaterialBindingReuseEnabled = Ship::Context::GetRawInstance()->GetConsoleVariables()->GetInteger(
        "gEnhancements.PreludeMaterialBindingReuse", 0) != 0;
    std::fill(std::begin(mPreludeMaterialBoundResources), std::end(mPreludeMaterialBoundResources), nullptr);
    const bool sampled = mRenderCost.BeginFrame(mCollectRenderCosts, mCollectRenderCosts ? RenderCostNow() : 0, mRenderCostEveryFrame);
    if (sampled) {
        mRenderCost.SetPass(mRendersToFb ? mGameFb : 0);
        auto& report = mRenderCost.MutableReport();
        report.attemptId = mDiagnosticFrameId;
        report.altRenderLookup = mAltRenderLookup;
        report.backend = mRapi->GetName();
        report.gameTick = mGameTick;
        report.interpolationIndex = mInterpolationIndex;
        report.interpolationT = mInterpolationT;
        report.renderWidth = mCurDimensions.width;
        report.renderHeight = mCurDimensions.height;
        report.windowWidth = mGfxCurrentWindowDimensions.width;
        report.windowHeight = mGfxCurrentWindowDimensions.height;
        report.msaa = mMsaaLevel;
    }
    {
        RenderCostScope timing(sampled ? &mRenderCost.MutableReport().framebufferSetup : nullptr);
        SpReset();

    mGetPixelDepthPending.clear();
    mGetPixelDepthCached.clear();

    mCurMtxReplacements = &mtx_replacements;

        mRapi->UpdateFramebufferParameters(0, mGfxCurrentWindowDimensions.width, mGfxCurrentWindowDimensions.height, 1,
                                           false, true, true, !mRendersToFb);
        mRapi->StartFrame();
        mRapi->StartDrawToFramebuffer(mRendersToFb ? mGameFb : 0,
                                      (float)mCurDimensions.height / mNativeDimensions.height);
        mRapi->ClearFramebuffer(true, true);
        mRdp->viewport_or_scissor_changed = true;
        mRenderingState.viewport = {};
        mRenderingState.scissor = {};
    }

    mVertexInterpolation = vertexInterpolation;
    auto dbg = mGfxDebugger;
    g_exec_stack.start((F3DGfx*)commands);
    while (!g_exec_stack.cmd_stack.empty()) {
        auto cmd = g_exec_stack.cmd_stack.top();

        if (dbg->IsDebugging()) {
            g_exec_stack.gfx_path.push_back(cmd);
            if (dbg->HasBreakPoint(g_exec_stack.gfx_path)) {
                // On a breakpoint with the active framebuffer still set, we need to reset back to prevent
                // soft locking the renderer
                if (mFbActive) {
                    mFbActive = 0;
                    mRapi->StartDrawToFramebuffer(mRendersToFb ? mGameFb : 0, 1);
                }

                break;
            }
            g_exec_stack.gfx_path.pop_back();
        }
        if (sampled) {
            mRenderCost.SyncDepth(g_exec_stack.cmd_stack.size());
            mRenderCost.EnterCommand(cmd);
            const int8_t opcode = static_cast<int8_t>(cmd->words.w0 >> 24);
            const auto ucode = ucode_handler_index;
            if (opcode == OTR_G_MARKER) {
                const uint64_t hash =
                    (static_cast<uint64_t>((cmd + 1)->words.w0) << 32) | static_cast<uint32_t>((cmd + 1)->words.w1);
                const auto* path = ActiveResMgr()->GetArchiveManager()->HashToString(hash);
                mRenderCost.SetResource(path ? *path : "<unresolved-marker>");
            }
            // Resolve diagnostic names outside the handler clock. Table strings
            // have static lifetime; no game-resource pointers enter the report.
            const char* name = "<unknown>";
            if (opcode == F3DEX2_G_LOAD_UCODE) {
                name = "G_LOAD_UCODE";
            } else if (otrHandlers.contains(opcode)) {
                name = otrHandlers.at(opcode).first;
            } else if (rdpHandlers.contains(opcode)) {
                name = rdpHandlers.at(opcode).first;
            } else if (ucode < ucode_handlers.size() && ucode_handlers[ucode]->contains(opcode)) {
                name = ucode_handlers[ucode]->at(opcode).first;
            }
            mRenderCost.SetPass(mFbActive && mActiveFrameBuffer != mFrameBuffers.end()
                                    ? mActiveFrameBuffer->first : (mRendersToFb ? mGameFb : 0));
            mRenderCost.BeginCommand();
            const uint64_t start = RenderCostNow();
            gfx_step(this);
            mRenderCost.AddCommand(static_cast<uint8_t>(ucode), static_cast<uint8_t>(opcode), name,
                                   RenderCostNow() - start);
        } else {
            gfx_step(this);
        }
    }

    {
        RenderCostScope timing(sampled ? &mRenderCost.MutableReport().framebufferFinish : nullptr);
        if (sampled) {
            mRenderCost.SetPass(mFbActive && mActiveFrameBuffer != mFrameBuffers.end()
                                    ? mActiveFrameBuffer->first : (mRendersToFb ? mGameFb : 0));
        }
        Flush();
        mGfxFrameBuffer = 0;
        currentDir = std::stack<std::string>();

        if (mRendersToFb) {
            mRapi->StartDrawToFramebuffer(0, 1);
            mRapi->ClearFramebuffer(true, true);
            if (mMsaaLevel > 1) {
                if (!ViewportMatchesRendererResolution()) {
                    mRapi->ResolveMSAAColorBuffer(mGameFbMsaaResolved, mGameFb);
                    mGfxFrameBuffer = (uintptr_t)mRapi->GetFramebufferTextureId(mGameFbMsaaResolved);
                } else {
                    mRapi->ResolveMSAAColorBuffer(0, mGameFb);
                }
            } else {
                mGfxFrameBuffer = (uintptr_t)mRapi->GetFramebufferTextureId(mGameFb);
            }
        } else if (mFbActive) {
            // Failsafe reset to main framebuffer to prevent softlocking the renderer
            mFbActive = 0;
            mRapi->StartDrawToFramebuffer(0, 1);

            assert(0 && "active framebuffer was never reset back to original");
        }
    }
    if (sampled) {
        auto& report = mRenderCost.MutableReport();
        report.cacheEntries = mTextureCache.map.size();
        report.cacheClearsTotal = mDiagnosticCacheClears;
        report.cacheDeletesTotal = mDiagnosticCacheDeletes;
        mRenderCost.EndFrame(RenderCostNow());
    }
    mVertexInterpolation = {};
}

void Interpreter::EndFrame() {
    mRapi->EndFrame();
    mWapi->SwapBuffersBegin();
    mRapi->FinishRender();
    mWapi->SwapBuffersEnd();
    auto& test = mFieldProbe;
    if ((test.mode || test.previous) &&
        test.Finish(RenderCostNow(), mCurDimensions.width, mCurDimensions.height, mMsaaLevel)) {
        SPDLOG_INFO("[FieldPerf] {} {}x{} msaa={} density={} distance={} water={} frames={} "
                    "scene={} grass_drawn={} water_drawn={} fps={:.2f} median_ms={:.3f} p95_ms={:.3f}",
                    mRapi->GetName(), test.width, test.height, test.samples, (test.mode >> 2) & 3,
                    (test.mode >> 4) & 31, test.mode & 3, test.Window, test.mode >> 16, test.grassFrames, test.waterFrames,
                    test.fps, test.median, test.p95);
        SPDLOG_INFO("[FieldPerf CPU/submit] wet_enabled={} grass_ms={:.3f} grass_tris={:.1f} "
                    "water_ms={:.3f} water_calls={:.1f} wet_ms={:.3f} wet_calls={:.1f} wet_tris={:.1f}",
                    bool(test.mode & 1024u), test.CpuMS(0), test.Triangles(0), test.CpuMS(1), test.Calls(1),
                    test.CpuMS(2), test.Calls(2), test.Triangles(2));
        SPDLOG_INFO("[FieldPerf CPU/submit] fog_ms={:.3f} fog_calls={:.1f} rain_ms={:.3f} "
                    "rain_tris={:.1f} lens_runoff_ms={:.3f} lens_runoff_tris={:.1f}",
                    test.CpuMS(3), test.Calls(3), test.CpuMS(4), test.Triangles(4),
                    test.CpuMS(5), test.Triangles(5));
    }
}

void gfx_set_target_ucode(UcodeHandlers ucode) {
    ucode_handler_index = ucode;
}

int Interpreter::GetTargetFps() {
    return mWapi->GetTargetFps();
}

void Interpreter::SetTargetFps(int fps) {
    mWapi->SetTargetFps(fps);
}

void Interpreter::SetMaxFrameLatency(int latency) {
    mWapi->SetMaxFrameLatency(latency);
}

int Interpreter::CreateFrameBuffer(uint32_t width, uint32_t height, uint32_t native_width, uint32_t native_height,
                                   uint8_t resize, bool forceFixedAspect) {
    uint32_t orig_width = width, orig_height = height;
    if (resize) {
        AdjustWidthHeightForScale(width, height, native_width, native_height);
    }

    int fb = mRapi->CreateFramebuffer();
    mRapi->UpdateFramebufferParameters(fb, width, height, 1, true, true, true, true);

    mFrameBuffers[fb] = {
        orig_width, orig_height, width, height, native_width, native_height, static_cast<bool>(resize), forceFixedAspect
    };
    return fb;
}

void Interpreter::SetFrameBuffer(int fb, float noiseScale) {
    mRapi->StartDrawToFramebuffer(fb, noiseScale);
    mRapi->ClearFramebuffer(false, true);
}

void Interpreter::CopyFrameBuffer(int fb_dst_id, int fb_src_id, bool copyOnce, bool* hasCopiedPtr) {
    // Do not copy again if we have already copied before
    if (copyOnce && hasCopiedPtr != nullptr && *hasCopiedPtr) {
        return;
    }

    if (fb_src_id == 0 && mRendersToFb) {
        // read from the framebuffer we've been rendering to
        fb_src_id = mGameFb;
    }

    int srcX0, srcY0, srcX1, srcY1;
    int dstX0, dstY0, dstX1, dstY1;

    // When rendering to the main window buffer or MSAA is enabled with a buffer size equal to the view port,
    // then the source coordinates must account for any docked ImGui elements
    if (fb_src_id == 0 || (mMsaaLevel > 1 && mCurDimensions.width == mGameWindowViewport.width &&
                           mCurDimensions.height == mGameWindowViewport.height)) {
        srcX0 = mGameWindowViewport.x;
        srcY0 = mGameWindowViewport.y;
        srcX1 = mGameWindowViewport.x + mGameWindowViewport.width;
        srcY1 = mGameWindowViewport.y + mGameWindowViewport.height;
    } else {
        srcX0 = 0;
        srcY0 = 0;
        srcX1 = mCurDimensions.width;
        srcY1 = mCurDimensions.height;
    }

    dstX0 = 0;
    dstY0 = 0;
    dstX1 = mCurDimensions.width;
    dstY1 = mCurDimensions.height;

    mRapi->CopyFramebuffer(fb_dst_id, fb_src_id, srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1);

    // Set the copied pointer if we have one
    if (hasCopiedPtr != nullptr) {
        *hasCopiedPtr = true;
    }
}

void Interpreter::ResetFrameBuffer() {
    mRapi->StartDrawToFramebuffer(0, (float)mCurDimensions.height / mNativeDimensions.height);
}

void Interpreter::AdjustPixelDepthCoordinates(float& x, float& y) {
    x = x * RATIO_X(mActiveFrameBuffer, mCurDimensions) -
        (mNativeDimensions.width * RATIO_X(mActiveFrameBuffer, mCurDimensions) - mCurDimensions.width) / 2;
    y *= RATIO_Y(mActiveFrameBuffer, mCurDimensions);
    if (!mRendersToFb || (mMsaaLevel > 1 && mCurDimensions.width == mGameWindowViewport.width &&
                          mCurDimensions.height == mGameWindowViewport.height)) {
        x += mGameWindowViewport.x;
        y += mGfxCurrentWindowDimensions.height - (mGameWindowViewport.y + mGameWindowViewport.height);
    }
}

void Interpreter::GetPixelDepthPrepare(float x, float y) {
    AdjustPixelDepthCoordinates(x, y);
    mGetPixelDepthPending.emplace(x, y);
}

uint16_t Interpreter::GetPixelDepth(float x, float y) {
    AdjustPixelDepthCoordinates(x, y);

    if (auto it = mGetPixelDepthCached.find(std::make_pair(x, y)); it != mGetPixelDepthCached.end()) {
        return it->second;
    }

    mGetPixelDepthPending.emplace(x, y);

    std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff> res =
        mRapi->GetPixelDepth(mRendersToFb ? mGameFb : 0, mGetPixelDepthPending);
    mGetPixelDepthCached.merge(res);
    mGetPixelDepthPending.clear();

    return mGetPixelDepthCached.find(std::make_pair(x, y))->second;
}

void gfx_push_current_dir(char* path) {
    if (gfx_check_image_signature(path) == 1)
        path = &path[7];

    currentDir.push(GetPathWithoutFileName(path));
}

int32_t gfx_check_image_signature(const char* imgData) {
    uintptr_t i = (uintptr_t)(imgData);

    if ((i & 1) == 1) {
        return 0;
    }

    // Filter addresses that are obviously not valid string pointers before
    // attempting to dereference for the "__OTR__" check.
    if (i == 0 || i < 0x10000) {
        return 0;
    }
#if UINTPTR_MAX > 0xFFFFFFFFu
    // On 64-bit: filter kernel/sentinel addresses. Upper bound covers all
    // user-space layouts (x86_64 47-bit canonical, ARM64 48-bit VA, etc.).
    if (i > 0x0000FFFFFFFFFFFFull) {
        return 0;
    }
    // A raw N64 KSEG address is not a host C string. The grotto-return
    // crash passed 0x80000000 to strncmp from G_REGBLENDEDTEX.
    // Keep legitimately mapped low module addresses on 64-bit hosts.
    if (i >= 0x80000000ull && i <= 0xFFFFFFFFull) {
#ifdef _WIN32
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(imgData, &info, sizeof(info)) || info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
            !(info.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                              PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) ||
            i - reinterpret_cast<uintptr_t>(info.BaseAddress) > info.RegionSize ||
            info.RegionSize - (i - reinterpret_cast<uintptr_t>(info.BaseAddress)) < 7) {
            return 0;
        }
#else
        Dl_info info{};
        if (!dladdr(imgData, &info)) {
            return 0;
        }
#endif
    }
#endif

    return ActiveResMgr()->OtrSignatureCheck(imgData);
}

void Interpreter::RegisterBlendedTexture(const char* name, uint8_t* mask, uint8_t* replacement) {
    if (gfx_check_image_signature(name)) {
        name += 7;
    }

    if (gfx_check_image_signature(reinterpret_cast<char*>(replacement))) {
        Fast::Texture* tex = std::static_pointer_cast<Fast::Texture>(
                                 ActiveResMgr()->LoadResourceProcess(
                                     reinterpret_cast<char*>(replacement)))
                                 .get();

        replacement = tex->ImageData;
    }

    mMaskedTextures[name] = MaskedTextureEntry{ mask, replacement };
}

void Interpreter::UnregisterBlendedTexture(const char* name) {
    if (gfx_check_image_signature(name)) {
        name += 7;
    }

    mMaskedTextures.erase(name);
}

// New getters and setters
void Interpreter::SetNativeDimensions(float width, float height) {
    mNativeDimensions.width = width;
    mNativeDimensions.height = height;
}

void Interpreter::SetResolutionMultiplier(float multiplier) {
    mCurDimensions.internal_mul = multiplier;
}

void Interpreter::SetMsaaLevel(uint32_t level) {
    mMsaaLevel = level;
}

void Interpreter::GetCurDimensions(uint32_t* width, uint32_t* height) {
    *width = mCurDimensions.width;
    *height = mCurDimensions.height;
}

} // namespace Fast

void gfx_cc_get_features(uint64_t shader_id0, uint64_t shader_id1, struct CCFeatures* cc_features) {
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 2; j++) {
            for (int k = 0; k < 4; k++) {
                cc_features->c[i][j][k] = shader_id0 >> i * 32 + j * 16 + k * 4 & 0xf;
            }
        }
    }

    cc_features->opt_alpha = (shader_id1 & SHADER_OPT(ALPHA)) != 0;
    cc_features->opt_fog = (shader_id1 & SHADER_OPT(FOG)) != 0;
    cc_features->opt_texture_edge = (shader_id1 & SHADER_OPT(TEXTURE_EDGE)) != 0;
    cc_features->opt_noise = (shader_id1 & SHADER_OPT(NOISE)) != 0;
    cc_features->opt_2cyc = (shader_id1 & SHADER_OPT(_2CYC)) != 0;
    cc_features->opt_alpha_threshold = (shader_id1 & SHADER_OPT(ALPHA_THRESHOLD)) != 0;
    cc_features->opt_invisible = (shader_id1 & SHADER_OPT(INVISIBLE)) != 0;
    cc_features->opt_grayscale = (shader_id1 & SHADER_OPT(GRAYSCALE)) != 0;
    cc_features->opt_prim_depth = (shader_id1 & SHADER_OPT(PRIM_DEPTH)) != 0;
    cc_features->opt_toon = (shader_id1 & SHADER_OPT(TOON)) != 0; // SOH [Enhancement] toon lighting
    cc_features->opt_model_opacity = (shader_id1 & SHADER_OPT(MODEL_OPACITY)) != 0;
    cc_features->opt_shadow_eye = (shader_id1 & SHADER_OPT(SHADOW_EYE)) != 0;
    cc_features->opt_shadow_iris_alpha = (shader_id1 & SHADER_OPT(SHADOW_IRIS_ALPHA)) != 0;
    cc_features->opt_shadow_eye_aperture = (shader_id1 & SHADER_OPT(SHADOW_EYE_APERTURE)) != 0;
    cc_features->opt_shadow_surface = (shader_id1 & SHADER_OPT(SHADOW_SURFACE)) != 0;
    cc_features->opt_shadow_hair = (shader_id1 & SHADER_OPT(SHADOW_HAIR)) != 0;
    cc_features->opt_shadow_hair_mask = (shader_id1 & SHADER_OPT(SHADOW_HAIR_MASK)) != 0;
    cc_features->opt_shadow_eye_cutout = (shader_id1 & SHADER_OPT(SHADOW_EYE_CUTOUT)) != 0;
    cc_features->opt_hydromancer = (shader_id1 & SHADER_OPT(HYDROMANCER)) != 0;
    cc_features->opt_hydromancer_eye = (shader_id1 & SHADER_OPT(HYDROMANCER_EYE)) != 0;
    cc_features->opt_luminary = (shader_id1 & SHADER_OPT(LUMINARY)) != 0;
    cc_features->opt_luminary_eye = (shader_id1 & SHADER_OPT(LUMINARY_EYE)) != 0;
    cc_features->opt_soulweaver = (shader_id1 & SHADER_OPT(SOULWEAVER)) != 0;
    cc_features->opt_soulweaver_echo = (shader_id1 & SHADER_OPT(SOULWEAVER_ECHO)) != 0;
    cc_features->opt_soulweaver_eye = (shader_id1 & SHADER_OPT(SOULWEAVER_EYE)) != 0;
    cc_features->opt_zephyr = (shader_id1 & SHADER_OPT(ZEPHYR)) != 0;
    cc_features->opt_zephyr_eye = (shader_id1 & SHADER_OPT(ZEPHYR_EYE)) != 0;
    cc_features->opt_nightstalker = (shader_id1 & SHADER_OPT(NIGHTSTALKER)) != 0;
    cc_features->opt_nightstalker_eye = (shader_id1 & SHADER_OPT(NIGHTSTALKER_EYE)) != 0;
    cc_features->opt_nightstalker_hair = (shader_id1 & SHADER_OPT(NIGHTSTALKER_HAIR)) != 0;
    cc_features->opt_nightstalker_hair_mask = (shader_id1 & SHADER_OPT(NIGHTSTALKER_HAIR_MASK)) != 0;
    cc_features->opt_nightstalker_veil = (shader_id1 & SHADER_OPT(NIGHTSTALKER_VEIL)) != 0;
    cc_features->opt_nightstalker_blink = (shader_id1 & SHADER_OPT(NIGHTSTALKER_BLINK)) != 0;
    cc_features->opt_pyreborn = (shader_id1 & SHADER_OPT(PYREBORN)) != 0;
    cc_features->opt_pyreborn_eye = (shader_id1 & SHADER_OPT(PYREBORN_EYE)) != 0;
    cc_features->opt_pyreborn_hair = (shader_id1 & SHADER_OPT(PYREBORN_HAIR)) != 0;
    cc_features->opt_pyreborn_hair_mask = (shader_id1 & SHADER_OPT(PYREBORN_HAIR_MASK)) != 0;
    cc_features->opt_spiritual_caustic = (shader_id1 & SHADER_OPT(SPIRITUAL_CAUSTIC)) != 0;

    cc_features->clamp[0][0] = shader_id1 & SHADER_OPT(TEXEL0_CLAMP_S);
    cc_features->clamp[0][1] = shader_id1 & SHADER_OPT(TEXEL0_CLAMP_T);
    cc_features->clamp[1][0] = shader_id1 & SHADER_OPT(TEXEL1_CLAMP_S);
    cc_features->clamp[1][1] = shader_id1 & SHADER_OPT(TEXEL1_CLAMP_T);

    cc_features->usedTextures[0] = false;
    cc_features->usedTextures[1] = false;
    cc_features->used_masks[0] = false;
    cc_features->used_masks[1] = false;
    cc_features->used_blend[0] = false;
    cc_features->used_blend[1] = false;
    cc_features->numInputs = 0;

    for (int c = 0; c < 2; c++) {
        for (int i = 0; i < 2; i++) {
            for (int j = 0; j < 4; j++) {
                if (cc_features->c[c][i][j] >= SHADER_INPUT_1 && cc_features->c[c][i][j] <= SHADER_INPUT_7) {
                    if (cc_features->c[c][i][j] > cc_features->numInputs) {
                        cc_features->numInputs = cc_features->c[c][i][j];
                    }
                }
                if (cc_features->c[c][i][j] == SHADER_TEXEL0 || cc_features->c[c][i][j] == SHADER_TEXEL0A) {
                    cc_features->usedTextures[0] = true;
                    if (cc_features->opt_2cyc) {
                        cc_features->usedTextures[1] = true;
                    }
                }
                if (cc_features->c[c][i][j] == SHADER_TEXEL1 || cc_features->c[c][i][j] == SHADER_TEXEL1A) {
                    cc_features->usedTextures[1] = true;
                    if (cc_features->opt_2cyc) {
                        cc_features->usedTextures[0] = true;
                    }
                }
            }
        }
    }

    for (int c = 0; c < 2; c++) {
        cc_features->do_single[c][0] = cc_features->c[c][0][2] == SHADER_0;
        cc_features->do_single[c][1] = cc_features->c[c][1][2] == SHADER_0;
        cc_features->do_multiply[c][0] = cc_features->c[c][0][1] == SHADER_0 && cc_features->c[c][0][3] == SHADER_0;
        cc_features->do_multiply[c][1] = cc_features->c[c][1][1] == SHADER_0 && cc_features->c[c][1][3] == SHADER_0;
        cc_features->do_mix[c][0] = cc_features->c[c][0][1] == cc_features->c[c][0][3];
        cc_features->do_mix[c][1] = cc_features->c[c][1][1] == cc_features->c[c][1][3];
        cc_features->color_alpha_same[c] = (shader_id0 >> c * 32 & 0xffff) == (shader_id0 >> c * 32 + 16 & 0xffff);
    }

    if (cc_features->usedTextures[0] && shader_id1 & SHADER_OPT(TEXEL0_MASK)) {
        cc_features->used_masks[0] = true;
    }
    if (cc_features->usedTextures[1] && shader_id1 & SHADER_OPT(TEXEL1_MASK)) {
        cc_features->used_masks[1] = true;
    }

    if (cc_features->usedTextures[0] && shader_id1 & SHADER_OPT(TEXEL0_BLEND)) {
        cc_features->used_blend[0] = true;
    }
    if (cc_features->usedTextures[1] && shader_id1 & SHADER_OPT(TEXEL1_BLEND)) {
        cc_features->used_blend[1] = true;
    }

    cc_features->shader_id = Fast::ShaderIdUnmask(shader_id1);
}

extern "C" int gfx_create_framebuffer(uint32_t width, uint32_t height, uint32_t native_width, uint32_t native_height,
                                      uint8_t resize, bool forceFixedAspect) {
    return Fast::mInstance.lock().get()->CreateFrameBuffer(width, height, native_width, native_height, resize,
                                                           forceFixedAspect);
}

extern "C" void gfx_texture_cache_clear() {
    Fast::mInstance.lock().get()->TextureCacheClear();
}

extern "C" void gfx_shader_cache_clear() {
    auto instance = Fast::mInstance.lock().get();
    instance->mColorCombinerPool.clear();
    instance->mPrevCombiner = Fast::mInstance.lock().get()->mColorCombinerPool.end();
    instance->mRenderingState.mShaderProgram = nullptr;
    instance->mRapi->ClearShaderCache();
}

extern "C" void gfx_register_fb_texture(const void* cpuAddr, int fbId) {
    Fast::mInstance.lock().get()->RegisterFbTexture(cpuAddr, fbId);
}

extern "C" void gfx_unregister_fb_texture(const void* cpuAddr) {
    Fast::mInstance.lock().get()->UnregisterFbTexture(cpuAddr);
}
