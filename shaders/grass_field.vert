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
out float v_gust_sheen;

void main() {
    vec4 world_pos = u_model * vec4(in_pos, 1.0);
    float h        = in_uv.y; /* 0 at root, 1 at tip */
    float t        = u_time_params.x;
    float wind_amp = max(u_play(5).x, 0.0);
    float wind_spd = max(u_play(5).y, 0.0);

    /* Match the exact dominant breeze vector & wave cadence used by trees */
    vec2 wind_dir  = vec2(0.91, 0.41);
    float wave_pos = dot(world_pos.xz, wind_dir);
    float gust_a   = sin(wave_pos * 0.42 - t * wind_spd * 0.95);
    float gust_b   = sin(wave_pos * 0.95 - t * wind_spd * 1.65 + world_pos.z * 0.35) * 0.35;
    float flutter  = sin(t * wind_spd * 2.4 + in_color.a * 6.2831853) * 0.25;

    float gust_raw = gust_a * 0.65 + gust_b + 0.32 + flutter;
    float bend     = gust_raw * wind_amp * (h * h) * 0.85;

    world_pos.x += wind_dir.x * bend;
    world_pos.z += wind_dir.y * bend;
    world_pos.y -= abs(bend) * 0.26;

    v_world_pos       = world_pos.xyz;
    v_world_normal    = normalize(vec3(wind_dir.x * bend * 0.45, 0.96, wind_dir.y * bend * 0.45));
    v_uv              = in_uv;
    v_color           = in_color;
    v_light_space_pos = u_light_space * world_pos;
    v_gust_sheen      = clamp(gust_a * 0.5 + 0.5, 0.0, 1.0);
    gl_Position       = u_view_proj * world_pos;
}