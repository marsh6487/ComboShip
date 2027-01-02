@prism(type='fragment', name='Fast3D Fragment Shader', version='1.0.0', description='Ported shader to prism', author='Emill & Prism Team')

@{GLSL_VERSION}

@if(VERTEX_SHADER)
    @{attr} vec4 aVtxPos;

    @for(i in 0..2)
        @if(o_textures[i])
            @{attr} vec2 aTexCoord@{i};
            @{out} vec2 vTexCoord@{i};
            @{update_floats(2)}
            @for(j in 0..2)
                @if(o_clamp[i][j])
                    @if(j == 0)
                        @{attr} float aTexClampS@{i};
                        @{out} float vTexClampS@{i};
                    @else
                        @{attr} float aTexClampT@{i};
                        @{out} float vTexClampT@{i};
                    @end
                    @{update_floats(1)}
                @end
            @end
        @end
    @end

    @if(o_fog)
        @{attr} vec4 aFog;
        @{out} vec4 vFog;
        @{update_floats(4)}
    @end

    @if(o_grayscale)
        @{attr} vec4 aGrayscaleColor;
        @{out} vec4 vGrayscaleColor;
        @{update_floats(4)}
    @end

    @if(o_toon)
        @{attr} vec3 aNormal;
        @{out} vec3 vNormal;
        @{update_floats(3)}
    @end
    @if(o_medallion)
        @{attr} vec3 aFormPosition;
        @{out} vec3 vFormPosition;
        @{update_floats(3)}
    @end

    @for(i in 0..o_inputs)
        @if(o_alpha)
            @{attr} vec4 aInput@{i + 1};
            @{out} vec4 vInput@{i + 1};
            @{update_floats(4)}
        @else
            @{attr} vec3 aInput@{i + 1};
            @{out} vec3 vInput@{i + 1};
            @{update_floats(3)}
        @end
    @end

    void main() {
        @for(i in 0..2)
            @if(o_textures[i])
                vTexCoord@{i} = aTexCoord@{i};
                @for(j in 0..2)
                    @if(o_clamp[i][j])
                        @if(j == 0)
                            vTexClampS@{i} = aTexClampS@{i};
                        @else
                            vTexClampT@{i} = aTexClampT@{i};
                        @end
                    @end
                @end
            @end
        @end
        @if(o_fog)
            vFog = aFog;
        @end
        @if(o_grayscale)
            vGrayscaleColor = aGrayscaleColor;
        @end
        @if(o_toon)
            vNormal = aNormal;
        @end
        @if(o_medallion)
            vFormPosition = aFormPosition;
        @end
        @for(i in 0..o_inputs)
            vInput@{i + 1} = aInput@{i + 1};
        @end
        gl_Position = aVtxPos;
        @if(opengles)
            gl_Position.z *= 0.3f;
        @end
    }
@else
    @if(core_opengl || opengles)
    out vec4 vOutColor;
    @end

    @for(i in 0..2)
        @if(o_textures[i])
            @{attr} vec2 vTexCoord@{i};
            @for(j in 0..2)
                @if(o_clamp[i][j])
                    @if(j == 0)
                        @{attr} float vTexClampS@{i};
                    @else
                        @{attr} float vTexClampT@{i};
                    @end
                @end
            @end
        @end
    @end

    @if(o_model_opacity) uniform float model_opacity;
    @if(o_fog) @{attr} vec4 vFog;
    @if(o_grayscale) @{attr} vec4 vGrayscaleColor;
    @if(o_toon) @{attr} vec3 vNormal;
    @if(o_medallion)
        @{attr} vec3 vFormPosition;
#ifdef GL_ES
        precision highp sampler3D;
        precision highp float;
#endif
        uniform sampler3D medallionField;
        uniform float medallion_seconds;
        @if(o_hydromancer)
            uniform sampler2D medallionScene;
        @end
    @end

    @for(i in 0..o_inputs)
        @if(o_alpha)
            @{attr} vec4 vInput@{i + 1};
        @else
            @{attr} vec3 vInput@{i + 1};
        @end
    @end

    @if(o_textures[0]) uniform sampler2D uTex0;
    @if(o_textures[1]) uniform sampler2D uTex1;

    @if(o_masks[0]) uniform sampler2D uTexMask0;
    @if(o_masks[1]) uniform sampler2D uTexMask1;

    @if(o_blend[0]) uniform sampler2D uTexBlend0;
    @if(o_blend[1]) uniform sampler2D uTexBlend1;

    uniform int frame_count;
    uniform float noise_scale;
    @if((o_shadow_eye && o_grayscale && o_textures[0]) || o_hydromancer || o_hydromancer_eye || o_luminary || o_luminary_eye || o_soulweaver || o_zephyr || o_nightstalker || o_pyreborn || o_spiritual_caustic)
    uniform float shadow_eye_phase;
    @end

    @if(o_toon && !o_hydromancer && !o_luminary && !o_soulweaver && !o_zephyr && !o_nightstalker && !o_pyreborn)
    uniform vec3 toon_light_dir;
    uniform vec3 toon_light_color;
    uniform vec3 toon_ambient;
    uniform float toon_ramp_center;
    uniform float toon_ramp_softness;
    uniform float toon_highlight_intensity;
    uniform float toon_shadow_intensity;
    uniform float toon_debug;
    @end

    @if(o_prim_depth)
    uniform float prim_depth;
    @end

    uniform int texture_width[2];
    uniform int texture_height[2];
    uniform int texture_filtering[2];

    #define TEX_OFFSET(off) @{texture}(tex, texCoord - off / texSize)
    #define WRAP(x, low, high) mod((x)-(low), (high)-(low)) + (low)

    @if(o_medallion)
