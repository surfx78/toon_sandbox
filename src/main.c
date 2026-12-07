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
#include "ui_panel.h"
#include "render_passes.h"
#include "vfx_compute.h"
#include "preset_io.h"
#ifdef _WIN32
extern void* __stdcall wglGetProcAddress(const char* name);
typedef int (__stdcall *PFNWGLSWAPINTERVALEXTPROC)(int);
extern void __stdcall glEnable(unsigned int cap);
#endif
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
    /* 3D Compute Particles: play[0] = (swirl_add, size_scale, enable_3d, rise_scale) */
    state.uber.play[0][0] = 0.0f;  state.uber.play[0][1] = 1.0f;  state.uber.play[0][2] = 1.0f; state.uber.play[0][3] = 1.0f;
    /* Exclusive Shadow Style: play[1] = (shadow_type 0=Cel 1=Hatch 2=Dots, scale, map_mode, cross_depth) */
    state.uber.play[1][0] = 2.0f;  state.uber.play[1][1] = 10.0f; state.uber.play[1][2] = 0.0f; state.uber.play[1][3] = 0.55f;
    /* Ink Pattern Style: play[2] = (angle_deg, sharpness, grain, pattern_strength) */
    state.uber.play[2][0] = 0.0f;  state.uber.play[2][1] = 1.0f;  state.uber.play[2][2] = 0.12f; state.uber.play[2][3] = 1.0f;
    /* Halftone Dots: play[3] = (dot_scale, max_radius, dot_style, dot_color_mode 0=Custom 1=CMYK) */
    state.uber.play[3][0] = 1.0f;  state.uber.play[3][1] = 0.72f; state.uber.play[3][2] = 0.0f; state.uber.play[3][3] = 0.0f;
    /* Comic Dot Ink Color RGBA: play[4] = (r, g, b, color_mix) */
    state.uber.play[4][0] = 0.88f; state.uber.play[4][1] = 0.14f; state.uber.play[4][2] = 0.36f; state.uber.play[4][3] = 1.0f;

    state.samplers[SMP_SLOT_LINEAR_REPEAT] = sg_make_sampler(&(sg_sampler_desc){ .min_filter = SG_FILTER_LINEAR,  .mag_filter = SG_FILTER_LINEAR,  .wrap_u = SG_WRAP_REPEAT,        .wrap_v = SG_WRAP_REPEAT });
    state.samplers[SMP_SLOT_LINEAR_CLAMP]  = sg_make_sampler(&(sg_sampler_desc){ .min_filter = SG_FILTER_LINEAR,  .mag_filter = SG_FILTER_LINEAR,  .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE });
    state.samplers[SMP_SLOT_NEAREST_CLAMP] = sg_make_sampler(&(sg_sampler_desc){ .min_filter = SG_FILTER_NEAREST, .mag_filter = SG_FILTER_NEAREST, .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE });
    rig_init(&state.rig);
    state.meshes[MESH_PRESET_SPHERE] = mesh_create_uv_sphere(32, 48, 0.85f);
    state.meshes[MESH_PRESET_TORUS]  = mesh_create_torus(48, 24, 0.75f, 0.28f);
    state.ground_mesh = mesh_create_ground_plane(4.0f, -1.0f);
    state.active_mesh = MESH_PRESET_SPHERE;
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
    passes_execute(&state.passes, &state.uber, &state.meshes[state.active_mesh], &state.ground_mesh, &state.assets, state.samplers);
    // [[ANCHOR:FRAME_PASSES_END]]

    sg_commit();
}

static void event(const sapp_event* ev) {
    (void)ev;
    rig_handle_event(&state.rig, ev, state.ui_wants_mouse);
    state.ui_wants_mouse = ui_handle_event(ev);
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