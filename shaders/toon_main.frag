#version 430 core
#include "common_uber.glsl"

uniform sampler2D u_tex_albedo;
uniform sampler2D u_tex_ramp;
uniform sampler2D u_tex_mask;
uniform sampler2D u_tex_shadow;
uniform sampler2D u_tex_pattern;

in vec3 v_world_pos;
in vec3 v_world_normal;
in vec2 v_uv;
in vec4 v_color;
in vec4 v_light_space_pos;

out vec4 frag_color;

/* --- 1. Stylized Cast Shadow Map (9-tap PCF + crisp anime terminator) --- */
float sample_stylized_shadow(vec4 lsp, float ndotl) {
    vec3 proj = lsp.xyz / lsp.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) {
        return 1.0;
    }
    float base_bias = max(u_shadow_tint.w, 0.0018);
    float bias      = base_bias * (1.35 - clamp(ndotl, 0.0, 1.0) * 0.6);
    vec2 texel      = 1.0 / vec2(textureSize(u_tex_shadow, 0));

    float lit_sum = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float d = texture(u_tex_shadow, proj.xy + vec2(x, y) * texel).r;
            lit_sum += (proj.z - bias > d) ? 0.0 : 1.0;
        }
    }
    float raw  = lit_sum / 9.0;
    float soft = max(u_shadow_params.x, 0.02);
    return smoothstep(0.5 - soft, 0.5 + soft, raw);
}

/* --- 2. Painterly Ghibli Meadow Turf (shared with grass blade roots) --- */
vec3 eval_meadow_turf(vec2 xz) {
    float n_big  = uber_vnoise(xz * 0.24);
    float n_med  = uber_vnoise(xz * 0.85 + vec2(7.3, 2.1));
    float n_fine = uber_vnoise(xz * 2.40 - vec2(4.1, 8.7));

    vec3 clover_deep = vec3(0.24, 0.50, 0.21);
    vec3 meadow_mid  = vec3(0.36, 0.66, 0.26);
    vec3 sunlit_lime = vec3(0.54, 0.78, 0.30);

    vec3 turf = mix(clover_deep, meadow_mid, smoothstep(0.25, 0.75, n_big));
    turf      = mix(turf, sunlit_lime, smoothstep(0.52, 0.88, n_med * 0.7 + n_big * 0.3) * 0.55);
    turf     *= (0.94 + 0.12 * n_fine);

    /* Soft mossy earth path around stepping stones */
    float path_d = length((xz - vec2(0.05, 1.75)) * vec2(1.45, 0.62));
    float path_m = (1.0 - smoothstep(0.55, 1.45, path_d + (n_med - 0.5) * 0.45)) * 0.42;
    turf = mix(turf, vec3(0.46, 0.43, 0.28), path_m);
    return turf;
}

/* --- 3. Pattern Coordinates & Analytic Ink Hatch / Halftone Evaluators --- */
vec2 compute_pattern_coords(vec2 mesh_uv) {
    int map_mode = int(u_play(1).z + 0.5);
    float scale  = clamp(u_play(1).y, 1.0, 80.0);
    vec2 p;
    if (map_mode == 1) {
        p = vec2(mesh_uv.x * 2.0, mesh_uv.y) * (scale * 2.0);
    } else if (map_mode == 2) {
        vec4 clip_orig = u_view_proj * (u_model * vec4(0.0, 0.0, 0.0, 1.0));
        vec2 scr_orig  = (clip_orig.xy / max(clip_orig.w, 0.0001) * 0.5 + 0.5) * u_viewport.xy;
        p = ((gl_FragCoord.xy - scr_orig) / max(u_viewport.y, 1.0)) * (scale * 4.5);
    } else {
        p = (gl_FragCoord.xy / max(u_viewport.y, 1.0)) * (scale * 4.5);
    }
    float ang = radians(u_play(2).x);
    float ca = cos(ang), sa = sin(ang);
    return mat2(ca, -sa, sa, ca) * p;
}

