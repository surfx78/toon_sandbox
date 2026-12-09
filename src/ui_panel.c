#include "ui_panel.h"
#include "preset_io.h"
#include "toon_vfx.h"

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

static void apply_sandbox_ui_theme(struct nk_context* ctx) {
    struct nk_style* s = &ctx->style;

    /* Base panel & typography */
    s->text.color               = nk_rgba(226, 232, 242, 255);
    s->window.background        = nk_rgba(24, 27, 34, 242);
    s->window.fixed_background  = nk_style_item_color(nk_rgba(24, 27, 34, 242));
    s->window.border_color      = nk_rgba(64, 76, 98, 255);
    s->window.border            = 1.0f;
    s->window.combo_border_color = nk_rgba(98, 152, 235, 255);
    s->window.combo_border      = 1.5f;
    s->window.padding           = nk_vec2(8.0f, 8.0f);
    s->window.spacing           = nk_vec2(4.0f, 4.0f);

    s->window.header.normal       = nk_style_item_color(nk_rgba(18, 22, 30, 255));
    s->window.header.hover        = nk_style_item_color(nk_rgba(18, 22, 30, 255));
    s->window.header.active       = nk_style_item_color(nk_rgba(24, 30, 42, 255));
    s->window.header.label_normal = nk_rgba(240, 245, 255, 255);
    s->window.header.label_hover  = nk_rgba(240, 245, 255, 255);
    s->window.header.label_active = nk_rgba(140, 195, 255, 255);

    /* PARENT collapsible sections (NK_TREE_TAB): bold steel-blue header bar + 16px child indent */
    s->tab.background   = nk_style_item_color(nk_rgba(44, 66, 102, 255));
    s->tab.border_color = nk_rgba(92, 138, 208, 255);
    s->tab.text         = nk_rgba(245, 248, 255, 255);
    s->tab.border       = 1.5f;
    s->tab.rounding     = 4.0f;
    s->tab.indent       = 16.0f;
    s->tab.padding      = nk_vec2(6.0f, 5.0f);
    s->tab.spacing      = nk_vec2(6.0f, 4.0f);

    s->tab.tab_minimize_button.normal          = nk_style_item_color(nk_rgba(68, 106, 166, 255));
    s->tab.tab_minimize_button.hover           = nk_style_item_color(nk_rgba(92, 140, 212, 255));
    s->tab.tab_minimize_button.active          = nk_style_item_color(nk_rgba(110, 162, 236, 255));
    s->tab.tab_minimize_button.border_color    = nk_rgba(120, 170, 240, 255);
    s->tab.tab_minimize_button.border          = 0.0f;
    s->tab.tab_minimize_button.rounding        = 3.0f;
    s->tab.tab_minimize_button.text_background = nk_rgba(68, 106, 166, 255);
    s->tab.tab_minimize_button.text_normal     = nk_rgba(245, 250, 255, 255);
    s->tab.tab_minimize_button.text_hover      = nk_rgba(255, 255, 255, 255);
    s->tab.tab_minimize_button.text_active     = nk_rgba(255, 255, 255, 255);
    s->tab.tab_maximize_button                 = s->tab.tab_minimize_button;

    /* CHILD dropdowns (nk_combo): dark recessed well + distinct right chevron button */
    s->combo.normal          = nk_style_item_color(nk_rgba(16, 19, 25, 255));
    s->combo.hover           = nk_style_item_color(nk_rgba(22, 27, 36, 255));
    s->combo.active          = nk_style_item_color(nk_rgba(28, 35, 48, 255));
    s->combo.border_color    = nk_rgba(74, 84, 104, 255);
    s->combo.label_normal    = nk_rgba(220, 228, 240, 255);
    s->combo.label_hover     = nk_rgba(245, 248, 255, 255);
    s->combo.label_active    = nk_rgba(145, 200, 255, 255);
    s->combo.symbol_normal   = nk_rgba(180, 205, 240, 255);
    s->combo.symbol_hover    = nk_rgba(245, 250, 255, 255);
    s->combo.symbol_active   = nk_rgba(145, 200, 255, 255);
    s->combo.border          = 1.0f;
    s->combo.rounding        = 3.0f;
    s->combo.content_padding = nk_vec2(6.0f, 3.0f);
    s->combo.button_padding  = nk_vec2(4.0f, 3.0f);

    s->combo.button.normal          = nk_style_item_color(nk_rgba(48, 56, 72, 255));
    s->combo.button.hover           = nk_style_item_color(nk_rgba(68, 96, 142, 255));
    s->combo.button.active          = nk_style_item_color(nk_rgba(86, 130, 196, 255));
    s->combo.button.border_color    = nk_rgba(74, 84, 104, 255);
    s->combo.button.border          = 0.0f;
    s->combo.button.rounding        = 2.0f;
    s->combo.button.text_background = nk_rgba(48, 56, 72, 255);
    s->combo.button.text_normal     = nk_rgba(210, 224, 245, 255);
    s->combo.button.text_hover      = nk_rgba(255, 255, 255, 255);
    s->combo.button.text_active     = nk_rgba(255, 255, 255, 255);

    /* Dropdown popup list items */
    s->selectable.normal              = nk_style_item_color(nk_rgba(20, 24, 32, 255));
    s->selectable.hover               = nk_style_item_color(nk_rgba(56, 98, 164, 255));
    s->selectable.pressed             = nk_style_item_color(nk_rgba(74, 126, 206, 255));
    s->selectable.normal_active       = nk_style_item_color(nk_rgba(42, 74, 126, 255));
    s->selectable.hover_active        = nk_style_item_color(nk_rgba(64, 112, 186, 255));
    s->selectable.pressed_active      = nk_style_item_color(nk_rgba(80, 134, 214, 255));
    s->selectable.text_normal         = nk_rgba(216, 224, 238, 255);
    s->selectable.text_hover          = nk_rgba(255, 255, 255, 255);
    s->selectable.text_pressed        = nk_rgba(255, 255, 255, 255);
    s->selectable.text_normal_active  = nk_rgba(255, 255, 255, 255);
    s->selectable.text_hover_active   = nk_rgba(255, 255, 255, 255);
    s->selectable.text_pressed_active = nk_rgba(255, 255, 255, 255);
    s->selectable.rounding            = 2.0f;

    /* Sliders/properties, buttons, checkboxes, and text inputs */
    s->property.normal       = nk_style_item_color(nk_rgba(26, 30, 39, 255));
    s->property.hover        = nk_style_item_color(nk_rgba(32, 38, 50, 255));
    s->property.active       = nk_style_item_color(nk_rgba(38, 46, 62, 255));
    s->property.border_color = nk_rgba(56, 64, 80, 255);
    s->property.border       = 1.0f;
    s->property.rounding     = 3.0f;

    s->button.normal       = nk_style_item_color(nk_rgba(48, 55, 70, 255));
    s->button.hover        = nk_style_item_color(nk_rgba(66, 86, 120, 255));
    s->button.active       = nk_style_item_color(nk_rgba(82, 122, 184, 255));
    s->button.border_color = nk_rgba(78, 90, 112, 255);
    s->button.border       = 1.0f;
    s->button.rounding     = 3.0f;
    s->button.text_normal  = nk_rgba(232, 238, 248, 255);
    s->button.text_hover   = nk_rgba(255, 255, 255, 255);
    s->button.text_active  = nk_rgba(255, 255, 255, 255);

    s->checkbox.normal        = nk_style_item_color(nk_rgba(18, 22, 30, 255));
    s->checkbox.hover         = nk_style_item_color(nk_rgba(28, 34, 46, 255));
    s->checkbox.active        = nk_style_item_color(nk_rgba(34, 42, 58, 255));
    s->checkbox.border_color  = nk_rgba(86, 102, 130, 255);
    s->checkbox.cursor_normal = nk_style_item_color(nk_rgba(92, 156, 245, 255));
    s->checkbox.cursor_hover  = nk_style_item_color(nk_rgba(122, 180, 255, 255));

    s->edit.normal       = nk_style_item_color(nk_rgba(16, 19, 25, 255));
    s->edit.hover        = nk_style_item_color(nk_rgba(20, 24, 32, 255));
    s->edit.active       = nk_style_item_color(nk_rgba(24, 30, 42, 255));
    s->edit.border_color = nk_rgba(78, 92, 118, 255);
    s->edit.border       = 1.0f;
    s->edit.rounding     = 3.0f;
}

