// Shared Uber-Uniform Block (Slot 0) & Fixed Resource Bindings (GLSL 430)
layout(std140, binding = 0) uniform UberBlock {
    mat4 u_model;
    mat4 u_view;
    mat4 u_proj;
    mat4 u_view_proj;
    mat4 u_inv_view_proj;
    mat4 u_light_space;

    vec4 u_camera_pos;
    vec4 u_viewport;
    vec4 u_time_params;

    vec4 u_light_dir;
    vec4 u_light_color;
    vec4 u_shadow_tint;
    vec4 u_shadow_params;

    vec4 u_toon_params;
    vec4 u_outline_params;
    vec4 u_outline_color;

    vec4 u_debug_params;
    vec4 u_play[8];
};

// Fixed Texture & Sampler Slots (GLSL 430)
// Slot 0: Albedo | Slot 1: Toon Ramp | Slot 2: Material/SDF Mask | Slot 3: VFX Noise
// Slot 4: Shadow Map | Slot 5: Scene Aux (Depth/Normals) | Slot 6: Compute Image