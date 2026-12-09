#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_log.h"
#include "sokol_glue.h"
#include "sokol_time.h"
#include "sandbox_types.h"
#include <string.h>
#include <stdio.h>
#include "shader_hotreload.h"
#include "camera_rig.h"
#include "mesh_primitives.h"
#include "asset_loader.h"
#include "gltf_model.h"
#include "toon_vfx.h"
#include "ui_panel.h"
#include "render_passes.h"
#include "vfx_compute.h"
#include "preset_io.h"
#ifdef _WIN32
extern void* __stdcall wglGetProcAddress(const char* name);
typedef int (__stdcall *PFNWGLSWAPINTERVALEXTPROC)(int);
extern void __stdcall glEnable(unsigned int cap);
#endif
typedef enum {
    NAT_TREE_COMMON_1 = 0,
    NAT_TREE_COMMON_3,
    NAT_TREE_COMMON_5,
    NAT_TREE_PINE_1,
    NAT_TREE_PINE_3,
    NAT_TREE_TWISTED_1,
    NAT_TREE_TWISTED_2,
    NAT_BUSH_COMMON,
    NAT_BUSH_FLOWERS,
    NAT_ROCK_1,
    NAT_ROCK_2,
    NAT_ROCK_3,
    NAT_PATH_WIDE,
    NAT_PATH_SMALL_1,
    NAT_PATH_SMALL_2,
    NAT_FLOWER_3,
    NAT_FLOWER_4,
    NAT_FERN_1,
    NAT_MUSHROOM_COMMON,
    NAT_MUSHROOM_SHELF,
    NAT_PEBBLE_1,
    NAT_ASSET_COUNT
} NatureAssetId;

static const char* g_nature_files[NAT_ASSET_COUNT] = {
    "CommonTree_1.gltf", "CommonTree_3.gltf", "CommonTree_5.gltf",
    "Pine_1.gltf", "Pine_3.gltf", "TwistedTree_1.gltf", "TwistedTree_2.gltf",
    "Bush_Common.gltf", "Bush_Common_Flowers.gltf",
    "Rock_Medium_1.gltf", "Rock_Medium_2.gltf", "Rock_Medium_3.gltf",
    "RockPath_Round_Wide.gltf", "RockPath_Round_Small_1.gltf", "RockPath_Round_Small_2.gltf",
    "Flower_3_Group.gltf", "Flower_4_Group.gltf", "Fern_1.gltf",
    "Mushroom_Common.gltf", "Mushroom_Laetiporus.gltf", "Pebble_Round_1.gltf"
};
// [[ANCHOR:MAIN_INCLUDES]]

static struct {
    sg_pass_action default_pass_action;
    uint64_t last_time;
    UberUniforms uber;
    sg_sampler samplers[SMP_SLOT_COUNT];
    float total_time;
    uint32_t frame_counter;
    bool paused;
    double hotreload_accum;
    CameraLightRig rig;
    bool ui_wants_mouse;
    SandboxMesh meshes[MESH_PRESET_COUNT];
    SandboxMesh ground_mesh;
    SandboxMesh grass_mesh;
    GltfModel nature[NAT_ASSET_COUNT];
    int active_mesh;
    SandboxAssets assets;
    SandboxRenderPasses passes;
    SandboxVfxCompute vfx;
    // [[ANCHOR:APP_STATE_FIELDS]]
} state;

