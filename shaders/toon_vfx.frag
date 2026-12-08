#version 430 core
#include "common_uber.glsl"

in vec3 v_world_pos;
in vec3 v_world_normal;
in vec3 v_local_pos;
in vec2 v_uv;
in vec4 v_color;

out vec4 frag_color;

/* Smooth 3D value noise for seamless cel dissolve holes & cloud texture */
float vfx_hash31(vec3 p) {
    p = fract(p * vec3(443.897, 441.423, 437.195));
    p += dot(p, p.yzx + 19.19);
    return fract((p.x + p.y) * p.z);
}

float vfx_noise3(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    float n000 = vfx_hash31(i + vec3(0,0,0));
    float n100 = vfx_hash31(i + vec3(1,0,0));
    float n010 = vfx_hash31(i + vec3(0,1,0));
    float n110 = vfx_hash31(i + vec3(1,1,0));
    float n001 = vfx_hash31(i + vec3(0,0,1));
    float n101 = vfx_hash31(i + vec3(1,0,1));
    float n011 = vfx_hash31(i + vec3(0,1,1));
    float n111 = vfx_hash31(i + vec3(1,1,1));
    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);
    return mix(mix(nx00, nx10, u.y), mix(nx01, nx11, u.y), u.z);
}

float vfx_fbm3(vec3 p) {
    return vfx_noise3(p) * 0.58 + vfx_noise3(p * 2.15 + vec3(3.1, 1.7, 5.3)) * 0.29 + vfx_noise3(p * 4.3 - vec3(2.4, 4.1, 1.9)) * 0.13;
}

float anime_star4(vec2 p, float r, float sharpness) {
    vec2 ap = abs(p);
    float d = pow(ap.x, sharpness) + pow(ap.y, sharpness);
    return 1.0 - smoothstep(r * 0.72, r, pow(d, 1.0 / sharpness));
}

/* 1 & 2: Pre-Explosion Anticipation Light */
vec4 eval_anticipation(vec2 p, float t, float seed, bool is_large, vec3 col_a, vec3 col_b) {
    float r   = length(p);
    float ang = atan(p.y, p.x);

    float build = smoothstep(0.0, 0.25, t);
    float pinch = 1.0 - 0.55 * smoothstep(0.45, 0.80, t) + 1.15 * smoothstep(0.80, 0.90, t);
    float fade  = 1.0 - smoothstep(0.88, 1.0, t);
    float env   = build * fade;

    float h_len   = (is_large ? 1.05 : 0.82) * pinch;
    float v_len   = (is_large ? 0.72 : 0.65) * pinch;
    float h_ray   = exp(-abs(p.y) * (is_large ? 42.0 : 34.0)) * smoothstep(h_len, 0.0, abs(p.x));
    float v_ray   = exp(-abs(p.x) * (is_large ? 48.0 : 36.0)) * smoothstep(v_len, 0.0, abs(p.y));

    float diag_rays = 0.0;
    if (is_large) {
        float rot_a = ang + t * 1.4 + seed * 6.28;
        float spikes = pow(max(abs(cos(rot_a * 4.0)), 0.0), 14.0);
        diag_rays = spikes * smoothstep(0.88 * pinch, 0.04, r) * 0.85;
    }

    float ring_r1 = mix(0.88, 0.06, clamp(t / 0.84, 0.0, 1.0));
    float ring1   = smoothstep(0.055, 0.012, abs(r - ring_r1)) * (1.0 - smoothstep(0.80, 0.92, t));
    float ring2   = 0.0;
    if (is_large) {
        float ring_r2 = mix(0.98, 0.14, clamp((t - 0.12) / 0.74, 0.0, 1.0));
        ring2 = smoothstep(0.045, 0.008, abs(r - ring_r2)) * step(0.12, t) * (1.0 - smoothstep(0.82, 0.94, t));
    }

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
        float x  = uv.x;
        float ay = abs((uv.y - 0.5) * 2.0);
        float n_jag = sin(x * 18.0 + seed * 12.0 + plane_id * 9.0) * 0.10;
        float env_w = sin(clamp(x, 0.0, 1.0) * 3.14159265) * (1.0 - x * 0.42);
        float spike = max(env_w * 0.82 + n_jag * (1.0 - x), 0.0) * (1.0 - smoothstep(0.75, 1.0, x));
        float wing  = exp(-pow((x - 0.16) * 7.5, 2.0)) * 0.92;
        float shape = max(spike, wing);

        float outer = 1.0 - smoothstep(shape - 0.05, shape + 0.03, ay);
        float inner = 1.0 - smoothstep(shape * 0.52 - 0.04, shape * 0.52 + 0.02, ay);
        float core  = (1.0 - smoothstep(0.28, 0.42, x)) * inner;

        vec3 col = mix(col_b, col_a, inner);
        col      = mix(col, vec3(1.35, 1.32, 1.15), core);
        return vec4(col, clamp(outer * env, 0.0, 1.0));
    } else {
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

    float thickness = mix(0.22, 0.045, t);
    float rim_pos   = 0.88;
    float outer_rim = smoothstep(rim_pos - thickness, rim_pos - thickness * 0.4, r)
                    * (1.0 - smoothstep(rim_pos - 0.02, rim_pos + 0.03, r));

    float rays  = sin(ang * (is_air_ring ? 24.0 : 18.0) + seed * 20.0) * 0.5 + 0.5;
    float rays2 = sin(ang * 11.0 - seed * 15.0) * 0.5 + 0.5;
    float streak_band = smoothstep(0.42, 0.78, r) * (1.0 - smoothstep(0.84, 0.94, r));
    float dashes = step(0.58, rays * 0.65 + rays2 * 0.35) * streak_band * 0.72;

    float inner_rim = smoothstep(0.032, 0.010, abs(r - 0.64)) * 0.55;
    float env   = smoothstep(0.0, 0.08, t) * (1.0 - smoothstep(0.45, 1.0, t));
    float alpha = clamp((outer_rim + dashes + inner_rim) * env, 0.0, 1.0);
    vec3 col    = mix(col_b, col_a, clamp(outer_rim * 0.85 + inner_rim * 0.4, 0.0, 1.0));
    col         = mix(col, vec3(1.3, 1.28, 1.20), outer_rim * (1.0 - t * 0.65));
    return vec4(col, alpha);
}

