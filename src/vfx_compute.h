#pragma once
#include "sokol_gfx.h"
#include "sandbox_types.h"
#include "shader_hotreload.h"
#include "asset_loader.h"

#define VFX_PARTICLE_COUNT 4096

/* 64-byte aligned GPU particle record (std430) */
typedef struct {
    float pos_life[4];   /* xyz = pos, w = normalized life */
    float vel_size[4];   /* xyz = vel, w = billboard size */
    float color[4];      /* rgba */
    float extra[4];      /* custom trail/spin params */
} GpuParticle;

typedef struct {
    sg_buffer sbuf[SBUF_SLOT_COUNT]; /* 0=Particles/Ribbons, 1=Scratch, 2=Custom 3D VFX Mesh */
    HotShaderProgram particle_cs;
    HotShaderProgram particle_draw;
    sg_image proc2d_img; /* Slot 6 Compute Storage Image (256x256) */
    HotShaderProgram proc2d_cs;
    sg_view sbuf_views[SBUF_SLOT_COUNT];
    sg_view proc2d_storage_view;
    sg_view proc2d_tex_view;
    // [[ANCHOR:VFX_STATE_FIELDS]]
} SandboxVfxCompute;

void vfx_init(SandboxVfxCompute* vfx);
void vfx_poll_hotreload(SandboxVfxCompute* vfx, bool force);
void vfx_dispatch_compute(SandboxVfxCompute* vfx, const UberUniforms* uber);
void vfx_draw_3d(SandboxVfxCompute* vfx, const UberUniforms* uber, const SandboxAssets* assets, const sg_sampler samplers[SMP_SLOT_COUNT]);
void vfx_destroy(SandboxVfxCompute* vfx);