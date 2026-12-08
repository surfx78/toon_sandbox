// Shared Uber-Uniforms (Slot 0) compatible with Sokol GLSL glUniform4fv upload
uniform vec4 UberBlock[43];

#define u_model          mat4(UberBlock[0],  UberBlock[1],  UberBlock[2],  UberBlock[3])
#define u_view           mat4(UberBlock[4],  UberBlock[5],  UberBlock[6],  UberBlock[7])
#define u_proj           mat4(UberBlock[8],  UberBlock[9],  UberBlock[10], UberBlock[11])
#define u_view_proj      mat4(UberBlock[12], UberBlock[13], UberBlock[14], UberBlock[15])
#define u_inv_view_proj  mat4(UberBlock[16], UberBlock[17], UberBlock[18], UberBlock[19])
#define u_light_space    mat4(UberBlock[20], UberBlock[21], UberBlock[22], UberBlock[23])

#define u_camera_pos     UberBlock[24]
#define u_viewport       UberBlock[25]
#define u_time_params    UberBlock[26]

#define u_light_dir      UberBlock[27]
#define u_light_color    UberBlock[28]
#define u_shadow_tint    UberBlock[29]
#define u_shadow_params  UberBlock[30]

#define u_toon_params    UberBlock[31]
#define u_outline_params UberBlock[32]
#define u_outline_color  UberBlock[33]
#define u_debug_params   UberBlock[34]
#define u_play(i)        UberBlock[35 + (i)]

/* Shared synchronized wind displacement for trees, bushes, flowers, shadows, and outlines
   u_play(5): (wind_strength, wind_speed, show_grass, dusk_mood)
   u_play(6): (sway_weight, flutter_weight, mat_kind, ground_y) */
vec3 eval_wind_offset(vec3 world_pos, vec3 world_normal, float seed) {
    float sway_w    = u_play(6).x;
    float flutter_w = u_play(6).y;
    float wind_amp  = max(u_play(5).x, 0.0);
    if ((sway_w <= 0.001 && flutter_w <= 0.001) || wind_amp <= 0.001) {
        return vec3(0.0);
    }

    float t        = u_time_params.x;
    float spd      = max(u_play(5).y, 0.0);
    float groundY  = u_play(6).w;
    float h        = max(world_pos.y - groundY, 0.0);
    vec2  wind_dir = vec2(0.91, 0.41);
    float wave_pos = dot(world_pos.xz, wind_dir);

    float gust_main = sin(wave_pos * 0.42 - t * spd * 0.95);
    float gust_sub  = sin(wave_pos * 0.95 - t * spd * 1.65 + world_pos.z * 0.35) * 0.38;
    float gust      = gust_main * 0.65 + gust_sub;

    vec3 offset = vec3(0.0);

    /* Optional upper-crown sway (0 on sturdy tree trunks) */
    if (sway_w > 0.001) {
        float bend_curve = smoothstep(0.6, 3.5, h) * min(h, 4.0) * 0.12;
        float macro_push = (gust + 0.25) * wind_amp * sway_w * bend_curve;
        offset += vec3(wind_dir.x * macro_push, -abs(macro_push) * 0.12, wind_dir.y * macro_push);
    }

    /* Leaves-only gust ripple & organic flutter (pinned at stems, stays attached to branches) */
    if (flutter_w > 0.001) {
        float stem_pin   = smoothstep(0.06, 0.45, h);
        float leaf_phase = world_pos.x * 2.7 + world_pos.y * 2.1 + world_pos.z * 2.4 + seed * 6.2831853;
        float flutter_a  = sin(t * spd * 2.8 + leaf_phase);
        float flutter_b  = cos(t * spd * 2.0 - leaf_phase * 0.75);

        float gust_push = (gust * 0.85 + 0.20) * wind_amp * flutter_w * stem_pin * 0.11;
        offset += vec3(wind_dir.x * gust_push, flutter_b * wind_amp * flutter_w * stem_pin * 0.035, wind_dir.y * gust_push);

        vec3 n_safe = normalize(world_normal + vec3(0.0001, 0.001, 0.0001));
        offset += n_safe * (flutter_a * wind_amp * flutter_w * stem_pin * 0.065);
    }
    return offset;
}

/* Smooth procedural noise helpers for painterly turf & stylized clouds */
float uber_hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float uber_vnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = uber_hash21(i);
    float b = uber_hash21(i + vec2(1.0, 0.0));
    float c = uber_hash21(i + vec2(0.0, 1.0));
    float d = uber_hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

