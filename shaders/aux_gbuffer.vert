#version 430 core
#include "common_uber.glsl"
layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec3 in_normal;
out vec3 v_view_normal;
out float v_linear_depth;
void main() {
    vec4 vpos = u_view * u_model * vec4(in_pos, 1.0);
    v_view_normal = normalize(mat3(u_view) * mat3(u_model) * in_normal);
    v_linear_depth = -vpos.z;
    gl_Position = u_proj * vpos;
}