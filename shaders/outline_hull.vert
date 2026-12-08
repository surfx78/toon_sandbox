#version 430 core
#include "common_uber.glsl"

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_color;

out vec3 v_world_pos;

void main() {
    vec4 world_pos    = u_model * vec4(in_pos, 1.0);
    vec3 world_normal = normalize(mat3(u_model) * in_normal);
    world_pos.xyz    += eval_wind_offset(world_pos.xyz, world_normal, in_uv.x + in_uv.y);

    float cam_dist    = length(u_camera_pos.xyz - world_pos.xyz);
    float dist_scale  = mix(1.0, clamp(cam_dist * 0.20, 0.65, 2.2), u_outline_params.y);
    float mask_weight = mix(0.75, 1.0, clamp(in_color.r, 0.0, 1.0));
    world_pos.xyz    += world_normal * (u_outline_params.x * dist_scale * mask_weight);

    v_world_pos = world_pos.xyz;
    gl_Position = u_view_proj * world_pos;
}