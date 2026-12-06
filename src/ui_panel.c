#include "ui_panel.h"
#include "shader_hotreload.h"
#include "mesh_primitives.h"

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#include "nuklear.h"
#include "sokol_nuklear.h"
#include <stdio.h>
#include <string.h>

void ui_init(void) {
    snk_setup(&(snk_desc_t){ .enable_set_mouse_cursor = true });
}

void ui_shutdown(void) {
    snk_shutdown();
}

bool ui_handle_event(const sapp_event* ev) {
    return snk_handle_event(ev);
}

void ui_build_frame(SandboxUiState* ui) {
    struct nk_context* ctx = snk_new_frame();

    /* On-Screen Shader Compilation Error Banner */
    const char* err = hotreload_get_last_error();
    if (err && err[0] != '\0') {
        if (nk_begin(ctx, "SHADER COMPILE ERROR (Previous Shader Kept Active)",
                     nk_rect(20, 20, 760, 180),
                     NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_MOVABLE)) {
            nk_layout_row_dynamic(ctx, 26, 1);
            if (nk_button_label(ctx, "Dismiss Error")) {
                hotreload_clear_error();
            }
            nk_layout_row_dynamic(ctx, 110, 1);
            nk_label_wrap(ctx, err);
        }
        nk_end(ctx);
    }

    // [[ANCHOR:UI_INSPECTOR_PANELS]]
}

void ui_render(void) {
    snk_render(sapp_width(), sapp_height());
}