#version 430 core
#include "common_uber.glsl"

in vec3 v_world_pos;
in vec3 v_world_normal;
in vec2 v_uv;
in vec4 v_color;

out vec4 frag_color;

/* Sharp 4-point concave anime star SDF (kirakira / sakuga impact flare) */
float anime_star4(vec2 p, float r, float sharpness) {
    vec2 ap = abs(p);
    float d = pow(ap.x, sharpness) + pow(ap.y, sharpness);
    return 1.0 - smoothstep(r * 0.72, r, pow(d, 1.0 / sharpness));
}

/* 1 & 2: Pre-Explosion Anticipation Light (Small & Large anime Sakuga flash) */
vec4 eval_anticipation(vec2 p, float t, float seed, bool is_large, vec3 col_a, vec3 col_b) {
    float r   = length(p);
    float ang = atan(p.y, p.x);

    /* Brief pinch-in contraction before a blinding snap flash at t = 0.85 */
    float build = smoothstep(0.0, 0.25, t);
    float pinch = 1.0 - 0.55 * smoothstep(0.45, 0.80, t) + 1.15 * smoothstep(0.80, 0.90, t);
    float fade  = 1.0 - smoothstep(0.88, 1.0, t);
    float env   = build * fade;

    /* Razor horizontal + vertical anime cross flare */
    float h_len   = (is_large ? 1.05 : 0.82) * pinch;
    float v_len   = (is_large ? 0.72 : 0.65) * pinch;
    float h_ray   = exp(-abs(p.y) * (is_large ? 42.0 : 34.0)) * smoothstep(h_len, 0.0, abs(p.x));
    float v_ray   = exp(-abs(p.x) * (is_large ? 48.0 : 36.0)) * smoothstep(v_len, 0.0, abs(p.y));

    /* Secondary rotating diagonal rays for Large Anticipation */
    float diag_rays = 0.0;
    if (is_large) {
        float rot_a = ang + t * 1.4 + seed * 6.28;
        float spikes = pow(max(abs(cos(rot_a * 4.0)), 0.0), 14.0);
        diag_rays = spikes * smoothstep(0.88 * pinch, 0.04, r) * 0.85;
    }

    /* Imploding focus ring(s) collapsing toward the detonation point */
    float ring_r1 = mix(0.88, 0.06, clamp(t / 0.84, 0.0, 1.0));
    float ring1   = smoothstep(0.055, 0.012, abs(r - ring_r1)) * (1.0 - smoothstep(0.80, 0.92, t));
    float ring2   = 0.0;
    if (is_large) {
        float ring_r2 = mix(0.98, 0.14, clamp((t - 0.12) / 0.74, 0.0, 1.0));
        ring2 = smoothstep(0.045, 0.008, abs(r - ring_r2)) * step(0.12, t) * (1.0 - smoothstep(0.82, 0.94, t));
    }

    /* White-hot cel core + soft radial halo */
    float core_r = (is_large ? 0.18 : 0.14) * pinch;
    float core   = smoothstep(core_r, core_r * 0.35, r);
    float halo   = exp(-r * (is_large ? 4.2 : 5.5)) * 0.75;

    float energy = clamp(core * 1.4 + h_ray * 1.1 + v_ray * 0.95 + diag_rays + (ring1 + ring2) * 0.85 + halo, 0.0, 1.5);
    vec3 col     = mix(col_b, col_a, smoothstep(0.15, 0.85, core + h_ray * 0.6 + v_ray * 0.6));
    col          = mix(col, vec3(1.4, 1.4, 1.35), smoothstep(0.65, 1.15, core + h_ray * v_ray));
    return vec4(col, clamp(energy * env, 0.0, 1.0));
}