float eval_ink_line(float coord, float fw, float line_width, float sharpness) {
    float half_w = clamp(line_width * 0.5, 0.0, 0.5);
    if (half_w <= 0.001) return 1.0;
    if (half_w >= 0.499) return 0.0;
    float dist = abs(fract(coord) - 0.5);
    float aa   = clamp(fw * (0.60 / max(sharpness, 0.25)), 0.003, 0.16);
    return smoothstep(half_w - aa, half_w + aa, dist);
}

float eval_hatch_shade(float shadow_density, vec2 p, float grain_sample) {
    float sharpness   = max(u_play(2).y, 0.25);
    float wobble      = (grain_sample - 0.5) * u_play(2).z * 0.24;
    float cross_depth = clamp(u_play(1).w, 0.0, 1.0);

    /* Asymmetric manga ink angles (-38 deg primary, +52 deg cross-hatch) */
    float c1  = (p.x * 0.7880 + p.y * 0.6157) + wobble;
    float c2  = (-p.x * 0.6157 + p.y * 0.7880) - wobble;
    float fw1 = max(fwidth(c1), 0.0005);
    float fw2 = max(fwidth(c2), 0.0005);

    if (shadow_density <= 0.001) return 1.0;

    float t1   = smoothstep(0.02, 0.80, shadow_density);
    float w1   = mix(0.12, 0.66, t1);
    float ink1 = (1.0 - eval_ink_line(c1, fw1, w1, sharpness)) * smoothstep(0.0, 0.07, shadow_density);

    float ink2 = 0.0;
    if (cross_depth > 0.01) {
        float cross_start = mix(0.86, 0.34, cross_depth);
        float cross_amt   = clamp((shadow_density - cross_start) / max(1.0 - cross_start, 0.18), 0.0, 1.0);
        float w2          = mix(0.10, 0.54, cross_amt);
        ink2 = (1.0 - eval_ink_line(c2, fw2, w2, sharpness)) * smoothstep(0.0, 0.08, cross_amt);
    }
    float core_fill = smoothstep(0.85, 0.98, shadow_density);
    return 1.0 - clamp(max(max(ink1, ink2), core_fill), 0.0, 1.0);
}

float eval_halftone_shade(float shadow_density, vec2 p, float grain_sample) {
    float dot_scale = max(u_play(3).x, 0.25);
    float max_rad   = clamp(u_play(3).y, 0.25, 0.95) * 0.56;
    int   dot_style = int(u_play(3).z + 0.5);
    float sharpness = max(u_play(2).y, 0.25);
    float wobble    = (grain_sample - 0.5) * u_play(2).z * 0.14;

    vec2 p_scaled = p * dot_scale;
    vec2 hp       = mat2(0.70710678, -0.70710678, 0.70710678, 0.70710678) * p_scaled;
    float fw_p    = max(max(fwidth(hp.x), fwidth(hp.y)), 0.0005);
    float fw_hex  = max(max(fwidth(p_scaled.x), fwidth(p_scaled.y)), 0.0005);
    float tex_dot = texture(u_tex_pattern, hp * 0.1666667).r;
    float fw_tex  = max(fwidth(tex_dot), 0.002);

    if (shadow_density <= 0.001) return 1.0;

    float d_curve = smoothstep(0.02, 0.92, clamp(shadow_density + wobble * smoothstep(0.0, 0.15, shadow_density), 0.0, 1.0));
    float radius  = mix(0.06, max_rad, pow(d_curve, 0.68));

    float dot_clear = 1.0;
    if (dot_style == 3) {
        float aa       = clamp(fw_tex * (0.65 / sharpness), 0.005, 0.14);
        float thr_eval = mix(1.0 + aa, -aa, d_curve);
        dot_clear      = 1.0 - smoothstep(thr_eval - aa, thr_eval + aa, tex_dot);
    } else {
        vec2 cell_f = fract(hp) - 0.5;
        vec2 hp_hex = vec2(p_scaled.x + mod(floor(p_scaled.y), 2.0) * 0.5, p_scaled.y);
        vec2 hex_f  = fract(hp_hex) - 0.5;
        float dist  = (dot_style == 1) ? length(hex_f)
                    : (dot_style == 2) ? max(abs(cell_f.x), abs(cell_f.y)) * 1.18
                    : length(cell_f);
        float fw    = (dot_style == 1) ? fw_hex : fw_p;
        float aa    = clamp(fw * (0.65 / sharpness), 0.003, 0.14);
        float ink   = (1.0 - smoothstep(radius - aa, radius + aa, dist)) * smoothstep(0.0, 0.05, shadow_density);
        dot_clear   = 1.0 - ink;
    }
    return dot_clear * (1.0 - smoothstep(0.88, 0.99, shadow_density));
}

