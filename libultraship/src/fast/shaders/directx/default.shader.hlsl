@prism(type='hlsl', name='Fast3D HLSL Shader', version='1.0.0', description='Ported shader to prism', author='Emill & Prism Team')

@if(o_root_signature)
    @if(o_textures[0])
        #define RS "RootFlags(ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT | DENY_VERTEX_SHADER_ROOT_ACCESS), CBV(b0, visibility = SHADER_VISIBILITY_PIXEL), DescriptorTable(SRV(t0), visibility = SHADER_VISIBILITY_PIXEL), DescriptorTable(Sampler(s0), visibility = SHADER_VISIBILITY_PIXEL)"
    @end
    @if(o_textures[1])
        #define RS "RootFlags(ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT | DENY_VERTEX_SHADER_ROOT_ACCESS), CBV(b0, visibility = SHADER_VISIBILITY_PIXEL), DescriptorTable(SRV(t1), visibility = SHADER_VISIBILITY_PIXEL), DescriptorTable(Sampler(s1), visibility = SHADER_VISIBILITY_PIXEL)"
    @end
@end

struct PSInput {
    float4 position : SV_POSITION;
@for(i in 0..2)
    @if(o_textures[i])
        float2 uv@{i} : TEXCOORD@{i};
        @{update_floats(2)}
        @for(j in 0..2)
            @if(o_clamp[i][j])
                @if(j == 0)
                    float texClampS@{i} : TEXCLAMPS@{i};
                @else
                    float texClampT@{i} : TEXCLAMPT@{i};
                @end
                @{update_floats(1)}
            @end
        @end
    @end
@end

@if(o_fog)
float4 fog : FOG;
@{update_floats(4)}
@end
@if(o_grayscale)
float4 grayscale : GRAYSCALE;
@{update_floats(4)}
@end
@if(o_toon)
float3 normal : NORMAL;
@{update_floats(3)}
@end
@if(o_medallion)
float3 formPosition : FORMPOSITION;
@{update_floats(3)}
@end

@for(i in 0..o_inputs)
    @if(o_alpha)
        float4 input@{i + 1} : INPUT@{i};
        @{update_floats(4)}
    @else
        float3 input@{i + 1} : INPUT@{i};
        @{update_floats(3)}
    @end
@end
};

@if(o_textures[0]) 
    Texture2D g_texture0 : register(t0);
    SamplerState g_sampler0 : register(s0);
@end
@if(o_textures[1]) 
    Texture2D g_texture1 : register(t1);
    SamplerState g_sampler1 : register(s1);
@end

@if(o_masks[0]) Texture2D g_textureMask0 : register(t2);
@if(o_masks[1]) Texture2D g_textureMask1 : register(t3);

@if(o_blend[0]) Texture2D g_textureBlend0 : register(t4);
@if(o_blend[1]) Texture2D g_textureBlend1 : register(t5);

@if(o_medallion)
Texture3D medallionField : register(t6);
SamplerState fieldSampler : register(s6);
    @if(o_hydromancer)
    Texture2D medallionScene : register(t7);
    SamplerState sceneSampler : register(s7);
    @end
@end


cbuffer PerFrameCB : register(b0) {
    uint noise_frame;
    float noise_scale;
    @if((o_shadow_eye && o_grayscale && o_textures[0]) || o_hydromancer || o_hydromancer_eye || o_luminary || o_luminary_eye || o_soulweaver || o_zephyr || o_nightstalker || o_pyreborn || o_spiritual_caustic)
    float shadow_eye_phase;
    @end
    @if(o_medallion)
    float medallion_seconds;
    @end
}

// SOH [Enhancement] Toon lighting. Its own cbuffer (b3; b2 is reserved for primitive depth) so
// PerFrameCB stays frame-global; only the toon pixel shader declares/reads it. Layout matches the
// PerToonCB C++ struct; each float3 followed by a float fills a 16-byte register per HLSL packing.
@if(o_toon && !o_hydromancer && !o_luminary && !o_soulweaver && !o_zephyr && !o_nightstalker && !o_pyreborn)
cbuffer PerToonCB : register(b3) {
    float3 toon_light_dir;
    float toon_ramp_center;
    float3 toon_light_color;
    float toon_ramp_softness;
    float3 toon_ambient;
    float toon_highlight_intensity;
    float toon_shadow_intensity;
    float toon_debug;
    float2 _toon_pad;
}
@end

