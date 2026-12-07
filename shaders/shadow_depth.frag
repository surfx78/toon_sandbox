#version 430 core
uniform sampler2D u_tex_albedo;
in vec2 v_uv;
void main() {
    if (texture(u_tex_albedo, v_uv).a < 0.25) discard;
}