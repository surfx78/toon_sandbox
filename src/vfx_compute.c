#include "vfx_compute.h"
#include "asset_loader.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static sg_pipeline build_compute_pip(sg_shader shd, void* ud) {
    return sg_make_pipeline(&(sg_pipeline_desc){
        .compute = true,
        .shader = shd,
        .label = (const char*)ud
    });
}

static sg_pipeline build_particle_draw_pip(sg_shader shd, void* ud) {
    (void)ud;
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .primitive_type = SG_PRIMITIVETYPE_POINTS,
        .colors[0] = {
            .pixel_format = SG_PIXELFORMAT_RGBA8,
            .blend = {
                .enabled = true,
                .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
                .dst_factor_rgb = SG_BLENDFACTOR_ONE,
                .src_factor_alpha = SG_BLENDFACTOR_ZERO,
                .dst_factor_alpha = SG_BLENDFACTOR_ONE
            }
        },
        .depth = { .pixel_format = SG_PIXELFORMAT_DEPTH, .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = false },
        .sample_count = 1,
        .label = "vfx_particles_draw_pip"
    });
}

void vfx_init(SandboxVfxCompute* vfx) {
    memset(vfx, 0, sizeof(*vfx));
    GpuParticle* init_data = (GpuParticle*)calloc(VFX_PARTICLE_COUNT, sizeof(GpuParticle));
    uint32_t rng = 0x7F4A7C15u;
    for (int i = 0; i < VFX_PARTICLE_COUNT; ++i) {
        rng = rng * 1664525u + 1013904223u; float rx = (float)((rng >> 8) & 0xFFFFFFu) / 16777216.0f;
        rng = rng * 1664525u + 1013904223u; float ry = (float)((rng >> 8) & 0xFFFFFFu) / 16777216.0f;
        rng = rng * 1664525u + 1013904223u; float rz = (float)((rng >> 8) & 0xFFFFFFu) / 16777216.0f;
        rng = rng * 1664525u + 1013904223u; float rp = (float)((rng >> 8) & 0xFFFFFFu) / 16777216.0f;
        float x = (rx * 2.0f - 1.0f) * 6.2f;
        float y = -0.68f + ry * 1.95f;
        float z = (rz * 2.0f - 1.0f) * 6.2f;
        init_data[i].pos_life[0] = x;
        init_data[i].pos_life[1] = y;
        init_data[i].pos_life[2] = z;
        init_data[i].pos_life[3] = rp * 6.2831853f; /* Blink phase */
        init_data[i].vel_size[0] = (rp - 0.5f) * 0.4f;
        init_data[i].vel_size[1] = (ry - 0.5f) * 0.2f;
        init_data[i].vel_size[2] = (rx - 0.5f) * 0.4f;
        init_data[i].vel_size[3] = 13.0f + rp * 11.0f; /* Glow halo size */
        /* Warm bioluminescent chartreuse & amber-gold firefly tones */
        init_data[i].color[0] = 0.85f + rp * 0.15f;
        init_data[i].color[1] = 0.96f - rp * 0.10f;
        init_data[i].color[2] = 0.28f + (1.0f - rp) * 0.14f;
        init_data[i].color[3] = 1.0f;
        /* Home anchor + unique blink frequency */
        init_data[i].extra[0] = x;
        init_data[i].extra[1] = y;
        init_data[i].extra[2] = z;
        init_data[i].extra[3] = 0.85f + rp * 1.35f;
    }

    /* Slot 0: Compute Storage Buffer directly readable in vertex/render pass */
    vfx->sbuf[SBUF_SLOT_PARTICLES] = sg_make_buffer(&(sg_buffer_desc){
        .usage.storage_buffer = true,
        .data = { .ptr = init_data, .size = VFX_PARTICLE_COUNT * sizeof(GpuParticle) },
        .label = "vfx_sbuf_particles"
    });
    /* Slot 1: Scratch/Ping-Pong Buffer */
    vfx->sbuf[SBUF_SLOT_SCRATCH] = sg_make_buffer(&(sg_buffer_desc){
        .usage.storage_buffer = true,
        .size = VFX_PARTICLE_COUNT * sizeof(GpuParticle),
        .label = "vfx_sbuf_scratch"
    });
    /* Slot 2: Custom 3D VFX Mesh/Trail Buffer */
    vfx->sbuf[SBUF_SLOT_MESH_VFX] = sg_make_buffer(&(sg_buffer_desc){
        .usage.storage_buffer = true,
        .size = 1024 * sizeof(float) * 8,
        .label = "vfx_sbuf_mesh_trail"
    });
    free(init_data);

    hotreload_init_compute(&vfx->particle_cs,   "vfx_particles_cs",   "shaders/vfx_particles.comp", build_compute_pip, "vfx_particles_cs_pip");
    hotreload_init_program(&vfx->particle_draw, "vfx_particles_draw", "shaders/vfx_particles.vert", "shaders/vfx_particles.frag", build_particle_draw_pip, NULL);
    vfx->proc2d_img = sg_make_image(&(sg_image_desc){
        .width = 256, .height = 256, .pixel_format = SG_PIXELFORMAT_RGBA8,
        .usage.storage_image = true, .label = "compute_storage_img_slot6"
    });
    hotreload_init_compute(&vfx->proc2d_cs, "vfx_proc2d_cs", "shaders/vfx_proc2d.comp", build_compute_pip, "vfx_proc2d_cs_pip");
    for (int i = 0; i < SBUF_SLOT_COUNT; ++i) {
        vfx->sbuf_views[i] = sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = vfx->sbuf[i] });
    }
    vfx->proc2d_storage_view = sg_make_view(&(sg_view_desc){ .storage_image.image = vfx->proc2d_img });
    vfx->proc2d_tex_view     = sg_make_view(&(sg_view_desc){ .texture.image = vfx->proc2d_img });
    // [[ANCHOR:VFX_INIT_EXTRA]]
}

