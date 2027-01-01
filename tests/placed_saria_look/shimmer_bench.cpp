// Standalone CPU generation of the existing ForestGiParticles::Saria output.
// No timings in game, no renderer submission, no loaded model.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>
#include "combo/actors/ForestGiParticles.h"

int main() {
    using Clock=std::chrono::steady_clock;
    std::vector<double> times;
    times.reserve(5000);
    size_t checksum=0;
    for(int i=-500;i<5000;++i) {
        const float theta=0.008f * float(i);
        const NeiGi::Basis basis{{std::cos(theta),0,std::sin(theta)},{0,1,0},{-std::sin(theta),0,std::cos(theta)}};
        auto begin=Clock::now();
        const auto mesh=ForestGiParticles::Saria(static_cast<uint32_t>(i+500),true,basis);
        // Prevent the compiler from discarding any unobserved mesh writes.
        asm volatile("" : : "g"(&mesh) : "memory");
        auto end=Clock::now();
        if(mesh.count!=720)return 1;
        checksum+=mesh.vertices[(i+500)%mesh.count].rgb;
        if(i>=0)times.push_back(std::chrono::duration<double,std::micro>(end-begin).count());
    }
    std::sort(times.begin(),times.end());
    std::printf("samples=%zu vertices=%d triangles=%d effect_vertex_bytes=%zu mesh_bytes=%zu p50_us=%.3f p95_us=%.3f checksum=%zu\n",
    times.size(),720,240,sizeof(NeiGi::EffectVertex),sizeof(NeiGi::Mesh),times[times.size()/2],times[times.size()*95/100],checksum);
}
