#include "render_passes.h"
#include "sokol_glue.h"
#include "ui_panel.h"
#include <string.h>
#include <stdio.h>
#include <cglm/cglm.h>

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
        .sample_count = 1,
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
        .colors[0].pixel_format = SG_PIXELFORMAT_RGBA8,
        .depth = { .pixel_format = SG_PIXELFORMAT_DEPTH, .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .sample_count = 1,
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
        .colors[0].pixel_format = SG_PIXELFORMAT_RGBA8,
        .depth = { .pixel_format = SG_PIXELFORMAT_DEPTH, .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .sample_count = 1,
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
        .sample_count = 1,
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
    rp->aux_img   = sg_make_image(&(sg_image_desc){ .usage.color_attachment = true, .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_RGBA16F });
    rp->aux_depth = sg_make_image(&(sg_image_desc){ .usage.depth_stencil_attachment = true, .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_DEPTH });
    rp->aux_color_att_view = sg_make_view(&(sg_view_desc){ .color_attachment.image = rp->aux_img });
    rp->aux_depth_att_view = sg_make_view(&(sg_view_desc){ .depth_stencil_attachment.image = rp->aux_depth });
    rp->aux_tex_view       = sg_make_view(&(sg_view_desc){ .texture.image = rp->aux_img });
    rp->aux_att   = (sg_attachments){ .colors[0] = rp->aux_color_att_view, .depth_stencil = rp->aux_depth_att_view };
    rp->scene_color_img = sg_make_image(&(sg_image_desc){ .usage.color_attachment = true, .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_RGBA8 });
    rp->scene_depth_img = sg_make_image(&(sg_image_desc){ .usage.depth_stencil_attachment = true, .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_DEPTH });
    rp->scene_color_att_view = sg_make_view(&(sg_view_desc){ .color_attachment.image = rp->scene_color_img });
    rp->scene_depth_att_view = sg_make_view(&(sg_view_desc){ .depth_stencil_attachment.image = rp->scene_depth_img });
    rp->scene_color_tex_view = sg_make_view(&(sg_view_desc){ .texture.image = rp->scene_color_img });
    rp->scene_att = (sg_attachments){ .colors[0] = rp->scene_color_att_view, .depth_stencil = rp->scene_depth_att_view };
}
static sg_pipeline build_grass_pip(sg_shader shd, void* ud) {
    (void)ud;
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = make_sandbox_vlayout(),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_NONE,
        .colors[0].pixel_format = SG_PIXELFORMAT_RGBA8,
        .depth = { .pixel_format = SG_PIXELFORMAT_DEPTH, .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .sample_count = 1,
        .label = "grass_field_pip"
    });
}

static void build_prop_uber(const UberUniforms* base, const SceneProp* p, UberUniforms* out) {
    *out = *base;
    mat4 m;
    glm_mat4_identity(m);
    glm_translate(m, (vec3){ p->pos[0], p->pos[1], p->pos[2] });
    if (p->rot_y != 0.0f) glm_rotate_y(m, p->rot_y, m);
    if (p->rot_x != 0.0f) glm_rotate_x(m, p->rot_x, m);
    if (p->scale > 0.001f && p->scale != 1.0f) glm_scale_uni(m, p->scale);
    memcpy(out->model, m, sizeof(mat4));
}
static sg_pipeline build_toon_ds_pip(sg_shader shd) {
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = make_sandbox_vlayout(),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_NONE,
        .colors[0].pixel_format = SG_PIXELFORMAT_RGBA8,
        .depth = { .pixel_format = SG_PIXELFORMAT_DEPTH, .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .sample_count = 1,
        .label = "toon_ds_pip"
    });
}

static void build_gltf_uber(const UberUniforms* base, const GltfProp* p, UberUniforms* out) {
    *out = *base;
    mat4 m;
    glm_mat4_identity(m);
    glm_translate(m, (vec3){ p->pos[0], p->pos[1], p->pos[2] });
    if (p->rot_y != 0.0f) glm_rotate_y(m, p->rot_y, m);
    if (p->rot_x != 0.0f) glm_rotate_x(m, p->rot_x, m);
    if (p->scale > 0.001f && p->scale != 1.0f) glm_scale_uni(m, p->scale);
    memcpy(out->model, m, sizeof(mat4));
}
// [[ANCHOR:EXTRA_PIP_BUILDERS]]

