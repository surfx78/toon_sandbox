#version 430 core
#include "common_uber.glsl"

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_color;

void main() {
    vec4 world_pos = u_model * vec4(in_pos, 1.0);
    vec3 world_nrm = normalize(mat3(u_model) * in_normal);
    float cam_dist = length(u_camera_pos.xyz - world_pos.xyz);
    /* Vertex color Red channel acts as painted anime outline thickness mask */
    float thickness = u_outline_params.x * in_color.r * mix(1.0, cam_dist * 0.35, u_outline_params.y);
    world_pos.xyz += world_nrm * thickness;
    gl_Position = u_view_proj * world_pos;
}