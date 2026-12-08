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

void main() {
    float is_billboard = u_play(6).w;
    vec4 world_pos;
    vec3 world_normal;

    if (is_billboard > 0.5) {
        vec3 center    = u_model[3].xyz;
        float scl      = length(u_model[0].xyz);
        float spin     = u_play(4).w;
        float cs = cos(spin), sn = sin(spin);
        vec2 rot_xy    = mat2(cs, -sn, sn, cs) * in_pos.xy;
        vec3 cam_right = vec3(u_view[0][0], u_view[1][0], u_view[2][0]);
        vec3 cam_up    = vec3(u_view[0][1], u_view[1][1], u_view[2][1]);
        world_pos      = vec4(center + (cam_right * rot_xy.x + cam_up * rot_xy.y) * scl, 1.0);
        world_normal   = normalize(u_camera_pos.xyz - center);
    } else {
        world_pos    = u_model * vec4(in_pos, 1.0);
        world_normal = normalize(mat3(u_model) * in_normal);
    }

    v_world_pos    = world_pos.xyz;
    v_world_normal = world_normal;
    v_uv           = in_uv;
    v_color        = in_color;
    gl_Position    = u_view_proj * world_pos;
}