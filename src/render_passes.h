#pragma once
#include "sokol_gfx.h"
#include "sandbox_types.h"
#include "shader_hotreload.h"
#include "mesh_primitives.h"
#include "asset_loader.h"
#include "vfx_compute.h"

#define SHADOW_MAP_SIZE 2048

typedef struct {
    /* Shadow Pass (Slot 4) */
    sg_image shadow_depth_img;
    sg_attachments shadow_att;
    sg_pass_action shadow_action;
    HotShaderProgram shadow_prog;

    /* Main Toon Pass */
    HotShaderProgram toon_prog;

    HotShaderProgram hull_prog;
    /* Offscreen Aux G-Buffer (Slot 5) & Scene Color Target */
    sg_image aux_img;
    sg_image aux_depth;
    sg_attachments aux_att;
    sg_image scene_color_img;
    sg_image scene_depth_img;
    sg_attachments scene_att;
    HotShaderProgram aux_prog;
    HotShaderProgram post_prog;
    int rt_w, rt_h;
    sg_view external_compute_tex_view;
    sg_view shadow_depth_att_view;
    sg_view shadow_depth_tex_view;
    sg_view aux_color_att_view;
    sg_view aux_depth_att_view;
    sg_view aux_tex_view;
    sg_view scene_color_att_view;
    sg_view scene_depth_att_view;
    sg_view scene_color_tex_view;
    SandboxVfxCompute* external_vfx;
    // [[ANCHOR:RENDER_PASSES_FIELDS]]
} SandboxRenderPasses;

void passes_init(SandboxRenderPasses* rp, int fb_w, int fb_h);
void passes_resize(SandboxRenderPasses* rp, int fb_w, int fb_h);
void passes_poll_hotreload(SandboxRenderPasses* rp, bool force);
void passes_execute(SandboxRenderPasses* rp, const UberUniforms* uber,
                    const SandboxMesh* active_mesh, const SandboxMesh* ground,
                    const SandboxAssets* assets, const sg_sampler samplers[SMP_SLOT_COUNT]);
void passes_destroy(SandboxRenderPasses* rp);