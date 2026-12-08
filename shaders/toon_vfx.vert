#version 430 core
#include "common_uber.glsl"

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_color;

out vec3 v_world_pos;
out vec3 v_world_normal;
out vec3 v_local_pos;
out vec2 v_uv;
out vec4 v_color;

/* Smooth seamless 3D boiling lobe field for sculpted anime clouds, fireballs & rock chunks */
float vfx_billow3(vec3 p) {
    float w1 = sin(p.x * 2.4 + p.y * 1.7) * cos(p.z * 2.3 - p.y * 1.5);
    float w2 = sin(p.y * 3.8 - p.z * 2.9 + 1.4) * cos(p.x * 3.5 + p.z * 2.1);
    float w3 = sin((p.x + p.z) * 5.2 - p.y * 4.1) * 0.35;
    return w1 * 0.55 + w2 * 0.32 + w3 * 0.25;
}

void main() {
    int   kind         = int(u_play(6).x + 0.5);
    float t            = clamp(u_play(6).y, 0.0, 1.0);
    float seed         = u_play(6).z;
    float is_billboard = u_play(6).w;
    float disp_amp     = u_play(4).w;

    vec4 world_pos;
    vec3 world_normal;
    vec3 local_p = in_pos;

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
    } else if (kind == 8 || kind == 9 || kind == 11) {
        /* Volumetric 3D displacement for Fireballs (8), Smoke Plumes (9), and Rocky Debris (11) */
        vec3 n = normalize(in_normal);
        float boil = (kind == 8) ? (t * 2.8) : ((kind == 9) ? (t * 1.35) : 0.0);
        float freq = (kind == 11) ? 1.55 : 1.15;
        vec3  off  = vec3(seed * 9.7, -boil, seed * 15.3);
        float amp  = max(disp_amp, 0.15) * ((kind == 11) ? 1.0 : (0.75 + 0.35 * sin(t * 3.14159)));

        float d0 = vfx_billow3(in_pos * freq + off);
        local_p  = in_pos + n * (d0 * amp);

        /* Perturb normal via tangent-plane finite differences so cel lighting hugs every cloud lobe */
        vec3 up  = (abs(n.y) < 0.9) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        vec3 T   = normalize(cross(up, n));
        vec3 B   = cross(n, T);
        float eps = 0.08;
        float dT  = vfx_billow3((in_pos + T * eps) * freq + off);
        float dB  = vfx_billow3((in_pos + B * eps) * freq + off);
        vec3 pN   = normalize(n - T * ((dT - d0) * amp / eps) * 0.55 - B * ((dB - d0) * amp / eps) * 0.55);

        world_pos    = u_model * vec4(local_p, 1.0);
        world_normal = normalize(mat3(u_model) * pN);
    } else {
        world_pos    = u_model * vec4(in_pos, 1.0);
        world_normal = normalize(mat3(u_model) * in_normal);
    }

    v_world_pos    = world_pos.xyz;
    v_world_normal = world_normal;
    v_local_pos    = in_pos;
    v_uv           = in_uv;
    v_color        = in_color;
    gl_Position    = u_view_proj * world_pos;
}