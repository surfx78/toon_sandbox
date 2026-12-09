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

    float density = clamp(u_play(7).y, 4.0, 60.0);
    float speed   = clamp(u_play(7).z, 0.05, 3.5);
    int   style   = int(u_play(7).w + 0.5);
    float t       = u_time_params.x;

    /* Two sparse parallax layers of pixel-crisp needles falling cleanly top -> bottom */
    float lines = 0.0;
    for (int layer = 0; layer < 2; ++layer) {
        float l_dens = density * (layer == 0 ? 1.0 : 0.65);
        float l_spd  = speed   * (layer == 0 ? 1.0 : 0.68);
        float col_x  = uv.x * l_dens + float(layer) * 7.31;
        float cid    = floor(col_x);
        float fx     = fract(col_x);

        float h_act   = uber_hash21(vec2(cid, float(layer) * 31.7 + 1.3));
        float h_x     = uber_hash21(vec2(cid, float(layer) * 59.1 + 7.9));
        float h_spd   = uber_hash21(vec2(cid, float(layer) * 13.3 + 4.1));
        float h_phase = uber_hash21(vec2(cid, float(layer) * 91.3 + 2.7));

        float active_thr = mix(0.76, 0.24, intensity);
        if (h_act > active_thr) {
            /* Full-screen drop cycle: enters above top (1.04) and exits completely below bottom */
            float col_spd  = l_spd * mix(0.75, 1.25, h_spd);
            float cycle_t  = t * col_spd + h_phase * 11.0;
            float cycle_id = floor(cycle_t);
            float prog     = fract(cycle_t);

            float h_drop_x   = uber_hash21(vec2(cid * 3.1, cycle_id + float(layer) * 17.0));
            float h_drop_len = uber_hash21(vec2(cid * 5.7, cycle_id + float(layer) * 43.0));

            float x_center = 0.16 + mix(h_x, h_drop_x, 0.55) * 0.68;
            float line_len = mix(0.20, 0.44, h_drop_len) * (layer == 0 ? 1.0 : 0.80);
            float head_y   = mix(1.04, -line_len - 0.04, prog);
            float dy       = uv.y - head_y;

            if (dy >= 0.0 && dy <= line_len) {
                float u_along = dy / line_len; /* 0 = falling bottom tip, 1 = trailing top tail */
                float taper   = smoothstep(0.0, 0.12, u_along) * (1.0 - smoothstep(0.20, 1.0, u_along));
                float base_px = (layer == 0 ? 2.1 : 1.35) * mix(0.80, 1.25, h_drop_len);
                float half_px = max(base_px * (0.22 + 0.78 * taper), 0.45);

                float col_px  = u_viewport.x / l_dens;
                float dist_px = abs(fx - x_center) * col_px;
                float x_mask  = 1.0 - smoothstep(half_px * 0.35, half_px + 0.65, dist_px);
                float y_alpha = smoothstep(0.0, 0.06, u_along) * (1.0 - smoothstep(0.28, 1.0, u_along));

                lines = max(lines, x_mask * y_alpha * (layer == 0 ? 1.0 : 0.62));
            }
        }
    }

    vec2  c_dist = abs(uv - 0.5) * 2.0;
    float edge   = smoothstep(0.15, 1.15, length(c_dist * vec2(1.0, 0.85)));
    float mask   = lines * intensity;

    if (style == 1) {
        col = mix(col, col * vec3(0.78, 0.68, 0.96), intensity * edge * 0.40);
        col = mix(col, vec3(0.70, 0.40, 1.08), mask * 0.88);
    } else if (style == 2) {
        col = mix(col, vec3(0.98, 0.99, 1.05), mask * 0.90);
    } else {
        col = mix(col, col * vec3(0.72, 0.74, 0.84), intensity * edge * 0.38);
        col = mix(col, vec3(0.05, 0.04, 0.09), mask * 0.94);
    }
    return col;
}

/* Sakuga Anime Impact-Frame Flash (u_play(6): amount, style + phase, blast_screen_u, blast_screen_v) */
vec3 apply_impact_frame(vec3 col, vec2 uv) {
    float amt = clamp(u_play(6).x, 0.0, 1.5);
    if (amt <= 0.001) return col;

    float impact_val = max(u_play(6).y, 0.0);
    int   style      = int(floor(impact_val));
    float phase      = fract(impact_val);
    vec2  center = u_play(6).zw;

    float aspect = u_viewport.x / max(u_viewport.y, 1.0);
    vec2  d      = (uv - center) * vec2(aspect, 1.0);
    float r      = length(d);
    float ang    = atan(d.y, d.x);

    /* Crisp radial sakuga speed-spikes shooting outward from the exact blast center */
    float beat_seed = floor(phase * 3.0) * 1.9;
    float s1        = pow(abs(sin(ang * 13.0 + beat_seed)), 7.0);
    float s2        = pow(abs(cos(ang * 29.0 - beat_seed * 1.4)), 11.0);
    float spikes    = clamp(s1 * 0.78 + s2 * 0.65, 0.0, 1.0) * smoothstep(0.06, 0.40, r);
    float core_glow = smoothstep(0.30, 0.03, r);

    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    float bw   = smoothstep(0.34, 0.44, luma);
    vec3  out_c = col;

    if (style == 1) {
        vec3 inv_c = vec3(1.0) - smoothstep(0.10, 0.88, col);
        out_c      = mix(inv_c, vec3(1.0, 0.98, 0.92), clamp(spikes * 0.70 + core_glow * 0.90, 0.0, 1.0));
    } else if (style == 2) {
        out_c = mix(vec3(0.99, 0.98, 0.95), vec3(0.04, 0.03, 0.07), spikes * 0.85);
        out_c = mix(out_c, vec3(1.0), core_glow);
    } else {
        bool  beat1 = (phase < 0.46);
        float ink   = beat1 ? (1.0 - bw) : bw;
        vec3  fg    = beat1 ? vec3(0.04, 0.03, 0.07) : vec3(0.99, 0.98, 0.94);
        vec3  bg    = beat1 ? vec3(0.99, 0.98, 0.95) : vec3(0.04, 0.03, 0.07);
        out_c       = mix(bg, fg, ink);
        out_c       = mix(out_c, beat1 ? vec3(1.0) : vec3(0.03, 0.02, 0.06), spikes * 0.85);
        out_c       = mix(out_c, vec3(1.0), core_glow * (beat1 ? 0.95 : 0.75));
    }

    return mix(col, out_c, clamp(amt, 0.0, 1.0));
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
        col = apply_impact_frame(col, v_uv);
    }

    frag_color = vec4(col, 1.0);
}