/* Shared anime sky palette (Day -> Golden Sunset -> Starry Twilight) */
vec3 eval_sky_gradient(vec3 ray_dir, vec3 sun_dir, float dusk) {
    vec3 d  = normalize(ray_dir);
    float u = clamp(d.y, 0.0, 1.0);

    /* Palette stops: 0.0 = Ghibli Summer Day, 0.5 = Golden Hour, 1.0 = Firefly Twilight */
    vec3 day_zen = vec3(0.16, 0.48, 0.90);
    vec3 day_mid = vec3(0.45, 0.77, 0.97);
    vec3 day_hor = vec3(0.84, 0.94, 0.98);

    vec3 set_zen = vec3(0.20, 0.28, 0.60);
    vec3 set_mid = vec3(0.76, 0.48, 0.45);
    vec3 set_hor = vec3(1.00, 0.76, 0.50);

    vec3 twi_zen = vec3(0.03, 0.05, 0.14);
    vec3 twi_mid = vec3(0.08, 0.14, 0.30);
    vec3 twi_hor = vec3(0.20, 0.25, 0.44);

    float t1 = clamp(dusk * 2.0, 0.0, 1.0);
    float t2 = clamp((dusk - 0.5) * 2.0, 0.0, 1.0);

    vec3 zen = mix(mix(day_zen, set_zen, t1), twi_zen, t2);
    vec3 mid = mix(mix(day_mid, set_mid, t1), twi_mid, t2);
    vec3 hor = mix(mix(day_hor, set_hor, t1), twi_hor, t2);

    vec3 col = mix(hor, mid, smoothstep(0.0, 0.28, u));
    col      = mix(col, zen, smoothstep(0.22, 0.88, u));

    /* Warm atmospheric sun halo */
    float sun_dot = max(dot(d, normalize(sun_dir)), 0.0);
    vec3 halo_col = mix(vec3(1.0, 0.95, 0.80), vec3(1.0, 0.60, 0.32), t1);
    halo_col      = mix(halo_col, vec3(0.45, 0.52, 0.85), t2);
    col += halo_col * pow(sun_dot, 7.0) * mix(0.36, 0.14, t2);
    return col;
}

vec3 eval_horizon_fog_color(vec3 view_dir, vec3 sun_dir, float dusk) {
    vec3 h_dir = normalize(vec3(view_dir.x, 0.07, view_dir.z));
    return eval_sky_gradient(h_dir, sun_dir, dusk);
}

vec3 eval_anime_sky_full(vec3 ray_dir, vec3 sun_dir, float dusk) {
    vec3 d   = normalize(ray_dir);
    vec3 col = eval_sky_gradient(d, sun_dir, dusk);

    /* Crisp sun/moon disc */
    float sun_dot = max(dot(d, normalize(sun_dir)), 0.0);
    float disc    = smoothstep(0.9980, 0.9992, sun_dot);
    vec3 disc_col = mix(vec3(1.25, 1.18, 0.98), vec3(1.10, 1.15, 1.30), smoothstep(0.6, 1.0, dusk));
    col = mix(col, disc_col, disc * (1.0 - smoothstep(0.55, 0.72, dusk) * 0.45));

    /* Stylized painted cumulus cloud deck */
    if (d.y > 0.015) {
        vec2 c_uv = d.xz / (d.y + 0.22) * 0.75 + vec2(u_time_params.x * 0.012, 0.0);
        float n   = uber_vnoise(c_uv) * 0.56
                  + uber_vnoise(c_uv * 2.15 + vec2(3.7, 1.9)) * 0.29
                  + uber_vnoise(c_uv * 4.50 - vec2(1.3, 4.1)) * 0.15;
        float mask = smoothstep(0.50, 0.66, n)
                   * smoothstep(0.02, 0.18, d.y)
                   * smoothstep(0.88, 0.22, d.y);

        /* Two-tone cel-shaded cloud lighting */
        float n_lit = uber_vnoise(c_uv + normalize(sun_dir).xz * 0.18);
        float lit   = smoothstep(0.42, 0.62, n - n_lit * 0.35 + 0.22);
        vec3 c_day_lit = vec3(1.00, 0.99, 0.96);
        vec3 c_day_shd = vec3(0.68, 0.79, 0.92);
        vec3 c_set_lit = vec3(1.02, 0.82, 0.64);
        vec3 c_set_shd = vec3(0.46, 0.38, 0.56);
        vec3 c_twi_lit = vec3(0.28, 0.34, 0.52);
        vec3 c_twi_shd = vec3(0.10, 0.13, 0.25);

        float t1 = clamp(dusk * 2.0, 0.0, 1.0);
        float t2 = clamp((dusk - 0.5) * 2.0, 0.0, 1.0);
        vec3 c_lit = mix(mix(c_day_lit, c_set_lit, t1), c_twi_lit, t2);
        vec3 c_shd = mix(mix(c_day_shd, c_set_shd, t1), c_twi_shd, t2);
        vec3 cloud_col = mix(c_shd, c_lit, lit);

        col = mix(col, cloud_col, mask * mix(0.88, 0.52, t2));
    }

    /* Twinkling twilight stars */
    float star_vis = smoothstep(0.45, 0.85, dusk) * smoothstep(0.08, 0.35, d.y);
    if (star_vis > 0.01) {
        vec2 s_grid = floor((d.xz / (d.y + 0.35)) * 95.0);
        float h_s   = uber_hash21(s_grid);
        if (h_s > 0.986) {
            float twk = 0.55 + 0.45 * sin(u_time_params.x * (2.5 + fract(h_s * 73.1) * 4.0) + h_s * 100.0);
            col += vec3(0.88, 0.93, 1.0) * star_vis * twk * 0.95;
        }
    }
    return col;
}