static void init(void) {
    stm_setup();
    sg_desc gfx_desc = {
        .environment = sglue_environment(),
        .logger.func = hotreload_logger_cb,
        // [[ANCHOR:SG_DESC_FIELDS]]
    };
    sg_setup(&gfx_desc);
#ifdef _WIN32
    { PFNWGLSWAPINTERVALEXTPROC fn = (PFNWGLSWAPINTERVALEXTPROC)wglGetProcAddress("wglSwapIntervalEXT"); if (fn) fn(0); }
    glEnable(0x8642); /* GL_PROGRAM_POINT_SIZE */
#endif

    state.default_pass_action = (sg_pass_action){
        .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0.10f, 0.11f, 0.14f, 1.0f } }
    };
    state.last_time = stm_now();
    memset(&state.uber, 0, sizeof(state.uber));
    state.uber.time_params[3]    = 1.0f; /* time_scale */
    state.uber.light_dir[0]      = 0.5f; state.uber.light_dir[1] = 0.8f; state.uber.light_dir[2] = 0.3f;
    state.uber.light_color[0]    = 1.0f; state.uber.light_color[1] = 0.98f; state.uber.light_color[2] = 0.94f; state.uber.light_color[3] = 1.0f;
    state.uber.shadow_tint[0]    = 0.25f; state.uber.shadow_tint[1] = 0.28f; state.uber.shadow_tint[2] = 0.45f; state.uber.shadow_tint[3] = 0.002f;
    state.uber.shadow_params[0]  = 0.02f; state.uber.shadow_params[1] = 0.85f;
    state.uber.toon_params[0]    = 0.15f; state.uber.toon_params[1] = 0.04f; state.uber.toon_params[2] = 3.5f; state.uber.toon_params[3] = 0.65f;
    state.uber.outline_params[0] = 0.025f; state.uber.outline_params[1] = 0.5f; state.uber.outline_params[2] = (float)OUTLINE_MODE_INVERTED_HULL; state.uber.outline_params[3] = 0.25f;
    state.uber.outline_color[0]  = 0.06f; state.uber.outline_color[1] = 0.04f; state.uber.outline_color[2] = 0.08f; state.uber.outline_color[3] = 1.0f;
    /* Curated Golden-Hour Anime Lighting, Shadow & Outline Defaults */
    state.uber.light_color[0]    = 1.04f; state.uber.light_color[1]   = 0.96f; state.uber.light_color[2]   = 0.84f; state.uber.light_color[3]   = 1.15f;
    state.uber.shadow_tint[0]    = 0.32f; state.uber.shadow_tint[1]   = 0.40f; state.uber.shadow_tint[2]   = 0.60f; state.uber.shadow_tint[3]   = 0.0025f;
    state.uber.shadow_params[0]  = 0.04f;
    state.uber.toon_params[0]    = 0.08f; state.uber.toon_params[1]   = 0.045f; state.uber.toon_params[2]  = 3.20f; state.uber.toon_params[3]   = 0.52f;
    state.uber.outline_params[0] = 0.014f; state.uber.outline_params[1] = 0.35f; state.uber.outline_params[2] = (float)OUTLINE_MODE_INVERTED_HULL;
    state.uber.outline_color[0]  = 0.13f; state.uber.outline_color[1] = 0.11f; state.uber.outline_color[2] = 0.20f; state.uber.outline_color[3] = 1.0f;
    /* 3D Roaming Fireflies: play[0] = (wander_speed, size_scale, enable_3d, blink_speed) */
    state.uber.play[0][0] = 0.35f; state.uber.play[0][1] = 1.15f; state.uber.play[0][2] = 1.0f; state.uber.play[0][3] = 1.10f;
    /* Exclusive Shadow Style: play[1] = (0=Flat Cel, 1=Ink Hatches, 2=Halftone Dots; scale, map_mode, cross_depth) */
    state.uber.play[1][0] = 0.0f;  state.uber.play[1][1] = 10.0f; state.uber.play[1][2] = 0.0f; state.uber.play[1][3] = 0.55f;
    /* Ink Pattern Style: play[2] = (angle_deg, sharpness, grain, pattern_strength) */
    state.uber.play[2][0] = 0.0f;  state.uber.play[2][1] = 1.20f; state.uber.play[2][2] = 0.10f; state.uber.play[2][3] = 1.0f;
    /* Halftone Dots: play[3] = (dot_scale, max_radius, dot_style, dot_color_mode) */
    state.uber.play[3][0] = 1.0f;  state.uber.play[3][1] = 0.68f; state.uber.play[3][2] = 0.0f; state.uber.play[3][3] = 0.0f;
    /* Comic Dot Ink Color RGBA: play[4] = (r, g, b, color_mix) */
    state.uber.play[4][0] = 0.20f; state.uber.play[4][1] = 0.28f; state.uber.play[4][2] = 0.56f; state.uber.play[4][3] = 0.85f;
    /* Meadow Wind & Sky Mood: play[5] = (wind_strength, wind_speed, show_grass, dusk_mood) */
    state.uber.play[5][0] = 0.32f; state.uber.play[5][1] = 1.75f; state.uber.play[5][2] = 1.0f; state.uber.play[5][3] = 0.22f;
    /* Pressure Emerge Filter: play[7] = (intensity, density, fall_speed, style 0=Ink 1=Violet 2=White) */
    state.uber.play[7][0] = 0.0f;  state.uber.play[7][1] = 18.0f; state.uber.play[7][2] = 0.55f; state.uber.play[7][3] = 0.0f;

    state.samplers[SMP_SLOT_LINEAR_REPEAT] = sg_make_sampler(&(sg_sampler_desc){ .min_filter = SG_FILTER_LINEAR,  .mag_filter = SG_FILTER_LINEAR,  .wrap_u = SG_WRAP_REPEAT,        .wrap_v = SG_WRAP_REPEAT });
    state.samplers[SMP_SLOT_LINEAR_CLAMP]  = sg_make_sampler(&(sg_sampler_desc){ .min_filter = SG_FILTER_LINEAR,  .mag_filter = SG_FILTER_LINEAR,  .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE });
    state.samplers[SMP_SLOT_NEAREST_CLAMP] = sg_make_sampler(&(sg_sampler_desc){ .min_filter = SG_FILTER_NEAREST, .mag_filter = SG_FILTER_NEAREST, .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE });
    rig_init(&state.rig);
    state.meshes[MESH_PRESET_SPHERE] = mesh_create_uv_sphere(32, 48, 0.85f);
    state.meshes[MESH_PRESET_TORUS]  = mesh_create_torus(48, 24, 0.75f, 0.28f);
    state.meshes[MESH_PRESET_CUBE]   = mesh_create_cube(1.20f);
    state.ground_mesh = mesh_create_ground_plane(24.0f, -1.0f);
    state.grass_mesh  = mesh_create_grass_field(9000, 9.5f, -1.0f);
    state.active_mesh = MESH_PRESET_NATURE_MIX;
    {
        int loaded_nat = 0;
        for (int i = 0; i < NAT_ASSET_COUNT; ++i) {
            char npath[512];
            snprintf(npath, sizeof(npath), "assets/nature/%s", g_nature_files[i]);
            state.nature[i] = gltf_model_load(npath, state.assets.albedo_view);
            if (state.nature[i].valid) loaded_nat++;
        }
        printf("[sandbox] Loaded %d/%d Stylized Nature MegaKit models\n", loaded_nat, NAT_ASSET_COUNT);
        fflush(stdout);
    }
    assets_init_defaults(&state.assets);
    state.meshes[MESH_PRESET_GLTF] = assets_load_gltf_mesh("assets/models/character.glb");
    ui_init();
    passes_init(&state.passes, sapp_width(), sapp_height());
    vfx_init(&state.vfx);
    state.passes.external_compute_tex_view = state.vfx.proc2d_tex_view;
    state.passes.external_vfx = &state.vfx;
    // [[ANCHOR:INIT_BODY]]
}