// R3 SURFACE BEGIN
// Position is measured in player heights, with Z up and -Y forward.
#define MEDALLION_SAMPLE(at) textureLod(medallionField, (at), 0.0)
float hi(float x) { return clamp(x, 0.0, 1.0); }
float sq(float x) { return x*x; }
float ridge(float x, float width) { return 1.0 / (1.0 + sq(x / width)); }
vec3 livingSurface(vec3 v, vec3 n, float l, float t, float hair, vec2 pixel) {
    n = dot(n,n) > 0.000001 ? normalize(n) : vec3(0.,0.,1.);
    if(n.z<0.) n=-n;
    float edge=1.-min(n.z,1.);
    float rim=edge*edge;
    float k=hi(dot(n,normalize(vec3(-.44,.68,.77))));
    vec3 q=v;
    @if(o_hydromancer)
    // Flowing dielectric water, not emissive cellular edges. The two
    // stretched volumes advect downhill at different velocities; the finer
    // layer bends over the broad sheet, rather than outlining every cell.
    vec3 stream=vec3(.029,.012,.215);
    vec3 broad=MEDALLION_SAMPLE(q*vec3(1.75,1.75,.91)+t*stream).rgb-.5;
    vec3 fine=MEDALLION_SAMPLE(q*vec3(4.6,4.6,2.15)+broad*.23+t*vec3(-.053,.029,.37)).rgb-.5;
    float wave=sin(q.z*34.+q.x*13.+q.y*7.+broad.x*6.2+t*3.6);
    float crossWave=sin(q.z*23.-q.x*17.+q.y*11.+broad.y*5.8+t*2.5);
    vec3 slope=vec3(broad.x*.89+fine.x*.59, broad.y*.93+fine.y*.61, broad.z*.33);
    slope.xy+=vec2(wave*.091+crossWave*.051, crossWave*.095-wave*.065);
    // Perturb along the surface, so a crest changes reflection and
    // refraction together while the original body silhouette is unchanged.
    vec3 wn=normalize(n+slope-n*dot(n,slope));
    vec3 r=reflect(vec3(0.,0.,-1.),wn);
    // R4 TRANSMISSION BEGIN
    vec3 back = vec3(.24,.32,.35);
    vec2 extent = vec2(textureSize(medallionScene, 0));
    if (extent.x > 1.0) {
        vec2 offset = (wn.xy*.032 + slope.xy*.041 + fine.yz*.024) * vec2(extent.y / extent.x, 1.0);
        vec2 sampleUV = clamp(pixel / extent - offset, .001, .999);
        back = textureLod(medallionScene, sampleUV, 0.0).rgb;
    }
    // R4 TRANSMISSION END
    // Beer-like channel absorption over an approximate body path length.
    // Use scene contrast as transmitted light, preserving the appearance of
    // clear water in sun and dark interiors. No additive cyan rim.
    float facing=hi(wn.z);
    float depthWave=hi(.53+.24*wave+.16*crossWave+.36*broad.z);
    float travel=.35+.27*facing+.40*depthWave;
    vec3 absorption=exp(-travel*vec3(.98,.29,.21));
    vec3 tint=vec3(.044,.105,.112)*(1.-.27*l);
    vec3 transmitted=back*absorption+tint*(.63+.37*facing);
    // Water's dielectric reflectance is near 2% at normal incidence and
    // rises at grazing angles. The reflection proxy is deliberately neutral
    // and broad, with tight white glints on individual moving crests.
    float fresnel=.021+.979*pow(1.-facing,5.);
    float sky=hi(.43+.56*r.y);
    float ribbon=exp(-sq((r.y-.36-.10*sin(r.x*5.))/ .19));
    vec3 reflected=mix(vec3(.14,.24,.26),vec3(.68,.76,.77),sky);
    reflected+=vec3(.32,.34,.34)*ribbon;
    float key=pow(hi(dot(wn,normalize(vec3(-.48,.63,.86)))),37.);
    float fill=pow(hi(dot(wn,normalize(vec3(.66,.16,.91)))),71.);
    float glints=(key*.66+fill*.43)*(.79+.21*wave);
    // Soft internal caustic pools on the crests. No cell-distance channel
    // and no line network: the white water highlights must stay local.
    float focus=smoothstep(.42,.96,.50+.34*wave+.16*crossWave);
    float scatter=hi(.45+.23*wave+broad.y*.77+fine.z*.33);
    float fold=1.-smoothstep(.065,.29,abs(wave+.43*crossWave+.39*fine.z));
    float crest=fold*smoothstep(.14,.68,.50+.50*crossWave+broad.x*.42);
    vec3 body=mix(transmitted,reflected,fresnel);
    body+=vec3(.075,.176,.193)*scatter*(1.-fresnel);
    body+=vec3(.40,.55,.56)*focus*(.23+.25*facing)*(1.-fresnel);
    body+=vec3(.52,.68,.69)*crest*(.13+.14*k)*(1.-fresnel);
    body+=vec3(.87,.94,.98)*glints;
    return body;
    @end
    @if(o_luminary)
    // Threads of light growing from the heart, wrapping around the shoulders.
    vec3 a=MEDALLION_SAMPLE(q*1.58-vec3(0.,0.,.13*t)).rgb-.5;
    vec3 d=q-vec3(.0,-.067,.677);
    float pulse=.50+.50*sin(t*3.7-length(d)*35.+a.y*3.);
    float radius=length(d+a*.035);
    float corona=exp(-radius*17.)*(.7+.6*pulse);
    vec4 threads=MEDALLION_SAMPLE(q*vec3(4.3,4.1,1.75)+a*.21+.09*n-vec3(.0,.05,.24)*t);
    float strand=ridge(threads.a,.052)*(.22+.95*pulse);
    float shimmer=ridge(sin(radius*40.+a.x*4.-3.6*t),.146)*threads.g;
    float illum=hi(.15+.60*k+.16*l+.38*a.z+.23*pulse+corona*.37-.28);
    vec3 c=mix(vec3(.42,.136,.022),vec3(1.,.735,.19),illum);
    c+=vec3(.72,.67,.48)*(strand+shimmer*.7+rim*.88+corona*.92);
    c+=vec3(1.,.84,.58)*(.48*pow(k,18.)+.18*sq(pulse));
    return c;
    @end
    @if(o_soulweaver)
    // Suspended curtains at different depths. Two colours shift in parallax.
    vec3 a=MEDALLION_SAMPLE(q*1.64+vec3(-.09,.035,-.097)*t).rgb-.5;
    vec3 d=q+vec3(n.xy*.032,0.);
    vec4 b=MEDALLION_SAMPLE(d*vec3(3.65,3.2,1.5)+a*.24-vec3(.04,.0,.17)*t);
    float veil=sin(d.z*28.-d.x*22.+5.*a.x+t*3.2+2.*b.b);
    float arc=ridge(veil,.155)*(.25+b.r);
    float opal=hi(.50+.50*sin(q.z*13.+a.z*4.+t*1.94+n.x*2.3));
    float vapour=hi(1.8*b.g-.54+a.y);
    vec3 c=mix(vec3(.15,.042,.31),vec3(.47,.195,.58),opal);
    c+=vec3(.30,.18,.41)*(k*.73+l*.22+vapour*.75);
    c+=mix(vec3(.17,.87,1.),vec3(.95,.46,.86),opal)*(arc*.56+rim*.75+sq(vapour)*.35);
    c+=vec3(.4,.76,1.)*ridge(b.a,.055)*hi(3.*a.z+.1);
    return c+vec3(.5,.45,.67)*pow(k,21.);
    @end
    @if(o_zephyr)
    // Long wind ribbons on a helical path with a second fine trailing edge.
    vec3 a=MEDALLION_SAMPLE(q*vec3(1.1,1.6,2.2)+vec3(.22,.035,-.25)*t).rgb-.5;
    float h=q.z+.56*q.x+.59*q.y+.055*sin(q.x*17.-t*2.6+q.z*7.2)+.09*a.x;
    float slope=sin(h*30.-t*5.1+n.y*1.2);
    vec4 b=MEDALLION_SAMPLE(vec3(q.x*.98,q.y*1.1,h*5.6)+vec3(.45*t,0.,-.36*t)+a*.16);
    float wisps=ridge(slope+.12*b.r,.106)*(.50+.55*b.b);
    wisps*=smoothstep(.1,.61,b.g);
    wisps+=ridge(slope-.31,.074)*b.g*.60;
    float crosswind=sin(q.y*28.-q.z*16.+2.1*sin(q.x*23.-t*1.45)+t*2.9+a.z*3.);
    wisps+=ridge(crosswind,.16)*hi(1.4*b.b-.25);

    float gust=hi(.46+.24*slope+.18*crosswind+.64*a.y+.54*(b.r-.5));
    vec3 c=mix(vec3(.018,.205,.172),vec3(.42,.88,.61),hi(.16+.68*gust+.24*k+.17*l-.15));
    c+=vec3(.74,1.,.86)*(.79*wisps+.62*rim+.22*sq(gust));
    return c;
    @end
    @if(o_nightstalker)
    // Rolling graphite smoke and sparse, short-lived red fissures.
    vec3 a=MEDALLION_SAMPLE(q*vec3(2.1,2.4,1.7)-vec3(.02,.06,.22)*t).rgb-.5;
    vec4 b=MEDALLION_SAMPLE(q*vec3(4.8,4.1,3.)+.27*a-vec3(-.04,.01,.44)*t);
    float smoke=hi(.44+1.17*a.z+.85*(b.b-.5));
    float coal=hi(2.7*smoke-1.85);
    float spark=ridge(b.a,.068)*coal;
    vec3 c=vec3(.027,.021,.048)+vec3(.24,.22,.29)*(.23*l+.41*k+.65*smoke*smoke)+vec3(.29,.22,.29)*rim;
    c+=vec3(.94,.04,.075)*(spark+.135*coal);
    vec3 ash=vec3(.30,.28,.36)+vec3(.51,.53,.55)*(.61*k+.59*smoke+.42*rim);
    return mix(c,ash,hair);
    @end
    @if(o_pyreborn)
    // Advected heat rises in tapering plumes. Burning fronts border cooler crust.
    vec3 a=MEDALLION_SAMPLE(q*vec3(2.44,2.44,1.43)-vec3(.0,.0,.236)*t).rgb-.5;
    vec4 b=MEDALLION_SAMPLE(q*vec3(5.3,5.5,2.4)+a*vec3(.26,.26,.088)-vec3(.01,.06,.57)*t);
    float flame=hi(.49+.93*a.x+.87*(b.r-.5)+.105*k+.125*rim+.11*l-.14+hair*.24);
    float veins=ridge(b.a,.075)*hi(.35+1.55*a.y+.72*(b.g-.5));
    float h=hi(flame+.38*veins);
    vec3 c=mix(vec3(.118,.007,.015),vec3(.83,.076,.008),smoothstep(.09,.52,h));
    c=mix(c,vec3(1.,.53,.04),smoothstep(.51,.79,h));
    c=mix(c,vec3(1.,.97,.51),smoothstep(.79,1.,h));
    return c+vec3(.50,.19,.044)*rim+veins*vec3(.65,.30,.03);
    @end
}
#undef MEDALLION_SAMPLE
// R3 SURFACE END
@end

