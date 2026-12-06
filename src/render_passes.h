#pragma once
#include "sokol_gfx.h"
#include "sandbox_types.h"
#include "shader_hotreload.h"
#include "mesh_primitives.h"
#include "asset_loader.h"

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
    // [[ANCHOR:RENDER_PASSES_FIELDS]]
} SandboxRenderPasses;

void passes_init(SandboxRenderPasses* rp, int fb_w, int fb_h);
void passes_resize(SandboxRenderPasses* rp, int fb_w, int fb_h);
void passes_poll_hotreload(SandboxRenderPasses* rp, bool force);
void passes_execute(SandboxRenderPasses* rp, const UberUniforms* uber,
                    const SandboxMesh* active_mesh, const SandboxMesh* ground,
                    const SandboxAssets* assets, const sg_sampler samplers[SMP_SLOT_COUNT]);
void passes_destroy(SandboxRenderPasses* rp);