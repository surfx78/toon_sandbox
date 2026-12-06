#version 430 core
#include "common_uber.glsl"

layout(binding = 0) uniform sampler2D u_scene_color;
layout(binding = 5) uniform sampler2D u_scene_aux;     /* RGB=view normal, A=linear depth */
layout(binding = 6) uniform sampler2D u_compute_vfx;   /* Procedural 2D VFX / impact mask */

in vec2 v_uv;
out vec4 frag_color;

float detect_sobel_edges(vec2 uv) {
    vec2 px = u_viewport.zw;
    vec4 tl = texture(u_scene_aux, uv + px * vec2(-1,  1));
    vec4 tc = texture(u_scene_aux, uv + px * vec2( 0,  1));
    vec4 tr = texture(u_scene_aux, uv + px * vec2( 1,  1));
    vec4 ml = texture(u_scene_aux, uv + px * vec2(-1,  0));
    vec4 mr = texture(u_scene_aux, uv + px * vec2( 1,  0));
    vec4 bl = texture(u_scene_aux, uv + px * vec2(-1, -1));
    vec4 bc = texture(u_scene_aux, uv + px * vec2( 0, -1));
    vec4 br = texture(u_scene_aux, uv + px * vec2( 1, -1));

    vec4 gx = -tl - 2.0*ml - bl + tr + 2.0*mr + br;
    vec4 gy = -tl - 2.0*tc - tr + bl + 2.0*bc + br;
    float edge_n = length(gx.rgb) + length(gy.rgb);
    float edge_d = abs(gx.a) + abs(gy.a);
    return smoothstep(u_outline_params.w, u_outline_params.w * 2.0, edge_n * 0.45 + edge_d * 0.85);
}

void main() {
    vec2 sample_uv = v_uv;
    // [[ANCHOR:POST_DISTORTION_HOOK]]

    vec3 col = texture(u_scene_color, sample_uv).rgb;

    int omode = int(u_outline_params.z + 0.5);
    if (omode == 2 || omode == 3) {
        float edge = detect_sobel_edges(sample_uv);
        col = mix(col, u_outline_color.rgb, edge * u_outline_color.a);
    }

    // [[ANCHOR:POST_VFX_COMPOSITE_HOOK]]
    if (u_debug_params.z > 0.5) {
        vec4 vfx2d = texture(u_compute_vfx, sample_uv);
        col = mix(col, vec3(1.0), vfx2d.a * 0.65);
    }
    /* High-contrast Anime Impact Frame Override */
    if (u_debug_params.w > 0.01) {
        float luma = dot(col, vec3(0.299, 0.587, 0.114));
        vec3 impact = vec3(step(0.42, luma));
        col = mix(col, impact, u_debug_params.w);
    }

    frag_color = vec4(col, 1.0);
}