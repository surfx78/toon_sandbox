#version 430 core
#include "common_uber.glsl"

uniform sampler2D u_scene_color;
uniform sampler2D u_scene_aux;
uniform sampler2D u_compute_vfx;

in vec2 v_uv;
out vec4 frag_color;

vec3 eval_world_ray(vec2 uv) {
    vec2 ndc   = uv * 2.0 - 1.0;
    vec4 p_n   = u_inv_view_proj * vec4(ndc, -1.0, 1.0);
    vec4 p_f   = u_inv_view_proj * vec4(ndc,  1.0, 1.0);
    return normalize(p_f.xyz / p_f.w - p_n.xyz / p_n.w);
}

vec3 stylized_tonemap(vec3 x) {
    /* Clean ACES-like curve that preserves vibrant anime greens & warm sunset golds */
    x = max(x, vec3(0.0));
    vec3 mapped = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    /* Gentle vibrance boost */
    float luma = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
    mapped = mix(vec3(luma), mapped, 1.08);
    return clamp(mapped, 0.0, 1.0);
}

/* Camera-space falling anime pressure / tension lines (u_play(7)) */
vec3 apply_pressure_emerge(vec3 col, vec2 uv) {
    float intensity = clamp(u_play(7).x, 0.0, 1.0);
    if (intensity <= 0.001) return col;

    float density = clamp(u_play(7).y, 15.0, 140.0);
    float speed   = max(u_play(7).z, 0.1);
    int   style   = int(u_play(7).w + 0.5);
    float t       = u_time_params.x;

    /* Two parallax falling layers of crisp vertical needles */
    float lines = 0.0;
    for (int layer = 0; layer < 2; ++layer) {
        float l_dens = density * (layer == 0 ? 1.0 : 1.75);
        float l_spd  = speed   * (layer == 0 ? 1.0 : 0.62);
        float col_x  = uv.x * l_dens + float(layer) * 17.3;
        float cid    = floor(col_x);
        float fx     = fract(col_x);

        float h1 = uber_hash21(vec2(cid, float(layer) * 31.7 + 1.3));
        float h2 = uber_hash21(vec2(cid, float(layer) * 59.1 + 7.9));
        float h3 = uber_hash21(vec2(cid, float(layer) * 13.3 + 4.1));

        /* Keep columns sparse at low intensity and dense at high intensity */
        float active_thr = mix(0.84, 0.26, intensity);
        if (h1 > active_thr) {
            float x_center = 0.25 + h2 * 0.50;
            float half_w   = mix(0.035, 0.075, h3) * (layer == 0 ? 1.0 : 0.72);
            float x_mask   = 1.0 - smoothstep(half_w * 0.35, half_w, abs(fx - x_center));

            /* Travel downward as t increases (uv.y + t * speed) */
            float row_scale = mix(2.2, 4.4, h2);
            float y_scroll  = uv.y * row_scale + t * l_spd * (0.75 + h3 * 0.65) + h1 * 23.0;
            float rid       = floor(y_scroll);
            float fy        = fract(y_scroll);
            float rh        = uber_hash21(vec2(cid * 1.7, rid + float(layer) * 19.0));

            if (rh > 0.32) {
                /* Sharp anime needle taper: crisp leading bottom tip, slender trailing top tail */
                float y_mask = smoothstep(0.04, 0.22, fy) * (1.0 - smoothstep(0.32, 0.94, fy));
                lines = max(lines, x_mask * y_mask * (layer == 0 ? 1.0 : 0.65));
            }
        }
    }

    /* Subtle edge emphasis while still filling the full viewport at higher intensity */
    vec2 c_dist = abs(uv - 0.5) * 2.0;
    float edge  = smoothstep(0.10, 1.05, length(c_dist * vec2(1.05, 0.78)));
    float mask  = lines * intensity * mix(mix(0.38, 0.92, intensity), 1.0, edge);

    if (style == 1) {
        /* Violet anime spiritual pressure aura */
        col = mix(col, col * vec3(0.76, 0.66, 0.96), intensity * edge * 0.45);
        col = mix(col, vec3(0.68, 0.38, 1.05), mask * 0.85);
    } else if (style == 2) {
        /* Crisp bright white/ice falling anime speedlines */
        col = mix(col, vec3(0.98, 0.99, 1.05), mask * 0.88);
    } else {
        /* Classic dark anime menacing ink pressure lines */
        col = mix(col, col * vec3(0.70, 0.72, 0.82), intensity * edge * 0.42);
        col = mix(col, vec3(0.05, 0.04, 0.09), mask * 0.92);
    }
    return col;
}

