#include "bk_mesh.h"

#include <math.h>

bool BanjoRoll_MeasureContacts(const BkModel* model, const BkMatrix* poses, uint32_t samples, float* contacts) {
    int16_t selectors[BK_SELECTOR_COUNT] = { 0 };
    for (unsigned index = 0x12; index <= 0x29; ++index) {
        selectors[index] = 1;
    }
    BkMesh mesh = { 0 };
    for (uint32_t sample = 0; sample < samples; ++sample) {
        BkMesh_Build(&mesh, model, poses + sample * model->boneCount, selectors);
        float lowest = INFINITY;
        for (uint32_t face = 0; face < mesh.triangleCount; ++face) {
            for (unsigned corner = 0; corner < 3; ++corner) {
                lowest = fminf(lowest, mesh.triangles[face].corners[corner].position[1]);
            }
        }
        if (!isfinite(lowest)) {
            BkMesh_Free(&mesh);
            return false;
        }
        contacts[sample] = lowest;
    }
    BkMesh_Free(&mesh);
    return true;
}
