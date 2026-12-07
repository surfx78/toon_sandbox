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

/* --- 1. Stylized Cast Shadow Map (Slot 4) --- */
float sample_stylized_shadow(vec4 light_space_pos, float ndotl) {
    vec3 proj = light_space_pos.xyz / light_space_pos.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) {
        return 1.0;
    }
    float base_bias = max(u_shadow_tint.w, 0.0015);
    float bias      = base_bias * (1.25 - clamp(ndotl, 0.0, 1.0) * 0.5);
    vec2 texel      = 1.0 / vec2(textureSize(u_tex_shadow, 0));

    float lit_sum = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float d = texture(u_tex_shadow, proj.xy + vec2(x, y) * texel).r;
            lit_sum += (proj.z - bias > d) ? 0.0 : 1.0;
        }
    }
    float raw  = lit_sum / 9.0;
    float soft = max(u_shadow_params.x, 0.005);
    return smoothstep(0.5 - soft, 0.5 + soft, raw);
}

/* --- 2. Pattern Coordinates (Screen-Space / Mesh UVs / View-Stabilized) --- */
vec2 compute_pattern_coords(vec2 mesh_uv) {
    int map_mode = int(u_play(1).z + 0.5);
    float scale  = max(u_play(1).y, 1.0);
    vec2 p;

    if (map_mode == 1) {
        /* Mesh UVs with 2:1 aspect correction for UV sphere */
        p = vec2(mesh_uv.x * 2.0, mesh_uv.y) * (scale * 2.0);
    } else if (map_mode == 2) {
        /* View-stabilized screen coordinates anchored to model origin */
        vec4 clip_orig = u_view_proj * (u_model * vec4(0.0, 0.0, 0.0, 1.0));
        vec2 scr_orig  = (clip_orig.xy / max(clip_orig.w, 0.0001) * 0.5 + 0.5) * u_viewport.xy;
        p = ((gl_FragCoord.xy - scr_orig) / max(u_viewport.y, 1.0)) * (scale * 4.5);
    } else {
        /* Screen-space comic print coordinates (~16px spacing at Scale = 10 on 720p) */
        p = (gl_FragCoord.xy / max(u_viewport.y, 1.0)) * (scale * 4.5);
    }

    float ang = radians(u_play(2).x);
    float ca  = cos(ang);
    float sa  = sin(ang);
    return mat2(ca, -sa, sa, ca) * p;
}

/* --- 3. Analytic Anti-Aliased Ink Line (0.0 = ink stroke, 1.0 = clean gap) --- */
float eval_ink_line(float coord, float fw, float line_width, float sharpness) {
    float half_w = clamp(line_width * 0.5, 0.0, 0.5);
    if (half_w <= 0.001) return 1.0;
    if (half_w >= 0.499) return 0.0;
    float dist = abs(fract(coord) - 0.5);
    float aa   = clamp(fw * (0.75 / max(sharpness, 0.25)), 0.002, 0.16);
    return smoothstep(half_w - aa, half_w + aa, dist);
}

/* --- 4. Two-Stage Shadow Hatching (Zero Bleed into Lit Surfaces) --- */
float eval_hatch_shade(float shadow_density, vec2 p, float grain_sample) {
    float sharpness   = max(u_play(2).y, 0.25);
    float wobble_amt  = u_play(2).z * 0.35;
    float cross_depth = clamp(u_play(1).w, 0.0, 1.0);

    float wobble = (grain_sample - 0.5) * wobble_amt;
    float c1 = (p.x + p.y) * 0.70710678 + wobble;
    float c2 = (p.x - p.y) * 0.70710678 - wobble;

    /* Compute screen-space derivatives unconditionally before branching */
    float fw1 = max(fwidth(c1), 0.0005);
    float fw2 = max(fwidth(c2), 0.0005);

    if (shadow_density <= 0.001) {
        return 1.0;
    }

    /* Stage 1: +45 deg primary ink hatches */
    float w1   = clamp(shadow_density / 0.85, 0.0, 1.0) * 0.58;
    float ink1 = (1.0 - eval_ink_line(c1, fw1, w1, sharpness)) * smoothstep(0.0, 0.06, shadow_density);

    /* Stage 2: -45 deg cross-hatching in deeper shadows */
    float ink2 = 0.0;
    if (cross_depth > 0.01) {
        float cross_start = mix(0.85, 0.20, cross_depth);
        float cross_amt   = clamp((shadow_density - cross_start) / max(1.0 - cross_start, 0.15), 0.0, 1.0);
        float w2          = cross_amt * 0.52;
        ink2 = (1.0 - eval_ink_line(c2, fw2, w2, sharpness)) * smoothstep(0.0, 0.08, cross_amt);
    }

    /* Merge smoothly into solid shadow tint in the darkest core */
    float core_fill = smoothstep(0.82, 0.98, shadow_density);
    float total_ink = clamp(max(max(ink1, ink2), core_fill), 0.0, 1.0);
    return 1.0 - total_ink;
}

