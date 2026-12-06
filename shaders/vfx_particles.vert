#version 430 core
#include "common_uber.glsl"

struct Particle {
    vec4 pos_life;
    vec4 vel_size;
    vec4 color;
    vec4 extra;
};

layout(std430, binding = 0) readonly buffer ParticlePool {
    Particle particles[];
};

out vec4 v_col;
out float v_life;

void main() {
    Particle p = particles[gl_VertexID];
    v_col = p.color;
    v_life = p.pos_life.w;
    gl_PointSize = p.vel_size.w * (1.0 - v_life);
    gl_Position = u_view_proj * vec4(p.pos_life.xyz, 1.0);
}