@if(o_medallion)
// R3 SURFACE BEGIN
// Position is measured in player heights, with Z up and -Y forward.
#define MEDALLION_SAMPLE(at) medallionField.SampleLevel(fieldSampler, (at), 0.0)
float hi(float x) { return clamp(x, 0.0, 1.0); }
float sq(float x) { return x*x; }
float ridge(float x, float width) { return 1.0 / (1.0 + sq(x / width)); }
float3 livingSurface(float3 v, float3 n, float l, float t, float hair, float2 pixel) {
    n = dot(n,n) > 0.000001 ? normalize(n) : float3(0.,0.,1.);
    if(n.z<0.) n=-n;
    float edge=1.-min(n.z,1.);
    float rim=edge*edge;
    float k=hi(dot(n,normalize(float3(-.44,.68,.77))));
    float3 q=v;
    @if(o_hydromancer)
    // Flowing dielectric water, not emissive cellular edges. The two
    // stretched volumes advect downhill at different velocities; the finer
    // layer bends over the broad sheet, rather than outlining every cell.
    float3 stream=float3(.029,.012,.215);
    float3 broad=MEDALLION_SAMPLE(q*float3(1.75,1.75,.91)+t*stream).rgb-.5;
    float3 fine=MEDALLION_SAMPLE(q*float3(4.6,4.6,2.15)+broad*.23+t*float3(-.053,.029,.37)).rgb-.5;
    float wave=sin(q.z*34.+q.x*13.+q.y*7.+broad.x*6.2+t*3.6);
    float crossWave=sin(q.z*23.-q.x*17.+q.y*11.+broad.y*5.8+t*2.5);
    float3 slope=float3(broad.x*.89+fine.x*.59, broad.y*.93+fine.y*.61, broad.z*.33);
    slope.xy+=float2(wave*.091+crossWave*.051, crossWave*.095-wave*.065);
    // Perturb along the surface, so a crest changes reflection and
    // refraction together while the original body silhouette is unchanged.
    float3 wn=normalize(n+slope-n*dot(n,slope));
    float3 r=reflect(float3(0.,0.,-1.),wn);
    // R4 TRANSMISSION BEGIN
    float3 back = float3(.24,.32,.35);
    uint sceneWidth, sceneHeight;
    medallionScene.GetDimensions(sceneWidth, sceneHeight);
    float2 extent = float2(sceneWidth, sceneHeight);
    if (extent.x > 1.0) {
        float2 offset = (wn.xy*.032 + slope.xy*.041 + fine.yz*.024) * float2(extent.y / extent.x, -1.0);
        float2 sampleUV = clamp(pixel / extent - offset, .001, .999);
        back = medallionScene.SampleLevel(sceneSampler, sampleUV, 0.0).rgb;
    }
    // R4 TRANSMISSION END
    // Beer-like channel absorption over an approximate body path length.
    // Use scene contrast as transmitted light, preserving the appearance of
    // clear water in sun and dark interiors. No additive cyan rim.
    float facing=hi(wn.z);
    float depthWave=hi(.53+.24*wave+.16*crossWave+.36*broad.z);
    float travel=.35+.27*facing+.40*depthWave;
    float3 absorption=exp(-travel*float3(.98,.29,.21));
    float3 tint=float3(.044,.105,.112)*(1.-.27*l);
    float3 transmitted=back*absorption+tint*(.63+.37*facing);
    // Water's dielectric reflectance is near 2% at normal incidence and
    // rises at grazing angles. The reflection proxy is deliberately neutral
    // and broad, with tight white glints on individual moving crests.
    float fresnel=.021+.979*pow(1.-facing,5.);
    float sky=hi(.43+.56*r.y);
    float ribbon=exp(-sq((r.y-.36-.10*sin(r.x*5.))/ .19));
    float3 reflected=lerp(float3(.14,.24,.26),float3(.68,.76,.77),sky);
    reflected+=float3(.32,.34,.34)*ribbon;
    float key=pow(hi(dot(wn,normalize(float3(-.48,.63,.86)))),37.);
    float fill=pow(hi(dot(wn,normalize(float3(.66,.16,.91)))),71.);
    float glints=(key*.66+fill*.43)*(.79+.21*wave);
    // Soft internal caustic pools on the crests. No cell-distance channel
    // and no line network: the white water highlights must stay local.
    float focus=smoothstep(.42,.96,.50+.34*wave+.16*crossWave);
    float scatter=hi(.45+.23*wave+broad.y*.77+fine.z*.33);
    float fold=1.-smoothstep(.065,.29,abs(wave+.43*crossWave+.39*fine.z));
    float crest=fold*smoothstep(.14,.68,.50+.50*crossWave+broad.x*.42);
    float3 body=lerp(transmitted,reflected,fresnel);
    body+=float3(.075,.176,.193)*scatter*(1.-fresnel);
    body+=float3(.40,.55,.56)*focus*(.23+.25*facing)*(1.-fresnel);
    body+=float3(.52,.68,.69)*crest*(.13+.14*k)*(1.-fresnel);
    body+=float3(.87,.94,.98)*glints;
    return body;
    @end
    @if(o_luminary)
    // Threads of light growing from the heart, wrapping around the shoulders.
    float3 a=MEDALLION_SAMPLE(q*1.58-float3(0.,0.,.13*t)).rgb-.5;
    float3 d=q-float3(.0,-.067,.677);
    float pulse=.50+.50*sin(t*3.7-length(d)*35.+a.y*3.);
    float radius=length(d+a*.035);
    float corona=exp(-radius*17.)*(.7+.6*pulse);
    float4 threads=MEDALLION_SAMPLE(q*float3(4.3,4.1,1.75)+a*.21+.09*n-float3(.0,.05,.24)*t);
    float strand=ridge(threads.a,.052)*(.22+.95*pulse);
    float shimmer=ridge(sin(radius*40.+a.x*4.-3.6*t),.146)*threads.g;
    float illum=hi(.15+.60*k+.16*l+.38*a.z+.23*pulse+corona*.37-.28);
    float3 c=lerp(float3(.42,.136,.022),float3(1.,.735,.19),illum);
    c+=float3(.72,.67,.48)*(strand+shimmer*.7+rim*.88+corona*.92);
    c+=float3(1.,.84,.58)*(.48*pow(k,18.)+.18*sq(pulse));
    return c;
    @end
    @if(o_soulweaver)
    // Suspended curtains at different depths. Two colours shift in parallax.
    float3 a=MEDALLION_SAMPLE(q*1.64+float3(-.09,.035,-.097)*t).rgb-.5;
    float3 d=q+float3(n.xy*.032,0.);
    float4 b=MEDALLION_SAMPLE(d*float3(3.65,3.2,1.5)+a*.24-float3(.04,.0,.17)*t);
    float veil=sin(d.z*28.-d.x*22.+5.*a.x+t*3.2+2.*b.b);
    float arc=ridge(veil,.155)*(.25+b.r);
    float opal=hi(.50+.50*sin(q.z*13.+a.z*4.+t*1.94+n.x*2.3));
    float vapour=hi(1.8*b.g-.54+a.y);
    float3 c=lerp(float3(.15,.042,.31),float3(.47,.195,.58),opal);
    c+=float3(.30,.18,.41)*(k*.73+l*.22+vapour*.75);
    c+=lerp(float3(.17,.87,1.),float3(.95,.46,.86),opal)*(arc*.56+rim*.75+sq(vapour)*.35);
    c+=float3(.4,.76,1.)*ridge(b.a,.055)*hi(3.*a.z+.1);
    return c+float3(.5,.45,.67)*pow(k,21.);
    @end
    @if(o_zephyr)
    // Long wind ribbons on a helical path with a second fine trailing edge.
    float3 a=MEDALLION_SAMPLE(q*float3(1.1,1.6,2.2)+float3(.22,.035,-.25)*t).rgb-.5;
    float h=q.z+.56*q.x+.59*q.y+.055*sin(q.x*17.-t*2.6+q.z*7.2)+.09*a.x;
    float slope=sin(h*30.-t*5.1+n.y*1.2);
    float4 b=MEDALLION_SAMPLE(float3(q.x*.98,q.y*1.1,h*5.6)+float3(.45*t,0.,-.36*t)+a*.16);
    float wisps=ridge(slope+.12*b.r,.106)*(.50+.55*b.b);
    wisps*=smoothstep(.1,.61,b.g);
    wisps+=ridge(slope-.31,.074)*b.g*.60;
    float crosswind=sin(q.y*28.-q.z*16.+2.1*sin(q.x*23.-t*1.45)+t*2.9+a.z*3.);
    wisps+=ridge(crosswind,.16)*hi(1.4*b.b-.25);

    float gust=hi(.46+.24*slope+.18*crosswind+.64*a.y+.54*(b.r-.5));
    float3 c=lerp(float3(.018,.205,.172),float3(.42,.88,.61),hi(.16+.68*gust+.24*k+.17*l-.15));
    c+=float3(.74,1.,.86)*(.79*wisps+.62*rim+.22*sq(gust));
    return c;
    @end
    @if(o_nightstalker)
    // Rolling graphite smoke and sparse, short-lived red fissures.
    float3 a=MEDALLION_SAMPLE(q*float3(2.1,2.4,1.7)-float3(.02,.06,.22)*t).rgb-.5;
    float4 b=MEDALLION_SAMPLE(q*float3(4.8,4.1,3.)+.27*a-float3(-.04,.01,.44)*t);
    float smoke=hi(.44+1.17*a.z+.85*(b.b-.5));
    float coal=hi(2.7*smoke-1.85);
    float spark=ridge(b.a,.068)*coal;
    float3 c=float3(.027,.021,.048)+float3(.24,.22,.29)*(.23*l+.41*k+.65*smoke*smoke)+float3(.29,.22,.29)*rim;
    c+=float3(.94,.04,.075)*(spark+.135*coal);
    float3 ash=float3(.30,.28,.36)+float3(.51,.53,.55)*(.61*k+.59*smoke+.42*rim);
    return lerp(c,ash,hair);
    @end
    @if(o_pyreborn)
    // Advected heat rises in tapering plumes. Burning fronts border cooler crust.
    float3 a=MEDALLION_SAMPLE(q*float3(2.44,2.44,1.43)-float3(.0,.0,.236)*t).rgb-.5;
    float4 b=MEDALLION_SAMPLE(q*float3(5.3,5.5,2.4)+a*float3(.26,.26,.088)-float3(.01,.06,.57)*t);
    float flame=hi(.49+.93*a.x+.87*(b.r-.5)+.105*k+.125*rim+.11*l-.14+hair*.24);
    float veins=ridge(b.a,.075)*hi(.35+1.55*a.y+.72*(b.g-.5));
    float h=hi(flame+.38*veins);
    float3 c=lerp(float3(.118,.007,.015),float3(.83,.076,.008),smoothstep(.09,.52,h));
    c=lerp(c,float3(1.,.53,.04),smoothstep(.51,.79,h));
    c=lerp(c,float3(1.,.97,.51),smoothstep(.79,1.,h));
    return c+float3(.50,.19,.044)*rim+veins*float3(.65,.30,.03);
    @end
}
#undef MEDALLION_SAMPLE
// R3 SURFACE END
@end

@if(o_hydromancer)
// HYDROMANCER WATER BEGIN: same math on every backend.
struct HydroSurface {
    float3 color;
};

