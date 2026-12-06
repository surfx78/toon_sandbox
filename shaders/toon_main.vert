#version 430 core
#include "common_uber.glsl"

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_color;

out vec3 v_world_pos;
out vec3 v_world_normal;
out vec2 v_uv;
out vec4 v_color;
out vec4 v_light_space_pos;

void main() {
    vec4 world_pos = u_model * vec4(in_pos, 1.0);
    v_world_pos = world_pos.xyz;
    v_world_normal = normalize(mat3(u_model) * in_normal);
    v_uv = in_uv;
    v_color = in_color;
    v_light_space_pos = u_light_space * world_pos;
    gl_Position = u_view_proj * world_pos;
}