@if(o_hydromancer)
// HYDROMANCER WATER BEGIN: same math on every backend.
struct HydroSurface {
    vec3 color;
};

HydroSurface hydroSurface(vec3 albedo, vec3 rawNormal, vec2 screenPx, float phase) {
    // View-space two-layer flow: smooth normal-space currents and a small
    // screen-space phase variation avoid sourcing patterns from atlas UV seams.
    vec3 n = rawNormal * inversesqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float t = phase * 6.2831853;
    float flowA = sin(n.y * 3.0 + n.x * 2.0 + screenPx.y * 0.095 + t * 3.0);
    float flowB = sin(n.x * 4.0 - n.y * 2.0 + screenPx.x * 0.083 - t * 2.0 + flowA * 0.8);
    vec3 rn = n + vec3(flowA * 0.09, flowB * 0.10, 0.025 * flowA * flowB);
    rn *= inversesqrt(max(dot(rn, rn), 0.000001));
    float face = clamp(abs(rn.z), 0.0, 1.0);
    float edge = 1.0 - face;
    float fresnel = edge * edge * (0.45 + 0.55 * edge);
    float detail = sqrt(clamp(dot(albedo, vec3(0.299, 0.587, 0.114)), 0.0, 1.0));
    // Respect original atlas luminance (outfit trim, hair and facial detail)
    // rather than swapping UVs or flattening the entire body to one blue.
    vec3 tint = mix(vec3(0.062, 0.16, 0.20), vec3(0.24, 0.39, 0.44), detail);
    float key = clamp(dot(rn, vec3(-0.36, 0.58, 0.73)), 0.0, 1.0);
    float s1 = clamp(dot(rn, vec3(-0.39, 0.59, 0.707)), 0.0, 1.0);
    float s2 = clamp(dot(rn, vec3(0.65, 0.18, 0.738)), 0.0, 1.0);
    // x^32 and x^64: no general pow, no per-fragment loops.
    s1 *= s1; s1 *= s1; s1 *= s1; s1 *= s1; s1 *= s1;
    s2 *= s2; s2 *= s2; s2 *= s2; s2 *= s2; s2 *= s2; s2 *= s2;
    float current = 0.5 + 0.5 * sin(screenPx.y * 0.16 + screenPx.x * 0.065 + flowB * 2.3 + flowA * 1.5 + t * 4.0);
    current *= current; current *= current;
    vec3 color = tint * (0.54 + 0.48 * key);
    color = mix(color, vec3(0.48, 0.59, 0.64), fresnel * 0.72);
    color += vec3(0.87, 0.94, 0.98) * (s1 * 0.46 + s2 * 0.30);
    color += vec3(0.028, 0.049, 0.056) * current;
    HydroSurface result;
    result.color = clamp(color, 0.0, 1.0);
    return result;
}