HydroSurface hydroSurface(float3 albedo, float3 rawNormal, float2 screenPx, float phase) {
    // View-space two-layer flow: smooth normal-space currents and a small
    // screen-space phase variation avoid sourcing patterns from atlas UV seams.
    float3 n = rawNormal * rsqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float t = phase * 6.2831853;
    float flowA = sin(n.y * 3.0 + n.x * 2.0 + screenPx.y * 0.095 + t * 3.0);
    float flowB = sin(n.x * 4.0 - n.y * 2.0 + screenPx.x * 0.083 - t * 2.0 + flowA * 0.8);
    float3 rn = n + float3(flowA * 0.09, flowB * 0.10, 0.025 * flowA * flowB);
    rn *= rsqrt(max(dot(rn, rn), 0.000001));
    float face = clamp(abs(rn.z), 0.0, 1.0);
    float edge = 1.0 - face;
    float fresnel = edge * edge * (0.45 + 0.55 * edge);
    float detail = sqrt(clamp(dot(albedo, float3(0.299, 0.587, 0.114)), 0.0, 1.0));
    // Respect original atlas luminance (outfit trim, hair and facial detail)
    // rather than swapping UVs or flattening the entire body to one blue.
    float3 tint = lerp(float3(0.062, 0.16, 0.20), float3(0.24, 0.39, 0.44), detail);
    float key = clamp(dot(rn, float3(-0.36, 0.58, 0.73)), 0.0, 1.0);
    float s1 = clamp(dot(rn, float3(-0.39, 0.59, 0.707)), 0.0, 1.0);
    float s2 = clamp(dot(rn, float3(0.65, 0.18, 0.738)), 0.0, 1.0);
    // x^32 and x^64: no general pow, no per-fragment loops.
    s1 *= s1; s1 *= s1; s1 *= s1; s1 *= s1; s1 *= s1;
    s2 *= s2; s2 *= s2; s2 *= s2; s2 *= s2; s2 *= s2; s2 *= s2;
    float current = 0.5 + 0.5 * sin(screenPx.y * 0.16 + screenPx.x * 0.065 + flowB * 2.3 + flowA * 1.5 + t * 4.0);
    current *= current; current *= current;
    float3 color = tint * (0.54 + 0.48 * key);
    color = lerp(color, float3(0.48, 0.59, 0.64), fresnel * 0.72);
    color += float3(0.87, 0.94, 0.98) * (s1 * 0.46 + s2 * 0.30);
    color += float3(0.028, 0.049, 0.056) * current;
    HydroSurface result;
    result.color = clamp(color, 0.0, 1.0);
    return result;
}

// HYDROMANCER WATER END
@end
@if(o_hydromancer_eye)
// HYDROMANCER EYE BEGIN
float3 hydroEye(float3 base, float3 eyeMask, float phase) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.45, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.94 + 0.06 * sin(phase * 6.2831853);
    float3 glow = lerp(float3(0.05, 0.66, 1.0), float3(0.94, 1.0, 1.0), core);
    base = lerp(base, float3(0.025, 0.38, 0.92), halo * 0.85);
    return clamp(lerp(base, glow * pulse, aperture), 0.0, 1.0);
}
// HYDROMANCER EYE END
@end

@if(o_luminary)
// LUMINARY LIGHT BEGIN: identical math on every backend.
float3 luminarySurface(float3 albedo, float3 rawNormal, float2 screenPx, float phase) {
    float3 n = rawNormal * rsqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = dot(albedo, float3(0.299, 0.587, 0.114));
    float light = 0.30 + 0.70 * max(dot(n, normalize(float3(-0.40, 0.70, 0.80))), 0.0);
    float edge = 1.0 - clamp(abs(n.z), 0.0, 1.0);
    float rim = edge * edge * (0.30 + 0.70 * edge);
    float t = phase * 6.2831853;
    // Flow relative to the view normal and low-resolution screen position:
    // avoid atlas borders and extra model attributes. Integral six-second
    // cycles ensure the loop's phase wraps without a discontinuity.
    float filament = 0.5 + 0.5 * sin(screenPx.y * 0.25 + screenPx.x * 0.065 +
        2.5 * sin(n.x * 3.0 + n.y * 2.0 + screenPx.x * 0.11 + t * 2.0) - t * 5.0);
    float f2 = filament * filament;
    float f4 = f2 * f2;
    float f8 = f4 * f4;
    filament = f8 * f4 * filament;
    float gate = 0.5 + 0.5 * sin(screenPx.x * 0.17 + screenPx.y * 0.11 + n.z * 2.0 + t * 2.0);
    gate = 0.30 + 0.70 * gate * gate * gate;
    float spark = max(dot(n, normalize(float3(0.36, 0.42, 0.86))), 0.0);
    float s2 = spark * spark;
    float s4 = s2 * s2;
    float s8 = s4 * s4;
    float s16 = s8 * s8;
    spark = s16 * s16 * s16;
    float l = (0.44 + 0.56 * light) * (0.75 + 0.25 * lum);
    float3 inner = lerp(float3(0.38, 0.205, 0.085), float3(1.0, 0.88, 0.55), l);
    inner += float3(0.44, 0.40, 0.28) * rim + float3(0.28, 0.24, 0.14) * filament * gate
             + float3(0.13, 0.12, 0.09) * spark;
    float white = clamp(rim * 0.74 + filament * 0.32 + spark * 0.11, 0.0, 0.90);
    return clamp(lerp(inner, float3(1.0, 0.975, 0.87), white), 0.0, 1.0);
}
// LUMINARY LIGHT END
@end
@if(o_luminary_eye)
// LUMINARY EYE BEGIN
float3 luminaryEye(float3 base, float3 eyeMask, float phase) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.45, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.97 + 0.03 * sin(phase * 6.2831853);
    float3 glow = lerp(float3(1.0, 0.76, 0.26), float3(1.0, 0.98, 0.79), core);
    base = lerp(base, float3(1.0, 0.75, 0.25), halo * 0.62);
    return clamp(lerp(base, glow * pulse, aperture), 0.0, 1.0);
}
// LUMINARY EYE END
@end