static void frame(void) {
    double dt = stm_sec(stm_laptime(&state.last_time));
    (void)dt;
    int fb_w = sapp_width();
    int fb_h = sapp_height();
    if (fb_w <= 0 || fb_h <= 0) { return; }
    if (fb_w != state.passes.rt_w || fb_h != state.passes.rt_h) {
        passes_resize(&state.passes, fb_w, fb_h);
    }
    float scaled_dt = state.paused ? 0.0f : (float)(dt * state.uber.time_params[3]);
    state.total_time += scaled_dt;
    state.frame_counter++;
    float w = (float)sapp_width();
    float h = (float)sapp_height();
    state.uber.viewport[0] = w; state.uber.viewport[1] = h;
    state.uber.viewport[2] = (w > 0.0f) ? (1.0f / w) : 0.0f;
    state.uber.viewport[3] = (h > 0.0f) ? (1.0f / h) : 0.0f;
    state.uber.time_params[0] = state.total_time;
    state.uber.time_params[1] = scaled_dt;
    state.uber.time_params[2] = (float)state.frame_counter;
    rig_update_uniforms(&state.rig, &state.uber, (h > 0.0f) ? (w / h) : 1.0f);
    SandboxUiState ui_state = {
        .uber = &state.uber,
        .assets = &state.assets,
        .active_mesh = &state.active_mesh,
        .paused = &state.paused,
    };
    ui_build_frame(&ui_state);
    state.hotreload_accum += dt;
    if (state.hotreload_accum >= 0.25 || ui_state.request_force_reload) {
        state.hotreload_accum = 0.0;
        passes_poll_hotreload(&state.passes, ui_state.request_force_reload);
        vfx_poll_hotreload(&state.vfx, ui_state.request_force_reload);
        // [[ANCHOR:POLL_EXTRA_SHADERS]]
    }
    static double fps_accum = 0.0; static int fps_frames = 0;
    fps_accum += dt; fps_frames++;
    if (fps_accum >= 0.5) {
        char title[128];
        snprintf(title, sizeof(title), "Sokol Toon Sandbox (GL 4.3) | %.0f FPS", fps_frames / fps_accum);
        sapp_set_window_title(title);
        fps_accum = 0.0; fps_frames = 0;
    }
    // [[ANCHOR:FRAME_UPDATE]]

    // [[ANCHOR:FRAME_PASSES_START]]
    // [[ANCHOR:COMPUTE_DISPATCH_HOOK]]
    vfx_dispatch_compute(&state.vfx, &state.uber);
    SceneProp props[4];
    int prop_count = 0;
    GltfProp gprops[48];
    int gcount = 0;
    const SandboxMesh* active_grass = NULL;

    if (state.active_mesh == MESH_PRESET_NATURE_MIX) {
        active_grass = &state.grass_mesh;
        props[prop_count++] = (SceneProp){ .mesh = &state.meshes[MESH_PRESET_SPHERE], .pos = {-1.35f, -0.15f,  0.35f}, .scale = 1.0f };
        props[prop_count++] = (SceneProp){ .mesh = &state.meshes[MESH_PRESET_TORUS],  .pos = { 1.45f, -0.50f,  0.65f}, .rot_y = -0.45f, .rot_x = 0.55f, .scale = 1.0f };
        props[prop_count++] = (SceneProp){ .mesh = &state.meshes[MESH_PRESET_CUBE],   .pos = { 0.15f, -0.40f, -1.55f}, .rot_y =  0.42f, .scale = 1.0f };
        /* Framing trees */
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_COMMON_1],  .pos = {-4.5f, -1.03f, -3.2f}, .rot_y =  0.4f, .scale = 1.05f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_COMMON_3],  .pos = { 4.4f, -1.03f, -2.5f}, .rot_y = -1.1f, .scale = 1.10f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_PINE_1],    .pos = {-1.9f, -1.03f, -5.2f}, .rot_y =  0.8f, .scale = 1.15f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_PINE_3],    .pos = { 2.3f, -1.03f, -5.0f}, .rot_y = -0.5f, .scale = 1.05f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_TWISTED_1], .pos = {-5.3f, -1.03f,  1.2f}, .rot_y =  1.7f, .scale = 0.95f, .wind_weight = 1.00f };
        /* Flowering bushes & mossy boulders */
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_BUSH_FLOWERS],   .pos = {-2.8f, -1.00f, -1.8f}, .rot_y =  0.3f, .scale = 1.05f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_BUSH_COMMON],    .pos = { 3.2f, -1.00f, -0.9f}, .rot_y = -0.9f, .scale = 1.00f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_BUSH_FLOWERS],   .pos = { 3.0f, -1.00f,  2.1f}, .rot_y =  2.1f, .scale = 0.90f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_ROCK_1],         .pos = {-3.2f, -1.04f,  1.4f}, .rot_y =  0.6f, .scale = 1.10f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_ROCK_2],         .pos = { 2.7f, -1.04f, -2.6f}, .rot_y = -1.4f, .scale = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_ROCK_3],         .pos = {-0.9f, -1.04f, -3.2f}, .rot_y =  0.9f, .scale = 0.95f };
        /* Wildflowers, ferns, mushrooms & stone stepping path */
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FLOWER_3],       .pos = {-2.3f, -1.00f,  1.5f}, .rot_y =  0.5f, .scale = 1.15f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FLOWER_3],       .pos = { 0.8f, -1.00f,  2.1f}, .rot_y =  1.8f, .scale = 1.10f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FLOWER_4],       .pos = { 2.2f, -1.00f, -0.1f}, .rot_y = -0.7f, .scale = 1.15f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FLOWER_4],       .pos = {-2.8f, -1.00f, -0.4f}, .rot_y =  2.4f, .scale = 1.05f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FERN_1],         .pos = {-3.5f, -1.00f, -1.0f}, .rot_y =  0.2f, .scale = 1.10f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FERN_1],         .pos = { 3.4f, -1.00f, -1.8f}, .rot_y =  1.6f, .scale = 1.05f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_MUSHROOM_COMMON],.pos = {-2.9f, -1.00f,  1.9f}, .rot_y =  0.4f, .scale = 1.15f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_MUSHROOM_SHELF], .pos = { 2.2f, -1.00f, -2.1f}, .rot_y = -0.6f, .scale = 1.10f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_PATH_WIDE],      .pos = { 0.0f, -0.99f,  2.6f}, .rot_y =  0.1f, .scale = 1.10f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_PATH_SMALL_1],   .pos = {-0.2f, -0.99f,  1.5f}, .rot_y = -0.3f, .scale = 1.05f };
    } else if (state.active_mesh == MESH_PRESET_FOREST) {
        active_grass = &state.grass_mesh;
        /* Pure Stylized Nature MegaKit clearing */
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_ROCK_1],         .pos = {-0.7f, -1.04f, -0.6f}, .rot_y =  0.5f, .scale = 1.35f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_ROCK_3],         .pos = { 0.6f, -1.04f, -1.1f}, .rot_y = -1.2f, .scale = 1.10f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_MUSHROOM_COMMON],.pos = {-1.3f, -1.00f,  0.1f}, .rot_y =  0.7f, .scale = 1.35f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_MUSHROOM_SHELF], .pos = { 1.1f, -1.00f, -0.5f}, .rot_y = -0.4f, .scale = 1.25f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_PATH_WIDE],      .pos = { 0.2f, -0.99f,  2.9f}, .rot_y =  0.2f, .scale = 1.15f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_PATH_SMALL_1],   .pos = {-0.1f, -0.99f,  1.7f}, .rot_y = -0.3f, .scale = 1.10f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_PATH_SMALL_2],   .pos = { 0.3f, -0.99f,  0.6f}, .rot_y =  0.5f, .scale = 1.05f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_COMMON_1],  .pos = {-3.8f, -1.03f, -2.4f}, .rot_y =  0.3f, .scale = 1.10f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_COMMON_5],  .pos = { 3.6f, -1.03f, -2.2f}, .rot_y = -0.8f, .scale = 1.15f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_TWISTED_1], .pos = {-4.3f, -1.03f,  1.3f}, .rot_y =  1.2f, .scale = 1.05f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_TWISTED_2], .pos = { 4.2f, -1.03f,  1.5f}, .rot_y = -1.6f, .scale = 1.00f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_PINE_1],    .pos = {-1.4f, -1.03f, -4.6f}, .rot_y =  0.9f, .scale = 1.20f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_TREE_PINE_3],    .pos = { 1.9f, -1.03f, -4.4f}, .rot_y = -0.4f, .scale = 1.15f, .wind_weight = 1.00f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_BUSH_FLOWERS],   .pos = {-2.2f, -1.00f, -1.6f}, .rot_y =  0.6f, .scale = 1.15f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_BUSH_FLOWERS],   .pos = { 2.3f, -1.00f, -1.2f}, .rot_y = -1.1f, .scale = 1.10f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_BUSH_COMMON],    .pos = {-2.6f, -1.00f,  1.8f}, .rot_y =  2.0f, .scale = 1.00f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_BUSH_COMMON],    .pos = { 2.5f, -1.00f,  2.0f}, .rot_y =  0.4f, .scale = 0.95f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FLOWER_3],       .pos = {-1.5f, -1.00f,  1.3f}, .rot_y =  0.2f, .scale = 1.25f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FLOWER_4],       .pos = { 1.4f, -1.00f,  1.1f}, .rot_y =  1.4f, .scale = 1.25f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FLOWER_3],       .pos = { 0.1f, -1.00f, -2.3f}, .rot_y =  2.5f, .scale = 1.20f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FERN_1],         .pos = {-1.8f, -1.00f, -0.4f}, .rot_y = -0.5f, .scale = 1.20f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_FERN_1],         .pos = { 1.8f, -1.00f, -0.2f}, .rot_y =  1.3f, .scale = 1.15f, .wind_weight = 0.85f };
        gprops[gcount++] = (GltfProp){ .model = &state.nature[NAT_PEBBLE_1],       .pos = { 0.9f, -1.00f,  1.9f}, .rot_y =  0.8f, .scale = 1.20f };
    } else if (state.active_mesh == MESH_PRESET_MEADOW) {
        active_grass = &state.grass_mesh;
        props[prop_count++] = (SceneProp){ .mesh = &state.meshes[MESH_PRESET_SPHERE], .pos = {-1.35f, -0.15f,  0.35f}, .scale = 1.0f };
        props[prop_count++] = (SceneProp){ .mesh = &state.meshes[MESH_PRESET_TORUS],  .pos = { 1.45f, -0.50f,  0.65f}, .rot_y = -0.45f, .rot_x = 0.55f, .scale = 1.0f };
        props[prop_count++] = (SceneProp){ .mesh = &state.meshes[MESH_PRESET_CUBE],   .pos = { 0.15f, -0.40f, -1.55f}, .rot_y =  0.42f, .scale = 1.0f };
    } else {
        float rest_y = (state.active_mesh == MESH_PRESET_SPHERE) ? -0.15f : ((state.active_mesh == MESH_PRESET_CUBE) ? -0.40f : -0.50f);
        props[prop_count++] = (SceneProp){ .mesh = &state.meshes[state.active_mesh], .pos = {0.0f, rest_y, 0.0f}, .scale = 1.0f };
    }
    toon_vfx_update(state.uber.time_params[1]);
    passes_execute(&state.passes, &state.uber, props, prop_count, gprops, gcount, &state.ground_mesh, active_grass, &state.assets, state.samplers);
    // [[ANCHOR:FRAME_PASSES_END]]

    sg_commit();
}