void main() {
    vec4 scene   = texture(u_scene_color, v_uv);
    vec4 aux_c   = texture(u_scene_aux, v_uv);
    vec4 vfx_2d  = texture(u_compute_vfx, v_uv);

    float dusk   = clamp(u_play(5).w, 0.0, 1.0);
    vec3 sun_dir = normalize(u_light_dir.xyz);

    /* Composite procedural anime sky + clouds behind empty pixels while keeping additive fireflies */
    vec3 col;
    if (scene.a < 0.5) {
        vec3 ray_dir = eval_world_ray(v_uv);
        col = eval_anime_sky_full(ray_dir, sun_dir, dusk) + scene.rgb;
    } else {
        col = scene.rgb;
    }

    /* Optional Screen-Space Sobel Outlines (when Screen-Space or Both outline mode is selected) */
    int omode = int(u_outline_params.z + 0.5);
    if ((omode == 2 || omode == 3) && scene.a > 0.5) {
        vec2 texel = u_viewport.zw * max(u_outline_params.x * 55.0, 1.0);
        vec4 nL = texture(u_scene_aux, v_uv - vec2(texel.x, 0.0));
        vec4 nR = texture(u_scene_aux, v_uv + vec2(texel.x, 0.0));
        vec4 nD = texture(u_scene_aux, v_uv - vec2(0.0, texel.y));
        vec4 nU = texture(u_scene_aux, v_uv + vec2(0.0, texel.y));

        float d_edge = abs(nL.a - nR.a) + abs(nD.a - nU.a);
        float n_edge = length(nL.rgb - nR.rgb) + length(nD.rgb - nU.rgb);
        float edge   = smoothstep(0.35, 0.75, d_edge * 0.45 + n_edge * 0.85);
        float dist_f = 1.0 - smoothstep(10.0, 22.0, aux_c.a);
        col = mix(col, u_outline_color.rgb, edge * dist_f * 0.82);
    }

    /* Soft luminous anime bloom on fireflies & bright sun highlights */
    vec2 b_step = u_viewport.zw * 2.8;
    vec3 bloom  = vec3(0.0);
    bloom += max(texture(u_scene_color, v_uv + vec2( b_step.x,  b_step.y)).rgb - vec3(0.92), vec3(0.0));
    bloom += max(texture(u_scene_color, v_uv + vec2(-b_step.x,  b_step.y)).rgb - vec3(0.92), vec3(0.0));
    bloom += max(texture(u_scene_color, v_uv + vec2( b_step.x, -b_step.y)).rgb - vec3(0.92), vec3(0.0));
    bloom += max(texture(u_scene_color, v_uv + vec2(-b_step.x, -b_step.y)).rgb - vec3(0.92), vec3(0.0));
    col += bloom * 0.16;

    /* Optional 2D Compute VFX Impact Frame overlay */
    float impact_mix = clamp(u_debug_params.w, 0.0, 1.0);
    col = mix(col, vfx_2d.rgb, impact_mix * vfx_2d.a);

    /* Filmic anime color grading + subtle framing vignette (skip on raw debug views) */
    if (u_debug_params.x < 0.5) {
        col = stylized_tonemap(col);
        vec2 vig_p = v_uv * 2.0 - 1.0;
        float vig  = 1.0 - dot(vig_p, vig_p) * 0.10;
        col *= clamp(vig, 0.82, 1.0);
        col = apply_pressure_emerge(col, v_uv);
    }

    frag_color = vec4(col, 1.0);
}