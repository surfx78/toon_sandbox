#version 430 core
#include "common_uber.glsl"
layout(location = 0) in vec3 in_pos;
void main() {
    gl_Position = u_light_space * u_model * vec4(in_pos, 1.0);
}