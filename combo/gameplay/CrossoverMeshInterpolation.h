#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

union Vtx;

typedef enum {
    CROSSOVER_MESH_PIKACHU,
    CROSSOVER_MESH_MARIO,
    CROSSOVER_MESH_WOLF_LINK,
    CROSSOVER_MESH_BANJO,
} CrossoverMeshKind;

typedef struct {
    const void* player;
    uint32_t tick;
    int32_t scene;
    int32_t room;
    float origin[3];
    uint64_t geometryKey;
} CrossoverMeshPose;

void FrameInterpolation_RecordCrossoverMesh(CrossoverMeshKind kind, const CrossoverMeshPose* pose,
                                            const union Vtx* vertices, size_t count);

#ifdef __cplusplus
}

namespace Combo {
inline constexpr char kTransformationInterpolationCvar[] = "gSettings.InterpolateTransformationForms";
inline constexpr char kTransformationInterpolationLabel[] = "Interpolate Transformation Forms";
inline constexpr char kTransformationInterpolationTooltip[] =
    "Smooth Pikachu, Mario, Wolf Link, and Banjo when Current FPS is above 20.";
} // namespace Combo
#endif
