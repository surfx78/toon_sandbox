#include "render_passes.h"
#include "sokol_glue.h"
#include "ui_panel.h"
#include <string.h>

static sg_vertex_layout_state make_sandbox_vlayout(void) {
    sg_vertex_layout_state l = {0};
    l.buffers[0].stride = sizeof(SandboxVertex);
    l.attrs[0] = (sg_vertex_attr_state){ .format = SG_VERTEXFORMAT_FLOAT3, .offset = offsetof(SandboxVertex, pos) };
    l.attrs[1] = (sg_vertex_attr_state){ .format = SG_VERTEXFORMAT_FLOAT3, .offset = offsetof(SandboxVertex, normal) };
    l.attrs[2] = (sg_vertex_attr_state){ .format = SG_VERTEXFORMAT_FLOAT2, .offset = offsetof(SandboxVertex, uv) };
    l.attrs[3] = (sg_vertex_attr_state){ .format = SG_VERTEXFORMAT_FLOAT4, .offset = offsetof(SandboxVertex, color) };
    return l;
}

static sg_pipeline build_shadow_pip(sg_shader shd, void* ud) {
    (void)ud;
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = make_sandbox_vlayout(),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_FRONT,
        .depth = { .pixel_format = SG_PIXELFORMAT_DEPTH, .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .colors[0].pixel_format = SG_PIXELFORMAT_NONE,
        .label = "shadow_depth_pip"
    });
}

static sg_pipeline build_toon_pip(sg_shader shd, void* ud) {
    (void)ud;
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = make_sandbox_vlayout(),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .label = "toon_main_pip"
    });
}

static sg_pipeline build_hull_pip(sg_shader shd, void* ud) {
    (void)ud;
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = make_sandbox_vlayout(),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_FRONT, /* Inverted-hull renders back-faces */
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .label = "outline_hull_pip"
    });
}
static sg_pipeline build_aux_pip(sg_shader shd, void* ud) {
    (void)ud;
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd, .layout = make_sandbox_vlayout(), .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .colors[0].pixel_format = SG_PIXELFORMAT_RGBA16F,
        .depth = { .pixel_format = SG_PIXELFORMAT_DEPTH, .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .label = "aux_gbuffer_pip"
    });
}
static sg_pipeline build_post_pip(sg_shader shd, void* ud) {
    (void)ud;
    return sg_make_pipeline(&(sg_pipeline_desc){ .shader = shd, .label = "post_composite_pip" });
}
static void create_screen_targets(SandboxRenderPasses* rp, int w, int h) {
    if (w < 1) w = 1; if (h < 1) h = 1;
    rp->rt_w = w; rp->rt_h = h;
    rp->aux_img   = sg_make_image(&(sg_image_desc){ .render_target = true, .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_RGBA16F });
    rp->aux_depth = sg_make_image(&(sg_image_desc){ .render_target = true, .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_DEPTH });
    rp->aux_att   = sg_make_attachments(&(sg_attachments_desc){ .colors[0].image = rp->aux_img, .depth_stencil.image = rp->aux_depth });
    rp->scene_color_img = sg_make_image(&(sg_image_desc){ .render_target = true, .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_RGBA8 });
    rp->scene_depth_img = sg_make_image(&(sg_image_desc){ .render_target = true, .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_DEPTH });
    rp->scene_att       = sg_make_attachments(&(sg_attachments_desc){ .colors[0].image = rp->scene_color_img, .depth_stencil.image = rp->scene_depth_img });
}
// [[ANCHOR:EXTRA_PIP_BUILDERS]]

void passes_init(SandboxRenderPasses* rp, int fb_w, int fb_h) {
    memset(rp, 0, sizeof(*rp));
    (void)fb_w; (void)fb_h;

    rp->shadow_depth_img = sg_make_image(&(sg_image_desc){
        .render_target = true,
        .width = SHADOW_MAP_SIZE, .height = SHADOW_MAP_SIZE,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .label = "shadow_map_depth"
    });
    rp->shadow_att = sg_make_attachments(&(sg_attachments_desc){
        .depth_stencil.image = rp->shadow_depth_img,
        .label = "shadow_attachments"
    });
    rp->shadow_action = (sg_pass_action){
        .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f }
    };

    hotreload_init_program(&rp->shadow_prog, "shadow_depth", "shaders/shadow_depth.vert", "shaders/shadow_depth.frag", build_shadow_pip, NULL);
    hotreload_init_program(&rp->toon_prog,   "toon_main",    "shaders/toon_main.vert",    "shaders/toon_main.frag",    build_toon_pip,   NULL);
    hotreload_init_program(&rp->hull_prog, "outline_hull", "shaders/outline_hull.vert", "shaders/outline_hull.frag", build_hull_pip, NULL);
    // [[ANCHOR:PASSES_INIT_EXTRA]]
}

void passes_resize(SandboxRenderPasses* rp, int fb_w, int fb_h) {
    (void)rp; (void)fb_w; (void)fb_h;
    // [[ANCHOR:PASSES_RESIZE_EXTRA]]
}

void passes_poll_hotreload(SandboxRenderPasses* rp, bool force) {
    hotreload_poll_and_swap(&rp->shadow_prog, force);
    hotreload_poll_and_swap(&rp->toon_prog, force);
    hotreload_poll_and_swap(&rp->aux_prog, force);
    hotreload_poll_and_swap(&rp->post_prog, force);
    // [[ANCHOR:PASSES_POLL_EXTRA]]
}

