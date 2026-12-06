#version 430 core
#include "common_uber.glsl"
out vec4 frag_color;
void main() {
    frag_color = u_outline_color;
}