static int ui_labeled_combo(struct nk_context* ctx, const char* label,
                            const char** items, int count, int selected, int popup_h) {
    static const float ratios[2] = { 0.34f, 0.66f };
    nk_layout_row(ctx, NK_DYNAMIC, 24, 2, ratios);
    nk_label_colored(ctx, label, NK_TEXT_LEFT, nk_rgba(154, 172, 202, 255));
    return nk_combo(ctx, items, count, selected, 22, nk_vec2(220.0f, (float)popup_h));
}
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
    static bool ui_theme_applied = false;
    if (!ui_theme_applied) { apply_sandbox_ui_theme(ctx); ui_theme_applied = true; }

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
        *ui->active_mesh = ui_labeled_combo(ctx, "Scene", mesh_names, MESH_PRESET_COUNT, *ui->active_mesh, (int)(120));
        ui->assets->active_ramp = ui_labeled_combo(ctx, "Toon Ramp", ramp_names, RAMP_PRESET_COUNT, ui->assets->active_ramp, (int)(120));

        int dbg = (int)u->debug_params[0];
        dbg = ui_labeled_combo(ctx, "Debug View", debug_names, DEBUG_VIEW_COUNT, dbg, (int)(180));
        u->debug_params[0] = (float)dbg;

        /* Toon & Lighting */
        nk_layout_row_dynamic(ctx, 4, 1); nk_spacing(ctx, 1); /* tab gap */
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
        nk_layout_row_dynamic(ctx, 4, 1); nk_spacing(ctx, 1); /* tab gap */
        if (nk_tree_push(ctx, NK_TREE_TAB, "Outlines (Dual Mode)", NK_MINIMIZED)) {
            nk_layout_row_dynamic(ctx, 24, 1);
            int om = (int)u->outline_params[2];
            om = ui_labeled_combo(ctx, "Outline", outline_names, 4, om, (int)(140));
            u->outline_params[2] = (float)om;
            nk_property_float(ctx, "Hull Thickness", 0.0f, &u->outline_params[0], 0.15f, 0.002f, 0.001f);
            nk_property_float(ctx, "Dist Scale",     0.0f, &u->outline_params[1], 2.0f, 0.05f, 0.02f);
            nk_property_float(ctx, "Edge Threshold", 0.01f, &u->outline_params[3], 2.0f, 0.02f, 0.01f);
            nk_tree_pop(ctx);
        }

        /* 8 Spare Playground vec4 Slots */
        nk_layout_row_dynamic(ctx, 4, 1); nk_spacing(ctx, 1); /* tab gap */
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
        nk_layout_row_dynamic(ctx, 4, 1); nk_spacing(ctx, 1); /* tab gap */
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
        nk_layout_row_dynamic(ctx, 4, 1); nk_spacing(ctx, 1); /* tab gap */
        if (nk_tree_push(ctx, NK_TREE_TAB, "Shadow Style (Exclusive)", NK_MAXIMIZED)) {
            static const char* shadow_types[] = { "Flat Cel", "Ink Hatches", "Halftone Dots" };
            static const char* map_names[]    = { "Screen-Space", "Mesh UVs", "View-Stabilized" };
            static const char* dot_styles[]   = { "Ben-Day 45 deg", "Staggered Comic", "Square Screen", "Pattern Tex (R)" };
            static const char* dot_cmodes[]   = { "Custom Comic Color", "CMYK Comic Print" };

            nk_layout_row_dynamic(ctx, 24, 1);
            int st = (int)(u->play[1][0] + 0.5f);
            if (st < 0) st = 0; if (st > 2) st = 2;
            st = ui_labeled_combo(ctx, "Shadow", shadow_types, 3, st, (int)(120));
            u->play[1][0] = (float)st;

            if (st == 0) {
                nk_layout_row_dynamic(ctx, 20, 1);
                nk_label(ctx, "Pure stepped cel shading active.", NK_TEXT_LEFT);
            } else {
                int mm = (int)(u->play[1][2] + 0.5f);
                if (mm < 0) mm = 0; if (mm > 2) mm = 2;
                mm = ui_labeled_combo(ctx, "Mapping", map_names, 3, mm, (int)(120));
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
                    ds = ui_labeled_combo(ctx, "Dot Style", dot_styles, 4, ds, (int)(140));
                    u->play[3][2] = (float)ds;

                    int dcm = (int)(u->play[3][3] + 0.5f);
                    if (dcm < 0) dcm = 0; if (dcm > 1) dcm = 1;
                    dcm = ui_labeled_combo(ctx, "Dot Color", dot_cmodes, 2, dcm, (int)(90));
                    u->play[3][3] = (float)dcm;

                    nk_layout_row_dynamic(ctx, 20, 1);
                    nk_property_float(ctx, "Dot Scale",      0.25f, &u->play[3][0], 4.0f,  0.1f,  0.05f);
                    nk_property_float(ctx, "Max Dot Radius", 0.25f, &u->play[3][1], 0.95f, 0.02f, 0.01f);
                    nk_property_float(ctx, "Dot Color Mix",  0.0f,  &u->play[4][3], 1.0f,  0.05f, 0.02f);

                    if (dcm == 0) {
                        struct nk_colorf dc = { u->play[4][0], u->play[4][1], u->play[4][2], 1.0f };
                        static const float col_r[2] = { 0.34f, 0.66f };
                        nk_layout_row(ctx, NK_DYNAMIC, 24, 2, col_r);
                        nk_label_colored(ctx, "Dot Ink", NK_TEXT_LEFT, nk_rgba(154, 172, 202, 255));
                        if (nk_combo_begin_color(ctx, nk_rgb_cf(dc), nk_vec2(240, 240))) {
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
        nk_layout_row_dynamic(ctx, 4, 1); nk_spacing(ctx, 1); /* tab gap */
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
        nk_layout_row_dynamic(ctx, 4, 1); nk_spacing(ctx, 1); /* tab gap */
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
                g_presets.selected = ui_labeled_combo(ctx, "Preset", g_presets.name_ptrs, g_presets.count, g_presets.selected, (int)(160));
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
        nk_layout_row_dynamic(ctx, 4, 1); nk_spacing(ctx, 1); /* tab gap */
        if (nk_tree_push(ctx, NK_TREE_TAB, "Anime VFX & Pressure", NK_MAXIMIZED)) {
            ToonVfxParams* vp = toon_vfx_get_params();
            static int   vfx_loop = 0;
            static float loop_acc = 0.0f;

            static const char* vfx_brush_names[] = {
                "Anticipate (Small)", "Anticipate (Large)", "Muzzle Flash",
                "Ground Shockwave", "Air Shockwave", "Sparkling Stars",
                "Ground Explosion (S)", "Ground Explosion (L)",
                "Air Explosion (S)", "Air Explosion (L)"
            };
            int brush_idx = vp->active_vfx - 1;
            if (brush_idx < 0) brush_idx = 0;
            if (brush_idx >= 10) brush_idx = 9;
            brush_idx = ui_labeled_combo(ctx, "Click VFX", vfx_brush_names, 10, brush_idx, 200);
            vp->active_vfx = brush_idx + 1;

            nk_layout_row_dynamic(ctx, 20, 1);
            nk_checkbox_label(ctx, "Click Viewport to Spawn (or Shift+Click)", &vp->click_to_spawn);
            nk_property_float(ctx, "VFX Scale", 0.3f, &vp->scale, 3.0f, 0.1f, 0.05f);
            nk_checkbox_label(ctx, "Auto-Loop Active VFX", &vfx_loop);

            nk_layout_row_dynamic(ctx, 24, 2);
            if (nk_button_label(ctx, "Ground Explode (S)")) { vp->active_vfx = TOON_VFX_GROUND_EXPLOSION_SMALL; toon_vfx_trigger(vp->active_vfx, 0.0f,-0.98f,          0.25f, vp->scale); loop_acc = 0.0f; }
            if (nk_button_label(ctx, "Ground Explode (L)")) { vp->active_vfx = TOON_VFX_GROUND_EXPLOSION_LARGE; toon_vfx_trigger(vp->active_vfx, 0.0f,-0.98f,          0.25f, vp->scale); loop_acc = 0.0f; }
            if (nk_button_label(ctx, "Air Explode (S)"))    { vp->active_vfx = TOON_VFX_AIR_EXPLOSION_SMALL;    toon_vfx_trigger(vp->active_vfx, 0.0f, vp->air_height, 0.00f, vp->scale); loop_acc = 0.0f; }
            if (nk_button_label(ctx, "Air Explode (L)"))    { vp->active_vfx = TOON_VFX_AIR_EXPLOSION_LARGE;    toon_vfx_trigger(vp->active_vfx, 0.0f, vp->air_height, 0.00f, vp->scale); loop_acc = 0.0f; }
            if (nk_button_label(ctx, "Muzzle Flash"))       { vp->active_vfx = TOON_VFX_MUZZLE_FLASH;           toon_vfx_trigger(vp->active_vfx, 0.0f, 0.10f,          0.40f, vp->scale); loop_acc = 0.0f; }
            if (nk_button_label(ctx, "Sparkling Stars"))    { vp->active_vfx = TOON_VFX_SPARKLING_STARS;        toon_vfx_trigger(vp->active_vfx, 0.0f, 0.35f,          0.00f, vp->scale); loop_acc = 0.0f; }
            if (nk_button_label(ctx, "Anticipate (S)"))     { vp->active_vfx = TOON_VFX_ANTICIPATION_SMALL;     toon_vfx_trigger(vp->active_vfx, 0.0f, 0.25f,          0.00f, vp->scale); loop_acc = 0.0f; }
            if (nk_button_label(ctx, "Anticipate (L)"))     { vp->active_vfx = TOON_VFX_ANTICIPATION_LARGE;     toon_vfx_trigger(vp->active_vfx, 0.0f, 0.35f,          0.00f, vp->scale); loop_acc = 0.0f; }
            if (nk_button_label(ctx, "Ground Shockwave"))   { vp->active_vfx = TOON_VFX_GROUND_SHOCKWAVE;       toon_vfx_trigger(vp->active_vfx, 0.0f,-0.95f,          0.00f, vp->scale); loop_acc = 0.0f; }
            if (nk_button_label(ctx, "Air Shockwave"))      { vp->active_vfx = TOON_VFX_AIR_SHOCKWAVE;          toon_vfx_trigger(vp->active_vfx, 0.0f, vp->air_height, 0.00f, vp->scale); loop_acc = 0.0f; }

            nk_layout_row_dynamic(ctx, 20, 2);
            if (nk_button_label(ctx, "Test Impact+Shake")) { toon_vfx_trigger_impact_test(0.0f, 0.25f, 0.0f); }
            if (nk_button_label(ctx, "Clear Active VFX"))  { toon_vfx_clear(); }

            if (nk_tree_push(ctx, NK_TREE_NODE, "VFX Parameters & Colors", NK_MINIMIZED)) {
                static const char* impact_styles[] = { "Sakuga B&W Ink", "Inverted Negative", "White + Ink Spikes" };
                vp->impact_style = ui_labeled_combo(ctx, "Impact Style", impact_styles, 3, vp->impact_style, 110);

                nk_layout_row_dynamic(ctx, 20, 1);
                nk_property_float(ctx, "Camera Shake",      0.00f, &vp->shake_strength,    2.50f, 0.05f, 0.02f);
                nk_property_float(ctx, "Impact Flash",      0.00f, &vp->impact_strength,   1.50f, 0.05f, 0.02f);
                nk_property_float(ctx, "Playback Speed",    0.15f, &vp->speed,             2.50f, 0.05f, 0.02f);
                nk_property_float(ctx, "Anticipation Mult", 0.00f, &vp->anticipation_mult, 2.00f, 0.05f, 0.02f);
                nk_property_float(ctx, "Cloud Billow",      0.00f, &vp->billow_amp,        2.00f, 0.05f, 0.02f);
                nk_property_float(ctx, "Glow Intensity",    0.30f, &vp->glow_intensity,    2.50f, 0.05f, 0.02f);
                nk_property_float(ctx, "Smoke Under-Glow",  0.00f, &vp->smoke_underglow,   2.00f, 0.05f, 0.02f);
                nk_property_float(ctx, "Air Spawn Height",  0.10f, &vp->air_height,        3.20f, 0.05f, 0.02f);

                static const float vfx_col_r[2] = { 0.38f, 0.62f };
                struct nk_colorf c_core = { vp->color_core[0], vp->color_core[1], vp->color_core[2], 1.0f };
                nk_layout_row(ctx, NK_DYNAMIC, 22, 2, vfx_col_r);
                nk_label_colored(ctx, "Core Color", NK_TEXT_LEFT, nk_rgba(154, 172, 202, 255));
                if (nk_combo_begin_color(ctx, nk_rgb_cf(c_core), nk_vec2(230, 230))) {
                    nk_layout_row_dynamic(ctx, 120, 1);
                    c_core = nk_color_picker(ctx, c_core, NK_RGB);
                    vp->color_core[0] = c_core.r; vp->color_core[1] = c_core.g; vp->color_core[2] = c_core.b;
                    nk_combo_end(ctx);
                }

                struct nk_colorf c_flm = { vp->color_flame[0], vp->color_flame[1], vp->color_flame[2], 1.0f };
                nk_layout_row(ctx, NK_DYNAMIC, 22, 2, vfx_col_r);
                nk_label_colored(ctx, "Flame Color", NK_TEXT_LEFT, nk_rgba(154, 172, 202, 255));
                if (nk_combo_begin_color(ctx, nk_rgb_cf(c_flm), nk_vec2(230, 230))) {
                    nk_layout_row_dynamic(ctx, 120, 1);
                    c_flm = nk_color_picker(ctx, c_flm, NK_RGB);
                    vp->color_flame[0] = c_flm.r; vp->color_flame[1] = c_flm.g; vp->color_flame[2] = c_flm.b;
                    nk_combo_end(ctx);
                }

                nk_layout_row_dynamic(ctx, 22, 4);
                if (nk_button_label(ctx, "Fire"))   { vp->color_core[0]=1.00f; vp->color_core[1]=0.94f; vp->color_core[2]=0.42f; vp->color_flame[0]=0.98f; vp->color_flame[1]=0.30f; vp->color_flame[2]=0.08f; }
                if (nk_button_label(ctx, "Plasma")) { vp->color_core[0]=0.84f; vp->color_core[1]=0.98f; vp->color_core[2]=1.00f; vp->color_flame[0]=0.14f; vp->color_flame[1]=0.56f; vp->color_flame[2]=1.00f; }
                if (nk_button_label(ctx, "Arcane")) { vp->color_core[0]=1.00f; vp->color_core[1]=0.76f; vp->color_core[2]=0.98f; vp->color_flame[0]=0.62f; vp->color_flame[1]=0.18f; vp->color_flame[2]=0.96f; }
                if (nk_button_label(ctx, "Toxic"))  { vp->color_core[0]=0.90f; vp->color_core[1]=1.00f; vp->color_core[2]=0.52f; vp->color_flame[0]=0.22f; vp->color_flame[1]=0.86f; vp->color_flame[2]=0.24f; }

                nk_layout_row_dynamic(ctx, 20, 1);
                if (nk_button_label(ctx, "Reset VFX Defaults")) { toon_vfx_reset_params(); }
                nk_tree_pop(ctx);
            }

            if (vfx_loop) {
                float eff_spd = (vp->speed > 0.1f) ? vp->speed : 0.1f;
                loop_acc += u->time_params[1] * eff_spd;
                float period = 1.05f;
                int vfx_last = vp->active_vfx;
                if      (vfx_last == TOON_VFX_MUZZLE_FLASH)           period = 0.45f;
                else if (vfx_last == TOON_VFX_GROUND_EXPLOSION_SMALL) period = 1.65f;
                else if (vfx_last == TOON_VFX_GROUND_EXPLOSION_LARGE) period = 2.95f;
                else if (vfx_last == TOON_VFX_AIR_EXPLOSION_SMALL)    period = 1.45f;
                else if (vfx_last == TOON_VFX_AIR_EXPLOSION_LARGE)    period = 2.75f;
                if (loop_acc >= period) {
                    loop_acc = 0.0f;
                    float sy = 0.25f, sz = 0.0f;
                    if (vfx_last == TOON_VFX_GROUND_SHOCKWAVE)            { sy = -0.95f; }
                    else if (vfx_last == TOON_VFX_AIR_SHOCKWAVE ||
                             vfx_last == TOON_VFX_AIR_EXPLOSION_SMALL ||
                             vfx_last == TOON_VFX_AIR_EXPLOSION_LARGE)    { sy = vp->air_height; }
                    else if (vfx_last == TOON_VFX_MUZZLE_FLASH)           { sy = 0.10f; sz = 0.40f; }
                    else if (vfx_last == TOON_VFX_GROUND_EXPLOSION_SMALL ||
                             vfx_last == TOON_VFX_GROUND_EXPLOSION_LARGE) { sy = -0.98f; sz = 0.25f; }
                    toon_vfx_trigger((ToonVfxId)vfx_last, 0.0f, sy, sz, vp->scale);
                }
            }

            nk_layout_row_dynamic(ctx, 18, 1);
            nk_label_colored(ctx, "-- Pressure Emerge (Camera Filter) --", NK_TEXT_LEFT, nk_rgba(154, 172, 202, 255));
            static const char* pressure_styles[] = { "Dark Menacing Ink", "Violet Aura", "White Speedlines" };
            int ps = (int)(u->play[7][3] + 0.5f);
            if (ps < 0) ps = 0; if (ps > 2) ps = 2;
            ps = ui_labeled_combo(ctx, "Style", pressure_styles, 3, ps, 110);
            u->play[7][3] = (float)ps;

            nk_layout_row_dynamic(ctx, 20, 1);
            nk_property_float(ctx, "Pressure Mix",  0.0f, &u->play[7][0],   1.0f, 0.05f, 0.02f);
            nk_property_float(ctx, "Line Density",  4.0f, &u->play[7][1],  60.0f, 1.0f,  0.5f);
            nk_property_float(ctx, "Fall Speed",   0.10f, &u->play[7][2],   3.0f, 0.05f, 0.02f);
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