static void draw_mesh(const SandboxMesh* m, sg_bindings* bind) {
    if (!m || !m->valid) return;
    bind->vertex_buffers[0] = m->vbuf;
    bind->index_buffer = m->ibuf;
    sg_apply_bindings(bind);
    sg_draw(0, m->index_count, 1);
}

void passes_execute(SandboxRenderPasses* rp, const UberUniforms* uber,
                    const SandboxMesh* active_mesh, const SandboxMesh* ground,
                    const SandboxAssets* assets, const sg_sampler samplers[SMP_SLOT_COUNT]) {
    sg_range u_range = { .ptr = uber, .size = sizeof(*uber) };

    /* PASS 2: Offscreen Directional Shadow Pass -> Slot 4 */
    if (rp->shadow_prog.pipeline.id != SG_INVALID_ID) {
        sg_begin_pass(&(sg_pass){ .action = rp->shadow_action, .attachments = rp->shadow_att });
        sg_apply_pipeline(rp->shadow_prog.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        sg_bindings sbind = {0};
        draw_mesh(active_mesh, &sbind);
        draw_mesh(ground, &sbind);
        sg_end_pass();
    }

    /* PASS 3: Offscreen Aux G-Buffer (View Normals + Linear Depth -> Slot 5) */
    if (rp->aux_prog.pipeline.id != SG_INVALID_ID) {
        sg_pass_action aux_act = {
            .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = {0.5f, 0.5f, 1.0f, 100.0f} },
            .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f }
        };
        sg_begin_pass(&(sg_pass){ .action = aux_act, .attachments = rp->aux_att });
        sg_apply_pipeline(rp->aux_prog.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        sg_bindings abind = {0};
        draw_mesh(active_mesh, &abind);
        draw_mesh(ground, &abind);
        sg_end_pass();
    }
    // [[ANCHOR:PASS_AUX_GBUFFER]]

    /* PASS 4: Main Toon Pass */
    // [[ANCHOR:MAIN_PASS_BEGIN]]
    sg_pass_action main_act = {
        .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0.10f, 0.11f, 0.14f, 1.0f } },
        .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f }
    };
    sg_begin_pass(&(sg_pass){ .action = main_act, .attachments = rp->scene_att });
    // [[ANCHOR:MAIN_PASS_BEGIN_END]]

    if (rp->toon_prog.pipeline.id != SG_INVALID_ID) {
        sg_apply_pipeline(rp->toon_prog.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        sg_bindings bind = {0};
        bind.images[TEX_SLOT_ALBEDO]        = assets->albedo_default;
        bind.images[TEX_SLOT_TOON_RAMP]     = assets->ramps[assets->active_ramp];
        bind.images[TEX_SLOT_MATERIAL_MASK] = assets->mask_default;
        bind.images[TEX_SLOT_VFX_NOISE]     = assets->noise_default;
        bind.images[TEX_SLOT_SHADOW_MAP]    = rp->shadow_depth_img;
        for (int s = 0; s < SMP_SLOT_COUNT; ++s) bind.samplers[s] = samplers[s];
        draw_mesh(active_mesh, &bind);
        draw_mesh(ground, &bind);
    }

    int omode = (int)(uber->outline_params[2] + 0.5f);
    if ((omode == OUTLINE_MODE_INVERTED_HULL || omode == OUTLINE_MODE_BOTH) && rp->hull_prog.pipeline.id != SG_INVALID_ID) {
        sg_apply_pipeline(rp->hull_prog.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        sg_bindings hbind = {0};
        draw_mesh(active_mesh, &hbind);
    }
    // [[ANCHOR:INVERTED_HULL_DRAW]]

    // [[ANCHOR:MAIN_PASS_END_AND_POST]]
    // [[ANCHOR:VFX_3D_DRAW_HOOK]]
    sg_end_pass();

    /* PASS 5: Post-Process (Screen-Space Outlines + VFX Composite + UI -> Swapchain) */
    sg_pass_action sw_act = { .colors[0] = { .load_action = SG_LOADACTION_DONTCARE } };
    sg_begin_pass(&(sg_pass){ .action = sw_act, .swapchain = sglue_swapchain() });
    if (rp->post_prog.pipeline.id != SG_INVALID_ID) {
        sg_apply_pipeline(rp->post_prog.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        sg_bindings pbind = {0};
        pbind.images[0] = rp->scene_color_img;
        pbind.images[TEX_SLOT_SCENE_AUX] = rp->aux_img;
        // [[ANCHOR:POST_BIND_COMPUTE_IMG]]
        pbind.images[TEX_SLOT_COMPUTE_IMG] = rp->external_compute_img;
        for (int s = 0; s < SMP_SLOT_COUNT; ++s) pbind.samplers[s] = samplers[s];
        sg_apply_bindings(&pbind);
        sg_draw(0, 3, 1);
    }
    ui_render();
    sg_end_pass();
    // [[ANCHOR:MAIN_PASS_END_AND_POST_CLOSE]]
}

void passes_destroy(SandboxRenderPasses* rp) {
    hotreload_destroy(&rp->shadow_prog);
    hotreload_destroy(&rp->toon_prog);
    sg_destroy_attachments(rp->shadow_att);
    sg_destroy_image(rp->shadow_depth_img);
    hotreload_destroy(&rp->hull_prog);
    // [[ANCHOR:PASSES_DESTROY_EXTRA]]
}