vec3 eval_cmyk_halftone(float shadow_density, vec2 p, float grain_sample, vec3 lit_rgb, vec3 shadow_rgb) {
    float c15 = 0.9659258, s15 = 0.2588190;
    float c75 = 0.2588190, s75 = 0.9659258;
    vec2 p_c = mat2(c15, -s15, s15, c15) * p + vec2(0.17, 0.08);
    vec2 p_m = mat2(c75, -s75, s75, c75) * p + vec2(-0.13, 0.21);
    vec2 p_y = p + vec2(0.05, -0.19);

    float d_c = 1.0 - eval_halftone_shade(shadow_density * 0.95, p_c, grain_sample);
    float d_m = 1.0 - eval_halftone_shade(shadow_density * 0.90, p_m, grain_sample);
    float d_y = 1.0 - eval_halftone_shade(shadow_density * 0.80, p_y, grain_sample);

    vec3 ink_filter = vec3(1.0)
                    - d_c * vec3(0.85, 0.12, 0.04)
                    - d_m * vec3(0.08, 0.82, 0.18)
                    - d_y * vec3(0.04, 0.08, 0.78);
    vec3 cmyk_rgb = lit_rgb * clamp(ink_filter, vec3(0.08), vec3(1.0));
    return mix(cmyk_rgb, shadow_rgb * 0.72, smoothstep(0.88, 0.99, shadow_density));
}

/* --- 4. Debug View Switcher --- */
vec3 apply_debug_view(vec3 final_rgb, vec3 N, float cast_shadow) {
    int dbg = int(u_debug_params.x + 0.5);
    if (dbg == 1) return N * 0.5 + 0.5;
    if (dbg == 2) return v_color.rgb;
    if (dbg == 3) return vec3(v_uv, 0.0);
    if (dbg == 4) return vec3(pow(gl_FragCoord.z, 16.0));
    if (dbg == 5) return vec3(cast_shadow);
    return final_rgb;
}

