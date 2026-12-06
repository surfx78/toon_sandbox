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
    snk_setup(&(snk_desc_t){ .enable_set_mouse_cursor = false });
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

    if (nk_begin(ctx, "Toon & VFX Inspector", nk_rect(12, 12, 330, 680),
                 NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_SCALABLE | NK_WINDOW_MINIMIZABLE | NK_WINDOW_TITLE)) {
        UberUniforms* u = ui->uber;

        /* Playback & Reload */
        nk_layout_row_dynamic(ctx, 24, 2);
        if (nk_button_label(ctx, *ui->paused ? "Resume VFX" : "Pause VFX")) { *ui->paused = !(*ui->paused); }
        if (nk_button_label(ctx, "Force Reload (F5)")) { ui->request_force_reload = true; }
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_property_float(ctx, "Time Scale", 0.0f, &u->time_params[3], 3.0f, 0.05f, 0.02f);

        /* Mesh & Ramp Switcher */
        static const char* mesh_names[] = { "UV Sphere", "Torus", "Character (.glb)" };
        static const char* ramp_names[] = { "Hard 2-Tone", "Soft 3-Band", "Anime Warm Shift" };
        static const char* debug_names[] = { "Final", "World Normals", "Vertex Colors", "UVs", "Depth", "Raw Shadow Map" };
        static const char* outline_names[] = { "Off", "Inverted-Hull", "Screen-Space", "Both" };

        nk_layout_row_dynamic(ctx, 24, 1);
        *ui->active_mesh = nk_combo(ctx, mesh_names, MESH_PRESET_COUNT, *ui->active_mesh, 22, nk_vec2(280, 120));
        ui->assets->active_ramp = nk_combo(ctx, ramp_names, RAMP_PRESET_COUNT, ui->assets->active_ramp, 22, nk_vec2(280, 120));

        int dbg = (int)u->debug_params[0];
        dbg = nk_combo(ctx, debug_names, DEBUG_VIEW_COUNT, dbg, 22, nk_vec2(280, 180));
        u->debug_params[0] = (float)dbg;

        /* Toon & Lighting */
        if (nk_tree_push(ctx, NK_TREE_TAB, "Toon & Shadows", NK_MAXIMIZED)) {
            nk_layout_row_dynamic(ctx, 20, 1);
            int use_ramp = u->debug_params[1] > 0.5f ? 1 : 0;
            nk_checkbox_label(ctx, "Use 1D Toon Ramp Texture", &use_ramp);
            u->debug_params[1] = (float)use_ramp;
            int use_sdf = u->shadow_params[3] > 0.5f ? 1 : 0;
            nk_checkbox_label(ctx, "Use SDF Face Shadow Map", &use_sdf);
            u->shadow_params[3] = (float)use_sdf;
            nk_property_float(ctx, "Shadow Threshold", -1.0f, &u->toon_params[0], 1.0f, 0.02f, 0.01f);
            nk_property_float(ctx, "Shadow Feather",    0.001f, &u->toon_params[1], 0.5f, 0.01f, 0.005f);
            nk_property_float(ctx, "Rim Power",         0.5f, &u->toon_params[2], 12.0f, 0.2f, 0.1f);
            nk_property_float(ctx, "Rim Intensity",     0.0f, &u->toon_params[3], 3.0f, 0.05f, 0.02f);
            nk_property_float(ctx, "Shadow Bias",       0.0f, &u->shadow_tint[3], 0.02f, 0.0005f, 0.0002f);
            nk_tree_pop(ctx);
        }

        /* Dual Outline Controls */
        if (nk_tree_push(ctx, NK_TREE_TAB, "Outlines (Dual Mode)", NK_MINIMIZED)) {
            nk_layout_row_dynamic(ctx, 24, 1);
            int om = (int)u->outline_params[2];
            om = nk_combo(ctx, outline_names, 4, om, 22, nk_vec2(280, 140));
            u->outline_params[2] = (float)om;
            nk_property_float(ctx, "Hull Thickness", 0.0f, &u->outline_params[0], 0.15f, 0.002f, 0.001f);
            nk_property_float(ctx, "Dist Scale",     0.0f, &u->outline_params[1], 2.0f, 0.05f, 0.02f);
            nk_property_float(ctx, "Edge Threshold", 0.01f, &u->outline_params[3], 2.0f, 0.02f, 0.01f);
            nk_tree_pop(ctx);
        }

        /* 8 Spare Playground vec4 Slots */
        if (nk_tree_push(ctx, NK_TREE_TAB, "Playground Slots (u_play[0..7])", NK_MINIMIZED)) {
            char lbl[32];
            for (int p = 0; p < 8; ++p) {
                nk_layout_row_dynamic(ctx, 18, 4);
                for (int c = 0; c < 4; ++c) {
                    snprintf(lbl, sizeof(lbl), "P%d.%c", p, "xyzw"[c]);
                    nk_property_float(ctx, lbl, -10.0f, &u->play[p][c], 10.0f, 0.05f, 0.02f);
                }
            }
            nk_tree_pop(ctx);
        }
        if (nk_tree_push(ctx, NK_TREE_TAB, "2D/3D Compute VFX", NK_MINIMIZED)) {
            nk_layout_row_dynamic(ctx, 20, 1);
            int vfx_on = u->debug_params[2] > 0.5f ? 1 : 0;
            nk_checkbox_label(ctx, "Enable Compute VFX Composite", &vfx_on);
            u->debug_params[2] = (float)vfx_on;
            nk_property_float(ctx, "Impact Frame Mix", 0.0f, &u->debug_params[3], 1.0f, 0.05f, 0.02f);
            nk_tree_pop(ctx);
        }
        // [[ANCHOR:UI_EXTRA_TABS]]
    }
    nk_end(ctx);
    // [[ANCHOR:UI_INSPECTOR_PANELS]]
}

void ui_render(void) {
    snk_render(sapp_width(), sapp_height());
}