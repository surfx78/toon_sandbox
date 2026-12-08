#version 430 core
#include "common_uber.glsl"

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;

out vec2 v_uv;

void main() {
    vec4 world_pos    = u_model * vec4(in_pos, 1.0);
    vec3 world_normal = normalize(mat3(u_model) * in_normal);
    world_pos.xyz    += eval_wind_offset(world_pos.xyz, world_normal, in_uv.x + in_uv.y);
    v_uv              = in_uv;
    gl_Position       = u_light_space * world_pos;
}