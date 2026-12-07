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
out float v_glow;

void main() {
    Particle p = particles[gl_VertexID];
    v_col = p.color;

    /* Soft organic firefly pulse: dim ember -> bright golden flash */
    float wave = 0.5 + 0.5 * sin(p.pos_life.w);
    v_glow = 0.14 + 0.86 * pow(wave, 2.2);

    vec4 clip        = u_view_proj * vec4(p.pos_life.xyz, 1.0);
    float size_scale = max(u_play(0).y, 0.2);
    float dist_scale = clamp(5.2 / max(clip.w, 0.6), 0.35, 2.8);
    gl_PointSize     = max(p.vel_size.w * size_scale * (0.55 + 0.65 * v_glow) * dist_scale, 3.0);
    gl_Position      = clip;
}