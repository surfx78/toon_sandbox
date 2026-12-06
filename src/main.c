#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_log.h"
#include "sokol_glue.h"
#include "sokol_time.h"
// [[ANCHOR:MAIN_INCLUDES]]

static struct {
    sg_pass_action default_pass_action;
    uint64_t last_time;
    // [[ANCHOR:APP_STATE_FIELDS]]
} state;

static void init(void) {
    stm_setup();
    sg_desc gfx_desc = {
        .environment = sglue_environment(),
        .logger.func = slog_func,
        // [[ANCHOR:SG_DESC_FIELDS]]
    };
    sg_setup(&gfx_desc);

    state.default_pass_action = (sg_pass_action){
        .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0.10f, 0.11f, 0.14f, 1.0f } }
    };
    state.last_time = stm_now();
    // [[ANCHOR:INIT_BODY]]
}

static void frame(void) {
    double dt = stm_sec(stm_laptime(&state.last_time));
    (void)dt;
    // [[ANCHOR:FRAME_UPDATE]]

    // [[ANCHOR:FRAME_PASSES_START]]
    sg_begin_pass(&(sg_pass){
        .action = state.default_pass_action,
        .swapchain = sglue_swapchain()
    });
    // [[ANCHOR:MAIN_PASS_DRAW]]
    sg_end_pass();
    // [[ANCHOR:FRAME_PASSES_END]]

    sg_commit();
}

static void event(const sapp_event* ev) {
    (void)ev;
    // [[ANCHOR:EVENT_BODY]]
}

static void cleanup(void) {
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
        .sample_count = 4,
        .window_title = "Sokol Toon & Anime VFX Sandbox (GL 4.3)",
        .logger.func = slog_func,
    };
}