#include "ui_panel.h"
#include "preset_io.h"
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
        static const char* mesh_names[] = { "Nature + Primitives Meadow", "Enchanted Forest Clearing", "Primitive Meadow", "UV Sphere (Studio)", "Torus (Studio)", "Stylized Cube (Studio)", "Character (.glb)" };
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
            int p3d_on = u->play[0][2] > 0.5f ? 1 : 0;
            nk_checkbox_label(ctx, "Enable Roaming Fireflies", &p3d_on);
            u->play[0][2] = (float)p3d_on;
            nk_property_float(ctx, "Wander Speed",  -5.0f, &u->play[0][0], 5.0f, 0.1f, 0.05f);
            nk_property_float(ctx, "Firefly Size",    0.2f, &u->play[0][1], 4.0f, 0.1f, 0.05f);
            nk_property_float(ctx, "Blink Speed",    0.0f, &u->play[0][3], 4.0f, 0.1f, 0.05f);
            nk_tree_pop(ctx);
        }
        if (nk_tree_push(ctx, NK_TREE_TAB, "Shadow Style (Exclusive)", NK_MAXIMIZED)) {
            static const char* shadow_types[] = { "Flat Cel", "Ink Hatches", "Halftone Dots" };
            static const char* map_names[]    = { "Screen-Space", "Mesh UVs", "View-Stabilized" };
            static const char* dot_styles[]   = { "Ben-Day 45 deg", "Staggered Comic", "Square Screen", "Pattern Tex (R)" };
            static const char* dot_cmodes[]   = { "Custom Comic Color", "CMYK Comic Print" };

            nk_layout_row_dynamic(ctx, 24, 1);
            int st = (int)(u->play[1][0] + 0.5f);
            if (st < 0) st = 0; if (st > 2) st = 2;
            st = nk_combo(ctx, shadow_types, 3, st, 22, nk_vec2(280, 120));
            u->play[1][0] = (float)st;

            if (st == 0) {
                nk_layout_row_dynamic(ctx, 20, 1);
                nk_label(ctx, "Pure stepped cel shading active.", NK_TEXT_LEFT);
            } else {
                int mm = (int)(u->play[1][2] + 0.5f);
                if (mm < 0) mm = 0; if (mm > 2) mm = 2;
                mm = nk_combo(ctx, map_names, 3, mm, 22, nk_vec2(280, 120));
                u->play[1][2] = (float)mm;

                nk_layout_row_dynamic(ctx, 20, 1);
                nk_property_float(ctx, "Pattern Strength", 0.0f,   &u->play[2][3], 1.0f,   0.05f, 0.02f);
                nk_property_float(ctx, "Pattern Scale",    1.0f,   &u->play[1][1], 80.0f,  0.5f,  0.2f);
                nk_property_float(ctx, "Pattern Angle",   -180.0f, &u->play[2][0], 180.0f, 5.0f,  1.0f);
                nk_property_float(ctx, "Ink Sharpness",    0.2f,   &u->play[2][1], 4.0f,   0.1f,  0.05f);
                nk_property_float(ctx, "Paper Grain",      0.0f,   &u->play[2][2], 0.5f,   0.02f, 0.01f);

                if (st == 1) {
                    nk_property_float(ctx, "Cross-Hatch Depth", 0.0f, &u->play[1][3], 1.0f, 0.05f, 0.02f);
                } else if (st == 2) {
                    nk_layout_row_dynamic(ctx, 24, 1);
                    int ds = (int)(u->play[3][2] + 0.5f);
                    if (ds < 0) ds = 0; if (ds > 3) ds = 3;
                    ds = nk_combo(ctx, dot_styles, 4, ds, 22, nk_vec2(280, 140));
                    u->play[3][2] = (float)ds;

                    int dcm = (int)(u->play[3][3] + 0.5f);
                    if (dcm < 0) dcm = 0; if (dcm > 1) dcm = 1;
                    dcm = nk_combo(ctx, dot_cmodes, 2, dcm, 22, nk_vec2(280, 90));
                    u->play[3][3] = (float)dcm;

                    nk_layout_row_dynamic(ctx, 20, 1);
                    nk_property_float(ctx, "Dot Scale",      0.25f, &u->play[3][0], 4.0f,  0.1f,  0.05f);
                    nk_property_float(ctx, "Max Dot Radius", 0.25f, &u->play[3][1], 0.95f, 0.02f, 0.01f);
                    nk_property_float(ctx, "Dot Color Mix",  0.0f,  &u->play[4][3], 1.0f,  0.05f, 0.02f);

                    if (dcm == 0) {
                        struct nk_colorf dc = { u->play[4][0], u->play[4][1], u->play[4][2], 1.0f };
                        nk_layout_row_dynamic(ctx, 24, 1);
                        if (nk_combo_begin_color(ctx, nk_rgb_cf(dc), nk_vec2(260, 240))) {
                            nk_layout_row_dynamic(ctx, 130, 1);
                            dc = nk_color_picker(ctx, dc, NK_RGB);
                            nk_layout_row_dynamic(ctx, 20, 1);
                            dc.r = nk_propertyf(ctx, "#R:", 0.0f, dc.r, 1.0f, 0.01f, 0.005f);
                            dc.g = nk_propertyf(ctx, "#G:", 0.0f, dc.g, 1.0f, 0.01f, 0.005f);
                            dc.b = nk_propertyf(ctx, "#B:", 0.0f, dc.b, 1.0f, 0.01f, 0.005f);
                            u->play[4][0] = dc.r; u->play[4][1] = dc.g; u->play[4][2] = dc.b;
                            nk_combo_end(ctx);
                        }
                        nk_layout_row_dynamic(ctx, 22, 4);
                        if (nk_button_label(ctx, "Magenta")) { u->play[4][0]=0.88f; u->play[4][1]=0.14f; u->play[4][2]=0.36f; }
                        if (nk_button_label(ctx, "Cyan"))    { u->play[4][0]=0.06f; u->play[4][1]=0.68f; u->play[4][2]=0.92f; }
                        if (nk_button_label(ctx, "Gold"))    { u->play[4][0]=0.95f; u->play[4][1]=0.65f; u->play[4][2]=0.08f; }
                        if (nk_button_label(ctx, "Ink"))     { u->play[4][0]=0.10f; u->play[4][1]=0.11f; u->play[4][2]=0.26f; }
                    }
                }
            }
            nk_tree_pop(ctx);
        }
        if (nk_tree_push(ctx, NK_TREE_TAB, "Grass Meadow & Mood", NK_MAXIMIZED)) {
            nk_layout_row_dynamic(ctx, 20, 1);
            int grass_on = u->play[5][2] > 0.5f ? 1 : 0;
            nk_checkbox_label(ctx, "Show Grass Field", &grass_on);
            u->play[5][2] = (float)grass_on;
            nk_property_float(ctx, "Wind Strength", 0.0f, &u->play[5][0], 1.0f, 0.02f, 0.01f);
            nk_property_float(ctx, "Wind Speed",    0.0f, &u->play[5][1], 5.0f, 0.1f,  0.05f);
            nk_property_float(ctx, "Dusk Mood",     0.0f, &u->play[5][3], 1.0f, 0.05f, 0.02f);
            nk_tree_pop(ctx);
        }
        if (nk_tree_push(ctx, NK_TREE_TAB, "Shader Presets", NK_MAXIMIZED)) {
            static ShaderPresetManager g_presets = {0};
            if (!g_presets.initialized) {
                g_presets.initialized = true;
                shader_preset_capture_defaults(&g_presets, u);
                snprintf(g_presets.input_name, sizeof(g_presets.input_name), "my_preset");
                shader_preset_refresh(&g_presets);
            }

            nk_layout_row_dynamic(ctx, 24, 1);
            if (g_presets.count > 0) {
                if (g_presets.selected < 0 || g_presets.selected >= g_presets.count) g_presets.selected = 0;
                g_presets.selected = nk_combo(ctx, g_presets.name_ptrs, g_presets.count, g_presets.selected, 22, nk_vec2(280, 160));
                nk_layout_row_dynamic(ctx, 22, 3);
                if (nk_button_label(ctx, "Load")) {
                    shader_preset_load(&g_presets, g_presets.names[g_presets.selected], u);
                }
                if (nk_button_label(ctx, "Overwrite")) {
                    shader_preset_save(&g_presets, g_presets.names[g_presets.selected], u);
                }
                if (nk_button_label(ctx, "Delete")) {
                    shader_preset_delete(&g_presets, g_presets.names[g_presets.selected]);
                }
            } else {
                nk_label(ctx, "No saved .preset files in presets/", NK_TEXT_LEFT);
            }

            nk_layout_row_dynamic(ctx, 24, 1);
            nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD, g_presets.input_name, SHADER_PRESET_NAME_MAX - 1, nk_filter_ascii);

            nk_layout_row_dynamic(ctx, 22, 3);
            if (nk_button_label(ctx, "Save New")) {
                shader_preset_save(&g_presets, g_presets.input_name, u);
            }
            if (nk_button_label(ctx, "Refresh")) {
                shader_preset_refresh(&g_presets);
                snprintf(g_presets.status_msg, sizeof(g_presets.status_msg), "Found %d preset(s)", g_presets.count);
            }
            if (nk_button_label(ctx, "Reset")) {
                shader_preset_reset_defaults(&g_presets, u);
            }

            if (g_presets.status_msg[0]) {
                nk_layout_row_dynamic(ctx, 18, 1);
                nk_label(ctx, g_presets.status_msg, NK_TEXT_LEFT);
            }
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