/* --- 4b. Analytic & Texture-Driven Halftone Dots (Zero Bleed into Lit Surfaces) --- */
float eval_halftone_shade(float shadow_density, vec2 p, float grain_sample) {
    float dot_scale = max(u_play(3).x, 0.25);
    float max_rad   = clamp(u_play(3).y, 0.25, 0.95);
    int   dot_style = int(u_play(3).z + 0.5);
    float sharpness = max(u_play(2).y, 0.25);
    float wobble    = (grain_sample - 0.5) * u_play(2).z * 0.18;

    vec2 p_scaled = p * dot_scale;
    vec2 hp       = mat2(0.70710678, -0.70710678, 0.70710678, 0.70710678) * p_scaled;

    /* Compute continuous derivatives & texture lookup uniformly before branching */
    float fw_p    = max(max(fwidth(hp.x), hp.y * 0.0 + fwidth(hp.y)), 0.0005);
    float fw_hex  = max(max(fwidth(p_scaled.x), fwidth(p_scaled.y)), 0.0005);
    float tex_dot = texture(u_tex_pattern, hp * 0.1666667).r;
    float fw_tex  = max(fwidth(tex_dot), 0.002);

    if (shadow_density <= 0.001) {
        return 1.0;
    }

    float d_curve = clamp(shadow_density + wobble * smoothstep(0.0, 0.15, shadow_density), 0.0, 1.0);
    float radius  = sqrt(d_curve) * max_rad;

    float dot_clear = 1.0;
    if (dot_style == 3) {
        /* Pattern texture R channel (1.0 at dot center, 0.0 at corners) */
        float aa        = clamp(fw_tex * (0.75 / sharpness), 0.005, 0.14);
        float thr_eval  = mix(1.0 + aa, -aa, d_curve);
        float ink       = smoothstep(thr_eval - aa, thr_eval + aa, tex_dot);
        dot_clear       = 1.0 - ink;
    } else {
        vec2 cell_f = fract(hp) - 0.5;
        vec2 hp_hex = vec2(p_scaled.x + mod(floor(p_scaled.y), 2.0) * 0.5, p_scaled.y);
        vec2 hex_f  = fract(hp_hex) - 0.5;

        float dist;
        float fw;
        if (dot_style == 1) {
            dist = length(hex_f);
            fw   = fw_hex;
        } else if (dot_style == 2) {
            dist = max(abs(cell_f.x), abs(cell_f.y)) * 1.25;
            fw   = fw_p;
        } else {
            dist = length(cell_f);
            fw   = fw_p;
        }
        float aa  = clamp(fw * (0.85 / sharpness), 0.002, 0.16);
        float ink = (1.0 - smoothstep(radius - aa, radius + aa, dist)) * smoothstep(0.0, 0.04, shadow_density);
        dot_clear = 1.0 - ink;
    }

    float core_fill = smoothstep(0.88, 0.99, shadow_density);
    return dot_clear * (1.0 - core_fill);
}

/* --- 4c. Subtractive CMYK Comic Print Halftone --- */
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
    vec3 cmyk_rgb = lit_rgb * clamp(ink_filter, vec3(0.06), vec3(1.0));
    float core_fill = smoothstep(0.86, 0.99, shadow_density);
    return mix(cmyk_rgb, shadow_rgb * 0.75, core_fill);
}