@if(o_soulweaver)
// SOULWEAVER BODY BEGIN: identical math on every backend.
float3 soulweaverSurface(float3 albedo, float3 rawNormal, float2 screenPx, float phase, float copper) {
    float3 n = rawNormal * rsqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = dot(albedo, float3(0.299, 0.587, 0.114));
    float diffuse = 0.30 + 0.70 * max(dot(n, normalize(float3(-0.40, 0.65, 0.78))), 0.0);
    float edge = 1.0 - clamp(abs(n.z), 0.0, 1.0);
    float rim = edge * edge * (0.30 + 0.70 * edge);
    float t = phase * 6.2831853;
    // Screen-relative flowing veins and opalescent tint approximate the
    // offline mesh shader without a new vertex lane or texture sample.
    float opal = 0.5 + 0.5 * sin(screenPx.y * 0.075 + screenPx.x * 0.045 + n.x * 2.3 - n.y * 1.9 + t);
    float tide = 0.5 + 0.5 * sin(screenPx.y * 0.20 + screenPx.x * 0.07 +
        2.4 * sin(n.y * 3.0 + screenPx.x * 0.13 + t * 2.0) - t * 3.0);
    float tide2 = tide * tide;
    float tide4 = tide2 * tide2;
    float tide8 = tide4 * tide4;
    float gate = 0.5 + 0.5 * sin(screenPx.x * 0.16 + screenPx.y * 0.12 + n.z * 3.0 + t * 2.0);
    float veins = tide8 * tide2 * (0.25 + 0.75 * gate * gate);
    float pearl = max(dot(n, normalize(float3(0.29, 0.44, 0.85))), 0.0);
    float p2 = pearl * pearl;
    float p4 = p2 * p2;
    float p8 = p4 * p4;
    pearl = p8 * p8 * p4;
    float3 low = lerp(lerp(float3(0.21, 0.11, 0.39), float3(0.47, 0.22, 0.43), opal),
                   lerp(float3(0.36, 0.075, 0.035), float3(0.66, 0.24, 0.065), opal), copper);
    float3 high = lerp(lerp(float3(0.68, 0.62, 0.94), float3(0.91, 0.61, 0.81), opal),
                    lerp(float3(0.98, 0.43, 0.12), float3(1.0, 0.70, 0.36), opal), copper);
    float light = (0.34 + 0.66 * diffuse) * (0.66 + 0.34 * lum);
    float3 inner = lerp(low, high, light);
    inner += lerp(float3(0.30, 0.19, 0.36), float3(0.38, 0.22, 0.07), copper) * rim
           + lerp(float3(0.32, 0.16, 0.35), float3(0.39, 0.23, 0.10), copper) * veins
           + lerp(float3(0.22, 0.18, 0.29), float3(0.25, 0.13, 0.04), copper) * pearl;
    float gleam = clamp(rim * 0.56 + veins * 0.26 + pearl * 0.18, 0.0, 0.83);
    float3 core = lerp(float3(0.97, 0.90, 1.0), float3(1.0, 0.72, 0.38), copper);
    return clamp(lerp(inner, core, gleam), 0.0, 1.0);
}
// SOULWEAVER BODY END
@end
@if(o_soulweaver_eye)
// SOULWEAVER EYE BEGIN
float3 soulweaverEye(float3 base, float3 eyeMask, float phase, float copper) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.45, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.96 + 0.04 * sin(phase * 6.2831853);
    float3 outer = lerp(float3(0.76, 0.44, 1.0), float3(1.0, 0.47, 0.12), copper);
    float3 inner = lerp(float3(0.99, 0.92, 1.0), float3(1.0, 0.82, 0.47), copper);
    float3 glow = lerp(outer, inner, core);
    base = lerp(base, outer, halo * 0.70);
    return clamp(lerp(base, glow * pulse, aperture), 0.0, 1.0);
}
// SOULWEAVER EYE END
@end

@if(o_zephyr)
// ZEPHYR AIR BEGIN: identical math on every backend.
float3 zephyrSurface(float3 albedo, float3 rawNormal, float2 screenPx, float phase) {
    float3 n = rawNormal * rsqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = dot(albedo, float3(0.299, 0.587, 0.114));
    float diffuse = 0.28 + 0.72 * max(dot(n, normalize(float3(-0.40, 0.64, 0.83))), 0.0);
    float edge = 1.0 - clamp(abs(n.z), 0.0, 1.0);
    float rim = edge * edge * (0.35 + 0.65 * edge);
    float t = phase * 6.2831853;
    // Rising currents with curved cross-stream bands. Use only existing view
    // normals and screen coordinates; native texture/geometry stay untouched.
    // Integer phase frequencies make the six-second loop continuous.
    float flow = 0.5 + 0.5 * sin(screenPx.y * 0.23 + screenPx.x * 0.12 +
        2.8 * sin(n.y * 3.0 + screenPx.x * 0.10 + t * 2.0) - t * 4.0);
    float swirl = 0.5 + 0.5 * sin(screenPx.x * 0.18 - screenPx.y * 0.14 +
        2.1 * sin(n.x * 3.0 + screenPx.y * 0.09 - t) + t * 3.0);
    float flow2 = flow * flow;
    float flow4 = flow2 * flow2;
    float flow8 = flow4 * flow4;
    float strand = flow8 * flow * (0.30 + 0.70 * swirl * swirl);
    float cloud = sqrt(max(flow, 0.0)) * (0.45 + 0.55 * swirl);
    float3 low = lerp(float3(0.045, 0.27, 0.20), float3(0.15, 0.49, 0.33), cloud);
    float3 high = lerp(float3(0.29, 0.73, 0.52), float3(0.74, 0.98, 0.82), cloud);
    float3 air = lerp(low, high, (0.35 + 0.65 * diffuse) * (0.71 + 0.29 * lum));
    air += float3(0.30, 0.38, 0.31) * rim + float3(0.43, 0.44, 0.36) * strand;
    return clamp(lerp(air, float3(0.96, 1.0, 0.93), clamp(rim * 0.65 + strand * 0.32, 0.0, 0.83)), 0.0, 1.0);
}
// ZEPHYR AIR END
@end
@if(o_zephyr_eye)
// ZEPHYR EYE BEGIN
float3 zephyrEye(float3 base, float3 eyeMask, float phase) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.45, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.96 + 0.04 * sin(phase * 6.2831853);
    float3 glow = lerp(float3(0.55, 1.0, 0.73), float3(0.94, 1.0, 0.92), core);
    base = lerp(base, float3(0.30, 0.83, 0.46), halo * 0.70);
    return clamp(lerp(base, glow * pulse, aperture), 0.0, 1.0);
}
// ZEPHYR EYE END
@end
@if(o_pyreborn)
// PYREBORN SURFACE BEGIN: identical math on every backend.
float3 pyrebornSurface(float3 albedo, float3 rawNormal, float2 screenPx, float phase) {
    float3 n = rawNormal * rsqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = clamp(dot(albedo, float3(0.299, 0.587, 0.114)), 0.0, 1.0);
    float diffuse = 0.18 + 0.82 * max(dot(n, normalize(float3(-0.40, 0.64, 0.83))), 0.0);
    float edge = 1.0 - clamp(abs(n.z), 0.0, 1.0);
    float rim = edge * edge * sqrt(edge);
    float t = phase * 6.2831853;
    // Integer phase harmonics wrap continuously at the shared six-second period.
    // The denser fine modulator breaks up bands into moving orange hot pockets.
    float wave = 0.5 + 0.5 * sin(screenPx.y * 0.17 + screenPx.x * 0.11 +
        2.6 * sin(n.y * 4.2 + screenPx.x * 0.065 + t * 3.0) - t * 10.0);
    float fine = 0.5 + 0.5 * sin(screenPx.y * 0.31 - screenPx.x * 0.19 +
        2.0 * sin(n.x * 6.0 + screenPx.x * 0.14 - t * 3.0) - t * 13.0);
    float w2 = wave * wave;
    float w4 = w2 * w2;
    float f2 = fine * fine;
    float f4 = f2 * f2;
    float filament = w4 * w2 * 0.70 + f4 * f4 * f2 * 0.30;
    float heat = clamp(0.07 + 0.27 * wave + 0.17 * lum + 0.30 * diffuse +
        0.18 * rim + 0.15 * filament, 0.0, 1.0);
    float3 color = lerp(float3(0.19, 0.018, 0.009), float3(0.97, 0.20, 0.024),
        smoothstep(0.16, 0.67, heat));
    color = lerp(color, float3(1.0, 0.80, 0.31), smoothstep(0.60, 1.0, heat));
    // Retain the near-black pigmentation sculpting lashes and outfit detail.
    float pigment = lerp(0.44, 1.0, smoothstep(0.025, 0.28, lum));
    return clamp((color + filament * float3(0.22, 0.08, 0.006)) * pigment, 0.0, 1.0);
}
// PYREBORN SURFACE END
@end
@if(o_pyreborn_eye)
// PYREBORN EYE BEGIN
float3 pyrebornEye(float3 base, float3 eyeMask, float2 uv, float phase) {
    // G is the accepted eye aperture. B is only a soft core weighting;
    // even a fully blurred B sample outside G must never glow.
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    if (aperture <= 0.0) return base;
    float core = smoothstep(0.40, 0.96, min(eyeMask.g, eyeMask.b));
    float t = phase * 6.2831853;
    // Texture-local upward flame fronts; keep the iris bright at every phase
    // and color only the true aperture, never treating an entire UV atlas as eye.
    float wave = 0.5 + 0.5 * sin(uv.y * 170.0 + uv.x * 40.0 +
        1.4 * sin(uv.x * 180.0 + t * 3.0) + t * 10.0);
    float flame = smoothstep(0.23, 0.84, wave);
    float pulse = 0.96 + 0.04 * sin(t * 4.0);
    float3 amber = lerp(float3(1.0, 0.68, 0.10), float3(1.0, 0.89, 0.30), flame);
    float3 whiteHot = lerp(float3(1.0, 0.91, 0.38), float3(1.0, 0.99, 0.78), flame);
    float3 glow = lerp(amber, whiteHot, 0.50 + 0.50 * core);
    return clamp(lerp(base, glow * pulse, aperture), 0.0, 1.0);
}
// PYREBORN EYE END
@end
@if(o_pyreborn_hair)
// PYREBORN HAIR BEGIN
float3 pyrebornHair(float3 base, float3 rawNormal, float albedo, float mask) {
    float3 n = rawNormal * rsqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float diffuse = 0.18 + 0.82 * max(dot(n, normalize(float3(-0.40, 0.64, 0.83))), 0.0);
    float edge = 1.0 - clamp(abs(n.z), 0.0, 1.0);
    // Preserve the moving molten surface inside the known hair chart and
    // raise it to the brighter golden flame seen in the accepted preview.
    float heat = 0.45 * base.r + 0.28 * diffuse + 0.20 * edge * edge + 0.18 * clamp(albedo, 0.0, 1.0);
    float3 hair = lerp(float3(0.50, 0.045, 0.008), float3(1.0, 0.70, 0.18), smoothstep(0.18, 0.80, heat));
    return lerp(base, hair, smoothstep(0.05, 0.60, mask));
}
// PYREBORN HAIR END
@end
@if(o_nightstalker)
// NIGHTSTALKER SURFACE BEGIN: identical math on every backend.
float3 nightstalkerSurface(float3 albedo, float3 rawNormal, float2 screenPx, float phase) {
    float3 n = rawNormal * rsqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = dot(albedo, float3(0.299, 0.587, 0.114));
    float diffuse = 0.30 + 0.70 * max(dot(n, normalize(float3(-0.40, 0.64, 0.83))), 0.0);
    float edge = 1.0 - clamp(abs(n.z), 0.0, 1.0);
    float rim = edge * edge;
    float t = phase * 6.2831853;
    // Muted graphite ripple, never color-key on skin or unknown outfit maps.
    float flow = 0.5 + 0.5 * sin(screenPx.y * 0.16 + screenPx.x * 0.09 +
        2.1 * sin(n.y * 5.0 + screenPx.x * 0.06 + t) - t * 3.0);
    float ripple = flow * flow * flow * flow;
    float grey = 0.075 + 0.15 * lum + diffuse * 0.04 + 0.13 * rim + ripple * 0.045;
    return clamp(float3(grey * 0.92, grey * 0.96, grey), 0.0, 1.0);
}
// NIGHTSTALKER SURFACE END
@end
@if(o_nightstalker_eye)
// NIGHTSTALKER EYE BEGIN
float3 nightstalkerEye(float3 base, float3 eyeMask, float phase) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.40, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.94 + 0.06 * sin(phase * 6.2831853);
    float3 glow = lerp(float3(0.65, 0.006, 0.025), float3(1.0, 0.08, 0.14), core);
    base = lerp(base, float3(0.29, 0.012, 0.04), halo * 0.64);
    return clamp(lerp(base, glow * pulse, aperture), 0.0, 1.0);
}
// NIGHTSTALKER EYE END
@end
@if(o_nightstalker_hair)
// NIGHTSTALKER HAIR BEGIN
float3 nightstalkerHair(float3 base, float3 rawNormal, float albedo, float mask) {
    float3 n = rawNormal * rsqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float diffuse = 0.28 + 0.72 * max(dot(n, normalize(float3(-0.40, 0.64, 0.83))), 0.0);
    float ash = 0.40 + 0.32 * diffuse + 0.13 * clamp(albedo, 0.0, 1.0);
    return lerp(base, float3(ash, ash, ash * 0.99), smoothstep(0.05, 0.60, mask));
}
// NIGHTSTALKER HAIR END
@end
@if(o_nightstalker_veil || o_nightstalker_blink)
// NIGHTSTALKER COVERAGE BEGIN
float nightstalkerCoverage(float2 screenPx) {
    // Stable screen-door coverage preserves depth at surviving fragments;
    // an identical pixel cannot reveal an internal/rear surface in the shell.
    return frac(dot(floor(screenPx), float2(0.75487766, 0.56984029)));
}
// NIGHTSTALKER COVERAGE END
@end