/* 5: 3D Air Shockwave Fresnel Energy Dome */
vec4 eval_air_dome(vec3 N, vec3 V, float t, float seed, vec3 col_a, vec3 col_b) {
    float ndotv      = abs(dot(normalize(N), normalize(V)));
    float fresnel    = pow(1.0 - ndotv, 2.2);
    float outer_band = smoothstep(0.32, 0.48, fresnel);
    float bright_rim = smoothstep(0.68, 0.82, fresnel);
    float wave       = sin(v_world_pos.y * 10.0 - t * 14.0 + seed * 6.28) * 0.5 + 0.5;
    float band_mod   = mix(0.75, 1.0, step(0.45, wave));

    float env   = smoothstep(0.0, 0.10, t) * (1.0 - smoothstep(0.35, 1.0, t));
    float alpha = clamp((outer_band * 0.62 * band_mod + bright_rim * 0.95) * env, 0.0, 1.0);
    vec3 col    = mix(col_b, col_a, bright_rim);
    col         = mix(col, vec3(1.35, 1.40, 1.45), bright_rim * (1.0 - t * 0.5));
    return vec4(col, alpha);
}

/* 6: Sparkling 4-Point Anime Stars / Ballistic Embers */
vec4 eval_sparkling_star(vec2 p, float t, float seed, vec3 col_a, vec3 col_b) {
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

/* 8: Volumetric Cel-Shaded Anime Fireball (Opaque + Crisp Dissolve Cutout) */
vec3 eval_cel_fireball(vec3 N, vec3 V, float t, float seed, vec3 col_a, vec3 col_b) {
    vec3 np  = v_local_pos * 2.5 + vec3(seed * 7.3, -t * 3.4, seed * 11.9);
    float n  = vfx_fbm3(np);

    /* Crisp anime flame erosion in the second half of life */
    float dissolve_thr = smoothstep(0.42, 0.98, t) * 0.92;
    if (n < dissolve_thr) discard;

    float ndotv   = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 1.0 - ndotv;

    /* Heat value cools over time and concentrates inside crevices/core */
    float heat = clamp((1.0 - t * 0.92) + (n - 0.45) * 0.72 - fresnel * 0.42, 0.0, 1.25);

    /* 4-step cel-shaded anime fire palette: White-Hot -> Gold -> Vermilion -> Sooty Umber */
    vec3 c_white = vec3(1.45, 1.40, 1.12);
    vec3 c_gold  = col_a * 1.18;
    vec3 c_orang = col_b * 1.08;
    vec3 c_soot  = vec3(0.20, 0.11, 0.14);

    vec3 col = c_soot;
    col = mix(col, c_orang, smoothstep(0.18, 0.24, heat));
    col = mix(col, c_gold,  smoothstep(0.46, 0.52, heat));
    col = mix(col, c_white, smoothstep(0.76, 0.82, heat));

    /* Blinding initial detonation flash */
    float init_flash = 1.0 - smoothstep(0.0, 0.16, t);
    col = mix(col, c_white, init_flash * 0.85);

    /* Hot glowing rim along dissolving flame edges */
    float diss_edge = smoothstep(dissolve_thr + 0.09, dissolve_thr, n) * step(0.02, dissolve_thr);
    col = mix(col, vec3(1.30, 0.65, 0.16), diss_edge * 0.85);

    /* Dark ink anime silhouette rim emerges as the fireball cools */
    float ink_rim = smoothstep(0.70, 0.82, fresnel) * smoothstep(0.15, 0.50, t);
    col = mix(col, u_outline_color.rgb, ink_rim * 0.80);
    return col;
}

/* 9: Volumetric Cel-Shaded Billowing Anime Smoke Plume (with Fire Under-Glow & Ink Contour) */
vec3 eval_cel_smoke(vec3 N, vec3 V, vec3 L, float t, float seed, vec3 col_lit, vec3 col_shd, float underglow_w) {
    vec3 np  = v_local_pos * 2.15 + vec3(seed * 6.7, -t * 1.4, seed * 13.1);
    float n  = vfx_fbm3(np);

    /* Classic anime cel smoke dissipation: crisp holes eat through the puff from t=0.52 -> 1.0 */
    float dissolve_thr = smoothstep(0.50, 1.00, t) * 0.94;
    if (n < dissolve_thr) discard;

    float dusk  = clamp(u_play(5).w, 0.0, 1.0);
    float t_set = clamp(dusk * 2.0, 0.0, 1.0);
    float t_twi = clamp((dusk - 0.5) * 2.0, 0.0, 1.0);
    vec3 sun_m  = mix(mix(vec3(1.00, 0.98, 0.94), vec3(1.10, 0.82, 0.58), t_set), vec3(0.52, 0.62, 0.86), t_twi);
    vec3 shd_m  = mix(mix(vec3(1.00, 1.02, 1.08), vec3(0.88, 0.72, 0.92), t_set), vec3(0.45, 0.52, 0.78), t_twi);

    /* 3-band stepped anime cloud shading */
    float ndotl    = dot(N, L) + (n - 0.5) * 0.36;
    float mid_step = smoothstep(-0.24, -0.14, ndotl);
    float hi_step  = smoothstep( 0.16,  0.26, ndotl);

    vec3 c_dark = col_shd * shd_m * 0.85;
    vec3 c_mid  = mix(col_shd, col_lit, 0.52) * mix(shd_m, sun_m, 0.45);
    vec3 c_hi   = col_lit * sun_m * 1.08;

    vec3 col = mix(c_dark, c_mid, mid_step);
    col      = mix(col, c_hi, hi_step);

    /* Warm fiery orange under-lighting from the detonation core onto the bottom of billowing clouds */
    float fire_fade = (1.0 - smoothstep(0.08, 0.58, t)) * clamp(underglow_w, 0.0, 1.6);
    float under_m   = smoothstep(0.28, -0.55, N.y + (n - 0.5) * 0.30);
    float hot_step  = smoothstep(0.32, 0.68, under_m * fire_fade);
    vec3 base_fire  = max(u_play(2).rgb, vec3(0.05));
    vec3 fire_tint  = mix(base_fire * 1.15, mix(base_fire, vec3(1.38, 1.34, 1.15), 0.58), smoothstep(0.65, 1.0, under_m * fire_fade));
    col = mix(col, fire_tint, hot_step * 0.78);

    /* Crisp anime dark-ink contour around each cloud silhouette */
    float fresnel = 1.0 - clamp(dot(N, V), 0.0, 1.0);
    float ink_rim = smoothstep(0.70, 0.82, fresnel);
    col = mix(col, u_outline_color.rgb * 1.15, ink_rim * 0.76);

    /* Match meadow atmospheric distance fog */
    float dist = length(u_camera_pos.xyz - v_world_pos);
    vec3 fog_c = eval_horizon_fog_color(v_world_pos - u_camera_pos.xyz, L, dusk);
    return mix(col, fog_c, smoothstep(11.5, 25.0, dist) * 0.90);
}

/* 10: Ground Scorch & Cooling Molten Crater Decal */
vec4 eval_ground_scorch(vec2 p, float t, float seed, vec3 col_ember, vec3 col_char) {
    float r   = length(p);
    if (r > 1.0) discard;
    float ang = atan(p.y, p.x);

    /* Jagged stylized starburst crater perimeter */
    float rays = sin(ang * 11.0 + seed * 19.0) * 0.09 + cos(ang * 23.0 - seed * 11.0) * 0.05;
    float n    = uber_vnoise(p * 4.5 + vec2(seed * 13.0, seed * 7.0));
    float edge = r + rays + (n - 0.5) * 0.16;

    float outer = 1.0 - smoothstep(0.68, 0.82, edge);
    float fade  = smoothstep(0.0, 0.06, t) * (1.0 - smoothstep(0.58, 1.0, t));
    float alpha = outer * fade * 0.86;

    /* Cooling incandescent molten cracks in the center */
    float heat_fade = 1.0 - smoothstep(0.08, 0.52, t);
    float crack     = smoothstep(0.48, 0.22, edge) * step(0.46, n) * heat_fade;
    vec3 col        = mix(col_char, col_ember * 1.35, crack);
    return vec4(col, alpha);
}

/* 11: Cel-Shaded Flying Dirt / Rock Debris Chunks */
vec3 eval_cel_debris(vec3 N, vec3 V, vec3 L, float t, vec3 col_a, vec3 col_b) {
    float ndotl = dot(N, L);
    float band  = smoothstep(-0.05, 0.08, ndotl);
    vec3 col    = mix(col_b, col_a, band);
    /* Brief warm ember highlight right at launch */
    float hot = (1.0 - smoothstep(0.0, 0.25, t)) * smoothstep(0.55, 0.85, 1.0 - clamp(dot(N, V), 0.0, 1.0));
    col += max(u_play(2).rgb, vec3(0.1)) * 1.25 * hot * 0.7;
    float ink = smoothstep(0.68, 0.82, 1.0 - clamp(dot(N, V), 0.0, 1.0));
    return mix(col, u_outline_color.rgb, ink * 0.85);
}

/* 12: Crisp Sakuga Spiked Anime Starburst Core (Air & Large Detonation Flash) */
vec4 eval_air_starburst(vec2 p, float t, float seed, vec3 col_a, vec3 col_b) {
    float r   = length(p);
    if (r > 1.0) discard;
    float ang = atan(p.y, p.x);

    /* Quick explosive snap-out + crisp collapse */
    float pop  = smoothstep(0.0, 0.10, t);
    float fade = 1.0 - smoothstep(0.38, 1.0, t);
    float env  = pop * fade;

    /* Irregular anime star spikes (primary 7-ray + secondary 11-ray harmonics) */
    float sp1 = pow(abs(cos(ang * 3.5 + seed * 6.2831)), 5.0);
    float sp2 = pow(abs(sin(ang * 5.5 - seed * 9.4247)), 8.0);
    float spike_r = (0.30 + 0.58 * sp1 + 0.36 * sp2) * mix(0.75, 1.05, pop) * (1.0 - t * 0.35);

    float outer = 1.0 - smoothstep(spike_r - 0.05, spike_r + 0.02, r);
    float inner = 1.0 - smoothstep(spike_r * 0.52 - 0.04, spike_r * 0.52 + 0.02, r);
    float core  = 1.0 - smoothstep(0.18, 0.30, r);
    float halo  = exp(-r * 4.2) * 0.65;

    vec3 col = mix(col_b, col_a, clamp(inner * 1.1 + halo * 0.4, 0.0, 1.0));
    col      = mix(col, vec3(1.45, 1.42, 1.32), clamp(core + inner * 0.55, 0.0, 1.0));
    return vec4(col, clamp((outer + halo) * env, 0.0, 1.0));
}

void main() {
    int   kind      = int(u_play(6).x + 0.5);
    float t         = clamp(u_play(6).y, 0.0, 1.0);
    float seed      = u_play(6).z;
    vec3  col_a     = u_play(4).rgb;
    vec3  col_b     = u_play(3).rgb;
    float intensity = max(u_play(3).w, 0.1);

    vec3 N = normalize(v_world_normal);
    vec3 V = normalize(u_camera_pos.xyz - v_world_pos);
    vec3 L = normalize(u_light_dir.xyz);
    vec2 p = v_uv * 2.0 - 1.0;

    /* Solid / Alpha-Cutout Cel Volumetric VFX (Output alpha = 1.0 for clean sky occlusion) */
    if (kind == 8) {
        frag_color = vec4(eval_cel_fireball(N, V, t, seed, col_a, col_b), 1.0);
        return;
    }
    if (kind == 9) {
        frag_color = vec4(eval_cel_smoke(N, V, L, t, seed, col_a, col_b, intensity), 1.0);
        return;
    }
    if (kind == 11) {
        frag_color = vec4(eval_cel_debris(N, V, L, t, col_a, col_b), 1.0);
        return;
    }

    /* Alpha Decal & Additive Glow VFX */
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
        res = eval_air_dome(N, V, t, seed, col_a, col_b);
    } else if (kind == 6) {
        res = eval_sparkling_star(p, t, seed, col_a, col_b);
    } else if (kind == 7) {
        res = eval_shock_ring(p, t, seed, true, col_a, col_b);
    } else if (kind == 10) {
        res = eval_ground_scorch(p, t, seed, col_a, col_b);
    } else if (kind == 12) {
        res = eval_air_starburst(p, t, seed, col_a, col_b);
    }

    if (res.a < 0.005) discard;
    float scale_rgb = (kind == 10) ? 1.0 : intensity;
    frag_color = vec4(res.rgb * scale_rgb, clamp(res.a, 0.0, 1.0));
}