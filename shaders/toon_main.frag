#version 430 core
#include "common_uber.glsl"

layout(binding = 0) uniform sampler2D u_tex_albedo;
layout(binding = 1) uniform sampler2D u_tex_ramp;
layout(binding = 2) uniform sampler2D u_tex_mask;
layout(binding = 4) uniform sampler2D u_tex_shadow;

in vec3 v_world_pos;
in vec3 v_world_normal;
in vec2 v_uv;
in vec4 v_color;
in vec4 v_light_space_pos;

out vec4 frag_color;

// [[ANCHOR:TOON_HELPERS]]

void main() {
    vec3 N = normalize(v_world_normal);
    vec3 L = normalize(u_light_dir.xyz);
    vec3 V = normalize(u_camera_pos.xyz - v_world_pos);
    vec3 albedo = texture(u_tex_albedo, v_uv).rgb * v_color.rgb;

    // [[ANCHOR:TOON_LIGHTING_START]]
    float ndotl = max(dot(N, L), 0.0);
    vec3 final_rgb = albedo * (0.25 + 0.75 * ndotl);
    // [[ANCHOR:TOON_LIGHTING_END]]

    // [[ANCHOR:DEBUG_VIEWS_START]]
    // Debug views added in Phase 5 Step 5.3
    // [[ANCHOR:DEBUG_VIEWS_END]]

    frag_color = vec4(final_rgb, 1.0);
}