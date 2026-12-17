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

cbuffer PerFrameCB : register(b0) {
    uint noise_frame;
    float noise_scale;
    @if(o_shadow_eye && o_grayscale && o_textures[0])
    float shadow_eye_phase;
    @end
}

// SOH [Enhancement] Toon lighting. Its own cbuffer (b3; b2 is reserved for primitive depth) so
// PerFrameCB stays frame-global; only the toon pixel shader declares/reads it. Layout matches the
// PerToonCB C++ struct; each float3 followed by a float fills a 16-byte register per HLSL packing.
@if(o_toon)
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
    @if(o_toon)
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