void main() {
    vec4 albedo_tex = texture(u_tex_albedo, v_uv);
    if (albedo_tex.a < 0.25) discard;

    vec4 mat_mask = texture(u_tex_mask, v_uv);
    vec3 N = normalize(v_world_normal);
    if (!gl_FrontFacing) N = -N;

    vec3 L = normalize(u_light_dir.xyz);
    vec3 V = normalize(u_camera_pos.xyz - v_world_pos);

    float mat_kind   = u_play(6).z; /* -1 = Meadow Ground, 0 = Solid Props, +1 = Foliage */
    float dusk       = clamp(u_play(5).w, 0.0, 1.0);
    bool  is_ground  = (mat_kind < -0.5);
    bool  is_foliage = (mat_kind >  0.5);

    /* Base albedo: painterly turf for meadow ground, rich sRGB-lifted texture color for assets */
    vec3 albedo = is_ground
                  ? eval_meadow_turf(v_world_pos.xz)
                  : (albedo_tex.rgb * v_color.rgb);

    /* Foliage normal softening: blend gently upward so tree crowns read as painted anime puffs */
    vec3 N_shade = is_foliage ? normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.42)) : N;

    /* Subtle foliage canopy height & sun-crown warmth */
    if (is_foliage) {
        float canopy_h = clamp((v_world_pos.y - u_play(6).w) / 3.8, 0.0, 1.0);
        albedo *= mix(vec3(0.84, 0.90, 0.88), vec3(1.12, 1.10, 0.94), canopy_h);
    }

    float ndotl       = dot(N_shade, L);
    float threshold   = u_toon_params.x - (is_foliage ? 0.14 : 0.0);
    float feather     = max(u_toon_params.y, 0.005) * (is_foliage ? 2.4 : 1.0);
    float cast_shadow = sample_stylized_shadow(v_light_space_pos, ndotl);

    /* Core cel lighting band (or SDF face shadow when toggled) */
    float lit_band = smoothstep(threshold - feather, threshold + feather, ndotl);
    if (u_shadow_params.w > 0.5 && !is_ground && !is_foliage) {
        vec2 l_xz     = normalize(vec2(L.x, L.z) + vec2(1e-5));
        vec2 sdf_uv   = vec2((l_xz.x < 0.0) ? (1.0 - v_uv.x) : v_uv.x, v_uv.y);
        float sdf_thr = texture(u_tex_mask, sdf_uv).r;
        float face_d  = dot(vec2(0.0, 1.0), l_xz) * 0.5 + 0.5;
        lit_band      = smoothstep(sdf_thr - feather, sdf_thr + feather, face_d);
    }

    /* Soft secondary mid-tone bounce for rich anime volume */
    float mid_band   = smoothstep(threshold - 0.42, threshold - 0.12, ndotl);
    float base_shade = lit_band * cast_shadow;

    /* Time-of-day modulated sunlight & luminous cool shadows */
    float t_set = clamp(dusk * 2.0, 0.0, 1.0);
    float t_twi = clamp((dusk - 0.5) * 2.0, 0.0, 1.0);
    vec3 sun_mood = mix(vec3(1.00, 0.98, 0.94), vec3(1.12, 0.82, 0.58), t_set);
    sun_mood      = mix(sun_mood, vec3(0.46, 0.56, 0.82), t_twi);

    vec3 shd_mood = mix(vec3(1.00, 1.02, 1.08), vec3(0.86, 0.72, 0.92), t_set);
    shd_mood      = mix(shd_mood, vec3(0.40, 0.48, 0.74), t_twi);

    /* Subtle sky/ground hemisphere lift keeps shadows colorful instead of muddy */
    vec3 hemi_lift = mix(vec3(0.05, 0.08, 0.05), vec3(0.07, 0.11, 0.18), N_shade.y * 0.5 + 0.5) * (1.0 - t_twi * 0.55);

    vec3 lit_term    = (u_debug_params.y > 0.5)
                       ? texture(u_tex_ramp, vec2(0.95, 0.5)).rgb * sun_mood
                       : (u_light_color.rgb * u_light_color.w * sun_mood);
    vec3 shadow_term = (u_debug_params.y > 0.5)
                       ? texture(u_tex_ramp, vec2(0.12, 0.5)).rgb * shd_mood
                       : (u_shadow_tint.rgb * shd_mood + hemi_lift);

    vec3 lit_rgb    = albedo * lit_term;
    vec3 shadow_rgb = albedo * mix(shadow_term * 0.84, shadow_term * 1.08, mid_band * 0.55);

    vec3 flat_cel_rgb = (u_debug_params.y > 0.5)
                        ? albedo * texture(u_tex_ramp, vec2(clamp(mix(0.12, 0.95, base_shade), 0.01, 0.99), 0.5)).rgb * mix(shd_mood, sun_mood, base_shade)
                        : mix(shadow_rgb, lit_rgb, base_shade);

    /* Always sample u_tex_pattern so Sokol OpenGL keeps slot active without warnings */
    vec2 p_coords   = compute_pattern_coords(v_uv);
    vec4 pat_sample = texture(u_tex_pattern, p_coords * 0.15);

    /* Exclusive Shadow Style Selection: 0 = Flat Cel | 1 = Ink Hatches | 2 = Halftone Dots */
    int shadow_type  = int(u_play(1).x + 0.5);
    vec3 surface_rgb = flat_cel_rgb;

    if (shadow_type == 1 || shadow_type == 2) {
        float self_shadow    = (u_shadow_params.w > 0.5)
                               ? (1.0 - lit_band)
                               : clamp((threshold - ndotl) / 0.62, 0.0, 1.0);
        float shadow_density = max(self_shadow, (1.0 - cast_shadow) * 0.54);
        float pat_strength   = clamp(u_play(2).w, 0.0, 1.0) * (is_foliage ? 0.55 : 1.0);

        /* Subtle shaded cel bed under the strokes/dots so comic ink pops with crisp contrast */
        vec3 cel_bed = mix(lit_rgb, shadow_rgb, 0.30 * smoothstep(0.0, 0.22, shadow_density));

        if (shadow_type == 1) {
            float hatch_clear   = eval_hatch_shade(shadow_density, p_coords, pat_sample.a);
            vec3  hatch_ink_rgb = mix(shadow_rgb * 0.54, u_outline_color.rgb, 0.32);
            vec3  hatched_rgb   = mix(hatch_ink_rgb, cel_bed, hatch_clear);
            surface_rgb         = mix(flat_cel_rgb, hatched_rgb, pat_strength);
        } else {
            float dot_clear = eval_halftone_shade(shadow_density, p_coords, pat_sample.a);
            float color_mix = clamp(u_play(4).w, 0.0, 1.0);
            int   dot_cmode = int(u_play(3).w + 0.5);
            vec3  dotted_full;
            if (dot_cmode == 1) {
                vec3 cmyk_rgb = eval_cmyk_halftone(shadow_density, p_coords, pat_sample.a, cel_bed, shadow_rgb);
                dotted_full   = mix(mix(cel_bed, shadow_rgb * 0.62, 1.0 - dot_clear), cmyk_rgb, color_mix);
            } else {
                float core_fill    = smoothstep(0.86, 0.99, shadow_density);
                vec3 comic_dot_rgb = mix(u_play(4).rgb, u_play(4).rgb * 0.42, core_fill * 0.65);
                vec3 dot_tint      = mix(shadow_rgb * 0.58, comic_dot_rgb, color_mix);
                dotted_full        = mix(cel_bed, dot_tint, 1.0 - dot_clear);
            }
            surface_rgb = mix(flat_cel_rgb, dotted_full, pat_strength);
        }
    }

    /* Backlit leaf subsurface glow for trees, bushes & flowers */
    vec3 sss_glow = vec3(0.0);
    if (is_foliage) {
        float back_dot = pow(clamp(dot(V, -L), 0.0, 1.0), 2.5);
        sss_glow = albedo * vec3(1.15, 1.25, 0.55) * back_dot * (0.28 + 0.35 * cast_shadow) * (1.0 - t_twi * 0.65);
    }

    /* Crisp stylized anime rim light (disabled on flat ground so turf stays painterly) */
    vec3 rim_rgb = vec3(0.0);
    if (!is_ground) {
        float rim_ndotv = 1.0 - max(dot(N, V), 0.0);
        float rim_raw   = pow(rim_ndotv, max(u_toon_params.z, 0.5)) * u_toon_params.w * mat_mask.b;
        float rim_step  = smoothstep(0.32, 0.52, rim_raw) * mix(0.20, 1.0, base_shade);
        rim_rgb = u_light_color.rgb * sun_mood * rim_step * (is_foliage ? 0.35 : 0.72);
    }

    /* Subtle stepped anime specular highlight on solid non-ground meshes */
    vec3 spec_rgb = vec3(0.0);
    if (!is_ground && !is_foliage) {
        vec3 H = normalize(L + V);
        float ndoth = max(dot(N, H), 0.0);
        float spec  = smoothstep(0.955, 0.970, ndoth) * mat_mask.g * base_shade * 0.24;
        spec_rgb    = u_light_color.rgb * sun_mood * spec;
    }

    vec3 final_rgb = surface_rgb + sss_glow + rim_rgb + spec_rgb + albedo * mat_mask.a;

    /* Atmospheric horizon fog dissolves meadow borders smoothly into the anime sky */
    float dist    = length(u_camera_pos.xyz - v_world_pos);
    float fog_f   = smoothstep(11.5, 25.0, dist);
    vec3  fog_col = eval_horizon_fog_color(v_world_pos - u_camera_pos.xyz, L, dusk);
    final_rgb     = mix(final_rgb, fog_col, fog_f * 0.92);

    final_rgb  = apply_debug_view(final_rgb, N, cast_shadow);
    frag_color = vec4(final_rgb, 1.0);
}