static void event(const sapp_event* ev) {
    (void)ev;
    state.ui_wants_mouse = ui_handle_event(ev);
    rig_handle_event(&state.rig, ev, state.ui_wants_mouse);
    toon_vfx_handle_mouse_event(ev, &state.uber, state.ui_wants_mouse);
    if (ev->type == SAPP_EVENTTYPE_KEY_DOWN && !ev->key_repeat) {
        if (ev->key_code == SAPP_KEYCODE_F5) {
            passes_poll_hotreload(&state.passes, true);
            vfx_poll_hotreload(&state.vfx, true);
        }
        if (ev->key_code == SAPP_KEYCODE_SPACE) { state.paused = !state.paused; }
        if (ev->key_code >= SAPP_KEYCODE_1 && ev->key_code <= SAPP_KEYCODE_6) {
            state.uber.debug_params[0] = (float)(ev->key_code - SAPP_KEYCODE_1);
        }
        if (ev->key_code == SAPP_KEYCODE_F6) { preset_save_binary("assets/last_preset.bin", &state.uber); }
        if (ev->key_code == SAPP_KEYCODE_F9) { preset_load_binary("assets/last_preset.bin", &state.uber); }
    }
    // [[ANCHOR:EVENT_BODY]]
}

static void cleanup(void) {
    for (int i = 0; i < MESH_PRESET_COUNT; ++i) mesh_destroy(&state.meshes[i]);
    mesh_destroy(&state.ground_mesh);
    mesh_destroy(&state.grass_mesh);
    for (int i = 0; i < NAT_ASSET_COUNT; ++i) gltf_model_destroy(&state.nature[i]);
    gltf_texture_cache_destroy();
    assets_destroy(&state.assets);
    ui_shutdown();
    passes_destroy(&state.passes);
    vfx_destroy(&state.vfx);
    // [[ANCHOR:CLEANUP_BODY]]
    sg_shutdown();
}

sapp_desc sokol_main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    return (sapp_desc){
        .init_cb = init,
        .frame_cb = frame,
        .event_cb = event,
        .cleanup_cb = cleanup,
        .width = 1280,
        .height = 720,
        .sample_count = 1,
        .swap_interval = 0,
        .window_title = "Sokol Toon & Anime VFX Sandbox (GL 4.3)",
        .logger.func = slog_func,
    };
}