/* 3: 3D Stylized Anime Muzzle Flash */
vec4 eval_muzzle_flash(vec2 uv, float is_side_plane, float plane_id, float t, float seed, vec3 col_a, vec3 col_b) {
    float env = smoothstep(0.0, 0.08, t) * (1.0 - smoothstep(0.45, 1.0, t));
    if (is_side_plane > 0.5) {
        /* Elongated jagged cel flame tongue extending from barrel (uv.x = 0 -> 1) */
        float x  = uv.x;
        float y  = (uv.y - 0.5) * 2.0;
        float ay = abs(y);

        /* Two-lobe stylized anime muzzle silhouette */
        float n_jag = sin(x * 18.0 + seed * 12.0 + plane_id * 9.0) * 0.10;
        float env_w = sin(clamp(x, 0.0, 1.0) * 3.14159265) * (1.0 - x * 0.42);
        float spike = max(env_w * 0.82 + n_jag * (1.0 - x), 0.0) * (1.0 - smoothstep(0.75, 1.0, x));
        /* Side-vent flash wing near barrel base */
        float wing  = exp(-pow((x - 0.16) * 7.5, 2.0)) * 0.92;
        float shape = max(spike, wing);

        float outer = 1.0 - smoothstep(shape - 0.05, shape + 0.03, ay);
        float inner = 1.0 - smoothstep(shape * 0.52 - 0.04, shape * 0.52 + 0.02, ay);
        float core  = (1.0 - smoothstep(0.28, 0.42, x)) * inner;

        vec3 col = mix(col_b, col_a, inner);
        col      = mix(col, vec3(1.35, 1.32, 1.15), core);
        return vec4(col, clamp(outer * env, 0.0, 1.0));
    } else {
        /* Front-facing crisp 6-point anime star burst */
        vec2 p    = uv * 2.0 - 1.0;
        float r   = length(p);
        float ang = atan(p.y, p.x) + seed * 6.2831853;
        float star_r = 0.36 + 0.48 * pow(abs(cos(ang * 3.0)), 3.2);
        float outer  = 1.0 - smoothstep(star_r - 0.06, star_r + 0.03, r);
        float core   = 1.0 - smoothstep(0.18, 0.30, r);
        vec3 col     = mix(col_b, col_a, smoothstep(0.2, 0.7, outer));
        col          = mix(col, vec3(1.4, 1.38, 1.2), core);
        return vec4(col, clamp(outer * env, 0.0, 1.0));
    }
}

/* 4 & 7: Ground Shockwave & Air Equatorial Shock Ring */
vec4 eval_shock_ring(vec2 p, float t, float seed, bool is_air_ring, vec3 col_a, vec3 col_b) {
    float r   = length(p);
    if (r > 1.0) discard;
    float ang = atan(p.y, p.x);

    /* Crisp cel-stepped leading shock rim + trailing secondary rim */
    float thickness = mix(0.22, 0.045, t);
    float rim_pos   = 0.88;
    float outer_rim = smoothstep(rim_pos - thickness, rim_pos - thickness * 0.4, r)
                    * (1.0 - smoothstep(rim_pos - 0.02, rim_pos + 0.03, r));

    /* Radial anime speed-streak notches carved along the shockwave */
    float rays = sin(ang * (is_air_ring ? 24.0 : 18.0) + seed * 20.0) * 0.5 + 0.5;
    float rays2 = sin(ang * 11.0 - seed * 15.0) * 0.5 + 0.5;
    float streak_band = smoothstep(0.42, 0.78, r) * (1.0 - smoothstep(0.84, 0.94, r));
    float dashes = step(0.58, rays * 0.65 + rays2 * 0.35) * streak_band * 0.72;

    /* Thin secondary inner ripple */
    float inner_r = 0.64;
    float inner_rim = smoothstep(0.032, 0.010, abs(r - inner_r)) * 0.55;

    float env   = smoothstep(0.0, 0.08, t) * (1.0 - smoothstep(0.45, 1.0, t));
    float alpha = clamp((outer_rim + dashes + inner_rim) * env, 0.0, 1.0);
    vec3 col    = mix(col_b, col_a, clamp(outer_rim * 0.85 + inner_rim * 0.4, 0.0, 1.0));
    col         = mix(col, vec3(1.3, 1.28, 1.20), outer_rim * (1.0 - t * 0.65));
    return vec4(col, alpha);
}

