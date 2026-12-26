#pragma once
// Review-only model: precipitation accumulates a water film; drying is slower
// than wetting. This material has not been wired to the game renderer.
namespace WetnessReview {
using Fast::FieldGrass::V;
using Fast::FieldGrass::Sat;
using Fast::FieldGrass::Smooth;
using Fast::FieldGrass::Mix;

struct Film {
    float amount=0.f;
    void Step(float seconds,float rain,bool paused=false) {
        if (paused || !std::isfinite(seconds) || seconds<=0) return;
        rain=Sat(rain);
        const float rate=rain>0.f ? rain/9.f : 1.f/48.f;
        const float target=rain>0.f ? 1.f : 0.f;
        amount+=(target-amount)*(1.f-std::exp(-seconds*rate));
    }
};

inline V Shade(V dry,float wet,float absorbency,float normalFacing,float poolMask,float micro) {
    wet=Sat(wet);
    const float pooled=Smooth((wet-.55f)/.45f)*Sat(poolMask);
    // Porous surfaces absorb water and retain their texture. A pooled area
    // has a smoother film and a stronger angle-dependent sky reflection.
    V diffuse=dry*(1.f-wet*(.15f+.31f*absorbency));
    const float F=.022f+.978f*std::pow(1.f-Sat(normalFacing),5.f);
    // Review-only reflection proxy: a broad sky patch on the film.
    // A game pass must sample the actual sky/environment with the appropriate normal.
    const float film=wet*(F*(.28f+.72f*pooled)+.40f*pooled*(.68f+.32f*micro));
    const V sky=V{.66f,.76f,.83f}*(.79f+.21f*micro);
    V result=Mix(diffuse,sky,Sat(film));
    const float glint=pooled*.12f*std::pow(Sat(micro),5.f)*(1.f-.55f*Sat(normalFacing));
    return result+V{.82f,.9f,.95f}*glint;
}
}
