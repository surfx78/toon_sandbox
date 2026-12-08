#version 430 core
#include "common_uber.glsl"

uniform sampler2D u_tex_ramp;
uniform sampler2D u_tex_pattern;
uniform sampler2D u_tex_shadow;

in vec3 v_world_pos;
in vec3 v_world_normal;
in vec2 v_uv;
in vec4 v_color;
in vec4 v_light_space_pos;
in float v_gust_sheen;

out vec4 frag_color;

float sample_grass_shadow(vec4 lsp) {
    vec3 proj = lsp.xyz / lsp.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) return 1.0;
    float bias = max(u_shadow_tint.w, 0.002);
    vec2 texel = 1.0 / vec2(textureSize(u_tex_shadow, 0));
    float lit  = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float d = texture(u_tex_shadow, proj.xy + vec2(x, y) * texel).r;
            lit += (proj.z - bias > d) ? 0.0 : 1.0;
        }
    }
    return smoothstep(0.32, 0.68, lit / 9.0);
}

vec3 sample_turf_base(vec2 xz) {
    float n_big = uber_vnoise(xz * 0.24);
    float n_med = uber_vnoise(xz * 0.85 + vec2(7.3, 2.1));
    vec3 turf   = mix(vec3(0.24, 0.50, 0.21), vec3(0.36, 0.66, 0.26), smoothstep(0.25, 0.75, n_big));
    return mix(turf, vec3(0.54, 0.78, 0.30), smoothstep(0.52, 0.88, n_med * 0.7 + n_big * 0.3) * 0.55);
}

void main() {
    vec3 N = normalize(v_world_normal);
    vec3 L = normalize(u_light_dir.xyz);
    vec3 V = normalize(u_camera_pos.xyz - v_world_pos);

    float ndotl       = dot(N, L);
    float cast_shadow = sample_grass_shadow(v_light_space_pos);
    float dusk        = clamp(u_play(5).w, 0.0, 1.0);
    float pat_var     = texture(u_tex_pattern, v_world_pos.xz * 0.14).a;

    float threshold = u_toon_params.x - 0.18;
    float feather   = max(u_toon_params.y, 0.03) * 1.8;
    float lit_band  = smoothstep(threshold - feather, threshold + feather, ndotl + (pat_var - 0.5) * 0.06) * cast_shadow;

    /* Seamless root match to meadow turf -> bright sun-kissed chartreuse tips */
    vec3 root_col  = sample_turf_base(v_world_pos.xz) * 0.90;
    vec3 tip_col   = mix(v_color.rgb * vec3(1.12, 1.24, 0.78), vec3(0.76, 0.94, 0.38), 0.35 + 0.30 * v_gust_sheen);
    vec3 blade_col = mix(root_col, tip_col, smoothstep(0.05, 0.95, v_uv.y));

    float t_set = clamp(dusk * 2.0, 0.0, 1.0);
    float t_twi = clamp((dusk - 0.5) * 2.0, 0.0, 1.0);
    vec3 sun_mood = mix(vec3(1.00, 0.98, 0.94), vec3(1.12, 0.82, 0.58), t_set);
    sun_mood      = mix(sun_mood, vec3(0.46, 0.56, 0.82), t_twi);
    vec3 shd_mood = mix(vec3(1.00, 1.02, 1.08), vec3(0.86, 0.72, 0.92), t_set);
    shd_mood      = mix(shd_mood, vec3(0.40, 0.48, 0.74), t_twi);

    vec3 light_term;
    if (u_debug_params.y > 0.5) {
        float ramp_u = clamp(mix(0.16, 0.95, lit_band), 0.01, 0.99);
        light_term   = texture(u_tex_ramp, vec2(ramp_u, 0.5)).rgb * mix(shd_mood, sun_mood, lit_band);
    } else {
        vec3 cool_shd = u_shadow_tint.rgb * shd_mood + vec3(0.06, 0.10, 0.08) * (1.0 - t_twi * 0.5);
        light_term    = mix(cool_shd, u_light_color.rgb * u_light_color.w * sun_mood, lit_band);
    }

    /* Rolling wind-wave sunlit shimmer + translucent backlit tip glow */
    float backlit  = pow(clamp(dot(V, -L), 0.0, 1.0), 2.8) * v_uv.y * cast_shadow * 0.38 * (1.0 - t_twi * 0.65);
    float sheen    = v_gust_sheen * v_uv.y * lit_band * 0.12 * (1.0 - t_twi * 0.7);
    vec3 final_rgb = blade_col * light_term + vec3(0.75, 0.92, 0.36) * sun_mood * (backlit + sheen);

    float dist    = length(u_camera_pos.xyz - v_world_pos);
    float fog_f   = smoothstep(11.5, 25.0, dist);
    vec3 fog_col  = eval_horizon_fog_color(v_world_pos - u_camera_pos.xyz, L, dusk);
    final_rgb     = mix(final_rgb, fog_col, fog_f * 0.92);

    int dbg = int(u_debug_params.x + 0.5);
    if      (dbg == 1) final_rgb = N * 0.5 + 0.5;
    else if (dbg == 2) final_rgb = v_color.rgb;
    else if (dbg == 3) final_rgb = vec3(v_uv, 0.0);
    else if (dbg == 4) final_rgb = vec3(pow(gl_FragCoord.z, 16.0));
    else if (dbg == 5) final_rgb = vec3(cast_shadow);

    frag_color = vec4(final_rgb, 1.0);
}