/* 5: 3D Air Shockwave Fresnel Energy Dome */
vec4 eval_air_dome(vec3 N, vec3 V, float t, float seed, vec3 col_a, vec3 col_b) {
    float ndotv   = abs(dot(normalize(N), normalize(V)));
    float fresnel = pow(1.0 - ndotv, 2.2);

    /* Crisp two-step anime cel rim on the expanding air sphere */
    float outer_band = smoothstep(0.32, 0.48, fresnel);
    float bright_rim = smoothstep(0.68, 0.82, fresnel);

    /* Subtle traveling pressure-ripple stripes */
    float wave = sin(v_world_pos.y * 10.0 - t * 14.0 + seed * 6.28) * 0.5 + 0.5;
    float band_mod = mix(0.75, 1.0, step(0.45, wave));

    float env   = smoothstep(0.0, 0.10, t) * (1.0 - smoothstep(0.35, 1.0, t));
    float alpha = clamp((outer_band * 0.62 * band_mod + bright_rim * 0.95) * env, 0.0, 1.0);
    vec3 col    = mix(col_b, col_a, bright_rim);
    col         = mix(col, vec3(1.35, 1.40, 1.45), bright_rim * (1.0 - t * 0.5));
    return vec4(col, alpha);
}

/* 6: Sparkling 4-Point Anime Kirakira Stars */
vec4 eval_sparkling_star(vec2 p, float t, float seed, vec3 col_a, vec3 col_b) {
    /* Quick anime pop-in + twinkling sparkle oscillation + crisp shrink-out */
    float pop_in  = smoothstep(0.0, 0.14, t);
    float pop_out = 1.0 - smoothstep(0.72, 1.0, t);
    float twinkle = 0.55 + 0.45 * sin(t * 20.0 + seed * 31.4159);
    float size_m  = max(pop_in * pop_out * (0.65 + 0.40 * twinkle), 0.001);

    vec2 sp = p / size_m;
    float r = length(sp);
    if (r > 1.25) discard;

    float outer_star = anime_star4(sp, 0.92, 0.52);
    float inner_star = anime_star4(sp, 0.48, 0.55);
    float halo       = exp(-r * 3.8) * 0.45 * twinkle;

    vec3 col    = mix(col_b, col_a, clamp(inner_star * 1.15, 0.0, 1.0));
    col         = mix(col, vec3(1.4, 1.4, 1.35), inner_star);
    float alpha = clamp((outer_star + halo) * pop_in * pop_out, 0.0, 1.0);
    return vec4(col, alpha);
}

void main() {
    int   kind      = int(u_play(6).x + 0.5);
    float t         = clamp(u_play(6).y, 0.0, 1.0);
    float seed      = u_play(6).z;
    vec3  col_a     = u_play(4).rgb;
    vec3  col_b     = u_play(3).rgb;
    float intensity = max(u_play(3).w, 0.1);

    vec2 p = v_uv * 2.0 - 1.0;
    vec4 res = vec4(0.0);

    if (kind == 1) {
        res = eval_anticipation(p, t, seed, false, col_a, col_b);
    } else if (kind == 2) {
        res = eval_anticipation(p, t, seed, true, col_a, col_b);
    } else if (kind == 3) {
        res = eval_muzzle_flash(v_uv, v_color.r, v_color.g, t, seed, col_a, col_b);
    } else if (kind == 4) {
        res = eval_shock_ring(p, t, seed, false, col_a, col_b);
    } else if (kind == 5) {
        vec3 V = normalize(u_camera_pos.xyz - v_world_pos);
        res = eval_air_dome(v_world_normal, V, t, seed, col_a, col_b);
    } else if (kind == 6) {
        res = eval_sparkling_star(p, t, seed, col_a, col_b);
    } else if (kind == 7) {
        res = eval_shock_ring(p, t, seed, true, col_a, col_b);
    }

    if (res.a < 0.005) discard;
    frag_color = vec4(res.rgb * intensity, clamp(res.a, 0.0, 1.0));
}