float random(in float3 value) {
    float random = dot(value, float3(12.9898, 78.233, 37.719));
    return frac(sin(random) * 143758.5453);
}

// 3 point texture filtering
// Original author: ArthurCarvalho
// Based on GLSL implementation by twinaphex, mupen64plus-libretro project.

@if(o_three_point_filtering && (o_textures[0] || o_textures[1]))
cbuffer PerDrawCB : register(b1) {
    struct {
        uint width;
        uint height;
        bool linear_filtering;
    } textures[2];
}

#define TEX_OFFSET(tex, tSampler, texCoord, off, texSize) tex.Sample(tSampler, texCoord - off / texSize)

float4 tex2D3PointFilter(in Texture2D tex, in SamplerState tSampler, in float2 texCoord, in float2 texSize) {
    float2 offset = frac(texCoord * texSize - float2(0.5, 0.5));
    offset -= step(1.0, offset.x + offset.y);
    float4 c0 = TEX_OFFSET(tex, tSampler, texCoord, offset, texSize);
    float4 c1 = TEX_OFFSET(tex, tSampler, texCoord, float2(offset.x - sign(offset.x), offset.y), texSize);
    float4 c2 = TEX_OFFSET(tex, tSampler, texCoord, float2(offset.x, offset.y - sign(offset.y)), texSize);
    return c0 + abs(offset.x)*(c1-c0) + abs(offset.y)*(c2-c0);
}
@end

@if(o_prim_depth || o_model_opacity)
cbuffer PerPrimDepthCB : register(b2) {
    float prim_depth;
    @if(o_model_opacity)
        float model_opacity;
        float2 _pad;
    @else
        float3 _pad; // pad to 16-byte cbuffer alignment
    @end
}
@end

PSInput VSMain(
    float4 position : POSITION
@for(i in 0..2)
    @if(o_textures[i])
        , float2 uv@{i} : TEXCOORD@{i}
    @end
    @for(j in 0..2)
        @if(o_clamp[i][j])
            @if(j == 0)
                , float texClampS@{i} : TEXCLAMPS@{i}
            @else
                , float texClampT@{i} : TEXCLAMPT@{i}
            @end
        @end
    @end
@end
@if(o_fog)
    , float4 fog : FOG
@end
@if(o_grayscale)
    , float4 grayscale : GRAYSCALE
@end
@if(o_toon)
    , float3 normal : NORMAL
@end
@if(o_medallion)
    , float3 formPosition : FORMPOSITION
@end
@for(i in 0..o_inputs)
    @if(o_alpha)
        , float4 input@{i + 1} : INPUT@{i}
    @else
        , float3 input@{i + 1} : INPUT@{i}
    @end
@end
) {
    PSInput result;
    result.position = position;
    @for(i in 0..2)
        @if(o_textures[i])
            result.uv@{i} = uv@{i};
            @for(j in 0..2)
                @if(o_clamp[i][j])
                    @if(j == 0)
                        result.texClampS@{i} = texClampS@{i};
                    @else
                        result.texClampT@{i} = texClampT@{i};
                    @end
                @end
            @end
        @end
    @end

    @if(o_fog)
        result.fog = fog;
    @end

    @if(o_grayscale)
        result.grayscale = grayscale;
    @end

    @if(o_toon)
        result.normal = normal;
    @end
    @if(o_medallion)
        result.formPosition = formPosition;
    @end

    @for(i in 0..o_inputs)
        @if(o_alpha)
            result.input@{i + 1} = input@{i + 1};
        @else
            result.input@{i + 1} = float4(input@{i + 1}, 1.0);
        @end
    @end

    return result;
}