void passes_init(SandboxRenderPasses* rp, int fb_w, int fb_h) {
    memset(rp, 0, sizeof(*rp));
    (void)fb_w; (void)fb_h;

    rp->shadow_depth_img = sg_make_image(&(sg_image_desc){
        .usage.depth_stencil_attachment = true,
        .width = SHADOW_MAP_SIZE, .height = SHADOW_MAP_SIZE,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .label = "shadow_map_depth"
    });
    rp->shadow_depth_att_view = sg_make_view(&(sg_view_desc){ .depth_stencil_attachment.image = rp->shadow_depth_img });
    rp->shadow_depth_tex_view = sg_make_view(&(sg_view_desc){ .texture.image = rp->shadow_depth_img });
    rp->shadow_att = (sg_attachments){ .depth_stencil = rp->shadow_depth_att_view };
    rp->shadow_action = (sg_pass_action){
        .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f }
    };

    hotreload_init_program(&rp->shadow_prog, "shadow_depth", "shaders/shadow_depth.vert", "shaders/shadow_depth.frag", build_shadow_pip, NULL);
    hotreload_init_program(&rp->toon_prog,   "toon_main",    "shaders/toon_main.vert",    "shaders/toon_main.frag",    build_toon_pip,   NULL);
    hotreload_init_program(&rp->hull_prog, "outline_hull", "shaders/outline_hull.vert", "shaders/outline_hull.frag", build_hull_pip, NULL);
    create_screen_targets(rp, fb_w, fb_h);
    hotreload_init_program(&rp->aux_prog,  "aux_gbuffer",    "shaders/aux_gbuffer.vert",    "shaders/aux_gbuffer.frag",    build_aux_pip,  NULL);
    hotreload_init_program(&rp->post_prog, "post_composite", "shaders/post_composite.vert", "shaders/post_composite.frag", build_post_pip, NULL);
    hotreload_init_program(&rp->grass_prog, "grass_field", "shaders/grass_field.vert", "shaders/grass_field.frag", build_grass_pip, NULL);
    if (rp->toon_prog.shader.id != SG_INVALID_ID) rp->toon_ds_pip = build_toon_ds_pip(rp->toon_prog.shader);
    // [[ANCHOR:PASSES_INIT_EXTRA]]
}

void passes_resize(SandboxRenderPasses* rp, int fb_w, int fb_h) {
    if (fb_w <= 0 || fb_h <= 0) return;
    if (rp->rt_w == fb_w && rp->rt_h == fb_h && rp->scene_att.colors[0].id != 0) return;
    if (rp->aux_color_att_view.id != 0)   sg_destroy_view(rp->aux_color_att_view);
    if (rp->aux_depth_att_view.id != 0)   sg_destroy_view(rp->aux_depth_att_view);
    if (rp->aux_tex_view.id != 0)         sg_destroy_view(rp->aux_tex_view);
    if (rp->aux_img.id != 0)              sg_destroy_image(rp->aux_img);
    if (rp->aux_depth.id != 0)            sg_destroy_image(rp->aux_depth);
    if (rp->scene_color_att_view.id != 0) sg_destroy_view(rp->scene_color_att_view);
    if (rp->scene_depth_att_view.id != 0) sg_destroy_view(rp->scene_depth_att_view);
    if (rp->scene_color_tex_view.id != 0) sg_destroy_view(rp->scene_color_tex_view);
    if (rp->scene_color_img.id != 0)      sg_destroy_image(rp->scene_color_img);
    if (rp->scene_depth_img.id != 0)      sg_destroy_image(rp->scene_depth_img);
    create_screen_targets(rp, fb_w, fb_h);
    // [[ANCHOR:PASSES_RESIZE_EXTRA]]
}

