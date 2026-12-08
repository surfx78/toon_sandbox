#version 430 core
#include "common_uber.glsl"

in vec3 v_world_pos;
out vec4 frag_color;

void main() {
    float dusk    = clamp(u_play(5).w, 0.0, 1.0);
    float dist    = length(u_camera_pos.xyz - v_world_pos);
    float fog_f   = smoothstep(11.5, 25.0, dist);
    vec3 fog_col  = eval_horizon_fog_color(v_world_pos - u_camera_pos.xyz, normalize(u_light_dir.xyz), dusk);
    vec3 ink_col  = mix(u_outline_color.rgb, u_outline_color.rgb * vec3(0.65, 0.72, 1.0), dusk * 0.6);
    frag_color    = vec4(mix(ink_col, fog_col, fog_f * 0.92), 1.0);
}