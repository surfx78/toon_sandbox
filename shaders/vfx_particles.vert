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

    vec4 clip = u_view_proj * vec4(p.pos_life.xyz, 1.0);
    float size_scale = max(u_play(0).y, 0.2);
    float life_curve = sin(clamp(v_life, 0.0, 1.0) * 3.14159265);
    float dist_scale = clamp(3.5 / max(clip.w, 0.5), 0.35, 2.5);
    gl_PointSize = max(p.vel_size.w * size_scale * life_curve * dist_scale, 2.0);
    gl_Position = clip;
}