void passes_poll_hotreload(SandboxRenderPasses* rp, bool force) {
    hotreload_poll_and_swap(&rp->shadow_prog, force);
    bool toon_swapped = hotreload_poll_and_swap(&rp->toon_prog, force);
    if ((toon_swapped || rp->toon_ds_pip.id == SG_INVALID_ID) && rp->toon_prog.shader.id != SG_INVALID_ID) {
        if (rp->toon_ds_pip.id != SG_INVALID_ID) sg_destroy_pipeline(rp->toon_ds_pip);
        rp->toon_ds_pip = build_toon_ds_pip(rp->toon_prog.shader);
    }
    hotreload_poll_and_swap(&rp->aux_prog, force);
    hotreload_poll_and_swap(&rp->post_prog, force);
    hotreload_poll_and_swap(&rp->hull_prog, force);
    hotreload_poll_and_swap(&rp->grass_prog, force);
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
                    const SceneProp* props, int prop_count,
                    const GltfProp* gltf_props, int gltf_count,
                    const SandboxMesh* ground, const SandboxMesh* grass,
                    const SandboxAssets* assets, const sg_sampler samplers[SMP_SLOT_COUNT]) {
    sg_range u_range = { .ptr = uber, .size = sizeof(*uber) };
    UberUniforms obj_uber;
    sg_range obj_range = { .ptr = &obj_uber, .size = sizeof(obj_uber) };

    /* PASS 2: Offscreen Directional Shadow Pass (with alpha-cutout leaves) -> Slot 4 */
    if (rp->shadow_prog.pipeline.id != SG_INVALID_ID) {
        sg_begin_pass(&(sg_pass){ .action = rp->shadow_action, .attachments = rp->shadow_att, .label = "shadow_pass" });
        sg_apply_pipeline(rp->shadow_prog.pipeline);
        sg_bindings sbind = {0};
        sbind.views[TEX_SLOT_ALBEDO] = assets->albedo_view;
        sbind.samplers[SMP_SLOT_LINEAR_REPEAT] = samplers[SMP_SLOT_LINEAR_REPEAT];
        for (int i = 0; i < prop_count; ++i) {
            build_prop_uber(uber, &props[i], &obj_uber);
            sg_apply_uniforms(UB_SLOT_UBER, &obj_range);
            draw_mesh(props[i].mesh, &sbind);
        }
        for (int i = 0; i < gltf_count; ++i) {
            if (!gltf_props[i].model || !gltf_props[i].model->valid) continue;
            build_gltf_uber(uber, &gltf_props[i], &obj_uber);
            sg_apply_uniforms(UB_SLOT_UBER, &obj_range);
            for (int s = 0; s < gltf_props[i].model->submesh_count; ++s) {
                const GltfSubmesh* sm = &gltf_props[i].model->submeshes[s];
                sbind.views[TEX_SLOT_ALBEDO] = sm->albedo_view;
                draw_mesh(&sm->mesh, &sbind);
            }
        }
        sbind.views[TEX_SLOT_ALBEDO] = assets->albedo_view;
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        draw_mesh(ground, &sbind);
        sg_end_pass();
    }

    /* PASS 3: Offscreen Aux G-Buffer (View Normals + Linear Depth -> Slot 5) */
    if (rp->aux_prog.pipeline.id != SG_INVALID_ID) {
        sg_pass_action aux_act = {
            .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = {0.5f, 0.5f, 1.0f, 100.0f} },
            .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f }
        };
        sg_begin_pass(&(sg_pass){ .action = aux_act, .attachments = rp->aux_att, .label = "aux_gbuffer_pass" });
        sg_apply_pipeline(rp->aux_prog.pipeline);
        sg_bindings abind = {0};
        for (int i = 0; i < prop_count; ++i) {
            build_prop_uber(uber, &props[i], &obj_uber);
            sg_apply_uniforms(UB_SLOT_UBER, &obj_range);
            draw_mesh(props[i].mesh, &abind);
        }
        for (int i = 0; i < gltf_count; ++i) {
            if (!gltf_props[i].model || !gltf_props[i].model->valid) continue;
            build_gltf_uber(uber, &gltf_props[i], &obj_uber);
            sg_apply_uniforms(UB_SLOT_UBER, &obj_range);
            for (int s = 0; s < gltf_props[i].model->submesh_count; ++s) {
                const GltfSubmesh* sm = &gltf_props[i].model->submeshes[s];
                if (sm->alpha_mask) continue;
                draw_mesh(&sm->mesh, &abind);
            }
        }
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        draw_mesh(ground, &abind);
        sg_end_pass();
    }

    /* PASS 4: Main Toon Pass (Sky + Meadow + Primitives + Nature MegaKit + Grass + Outlines + Fireflies) */
    float dusk = uber->play[5][3];
    if (dusk < 0.0f) dusk = 0.0f; if (dusk > 1.0f) dusk = 1.0f;
    float sky_r = 0.46f * (1.0f - dusk) + 0.06f * dusk;
    float sky_g = 0.72f * (1.0f - dusk) + 0.09f * dusk;
    float sky_b = 0.95f * (1.0f - dusk) + 0.19f * dusk;
    sg_pass_action main_act = {
        .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { sky_r, sky_g, sky_b, 1.0f } },
        .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f }
    };
    sg_begin_pass(&(sg_pass){ .action = main_act, .attachments = rp->scene_att, .label = "main_toon_pass" });

    if (rp->toon_prog.pipeline.id != SG_INVALID_ID) {
        sg_bindings bind = {0};
        bind.views[TEX_SLOT_ALBEDO]        = assets->albedo_view;
        bind.views[TEX_SLOT_TOON_RAMP]     = assets->ramp_views[assets->active_ramp];
        bind.views[TEX_SLOT_MATERIAL_MASK] = assets->mask_view;
        bind.views[TEX_SLOT_VFX_NOISE]     = assets->noise_view;
        bind.views[TEX_SLOT_SHADOW_MAP]    = rp->shadow_depth_tex_view;
        for (int s = 0; s < SMP_SLOT_COUNT; ++s) bind.samplers[s] = samplers[s];

        /* Opaque primitives, ground, and solid MegaKit submeshes */
        sg_apply_pipeline(rp->toon_prog.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        draw_mesh(ground, &bind);
        for (int i = 0; i < prop_count; ++i) {
            build_prop_uber(uber, &props[i], &obj_uber);
            sg_apply_uniforms(UB_SLOT_UBER, &obj_range);
            draw_mesh(props[i].mesh, &bind);
        }
        for (int i = 0; i < gltf_count; ++i) {
            if (!gltf_props[i].model || !gltf_props[i].model->valid) continue;
            build_gltf_uber(uber, &gltf_props[i], &obj_uber);
            sg_apply_uniforms(UB_SLOT_UBER, &obj_range);
            for (int s = 0; s < gltf_props[i].model->submesh_count; ++s) {
                const GltfSubmesh* sm = &gltf_props[i].model->submeshes[s];
                if (sm->double_sided) continue;
                bind.views[TEX_SLOT_ALBEDO] = sm->albedo_view;
                draw_mesh(&sm->mesh, &bind);
            }
        }

        /* Double-sided / alpha-masked foliage cards (leaves, bushes, flowers, ferns, mushrooms) */
        if (gltf_count > 0 && rp->toon_ds_pip.id != SG_INVALID_ID) {
            sg_apply_pipeline(rp->toon_ds_pip);
            for (int i = 0; i < gltf_count; ++i) {
                if (!gltf_props[i].model || !gltf_props[i].model->valid) continue;
                build_gltf_uber(uber, &gltf_props[i], &obj_uber);
                sg_apply_uniforms(UB_SLOT_UBER, &obj_range);
                for (int s = 0; s < gltf_props[i].model->submesh_count; ++s) {
                    const GltfSubmesh* sm = &gltf_props[i].model->submeshes[s];
                    if (!sm->double_sided) continue;
                    bind.views[TEX_SLOT_ALBEDO] = sm->albedo_view;
                    draw_mesh(&sm->mesh, &bind);
                }
            }
        }
    }

    /* Stylized Wind-Animated Grass Field */
    if (grass && grass->valid && uber->play[5][2] > 0.5f && rp->grass_prog.pipeline.id != SG_INVALID_ID) {
        sg_apply_pipeline(rp->grass_prog.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        sg_bindings gbind = {0};
        gbind.views[TEX_SLOT_TOON_RAMP]  = assets->ramp_views[assets->active_ramp];
        gbind.views[TEX_SLOT_VFX_NOISE]  = assets->noise_view;
        gbind.views[TEX_SLOT_SHADOW_MAP] = rp->shadow_depth_tex_view;
        gbind.samplers[SMP_SLOT_LINEAR_REPEAT] = samplers[SMP_SLOT_LINEAR_REPEAT];
        gbind.samplers[SMP_SLOT_LINEAR_CLAMP]  = samplers[SMP_SLOT_LINEAR_CLAMP];
        gbind.samplers[SMP_SLOT_NEAREST_CLAMP] = samplers[SMP_SLOT_NEAREST_CLAMP];
        draw_mesh(grass, &gbind);
    }

    /* Inverted-Hull Outlines on Primitives & Solid Tree Trunks/Rocks */
    int omode = (int)(uber->outline_params[2] + 0.5f);
    if ((omode == OUTLINE_MODE_INVERTED_HULL || omode == OUTLINE_MODE_BOTH) && rp->hull_prog.pipeline.id != SG_INVALID_ID) {
        sg_apply_pipeline(rp->hull_prog.pipeline);
        sg_bindings hbind = {0};
        for (int i = 0; i < prop_count; ++i) {
            build_prop_uber(uber, &props[i], &obj_uber);
            sg_apply_uniforms(UB_SLOT_UBER, &obj_range);
            draw_mesh(props[i].mesh, &hbind);
        }
        for (int i = 0; i < gltf_count; ++i) {
            if (!gltf_props[i].model || !gltf_props[i].model->valid) continue;
            build_gltf_uber(uber, &gltf_props[i], &obj_uber);
            sg_apply_uniforms(UB_SLOT_UBER, &obj_range);
            for (int s = 0; s < gltf_props[i].model->submesh_count; ++s) {
                const GltfSubmesh* sm = &gltf_props[i].model->submeshes[s];
                if (sm->alpha_mask || sm->double_sided) continue;
                draw_mesh(&sm->mesh, &hbind);
            }
        }
    }

    /* Roaming 3D Fireflies */
    if (rp->external_vfx && uber->play[0][2] > 0.5f) {
        vfx_draw_3d(rp->external_vfx, uber, assets, samplers);
    }
    // [[ANCHOR:VFX_3D_DRAW_HOOK]]
    sg_end_pass();

    /* PASS 5: Post-Process (Screen-Space Outlines + VFX Composite + UI -> Swapchain) */
    sg_pass_action sw_act = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { sky_r, sky_g, sky_b, 1.0f } } };
    sg_swapchain sw = sglue_swapchain();
    if (sw.width <= 0 || sw.height <= 0) { return; }
    sg_begin_pass(&(sg_pass){ .action = sw_act, .swapchain = sw, .label = "post_swapchain_pass" });
    if (rp->post_prog.pipeline.id != SG_INVALID_ID) {
        sg_apply_pipeline(rp->post_prog.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        sg_bindings pbind = {0};
        pbind.views[0] = rp->scene_color_tex_view;
        pbind.views[TEX_SLOT_SCENE_AUX] = rp->aux_tex_view;
        pbind.views[TEX_SLOT_COMPUTE_IMG] = rp->external_compute_tex_view;
        pbind.samplers[SMP_SLOT_LINEAR_CLAMP] = samplers[SMP_SLOT_LINEAR_CLAMP];
        sg_apply_bindings(&pbind);
        sg_draw(0, 3, 1);
    }
    ui_render();
    sg_end_pass();
}

void passes_destroy(SandboxRenderPasses* rp) {
    hotreload_destroy(&rp->shadow_prog);
    hotreload_destroy(&rp->toon_prog);
    sg_destroy_view(rp->shadow_depth_att_view); sg_destroy_view(rp->shadow_depth_tex_view);
    sg_destroy_image(rp->shadow_depth_img);
    hotreload_destroy(&rp->hull_prog);
    hotreload_destroy(&rp->grass_prog);
    // [[ANCHOR:PASSES_DESTROY_EXTRA]]
}