/* --- 5. Debug View Switcher --- */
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
    vec3 N = normalize(v_world_normal);
    vec3 L = normalize(u_light_dir.xyz);
    vec3 V = normalize(u_camera_pos.xyz - v_world_pos);

    vec4 albedo_tex = texture(u_tex_albedo, v_uv);
    if (albedo_tex.a < 0.25) discard;
    vec3 albedo     = albedo_tex.rgb * v_color.rgb;
    vec4 mat_mask = texture(u_tex_mask, v_uv);

    float ndotl       = dot(N, L);
    float threshold   = u_toon_params.x;
    float feather     = max(u_toon_params.y, 0.001);
    float cast_shadow = sample_stylized_shadow(v_light_space_pos, ndotl);

    /* Core cel lighting band (or SDF face shadow when enabled) */
    float lit_band = smoothstep(threshold - feather, threshold + feather, ndotl);
    if (u_shadow_params.w > 0.5) {
        vec2 l_xz     = normalize(vec2(L.x, L.z) + vec2(1e-5));
        vec2 sdf_uv   = vec2((l_xz.x < 0.0) ? (1.0 - v_uv.x) : v_uv.x, v_uv.y);
        float sdf_thr = texture(u_tex_mask, sdf_uv).r;
        float face_d  = dot(vec2(0.0, 1.0), l_xz) * 0.5 + 0.5;
        lit_band      = smoothstep(sdf_thr - feather, sdf_thr + feather, face_d);
    }

    float base_shade = lit_band * cast_shadow;

    /* Base lit & shadow colors (honors 1D Toon Ramp toggle) */
    vec3 lit_term    = (u_debug_params.y > 0.5)
                       ? texture(u_tex_ramp, vec2(0.96, 0.5)).rgb
                       : (u_light_color.rgb * u_light_color.w);
    vec3 shadow_term = (u_debug_params.y > 0.5)
                       ? texture(u_tex_ramp, vec2(0.10, 0.5)).rgb
                       : u_shadow_tint.rgb;
    vec3 lit_rgb      = albedo * lit_term;
    vec3 shadow_rgb   = albedo * shadow_term;
    vec3 flat_cel_rgb = (u_debug_params.y > 0.5)
                        ? albedo * texture(u_tex_ramp, vec2(clamp(mix(0.10, 0.96, base_shade), 0.01, 0.99), 0.5)).rgb
                        : mix(shadow_rgb, lit_rgb, base_shade);

    /* Exclusive Shadow Style Selection: 0 = Flat Cel | 1 = Ink Hatches | 2 = Halftone Dots */
    int shadow_type = int(u_play(1).x + 0.5);
    vec3 surface_rgb = flat_cel_rgb;

    if (shadow_type == 1 || shadow_type == 2) {
        float self_shadow    = (u_shadow_params.w > 0.5)
                               ? (1.0 - lit_band)
                               : clamp((threshold - ndotl) / 0.75, 0.0, 1.0);
        float shadow_density = max(self_shadow, (1.0 - cast_shadow) * 0.50);
        vec2 p_coords        = compute_pattern_coords(v_uv);
        vec4 pat_sample      = texture(u_tex_pattern, p_coords * 0.15);
        float pat_strength   = clamp(u_play(2).w, 0.0, 1.0);

        if (shadow_type == 1) {
            float hatched_shade = eval_hatch_shade(shadow_density, p_coords, pat_sample.a);
            float shade_factor  = mix(base_shade, hatched_shade, pat_strength);
            surface_rgb = (u_debug_params.y > 0.5)
                          ? albedo * texture(u_tex_ramp, vec2(clamp(mix(0.10, 0.96, shade_factor), 0.01, 0.99), 0.5)).rgb
                          : mix(shadow_rgb, lit_rgb, shade_factor);
        } else {
            float dot_clear = eval_halftone_shade(shadow_density, p_coords, pat_sample.a);
            float color_mix = clamp(u_play(4).w, 0.0, 1.0);
            int   dot_cmode = int(u_play(3).w + 0.5);
            vec3  dotted_full;

            if (dot_cmode == 1) {
                vec3 cmyk_rgb = eval_cmyk_halftone(shadow_density, p_coords, pat_sample.a, lit_rgb, shadow_rgb);
                dotted_full   = mix(mix(lit_rgb, shadow_rgb, 1.0 - dot_clear), cmyk_rgb, color_mix);
            } else {
                float core_fill    = smoothstep(0.86, 0.99, shadow_density);
                vec3 comic_dot_rgb = mix(u_play(4).rgb, u_play(4).rgb * 0.45, core_fill * 0.65);
                vec3 dot_tint      = mix(shadow_rgb, comic_dot_rgb, color_mix);
                dotted_full        = mix(lit_rgb, dot_tint, 1.0 - dot_clear);
            }
            surface_rgb = mix(flat_cel_rgb, dotted_full, pat_strength);
        }
    }

    /* Stylized anime rim light on lit edges */
    float rim_ndotv = 1.0 - max(dot(N, V), 0.0);
    float rim       = pow(rim_ndotv, u_toon_params.z) * u_toon_params.w * mat_mask.b;
    rim             = smoothstep(0.35, 0.55, rim) * base_shade;

    vec3 final_rgb = surface_rgb + u_light_color.rgb * rim + albedo * mat_mask.a;
    final_rgb      = apply_debug_view(final_rgb, N, cast_shadow);

    frag_color = vec4(final_rgb, 1.0);
}