void vfx_poll_hotreload(SandboxVfxCompute* vfx, bool force) {
    hotreload_poll_and_swap(&vfx->particle_cs, force);
    hotreload_poll_and_swap(&vfx->particle_draw, force);
    hotreload_poll_and_swap(&vfx->proc2d_cs, force);
    // [[ANCHOR:VFX_POLL_EXTRA]]
}

void vfx_dispatch_compute(SandboxVfxCompute* vfx, const UberUniforms* uber) {
    sg_range u_range = { .ptr = uber, .size = sizeof(*uber) };
    sg_begin_pass(&(sg_pass){ .compute = true, .label = "vfx_compute_pass" });

    if (vfx->particle_cs.pipeline.id != SG_INVALID_ID) {
        sg_apply_pipeline(vfx->particle_cs.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        sg_bindings cbind = {0};
        cbind.views[SBUF_SLOT_PARTICLES] = vfx->sbuf_views[SBUF_SLOT_PARTICLES];
        sg_apply_bindings(&cbind);
        sg_dispatch(VFX_PARTICLE_COUNT / 64, 1, 1);
    }

    if (vfx->proc2d_cs.pipeline.id != SG_INVALID_ID) {
        sg_apply_pipeline(vfx->proc2d_cs.pipeline);
        sg_apply_uniforms(UB_SLOT_UBER, &u_range);
        sg_bindings ibind = {0};
        ibind.views[TEX_SLOT_COMPUTE_IMG] = vfx->proc2d_storage_view;
        sg_apply_bindings(&ibind);
        sg_dispatch(256 / 16, 256 / 16, 1);
    }
    // [[ANCHOR:VFX_COMPUTE_2D_DISPATCH]]

    sg_end_pass();
}

void vfx_draw_3d(SandboxVfxCompute* vfx, const UberUniforms* uber, const SandboxAssets* assets, const sg_sampler samplers[SMP_SLOT_COUNT]) {
    if (vfx->particle_draw.pipeline.id == SG_INVALID_ID) return;
    sg_range u_range = { .ptr = uber, .size = sizeof(*uber) };
    sg_apply_pipeline(vfx->particle_draw.pipeline);
    sg_apply_uniforms(UB_SLOT_UBER, &u_range);
    sg_bindings dbind = {0};
    dbind.views[SBUF_SLOT_PARTICLES] = vfx->sbuf_views[SBUF_SLOT_PARTICLES];
    sg_apply_bindings(&dbind);
    sg_draw(0, VFX_PARTICLE_COUNT, 1);
}

void vfx_destroy(SandboxVfxCompute* vfx) {
    hotreload_destroy(&vfx->particle_cs);
    hotreload_destroy(&vfx->particle_draw);
    for (int i = 0; i < SBUF_SLOT_COUNT; ++i) sg_destroy_view(vfx->sbuf_views[i]);
    sg_destroy_view(vfx->proc2d_storage_view);
    sg_destroy_view(vfx->proc2d_tex_view);
    for (int i = 0; i < SBUF_SLOT_COUNT; ++i) sg_destroy_buffer(vfx->sbuf[i]);
    hotreload_destroy(&vfx->proc2d_cs);
    sg_destroy_image(vfx->proc2d_img);
    // [[ANCHOR:VFX_DESTROY_EXTRA]]
}