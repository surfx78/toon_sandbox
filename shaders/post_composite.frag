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
    }

    frag_color = vec4(col, 1.0);
}