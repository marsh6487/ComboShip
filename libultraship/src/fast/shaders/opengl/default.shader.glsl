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
    @if(o_shadow_eye && o_grayscale && o_textures[0])
    uniform float shadow_eye_phase;
    @end

    @if(o_toon)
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

        @if(o_toon)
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