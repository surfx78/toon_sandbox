#version 430 core
#include "common_uber.glsl"

layout(binding = 0) uniform sampler2D u_tex_albedo;
layout(binding = 1) uniform sampler2D u_tex_ramp;
layout(binding = 2) uniform sampler2D u_tex_mask;
layout(binding = 4) uniform sampler2D u_tex_shadow;

in vec3 v_world_pos;
in vec3 v_world_normal;
in vec2 v_uv;
in vec4 v_color;
in vec4 v_light_space_pos;

out vec4 frag_color;

float sample_stylized_shadow(vec4 light_space_pos) {
    vec3 proj = light_space_pos.xyz / light_space_pos.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) return 1.0;
    float bias = u_shadow_tint.w;
    vec2 texel = 1.0 / vec2(textureSize(u_tex_shadow, 0));
    float occ = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float d = texture(u_tex_shadow, proj.xy + vec2(x, y) * texel).r;
            occ += (proj.z - bias > d) ? 0.0 : 1.0;
        }
    }
    float raw = occ / 9.0;
    float soft = max(u_shadow_params.x, 0.001);
    return smoothstep(0.5 - soft, 0.5 + soft, raw);
}
// [[ANCHOR:TOON_HELPERS]]

void main() {
    vec3 N = normalize(v_world_normal);
    vec3 L = normalize(u_light_dir.xyz);
    vec3 V = normalize(u_camera_pos.xyz - v_world_pos);
    vec3 albedo = texture(u_tex_albedo, v_uv).rgb * v_color.rgb;

    // [[ANCHOR:TOON_LIGHTING_START]]
    vec4 mat_mask = texture(u_tex_mask, v_uv);
    float ndotl = dot(N, L);
    float threshold = u_toon_params.x;
    float feather   = max(u_toon_params.y, 0.0005);
    float lit_band  = smoothstep(threshold - feather, threshold + feather, ndotl);

    /* Cast shadow hook (populated in Phase 5 Step 5.2) */
    float cast_shadow = 1.0;
    // [[ANCHOR:CAST_SHADOW_EVAL]]
    cast_shadow = sample_stylized_shadow(v_light_space_pos);

    /* SDF face shadow hook (populated in Phase 5 Step 5.3) */
    // [[ANCHOR:SDF_FACE_EVAL]]
    if (u_shadow_params.w > 0.5) {
        /* Character front (+Z) & right (+X) SDF face threshold sampling */
        vec2 l_xz = normalize(vec2(L.x, L.z) + vec2(1e-5));
        bool flip_x = (l_xz.x < 0.0);
        vec2 sdf_uv = vec2(flip_x ? (1.0 - v_uv.x) : v_uv.x, v_uv.y);
        float sdf_thresh = texture(u_tex_mask, sdf_uv).r;
        float face_dot = dot(vec2(0.0, 1.0), l_xz) * 0.5 + 0.5;
        lit_band = smoothstep(sdf_thresh - feather, sdf_thresh + feather, face_dot);
    }

    float shade_factor = lit_band * cast_shadow;
    vec3 light_term;
    if (u_debug_params.y > 0.5) {
        float ramp_u = clamp((ndotl * 0.5 + 0.5) * cast_shadow, 0.01, 0.99);
        light_term = texture(u_tex_ramp, vec2(ramp_u, 0.5)).rgb;
    } else {
        light_term = mix(u_shadow_tint.rgb, u_light_color.rgb * u_light_color.w, shade_factor);
    }

    /* Anime Rim Light masked by Blue channel of Material Mask */
    float rim_ndotv = 1.0 - max(dot(N, V), 0.0);
    float rim = pow(rim_ndotv, u_toon_params.z) * u_toon_params.w * mat_mask.b;
    rim = smoothstep(0.35, 0.55, rim) * shade_factor;

    vec3 final_rgb = albedo * light_term + u_light_color.rgb * rim + albedo * mat_mask.a;
    // [[ANCHOR:TOON_LIGHTING_END]]

    // [[ANCHOR:DEBUG_VIEWS_START]]
    int dbg_mode = int(u_debug_params.x + 0.5);
    if      (dbg_mode == 1) { final_rgb = N * 0.5 + 0.5; }                                /* World Normals */
    else if (dbg_mode == 2) { final_rgb = v_color.rgb; }                                  /* Vertex Colors */
    else if (dbg_mode == 3) { final_rgb = vec3(v_uv, 0.0); }                              /* UVs */
    else if (dbg_mode == 4) { float z = gl_FragCoord.z; final_rgb = vec3(pow(z, 16.0)); } /* Depth */
    else if (dbg_mode == 5) { final_rgb = vec3(cast_shadow); }                            /* Raw Shadow Map */
    // [[ANCHOR:DEBUG_VIEWS_END]]

    frag_color = vec4(final_rgb, 1.0);
}