@if(o_root_signature)
    [RootSignature(RS)]
@end

@if(srgb_mode)
    float4 fromLinear(float4 linearRGB){
        bool3 cutoff = linearRGB.rgb < float3(0.0031308, 0.0031308, 0.0031308);
        float3 higher = 1.055 * pow(linearRGB.rgb, float3(1.0 / 2.4, 1.0 / 2.4, 1.0 / 2.4)) - float3(0.055, 0.055, 0.055);
        float3 lower = linearRGB.rgb * float3(12.92, 12.92, 12.92);
        return float4(lerp(higher, lower, cutoff), linearRGB.a);
    }
@end

#define MOD(x, y) ((x) - (y) * floor((x)/(y)))
#define WRAP(x, low, high) MOD((x)-(low), (high)-(low)) + (low)

struct PSOutput {
    float4 color : SV_TARGET;
    @if(o_prim_depth)
    float depth : SV_Depth;
    @end
};

PSOutput PSMain(PSInput input, float4 screenSpace : SV_Position) {
    @for(i in 0..2)
        @if(o_textures[i])
            float2 tc@{i} = input.uv@{i};
            @{s = o_clamp[i][0]}
            @{t = o_clamp[i][1]}
            @if(s || t)
                int2 texSize@{i};
                g_texture@{i}.GetDimensions(texSize@{i}.x, texSize@{i}.y);
                @if(s && t)
                    tc@{i} = clamp(tc@{i}, 0.5 / texSize@{i}, float2(input.texClampS@{i}, input.texClampT@{i}));
                @elseif(s)
                    tc@{i} = float2(clamp(tc@{i}.x, 0.5 / texSize@{i}.x, input.texClampS@{i}), tc@{i}.y);
                @else
                    tc@{i} = float2(tc@{i}.x, clamp(tc@{i}.y, 0.5 / texSize@{i}.y, input.texClampT@{i}));
                @end
            @end

            @if(o_three_point_filtering)
                float4 texVal@{i};
                if (textures[@{i}].linear_filtering) {
                    @if(o_masks[i])
                        texVal@{i} = tex2D3PointFilter(g_texture@{i}, g_sampler@{i}, tc@{i}, float2(textures[@{i}].width, textures[@{i}].height));
                        float2 maskSize@{i};
                        g_textureMask@{i}.GetDimensions(maskSize@{i}.x, maskSize@{i}.y);
                        float4 maskVal@{i} = tex2D3PointFilter(g_textureMask@{i}, g_sampler@{i}, tc@{i}, maskSize@{i});
                        @if(o_blend[i])
                            float4 blendVal@{i} = tex2D3PointFilter(g_textureBlend@{i}, g_sampler@{i}, tc@{i}, float2(textures[@{i}].width, textures[@{i}].height));
                        @else
                            float4 blendVal@{i} = float4(0, 0, 0, 0);
                        @end

                        texVal@{i} = lerp(texVal@{i}, blendVal@{i}, maskVal@{i}.a);
                    @else
                        texVal@{i} = tex2D3PointFilter(g_texture@{i}, g_sampler@{i}, tc@{i}, float2(textures[@{i}].width, textures[@{i}].height));
                    @end
                } else {
                    texVal@{i} = g_texture@{i}.Sample(g_sampler@{i}, tc@{i});
                    @if(o_masks[i])
                        @if(o_blend[i])
                            float4 blendVal@{i} = g_textureBlend@{i}.Sample(g_sampler@{i}, tc@{i});
                        @else
                            float4 blendVal@{i} = float4(0, 0, 0, 0);
                        @end
                        texVal@{i} = lerp(texVal@{i}, blendVal@{i}, g_textureMask@{i}.Sample(g_sampler@{i}, tc@{i}).a);
                    @end
                }
            @else
                float4 texVal@{i} = g_texture@{i}.Sample(g_sampler@{i}, tc@{i});
                @if(o_masks[i])
                    @if(o_blend[i])
                        float4 blendVal@{i} = g_textureBlend@{i}.Sample(g_sampler@{i}, tc@{i});
                    @else
                        float4 blendVal@{i} = float4(0, 0, 0, 0);
                    @end
                    texVal@{i} = lerp(texVal@{i}, blendVal@{i}, g_textureMask@{i}.Sample(g_sampler@{i}, tc@{i}).a);
                @end
            @end
        @end
    @end

    @if(o_alpha) 
        float4 texel;
    @else
        float3 texel;
    @end

    @if(o_2cyc)
        @{f_range = 2}
    @else
        @{f_range = 1}
    @end

    @for(c in 0..f_range)
        @if(c == 1)
            @if(o_alpha)
                @if(o_c[c][1][2] == SHADER_COMBINED)
                    texel.a = WRAP(texel.a, -1.01, 1.01);
                @else
                    texel.a = WRAP(texel.a, -0.51, 1.51);
                @end
            @end

            @if(o_c[c][0][2] == SHADER_COMBINED)
                texel.rgb = WRAP(texel.rgb, -1.01, 1.01);
            @else
                texel.rgb = WRAP(texel.rgb, -0.51, 1.51);
            @end
        @end

        @if(!o_color_alpha_same[c] && o_alpha)
            texel = float4(@{
            append_formula(o_c[c], o_do_single[c][0],
                           o_do_multiply[c][0], o_do_mix[c][0], false, false, true, c == 0)
            }, @{append_formula(o_c[c], o_do_single[c][1],
                           o_do_multiply[c][1], o_do_mix[c][1], true, true, true, c == 0)
            });
        @else
            texel = @{append_formula(o_c[c], o_do_single[c][0],
                           o_do_multiply[c][0], o_do_mix[c][0], o_alpha, false,
                           o_alpha, c == 0)};
        @end
    @end

    @if(o_texture_edge && o_alpha)
        if (texel.a > 0.19) texel.a = 1.0; else discard;
    @end

    texel = WRAP(texel, -0.51, 1.51);
    texel = clamp(texel, 0.0, 1.0);
    // TODO discard if alpha is 0?

    // SOH [Enhancement] Toon lighting: re-light the (white-shaded) albedo with the single dominant
    // light through a soft half-Lambert ramp.
    @if(o_toon && !o_hydromancer && !o_luminary && !o_soulweaver && !o_zephyr && !o_nightstalker && !o_pyreborn)
        float3 toonN = normalize(input.normal);
        float toonNL = dot(toonN, normalize(toon_light_dir)) * 0.5 + 0.5;
        float toonRamp = smoothstep(toon_ramp_center - toon_ramp_softness, toon_ramp_center + toon_ramp_softness, toonNL);
        float3 toonLit = toon_ambient + toon_light_color * toon_highlight_intensity;
        float3 toonShadow = lerp(toonLit, toon_ambient, toon_shadow_intensity);
        if (toon_debug > 0.5) {
            // Diagnostic view: flat white on the lit side of the ramp, flat black in shadow, albedo
            // discarded — makes it obvious which draws are receiving toon lighting.
            texel.rgb = float3(toonRamp, toonRamp, toonRamp);
        } else {
            texel.rgb = clamp(texel.rgb * lerp(toonShadow, toonLit, toonRamp), 0.0, 1.0);
        }
    @end

    @if(o_medallion)
        // R3 DRAW BEGIN
        uint fieldWidth, fieldHeight, fieldDepth;
        medallionField.GetDimensions(fieldWidth, fieldHeight, fieldDepth);
        bool useLiving = fieldWidth > 1 && input.formPosition.z > -1000.0;
        @if(o_soulweaver_echo)
            useLiving = false;
        @end
        if (useLiving) {
            float3 q = input.formPosition;
            float luma = dot(texel.rgb, float3(.299, .587, .114));
            float hair = 0.0;
            @if(o_nightstalker_hair || o_pyreborn_hair)
                @if(o_nightstalker_hair_mask || o_pyreborn_hair_mask)
                    hair = texVal0.b;
                    luma = texVal0.g;
                @else
                    hair = 1.0;
                @end
            @end
            @if(!o_nightstalker && !o_pyreborn)
                // These forms have no packed mask. Limit face toning to the front of the head.
                hair = max(smoothstep(.025, .048, abs(q.x)),
                           max(smoothstep(.839, .869, q.z), smoothstep(.017, .041, abs(q.y + .078))));
            @end
            @if(o_hydromancer_eye || o_luminary_eye || o_soulweaver_eye || o_zephyr_eye || o_nightstalker_eye || o_pyreborn_eye)
                hair = 0.0;
                luma = texVal0.r;
            @end
            float3 living = livingSurface(q, input.normal, luma, medallion_seconds, hair, screenSpace.xy);
            float face = smoothstep(.754,.79,q.z) * (1.-smoothstep(.85,.90,q.z)) * (1.-hair);
            living *= 1.-.30*face;
            float3 excess = max(living-float3(.84,.84,.84), float3(0.,0.,0.));
            texel.rgb = min(living, float3(.84,.84,.84)) + excess/(1.+excess*5.8);
        }
        // R3 DRAW END
        @end
        @if(o_hydromancer)
            @if(o_medallion)
            if (!useLiving) {
            @end
        @if(o_hydromancer_eye)
            HydroSurface water = hydroSurface(float3(texVal0.r, texVal0.r, texVal0.r), input.normal, screenSpace.xy * noise_scale, shadow_eye_phase);
        @else
            HydroSurface water = hydroSurface(texel.rgb, input.normal, screenSpace.xy * noise_scale, shadow_eye_phase);
        @end
        texel.rgb = water.color;
            @if(o_medallion)
            }
            @end
    @end
        @if(o_hydromancer_eye)
            @if(!o_hydromancer)
                texel.rgb = lerp(float3(0.035, 0.20, 0.29), float3(0.19, 0.55, 0.68), sqrt(clamp(texVal0.r, 0.0, 1.0)));
            @end
            texel.rgb = hydroEye(texel.rgb, texVal0.rgb, shadow_eye_phase);
        @end
        @if(o_luminary)
            @if(o_toon)
                float3 luminaryNormal = input.normal;
            @else
                float3 luminaryNormal = float3(0.0, 0.0, 1.0);
            @end
            @if(o_luminary_eye)
                float3 luminaryAlbedo = float3(texVal0.r, texVal0.r, texVal0.r);
            @else
                float3 luminaryAlbedo = texel.rgb;
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = luminarySurface(luminaryAlbedo, luminaryNormal, screenSpace.xy * noise_scale, shadow_eye_phase);
            @if(o_luminary_eye)
                texel.rgb = luminaryEye(texel.rgb, texVal0.rgb, shadow_eye_phase);
            @end
        @end
        @if(o_soulweaver)
            @if(o_toon)
                float3 spiritNormal = input.normal;
            @else
                float3 spiritNormal = float3(0.0, 0.0, 1.0);
            @end
            @if(o_soulweaver_eye)
                float3 spiritAlbedo = float3(texVal0.r, texVal0.r, texVal0.r);
            @else
                float3 spiritAlbedo = texel.rgb;
            @end
            @if(o_soulweaver_echo)
                const float spiritEcho = 1.0;
            @else
                const float spiritEcho = 0.0;
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = soulweaverSurface(spiritAlbedo, spiritNormal, screenSpace.xy * noise_scale, shadow_eye_phase, spiritEcho);
            @if(o_soulweaver_eye)
                texel.rgb = soulweaverEye(texel.rgb, texVal0.rgb, shadow_eye_phase, spiritEcho);
            @end
        @end
        @if(o_zephyr)
            @if(o_toon)
                float3 zephyrNormal = input.normal;
            @else
                float3 zephyrNormal = float3(0.0, 0.0, 1.0);
            @end
            @if(o_zephyr_eye)
                float3 zephyrAlbedo = float3(texVal0.r, texVal0.r, texVal0.r);
            @else
                float3 zephyrAlbedo = texel.rgb;
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = zephyrSurface(zephyrAlbedo, zephyrNormal, screenSpace.xy * noise_scale, shadow_eye_phase);
            @if(o_zephyr_eye)
                texel.rgb = zephyrEye(texel.rgb, texVal0.rgb, shadow_eye_phase);
            @end
        @end
        @if(o_pyreborn)
            @if(o_toon)
                float3 fireNormal = input.normal;
            @else
                float3 fireNormal = float3(0.0, 0.0, 1.0);
            @end
            @if(o_pyreborn_eye)
                float3 fireAlbedo = float3(texVal0.r, texVal0.r, texVal0.r);
            @else
                @if(o_pyreborn_hair_mask)
                    // The vetted packed hair texture keeps luminance in green and coverage in blue.
                    float3 fireAlbedo = float3(texVal0.g, texVal0.g, texVal0.g);
                @else
                    float3 fireAlbedo = texel.rgb;
                @end
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = pyrebornSurface(fireAlbedo, fireNormal, float2(screenSpace.x, -screenSpace.y) * noise_scale, shadow_eye_phase);
            @if(o_pyreborn_eye)
                texel.rgb = pyrebornEye(texel.rgb, texVal0.rgb, tc0, shadow_eye_phase);
            @end
            @if(o_pyreborn_hair)
                @if(o_pyreborn_hair_mask)
                    float fireHairMask = texVal0.b;
                @else
                    float fireHairMask = 1.0;
                @end
                @if(o_medallion)
                if (!useLiving)
                @end
                texel.rgb = pyrebornHair(texel.rgb, fireNormal,
                    dot(fireAlbedo, float3(0.299, 0.587, 0.114)), fireHairMask);
            @end
        @end
        @if(o_nightstalker)
            @if(o_toon)
                float3 nightNormal = input.normal;
            @else
                float3 nightNormal = float3(0.0, 0.0, 1.0);
            @end
            @if(o_nightstalker_eye)
                float3 nightAlbedo = float3(texVal0.r, texVal0.r, texVal0.r);
            @else
                @if(o_nightstalker_hair_mask)
                    // Reuse the native ash atlas; blue stores hair coverage.
                    float3 nightAlbedo = float3(texVal0.g, texVal0.g, texVal0.g);
                @else
                    float3 nightAlbedo = texel.rgb;
                @end
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = nightstalkerSurface(nightAlbedo, nightNormal, screenSpace.xy * noise_scale, shadow_eye_phase);
            @if(o_nightstalker_eye)
                texel.rgb = nightstalkerEye(texel.rgb, texVal0.rgb, shadow_eye_phase);
            @end
            @if(o_nightstalker_hair)
                @if(o_nightstalker_hair_mask)
                    float nightHairMask = texVal0.b;
                @else
                    float nightHairMask = 1.0;
                @end
                @if(o_medallion)
                if (!useLiving)
                @end
                texel.rgb = nightstalkerHair(texel.rgb, nightNormal,
                    dot(nightAlbedo, float3(0.299, 0.587, 0.114)), nightHairMask);
            @end
            @if(o_nightstalker_veil)
                if (nightstalkerCoverage(screenSpace.xy * noise_scale) < 0.12) discard;
            @end
            @if(o_nightstalker_blink)
                if (nightstalkerCoverage(screenSpace.xy * noise_scale) < 0.88) discard;
            @end
        @end
    @if(o_spiritual_caustic)
            float2 cq = (screenSpace.xy * noise_scale) * 0.155;
            float ct = shadow_eye_phase * 6.2831853;
            float c1 = sin(cq.x + 0.72*sin(cq.y*0.78+ct) + 0.42*sin(cq.y*1.62-ct*2.0));
            float c2 = sin(cq.y + 0.83*sin(cq.x*0.72-ct) + 0.38*sin(cq.x*1.41+ct*2.0));
            float cf = pow(max(0.0, 1.0-abs(c1*c2)), 10.0);
            float ce = cf*(0.44+0.56*pow(0.5+0.5*sin(cq.x*0.59+cq.y*0.41+ct),2.0));
            texel.rgb = min(texel.rgb + float3(0.16,0.34,0.40)*ce, float3(1.0,1.0,1.0));
        @end
        @if(o_fog)
        @if(o_alpha)
            texel = float4(lerp(texel.rgb, input.fog.rgb, input.fog.a), texel.a);
        @else
            texel = lerp(texel, input.fog.rgb, input.fog.a);
        @end
    @end

    @if(o_shadow_eye && o_textures[0])
        float eyeHighlight = 0.0;
    @end
    @if(o_grayscale)
        float intensity = (texel.r + texel.g + texel.b) / 3.0;
        @if(o_shadow_surface)
            // Light the shadow body from the same surface normals across material boundaries.
            @if(o_shadow_hair_mask || (o_shadow_eye_cutout && o_shadow_iris_alpha))
                // The baseline eye overlay and the face underneath share the same matte.
                intensity = 0.30;
            @else
                intensity = 0.243 + input.grayscale.a * 0.13;
            @end
        @end
        float3 new_texel = input.grayscale.rgb * intensity;
        @if(o_shadow_hair && o_textures[0])
            @if(o_shadow_hair_mask)
                // The shared baseline atlas stores albedo in green and ash coverage in blue.
                float hairCoverage = smoothstep(0.05, 0.60, texVal0.b);
            @else
                float hairCoverage = 1.0;
            @end
            float ash = 0.38 + input.grayscale.a * 0.30;
            new_texel = lerp(new_texel, float3(ash, ash, ash), hairCoverage);
        @end
        @if(o_shadow_eye && o_textures[0])
            @if(o_shadow_eye_aperture)
                // The shadow-only atlas carries coverage in green minus red and preserves alpha.
                float aperture = texVal0.g - texVal0.r;
                eyeHighlight = smoothstep(0.10, 0.76, aperture);
            @end
            @if(o_shadow_iris_alpha)
                eyeHighlight = smoothstep(0.02, 0.53, texVal0.a);
            @end
            @if(!o_shadow_eye_aperture && !o_shadow_iris_alpha)
                // Legacy eye textures have no explicit aperture coverage.
                float3 eyeSample = texVal0.rgb;
                float eyeLow = min(eyeSample.r, min(eyeSample.g, eyeSample.b));
                float eyeHigh = max(eyeSample.r, max(eyeSample.g, eyeSample.b));
                eyeHighlight = smoothstep(0.50, 0.82, eyeLow) * (1.0 - smoothstep(0.10, 0.22, eyeHigh - eyeLow));
            @end
            float phase = shadow_eye_phase * 6.2831853;
            @if(o_shadow_eye_aperture)
                // The atlas stores a common flow coordinate across split UV islands.
                float flowHeight = clamp((texVal0.g - texVal0.b) * (255.0 / 57.0) / max(aperture, 0.10), 0.0, 1.0);
                float flow = flowHeight * 4.4;
                float curl = 0.55 * sin(flowHeight * 6.0 + phase);
            @else
                @if(o_shadow_eye_cutout && o_shadow_iris_alpha)
                    float flow = texVal0.b * 4.4;
                    float curl = 0.55 * sin(texVal0.b * 6.0 + phase);
                @else
                    float flow = dot(tc0, float2(24.0, 92.0));
                    float curl = 0.55 * sin(tc0.x * 38.0 + phase);
                @end
            @end
            // The packed red channel bounds a short flare past the outer lid.
            @if((o_shadow_eye_aperture && !o_shadow_eye_cutout) || (o_shadow_eye_cutout && o_shadow_iris_alpha && o_alpha))
                float plume = texVal0.r * (1.0 - eyeHighlight);
                float drift = dot(tc0, float2(28.0, -21.0));
                float eddy = dot(tc0, float2(-23.0, 39.0));
                float wake = sin(3.2 * drift + 2.6 * eddy - 4.0 * phase + 0.9 * sin(3.8 * eddy + 2.0 * phase));
                float curlOut = sin(5.8 * eddy - 2.1 * drift + 7.0 * phase);
                float breakup = sin(11.0 * drift + 13.0 * eddy - 10.0 * phase);
                float surge = smoothstep(0.18, 0.79, 0.50 + 0.22 * wake + 0.19 * curlOut + 0.09 * breakup);
                float flare = plume * (0.36 + 0.64 * surge);
                @if(o_shadow_eye_cutout && o_alpha)
                    if (max(texVal0.a, flare) < 0.035) discard;
                    texel.a = max(min(texel.a, texVal0.a), flare);
                    float flareColor = flare / max(texel.a, 0.035);
                @else
                    float flareColor = flare;
                @end
                new_texel = lerp(new_texel, float3(0.92, 0.018, 0.055), flareColor);
            @else
                @if(o_shadow_eye_cutout)
                    // Keep the opaque eye sprite out of the skin and the flare.
                    if (texVal0.a < 0.035) discard;
                @end
            @end
            // The two upward currents give the crimson core fire-like motion.
            float ember = smoothstep(0.24, 0.91, 0.5 + 0.5 * sin(flow + curl + 2.0 * phase));
            float shimmer = 0.5 + 0.5 * sin(2.7 * flow + 3.0 * curl + 6.0 * phase);
            float core = smoothstep(0.20, 0.91, eyeHighlight);
            float heat = 0.23 + 0.23 * core + 0.36 * ember + 0.13 * shimmer;
            float3 eyeLight = lerp(float3(0.67, 0.006, 0.033), float3(1.0, 0.064, 0.126), heat);
            new_texel = lerp(new_texel, eyeLight, eyeHighlight);
        @end
        @if(o_shadow_surface)
            @if(o_fog)
                texel.rgb = lerp(new_texel, input.fog.rgb, input.fog.a);
            @else
                texel.rgb = new_texel;
            @end
        @else
            texel.rgb = lerp(texel.rgb, new_texel, input.grayscale.a);
        @end
    @end

    @if(o_alpha && o_noise)
        float2 coords = screenSpace.xy * noise_scale;
        texel.a *= round(saturate(random(float3(floor(coords), noise_frame)) + texel.a - 0.5));
    @end

    @if(o_alpha)
        @if(o_alpha_threshold)
            if (texel.a < 8.0 / 256.0) discard;
        @end
        @if(o_invisible)
            texel.a = 0.0;
        @end
    @end

    PSOutput output;
    @if(o_alpha)
        @if(o_model_opacity)
            @if(o_shadow_eye && o_textures[0])
                texel.a *= lerp(model_opacity, 1.0, eyeHighlight);
            @else
                texel.a *= model_opacity;
            @end
        @end
        @if(srgb_mode)
            output.color = fromLinear(texel);
        @else
            output.color = texel;
        @end
    @else
        @if(o_model_opacity)
            @if(srgb_mode)
                @if(o_shadow_eye && o_textures[0])
                    output.color = fromLinear(float4(texel, lerp(model_opacity, 1.0, eyeHighlight)));
                @else
                    output.color = fromLinear(float4(texel, model_opacity));
                @end
            @else
                @if(o_shadow_eye && o_textures[0])
                    output.color = float4(texel, lerp(model_opacity, 1.0, eyeHighlight));
                @else
                    output.color = float4(texel, model_opacity);
                @end
            @end
        @else
            @if(srgb_mode)
                output.color = fromLinear(float4(texel, 1.0));
            @else
                output.color = float4(texel, 1.0);
            @end
        @end
    @end
    @if(o_prim_depth)
        output.depth = prim_depth;
    @end
    return output;
}