// HYDROMANCER WATER END
    @end
@if(o_hydromancer_eye)
// HYDROMANCER EYE BEGIN
vec3 hydroEye(vec3 base, vec3 eyeMask, float phase) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.45, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.94 + 0.06 * sin(phase * 6.2831853);
    vec3 glow = mix(vec3(0.05, 0.66, 1.0), vec3(0.94, 1.0, 1.0), core);
    base = mix(base, vec3(0.025, 0.38, 0.92), halo * 0.85);
    return clamp(mix(base, glow * pulse, aperture), 0.0, 1.0);
}
// HYDROMANCER EYE END
@end

@if(o_luminary)
// LUMINARY LIGHT BEGIN: identical math on every backend.
vec3 luminarySurface(vec3 albedo, vec3 rawNormal, vec2 screenPx, float phase) {
    vec3 n = rawNormal * inversesqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
    float light = 0.30 + 0.70 * max(dot(n, normalize(vec3(-0.40, 0.70, 0.80))), 0.0);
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
    float spark = max(dot(n, normalize(vec3(0.36, 0.42, 0.86))), 0.0);
    float s2 = spark * spark;
    float s4 = s2 * s2;
    float s8 = s4 * s4;
    float s16 = s8 * s8;
    spark = s16 * s16 * s16;
    float l = (0.44 + 0.56 * light) * (0.75 + 0.25 * lum);
    vec3 inner = mix(vec3(0.38, 0.205, 0.085), vec3(1.0, 0.88, 0.55), l);
    inner += vec3(0.44, 0.40, 0.28) * rim + vec3(0.28, 0.24, 0.14) * filament * gate
             + vec3(0.13, 0.12, 0.09) * spark;
    float white = clamp(rim * 0.74 + filament * 0.32 + spark * 0.11, 0.0, 0.90);
    return clamp(mix(inner, vec3(1.0, 0.975, 0.87), white), 0.0, 1.0);
}
// LUMINARY LIGHT END
@end
@if(o_luminary_eye)
// LUMINARY EYE BEGIN
vec3 luminaryEye(vec3 base, vec3 eyeMask, float phase) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.45, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.97 + 0.03 * sin(phase * 6.2831853);
    vec3 glow = mix(vec3(1.0, 0.76, 0.26), vec3(1.0, 0.98, 0.79), core);
    base = mix(base, vec3(1.0, 0.75, 0.25), halo * 0.62);
    return clamp(mix(base, glow * pulse, aperture), 0.0, 1.0);
}
// LUMINARY EYE END
@end

@if(o_soulweaver)
// SOULWEAVER BODY BEGIN: identical math on every backend.
vec3 soulweaverSurface(vec3 albedo, vec3 rawNormal, vec2 screenPx, float phase, float copper) {
    vec3 n = rawNormal * inversesqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
    float diffuse = 0.30 + 0.70 * max(dot(n, normalize(vec3(-0.40, 0.65, 0.78))), 0.0);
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
    float pearl = max(dot(n, normalize(vec3(0.29, 0.44, 0.85))), 0.0);
    float p2 = pearl * pearl;
    float p4 = p2 * p2;
    float p8 = p4 * p4;
    pearl = p8 * p8 * p4;
    vec3 low = mix(mix(vec3(0.21, 0.11, 0.39), vec3(0.47, 0.22, 0.43), opal),
                   mix(vec3(0.36, 0.075, 0.035), vec3(0.66, 0.24, 0.065), opal), copper);
    vec3 high = mix(mix(vec3(0.68, 0.62, 0.94), vec3(0.91, 0.61, 0.81), opal),
                    mix(vec3(0.98, 0.43, 0.12), vec3(1.0, 0.70, 0.36), opal), copper);
    float light = (0.34 + 0.66 * diffuse) * (0.66 + 0.34 * lum);
    vec3 inner = mix(low, high, light);
    inner += mix(vec3(0.30, 0.19, 0.36), vec3(0.38, 0.22, 0.07), copper) * rim
           + mix(vec3(0.32, 0.16, 0.35), vec3(0.39, 0.23, 0.10), copper) * veins
           + mix(vec3(0.22, 0.18, 0.29), vec3(0.25, 0.13, 0.04), copper) * pearl;
    float gleam = clamp(rim * 0.56 + veins * 0.26 + pearl * 0.18, 0.0, 0.83);
    vec3 core = mix(vec3(0.97, 0.90, 1.0), vec3(1.0, 0.72, 0.38), copper);
    return clamp(mix(inner, core, gleam), 0.0, 1.0);
}
// SOULWEAVER BODY END
@end
@if(o_soulweaver_eye)
// SOULWEAVER EYE BEGIN
vec3 soulweaverEye(vec3 base, vec3 eyeMask, float phase, float copper) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.45, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.96 + 0.04 * sin(phase * 6.2831853);
    vec3 outer = mix(vec3(0.76, 0.44, 1.0), vec3(1.0, 0.47, 0.12), copper);
    vec3 inner = mix(vec3(0.99, 0.92, 1.0), vec3(1.0, 0.82, 0.47), copper);
    vec3 glow = mix(outer, inner, core);
    base = mix(base, outer, halo * 0.70);
    return clamp(mix(base, glow * pulse, aperture), 0.0, 1.0);
}
// SOULWEAVER EYE END
@end

@if(o_zephyr)
// ZEPHYR AIR BEGIN: identical math on every backend.
vec3 zephyrSurface(vec3 albedo, vec3 rawNormal, vec2 screenPx, float phase) {
    vec3 n = rawNormal * inversesqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
    float diffuse = 0.28 + 0.72 * max(dot(n, normalize(vec3(-0.40, 0.64, 0.83))), 0.0);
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
    vec3 low = mix(vec3(0.045, 0.27, 0.20), vec3(0.15, 0.49, 0.33), cloud);
    vec3 high = mix(vec3(0.29, 0.73, 0.52), vec3(0.74, 0.98, 0.82), cloud);
    vec3 air = mix(low, high, (0.35 + 0.65 * diffuse) * (0.71 + 0.29 * lum));
    air += vec3(0.30, 0.38, 0.31) * rim + vec3(0.43, 0.44, 0.36) * strand;
    return clamp(mix(air, vec3(0.96, 1.0, 0.93), clamp(rim * 0.65 + strand * 0.32, 0.0, 0.83)), 0.0, 1.0);
}
// ZEPHYR AIR END
@end
@if(o_zephyr_eye)
// ZEPHYR EYE BEGIN
vec3 zephyrEye(vec3 base, vec3 eyeMask, float phase) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.45, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.96 + 0.04 * sin(phase * 6.2831853);
    vec3 glow = mix(vec3(0.55, 1.0, 0.73), vec3(0.94, 1.0, 0.92), core);
    base = mix(base, vec3(0.30, 0.83, 0.46), halo * 0.70);
    return clamp(mix(base, glow * pulse, aperture), 0.0, 1.0);
}
// ZEPHYR EYE END
@end
@if(o_pyreborn)
// PYREBORN SURFACE BEGIN: identical math on every backend.
vec3 pyrebornSurface(vec3 albedo, vec3 rawNormal, vec2 screenPx, float phase) {
    vec3 n = rawNormal * inversesqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = clamp(dot(albedo, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);
    float diffuse = 0.18 + 0.82 * max(dot(n, normalize(vec3(-0.40, 0.64, 0.83))), 0.0);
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
    vec3 color = mix(vec3(0.19, 0.018, 0.009), vec3(0.97, 0.20, 0.024),
        smoothstep(0.16, 0.67, heat));
    color = mix(color, vec3(1.0, 0.80, 0.31), smoothstep(0.60, 1.0, heat));
    // Retain the near-black pigmentation sculpting lashes and outfit detail.
    float pigment = mix(0.44, 1.0, smoothstep(0.025, 0.28, lum));
    return clamp((color + filament * vec3(0.22, 0.08, 0.006)) * pigment, 0.0, 1.0);
}
// PYREBORN SURFACE END
@end
@if(o_pyreborn_eye)
// PYREBORN EYE BEGIN
vec3 pyrebornEye(vec3 base, vec3 eyeMask, vec2 uv, float phase) {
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
    vec3 amber = mix(vec3(1.0, 0.68, 0.10), vec3(1.0, 0.89, 0.30), flame);
    vec3 whiteHot = mix(vec3(1.0, 0.91, 0.38), vec3(1.0, 0.99, 0.78), flame);
    vec3 glow = mix(amber, whiteHot, 0.50 + 0.50 * core);
    return clamp(mix(base, glow * pulse, aperture), 0.0, 1.0);
}
// PYREBORN EYE END
@end
@if(o_pyreborn_hair)
// PYREBORN HAIR BEGIN
vec3 pyrebornHair(vec3 base, vec3 rawNormal, float albedo, float mask) {
    vec3 n = rawNormal * inversesqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float diffuse = 0.18 + 0.82 * max(dot(n, normalize(vec3(-0.40, 0.64, 0.83))), 0.0);
    float edge = 1.0 - clamp(abs(n.z), 0.0, 1.0);
    // Preserve the moving molten surface inside the known hair chart and
    // raise it to the brighter golden flame seen in the accepted preview.
    float heat = 0.45 * base.r + 0.28 * diffuse + 0.20 * edge * edge + 0.18 * clamp(albedo, 0.0, 1.0);
    vec3 hair = mix(vec3(0.50, 0.045, 0.008), vec3(1.0, 0.70, 0.18), smoothstep(0.18, 0.80, heat));
    return mix(base, hair, smoothstep(0.05, 0.60, mask));
}
// PYREBORN HAIR END
@end
@if(o_nightstalker)
// NIGHTSTALKER SURFACE BEGIN: identical math on every backend.
vec3 nightstalkerSurface(vec3 albedo, vec3 rawNormal, vec2 screenPx, float phase) {
    vec3 n = rawNormal * inversesqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
    float diffuse = 0.30 + 0.70 * max(dot(n, normalize(vec3(-0.40, 0.64, 0.83))), 0.0);
    float edge = 1.0 - clamp(abs(n.z), 0.0, 1.0);
    float rim = edge * edge;
    float t = phase * 6.2831853;
    // Muted graphite ripple, never color-key on skin or unknown outfit maps.
    float flow = 0.5 + 0.5 * sin(screenPx.y * 0.16 + screenPx.x * 0.09 +
        2.1 * sin(n.y * 5.0 + screenPx.x * 0.06 + t) - t * 3.0);
    float ripple = flow * flow * flow * flow;
    float grey = 0.075 + 0.15 * lum + diffuse * 0.04 + 0.13 * rim + ripple * 0.045;
    return clamp(vec3(grey * 0.92, grey * 0.96, grey), 0.0, 1.0);
}
// NIGHTSTALKER SURFACE END
@end
@if(o_nightstalker_eye)
// NIGHTSTALKER EYE BEGIN
vec3 nightstalkerEye(vec3 base, vec3 eyeMask, float phase) {
    float aperture = smoothstep(0.02, 0.85, eyeMask.g);
    float core = smoothstep(0.40, 0.96, min(eyeMask.g, eyeMask.b));
    float halo = eyeMask.b * (1.0 - aperture);
    float pulse = 0.94 + 0.06 * sin(phase * 6.2831853);
    vec3 glow = mix(vec3(0.65, 0.006, 0.025), vec3(1.0, 0.08, 0.14), core);
    base = mix(base, vec3(0.29, 0.012, 0.04), halo * 0.64);
    return clamp(mix(base, glow * pulse, aperture), 0.0, 1.0);
}
// NIGHTSTALKER EYE END
@end
@if(o_nightstalker_hair)
// NIGHTSTALKER HAIR BEGIN
vec3 nightstalkerHair(vec3 base, vec3 rawNormal, float albedo, float mask) {
    vec3 n = rawNormal * inversesqrt(max(dot(rawNormal, rawNormal), 0.000001));
    if (n.z < 0.0) n = -n;
    float diffuse = 0.28 + 0.72 * max(dot(n, normalize(vec3(-0.40, 0.64, 0.83))), 0.0);
    float ash = 0.40 + 0.32 * diffuse + 0.13 * clamp(albedo, 0.0, 1.0);
    return mix(base, vec3(ash, ash, ash * 0.99), smoothstep(0.05, 0.60, mask));
}
// NIGHTSTALKER HAIR END
@end
@if(o_nightstalker_veil || o_nightstalker_blink)
// NIGHTSTALKER COVERAGE BEGIN
float nightstalkerCoverage(vec2 screenPx) {
    // Stable screen-door coverage preserves depth at surviving fragments;
    // an identical pixel cannot reveal an internal/rear surface in the shell.
    return fract(dot(floor(screenPx), vec2(0.75487766, 0.56984029)));
}
// NIGHTSTALKER COVERAGE END
@end



    float random(in vec3 value) {
        float random = dot(sin(value), vec3(12.9898, 78.233, 37.719));
        return fract(sin(random) * 143758.5453);
    }

    vec4 fromLinear(vec4 linearRGB){
        bvec3 cutoff = lessThan(linearRGB.rgb, vec3(0.0031308));
        vec3 higher = vec3(1.055)*pow(linearRGB.rgb, vec3(1.0/2.4)) - vec3(0.055);
        vec3 lower = linearRGB.rgb * vec3(12.92);
        return vec4(mix(higher, lower, cutoff), linearRGB.a);
    }

    vec4 filter3point(in sampler2D tex, in vec2 texCoord, in vec2 texSize) {
        vec2 offset = fract(texCoord*texSize - vec2(0.5));
        offset -= step(1.0, offset.x + offset.y);
        vec4 c0 = TEX_OFFSET(offset);
        vec4 c1 = TEX_OFFSET(vec2(offset.x - sign(offset.x), offset.y));
        vec4 c2 = TEX_OFFSET(vec2(offset.x, offset.y - sign(offset.y)));
        return c0 + abs(offset.x)*(c1-c0) + abs(offset.y)*(c2-c0);
    }

    vec4 hookTexture2D(in int id, sampler2D tex, in vec2 uv, in vec2 texSize) {
    @if(o_three_point_filtering)
        if(texture_filtering[id] == @{FILTER_THREE_POINT}) {
            return filter3point(tex, uv, texSize);
        }
    @end
        return @{texture}(tex, uv);
    }

    #define TEX_SIZE(tex) vec2(texture_width[tex], texture_height[tex])

    void main() {
        @for(i in 0..2)
            @if(o_textures[i])
                @{s = o_clamp[i][0]}
                @{t = o_clamp[i][1]}

                vec2 texSize@{i} = TEX_SIZE(@{i});

                @if(!s && !t)
                    vec2 vTexCoordAdj@{i} = vTexCoord@{i};
                @else
                    @if(s && t)
                        vec2 vTexCoordAdj@{i} = clamp(vTexCoord@{i}, 0.5 / texSize@{i}, vec2(vTexClampS@{i}, vTexClampT@{i}));
                    @elseif(s)
                        vec2 vTexCoordAdj@{i} = vec2(clamp(vTexCoord@{i}.s, 0.5 / texSize@{i}.s, vTexClampS@{i}), vTexCoord@{i}.t);
                    @else
                        vec2 vTexCoordAdj@{i} = vec2(vTexCoord@{i}.s, clamp(vTexCoord@{i}.t, 0.5 / texSize@{i}.t, vTexClampT@{i}));
                    @end
                @end

                vec4 texVal@{i} = hookTexture2D(@{i}, uTex@{i}, vTexCoordAdj@{i}, texSize@{i});

                @if(o_masks[i])
                    @if(opengles) 
                        vec2 maskSize@{i} = vec2(textureSize(uTexMask@{i}, 0));
                    @else 
                        vec2 maskSize@{i} = textureSize(uTexMask@{i}, 0);
                    @end

                    vec4 maskVal@{i} = hookTexture2D(@{i}, uTexMask@{i}, vTexCoordAdj@{i}, maskSize@{i});

                    @if(o_blend[i])
                        vec4 blendVal@{i} = hookTexture2D(@{i}, uTexBlend@{i}, vTexCoordAdj@{i}, texSize@{i});
                    @else
                        vec4 blendVal@{i} = vec4(0, 0, 0, 0);
                    @end

                    texVal@{i} = mix(texVal@{i}, blendVal@{i}, maskVal@{i}.a);
                @end
            @end
        @end

        @if(o_alpha) 
            vec4 texel;
        @else 
            vec3 texel;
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
                texel = vec4(@{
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

        texel = WRAP(texel, -0.51, 1.51);
        texel = clamp(texel, 0.0, 1.0);
        // TODO discard if alpha is 0?

        @if(o_toon && !o_hydromancer && !o_luminary && !o_soulweaver && !o_zephyr && !o_nightstalker && !o_pyreborn)
            vec3 toonN = normalize(vNormal);
            float toonNL = dot(toonN, normalize(toon_light_dir)) * 0.5 + 0.5;
            float toonRamp = smoothstep(toon_ramp_center - toon_ramp_softness,
                                        toon_ramp_center + toon_ramp_softness, toonNL);
            vec3 toonLit = toon_ambient + toon_light_color * toon_highlight_intensity;
            vec3 toonShadow = mix(toonLit, toon_ambient, toon_shadow_intensity);
            if (toon_debug > 0.5) {
                texel.rgb = vec3(toonRamp);
            } else {
                texel.rgb = clamp(texel.rgb * mix(toonShadow, toonLit, toonRamp), 0.0, 1.0);
            }
        @end
        @if(o_medallion)
        // R3 DRAW BEGIN
        bool useLiving = textureSize(medallionField, 0).x > 1 && vFormPosition.z > -1000.0;
        @if(o_soulweaver_echo)
            useLiving = false;
        @end
        if (useLiving) {
            vec3 q = vFormPosition;
            float luma = dot(texel.rgb, vec3(.299, .587, .114));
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
            vec3 living = livingSurface(q, vNormal, luma, medallion_seconds, hair, gl_FragCoord.xy);
            float face = smoothstep(.754,.79,q.z) * (1.-smoothstep(.85,.90,q.z)) * (1.-hair);
            living *= 1.-.30*face;
            vec3 excess = max(living-vec3(.84,.84,.84), vec3(0.,0.,0.));
            texel.rgb = min(living, vec3(.84,.84,.84)) + excess/(1.+excess*5.8);
        }
        // R3 DRAW END
        @end
        @if(o_hydromancer)
            @if(o_medallion)
            if (!useLiving) {
            @end
            @if(o_hydromancer_eye)
            HydroSurface water = hydroSurface(vec3(texVal0.r, texVal0.r, texVal0.r), vNormal, gl_FragCoord.xy * noise_scale, shadow_eye_phase);
        @else
            HydroSurface water = hydroSurface(texel.rgb, vNormal, gl_FragCoord.xy * noise_scale, shadow_eye_phase);
        @end
            texel.rgb = water.color;
            @if(o_medallion)
            }
            @end
        @end
        @if(o_hydromancer_eye)
            @if(!o_hydromancer)
                texel.rgb = mix(vec3(0.035, 0.20, 0.29), vec3(0.19, 0.55, 0.68), sqrt(clamp(texVal0.r, 0.0, 1.0)));
            @end
            texel.rgb = hydroEye(texel.rgb, texVal0.rgb, shadow_eye_phase);
        @end
        @if(o_luminary)
            @if(o_toon)
                vec3 luminaryNormal = vNormal;
            @else
                vec3 luminaryNormal = vec3(0.0, 0.0, 1.0);
            @end
            @if(o_luminary_eye)
                vec3 luminaryAlbedo = vec3(texVal0.r, texVal0.r, texVal0.r);
            @else
                vec3 luminaryAlbedo = texel.rgb;
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = luminarySurface(luminaryAlbedo, luminaryNormal, gl_FragCoord.xy * noise_scale, shadow_eye_phase);
            @if(o_luminary_eye)
                texel.rgb = luminaryEye(texel.rgb, texVal0.rgb, shadow_eye_phase);
            @end
        @end
        @if(o_soulweaver)
            @if(o_toon)
                vec3 spiritNormal = vNormal;
            @else
                vec3 spiritNormal = vec3(0.0, 0.0, 1.0);
            @end
            @if(o_soulweaver_eye)
                vec3 spiritAlbedo = vec3(texVal0.r, texVal0.r, texVal0.r);
            @else
                vec3 spiritAlbedo = texel.rgb;
            @end
            @if(o_soulweaver_echo)
                const float spiritEcho = 1.0;
            @else
                const float spiritEcho = 0.0;
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = soulweaverSurface(spiritAlbedo, spiritNormal, gl_FragCoord.xy * noise_scale, shadow_eye_phase, spiritEcho);
            @if(o_soulweaver_eye)
                texel.rgb = soulweaverEye(texel.rgb, texVal0.rgb, shadow_eye_phase, spiritEcho);
            @end
        @end
        @if(o_zephyr)
            @if(o_toon)
                vec3 zephyrNormal = vNormal;
            @else
                vec3 zephyrNormal = vec3(0.0, 0.0, 1.0);
            @end
            @if(o_zephyr_eye)
                vec3 zephyrAlbedo = vec3(texVal0.r, texVal0.r, texVal0.r);
            @else
                vec3 zephyrAlbedo = texel.rgb;
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = zephyrSurface(zephyrAlbedo, zephyrNormal, gl_FragCoord.xy * noise_scale, shadow_eye_phase);
            @if(o_zephyr_eye)
                texel.rgb = zephyrEye(texel.rgb, texVal0.rgb, shadow_eye_phase);
            @end
        @end
        @if(o_pyreborn)
            @if(o_toon)
                vec3 fireNormal = vNormal;
            @else
                vec3 fireNormal = vec3(0.0, 0.0, 1.0);
            @end
            @if(o_pyreborn_eye)
                vec3 fireAlbedo = vec3(texVal0.r, texVal0.r, texVal0.r);
            @else
                @if(o_pyreborn_hair_mask)
                    // The vetted packed hair texture keeps luminance in green and coverage in blue.
                    vec3 fireAlbedo = vec3(texVal0.g, texVal0.g, texVal0.g);
                @else
                    vec3 fireAlbedo = texel.rgb;
                @end
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = pyrebornSurface(fireAlbedo, fireNormal, gl_FragCoord.xy * noise_scale, shadow_eye_phase);
            @if(o_pyreborn_eye)
                texel.rgb = pyrebornEye(texel.rgb, texVal0.rgb, vTexCoordAdj0, shadow_eye_phase);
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
                    dot(fireAlbedo, vec3(0.299, 0.587, 0.114)), fireHairMask);
            @end
        @end
        @if(o_nightstalker)
            @if(o_toon)
                vec3 nightNormal = vNormal;
            @else
                vec3 nightNormal = vec3(0.0, 0.0, 1.0);
            @end
            @if(o_nightstalker_eye)
                vec3 nightAlbedo = vec3(texVal0.r, texVal0.r, texVal0.r);
            @else
                @if(o_nightstalker_hair_mask)
                    // Reuse the native ash atlas; blue stores hair coverage.
                    vec3 nightAlbedo = vec3(texVal0.g, texVal0.g, texVal0.g);
                @else
                    vec3 nightAlbedo = texel.rgb;
                @end
            @end
            @if(o_medallion)
            if (!useLiving)
            @end
            texel.rgb = nightstalkerSurface(nightAlbedo, nightNormal, gl_FragCoord.xy * noise_scale, shadow_eye_phase);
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
                    dot(nightAlbedo, vec3(0.299, 0.587, 0.114)), nightHairMask);
            @end
            @if(o_nightstalker_veil)
                if (nightstalkerCoverage(gl_FragCoord.xy * noise_scale) < 0.12) discard;
            @end
            @if(o_nightstalker_blink)
                if (nightstalkerCoverage(gl_FragCoord.xy * noise_scale) < 0.88) discard;
            @end
        @end
        @if(o_spiritual_caustic)
            vec2 cq = (gl_FragCoord.xy * noise_scale) * 0.155;
            float ct = shadow_eye_phase * 6.2831853;
            float c1 = sin(cq.x + 0.72*sin(cq.y*0.78+ct) + 0.42*sin(cq.y*1.62-ct*2.0));
            float c2 = sin(cq.y + 0.83*sin(cq.x*0.72-ct) + 0.38*sin(cq.x*1.41+ct*2.0));
            float cf = pow(max(0.0, 1.0-abs(c1*c2)), 10.0);
            float ce = cf*(0.44+0.56*pow(0.5+0.5*sin(cq.x*0.59+cq.y*0.41+ct),2.0));
            texel.rgb = min(texel.rgb + vec3(0.16,0.34,0.40)*ce, vec3(1.0));
        @end
        @if(o_fog)
            @if(o_alpha)
                texel = vec4(mix(texel.rgb, vFog.rgb, vFog.a), texel.a);
            @else
                texel = mix(texel, vFog.rgb, vFog.a);
            @end
        @end

        @if(o_texture_edge && o_alpha)
            if (texel.a > 0.19) texel.a = 1.0; else discard;
        @end

        @if(o_alpha && o_noise)
            texel.a *= floor(clamp(random(vec3(floor(gl_FragCoord.xy * noise_scale), float(frame_count))) + texel.a, 0.0, 1.0));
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
                    intensity = 0.243 + vGrayscaleColor.a * 0.13;
                @end
            @end
            vec3 new_texel = vGrayscaleColor.rgb * intensity;
            @if(o_shadow_hair && o_textures[0])
                @if(o_shadow_hair_mask)
                    // The shared baseline atlas stores albedo in green and ash coverage in blue.
                    float hairCoverage = smoothstep(0.05, 0.60, texVal0.b);
                @else
                    float hairCoverage = 1.0;
                @end
                float ash = 0.38 + vGrayscaleColor.a * 0.30;
                new_texel = mix(new_texel, vec3(ash, ash, ash), hairCoverage);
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
                    vec3 eyeSample = texVal0.rgb;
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
                        float flow = dot(vTexCoordAdj0, vec2(24.0, 92.0));
                        float curl = 0.55 * sin(vTexCoordAdj0.x * 38.0 + phase);
                    @end
                @end
                // The packed red channel bounds a short flare past the outer lid.
                @if((o_shadow_eye_aperture && !o_shadow_eye_cutout) || (o_shadow_eye_cutout && o_shadow_iris_alpha && o_alpha))
                    float plume = texVal0.r * (1.0 - eyeHighlight);
                    float drift = dot(vTexCoordAdj0, vec2(28.0, -21.0));
                    float eddy = dot(vTexCoordAdj0, vec2(-23.0, 39.0));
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
                    new_texel = mix(new_texel, vec3(0.92, 0.018, 0.055), flareColor);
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
                vec3 eyeLight = mix(vec3(0.67, 0.006, 0.033), vec3(1.0, 0.064, 0.126), heat);
                new_texel = mix(new_texel, eyeLight, eyeHighlight);
            @end
            @if(o_shadow_surface)
                @if(o_fog)
                    texel.rgb = mix(new_texel, vFog.rgb, vFog.a);
                @else
                    texel.rgb = new_texel;
                @end
            @else
                texel.rgb = mix(texel.rgb, new_texel, vGrayscaleColor.a);
            @end
        @end

        @if(o_alpha)
            @if(o_alpha_threshold)
                if (texel.a < 8.0 / 256.0) discard;
            @end
            @if(o_invisible)
                texel.a = 0.0;
            @end
            @if(o_model_opacity)
                @if(o_shadow_eye && o_textures[0])
                    texel.a *= mix(model_opacity, 1.0, eyeHighlight);
                @else
                    texel.a *= model_opacity;
                @end
            @end
            @{vOutColor} = texel;
        @else
            @if(o_model_opacity)
                @if(o_shadow_eye && o_textures[0])
                    @{vOutColor} = vec4(texel, mix(model_opacity, 1.0, eyeHighlight));
                @else
                    @{vOutColor} = vec4(texel, model_opacity);
                @end
            @else
                @{vOutColor} = vec4(texel, 1.0);
            @end
        @end

        @if(srgb_mode)
            @{vOutColor} = fromLinear(@{vOutColor});
        @end

        @if(o_prim_depth)
            gl_FragDepth = prim_depth;
        @end
    }
@end