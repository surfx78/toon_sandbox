#include "toon_vfx.h"
#include "sokol_gfx.h"
#include "mesh_primitives.h"
#include "shader_hotreload.h"
#include <cglm/cglm.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define TOON_VFX_MAX_INSTANCES 128

typedef enum {
    VFX_GEO_BILLBOARD = 0,
    VFX_GEO_GROUND_QUAD,
    VFX_GEO_MUZZLE,
    VFX_GEO_SPHERE
} VfxGeoKind;

typedef struct {
    bool active;
    int  shader_kind;   /* 1=AnticS, 2=AnticL, 3=Muzzle, 4=GndShock, 5=AirDome, 6=Star, 7=AirRing */
    VfxGeoKind geo;
    float pos[3];
    float vel[3];
    float rot[3];       /* yaw, pitch, roll (or billboard spin in rot[2]) */
    float scale_start;
    float scale_end;
    float age;
    float duration;
    float delay;
    float seed;
    float color_a[3];
    float color_b[3];
    float intensity;
} ToonVfxInst;

static struct {
    bool initialized;
    HotShaderProgram prog;
    SandboxMesh quad_mesh;
    SandboxMesh ground_quad_mesh;
    SandboxMesh muzzle_mesh;
    SandboxMesh sphere_mesh;
    ToonVfxInst pool[TOON_VFX_MAX_INSTANCES];
    uint32_t rng;
} g_vfx = { .rng = 0x9E3779B9u };

static float vfx_rand01(void) {
    g_vfx.rng = g_vfx.rng * 1664525u + 1013904223u;
    return (float)((g_vfx.rng >> 8) & 0x00FFFFFFu) / 16777216.0f;
}

static SandboxMesh upload_vfx_mesh(const SandboxVertex* verts, int vcount, const uint32_t* idx, int icount) {
    SandboxMesh m = {0};
    m.vbuf = sg_make_buffer(&(sg_buffer_desc){
        .usage.vertex_buffer = true,
        .data = { .ptr = verts, .size = (size_t)vcount * sizeof(SandboxVertex) },
        .label = "toon_vfx_vbuf"
    });
    m.ibuf = sg_make_buffer(&(sg_buffer_desc){
        .usage.index_buffer = true,
        .data = { .ptr = idx, .size = (size_t)icount * sizeof(uint32_t) },
        .label = "toon_vfx_ibuf"
    });
    m.index_count = icount;
    m.valid = (m.vbuf.id != SG_INVALID_ID && m.ibuf.id != SG_INVALID_ID);
    return m;
}

static SandboxMesh make_unit_quad_xy(void) {
    SandboxVertex v[4] = {
        { .pos = {-1,-1, 0}, .normal = {0,0,1}, .uv = {0,0}, .color = {1,1,1,1} },
        { .pos = { 1,-1, 0}, .normal = {0,0,1}, .uv = {1,0}, .color = {1,1,1,1} },
        { .pos = { 1, 1, 0}, .normal = {0,0,1}, .uv = {1,1}, .color = {1,1,1,1} },
        { .pos = {-1, 1, 0}, .normal = {0,0,1}, .uv = {0,1}, .color = {1,1,1,1} }
    };
    uint32_t idx[6] = { 0, 2, 1, 0, 3, 2 };
    return upload_vfx_mesh(v, 4, idx, 6);
}

static SandboxMesh make_unit_quad_xz(void) {
    SandboxVertex v[4] = {
        { .pos = {-1, 0,-1}, .normal = {0,1,0}, .uv = {0,0}, .color = {1,1,1,1} },
        { .pos = { 1, 0,-1}, .normal = {0,1,0}, .uv = {1,0}, .color = {1,1,1,1} },
        { .pos = { 1, 0, 1}, .normal = {0,1,0}, .uv = {1,1}, .color = {1,1,1,1} },
        { .pos = {-1, 0, 1}, .normal = {0,1,0}, .uv = {0,1}, .color = {1,1,1,1} }
    };
    uint32_t idx[6] = { 0, 2, 1, 0, 3, 2 };
    return upload_vfx_mesh(v, 4, idx, 6);
}

/* 3 crossed longitudinal flame planes (color.r = 1) + 1 front-star plate (color.r = 0) */
static SandboxMesh make_muzzle_mesh(void) {
    SandboxVertex verts[16];
    uint32_t idx[24];
    int vc = 0, ic = 0;

    for (int p = 0; p < 3; ++p) {
        float a  = (float)p * 1.04719755f; /* 0, 60, 120 deg */
        float ca = cosf(a), sa = sinf(a);
        float w  = 0.58f, len = 1.65f;
        uint32_t base = (uint32_t)vc;
        float ly[4] = { -w,  w,  w, -w };
        float lz[4] = { 0.0f, 0.0f, len, len };
        float lu[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
        float lv[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
        for (int k = 0; k < 4; ++k) {
            verts[vc].pos[0]    = ca * ly[k];
            verts[vc].pos[1]    = sa * ly[k];
            verts[vc].pos[2]    = lz[k];
            verts[vc].normal[0] = -sa; verts[vc].normal[1] = ca; verts[vc].normal[2] = 0.0f;
            verts[vc].uv[0]     = lu[k]; verts[vc].uv[1] = lv[k];
            verts[vc].color[0]  = 1.0f; verts[vc].color[1] = (float)p * 0.33f; verts[vc].color[2] = 0.0f; verts[vc].color[3] = 1.0f;
            vc++;
        }
        idx[ic++] = base + 0; idx[ic++] = base + 2; idx[ic++] = base + 1;
        idx[ic++] = base + 0; idx[ic++] = base + 3; idx[ic++] = base + 2;
    }

    /* Front muzzle star cap at z = 0.10 (color.r = 0.0) */
    uint32_t base = (uint32_t)vc;
    float r = 0.72f;
    float px[4] = { -r,  r,  r, -r };
    float py[4] = { -r, -r,  r,  r };
    float pu[4] = {  0,  1,  1,  0 };
    float pv[4] = {  0,  0,  1,  1 };
    for (int k = 0; k < 4; ++k) {
        verts[vc].pos[0]    = px[k]; verts[vc].pos[1] = py[k]; verts[vc].pos[2] = 0.10f;
        verts[vc].normal[0] = 0; verts[vc].normal[1] = 0; verts[vc].normal[2] = 1;
        verts[vc].uv[0]     = pu[k]; verts[vc].uv[1] = pv[k];
        verts[vc].color[0]  = 0.0f; verts[vc].color[1] = 0.0f; verts[vc].color[2] = 0.0f; verts[vc].color[3] = 1.0f;
        vc++;
    }
    idx[ic++] = base + 0; idx[ic++] = base + 2; idx[ic++] = base + 1;
    idx[ic++] = base + 0; idx[ic++] = base + 3; idx[ic++] = base + 2;

    return upload_vfx_mesh(verts, vc, idx, ic);
}

static sg_vertex_layout_state make_vfx_vlayout(void) {
    sg_vertex_layout_state l = {0};
    l.buffers[0].stride = sizeof(SandboxVertex);
    l.attrs[0] = (sg_vertex_attr_state){ .format = SG_VERTEXFORMAT_FLOAT3, .offset = offsetof(SandboxVertex, pos) };
    l.attrs[1] = (sg_vertex_attr_state){ .format = SG_VERTEXFORMAT_FLOAT3, .offset = offsetof(SandboxVertex, normal) };
    l.attrs[2] = (sg_vertex_attr_state){ .format = SG_VERTEXFORMAT_FLOAT2, .offset = offsetof(SandboxVertex, uv) };
    l.attrs[3] = (sg_vertex_attr_state){ .format = SG_VERTEXFORMAT_FLOAT4, .offset = offsetof(SandboxVertex, color) };
    return l;
}

static sg_pipeline build_toon_vfx_pip(sg_shader shd, void* ud) {
    (void)ud;
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = make_vfx_vlayout(),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_NONE,
        .colors[0] = {
            .pixel_format = SG_PIXELFORMAT_RGBA8,
            .blend = {
                .enabled = true,
                .src_factor_rgb   = SG_BLENDFACTOR_SRC_ALPHA,
                .dst_factor_rgb   = SG_BLENDFACTOR_ONE,
                .src_factor_alpha = SG_BLENDFACTOR_ZERO,
                .dst_factor_alpha = SG_BLENDFACTOR_ONE
            }
        },
        .depth = {
            .pixel_format = SG_PIXELFORMAT_DEPTH,
            .compare = SG_COMPAREFUNC_LESS_EQUAL,
            .write_enabled = false
        },
        .sample_count = 1,
        .label = "toon_vfx_add_pip"
    });
}

static ToonVfxInst* alloc_inst(void) {
    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        if (!g_vfx.pool[i].active) {
            memset(&g_vfx.pool[i], 0, sizeof(ToonVfxInst));
            g_vfx.pool[i].active = true;
            g_vfx.pool[i].seed   = vfx_rand01();
            g_vfx.pool[i].intensity = 1.0f;
            return &g_vfx.pool[i];
        }
    }
    /* Recycle oldest slot if full */
    int oldest = 0;
    for (int i = 1; i < TOON_VFX_MAX_INSTANCES; ++i) {
        if (g_vfx.pool[i].age > g_vfx.pool[oldest].age) oldest = i;
    }
    memset(&g_vfx.pool[oldest], 0, sizeof(ToonVfxInst));
    g_vfx.pool[oldest].active = true;
    g_vfx.pool[oldest].seed   = vfx_rand01();
    g_vfx.pool[oldest].intensity = 1.0f;
    return &g_vfx.pool[oldest];
}

void toon_vfx_init(void) {
    if (g_vfx.initialized) return;
    g_vfx.quad_mesh        = make_unit_quad_xy();
    g_vfx.ground_quad_mesh = make_unit_quad_xz();
    g_vfx.muzzle_mesh      = make_muzzle_mesh();
    g_vfx.sphere_mesh      = mesh_create_uv_sphere(20, 28, 1.0f);
    hotreload_init_program(&g_vfx.prog, "toon_vfx", "shaders/toon_vfx.vert", "shaders/toon_vfx.frag", build_toon_vfx_pip, NULL);
    g_vfx.initialized = true;
}

void toon_vfx_poll_hotreload(bool force) {
    if (!g_vfx.initialized) return;
    hotreload_poll_and_swap(&g_vfx.prog, force);
}

void toon_vfx_clear(void) {
    memset(g_vfx.pool, 0, sizeof(g_vfx.pool));
}

int toon_vfx_active_count(void) {
    int n = 0;
    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        if (g_vfx.pool[i].active) n++;
    }
    return n;
}

void toon_vfx_trigger(ToonVfxId id, float x, float y, float z, float scale) {
    if (!g_vfx.initialized) return;
    if (scale < 0.1f) scale = 1.0f;

    switch (id) {
    case TOON_VFX_ANTICIPATION_SMALL: {
        /* Fast anime pre-explosion light pinch + sharp 4-point cross flare */
        ToonVfxInst* a = alloc_inst();
        a->shader_kind = 1;
        a->geo         = VFX_GEO_BILLBOARD;
        a->pos[0] = x; a->pos[1] = y; a->pos[2] = z;
        a->scale_start = 0.85f * scale;
        a->scale_end   = 1.25f * scale;
        a->duration    = 0.42f;
        a->rot[2]      = (vfx_rand01() - 0.5f) * 0.35f;
        a->color_a[0] = 1.00f; a->color_a[1] = 0.96f; a->color_a[2] = 0.78f;
        a->color_b[0] = 1.00f; a->color_b[1] = 0.52f; a->color_b[2] = 0.18f;
        a->intensity  = 1.35f;
        break;
    }
    case TOON_VFX_ANTICIPATION_LARGE: {
        /* Dramatic boss-tier anime pre-detonation anamorphic flare + imploding focus rings */
        ToonVfxInst* a = alloc_inst();
        a->shader_kind = 2;
        a->geo         = VFX_GEO_BILLBOARD;
        a->pos[0] = x; a->pos[1] = y; a->pos[2] = z;
        a->scale_start = 1.80f * scale;
        a->scale_end   = 2.65f * scale;
        a->duration    = 0.78f;
        a->rot[2]      = 0.0f;
        a->color_a[0] = 1.00f; a->color_a[1] = 0.98f; a->color_a[2] = 0.88f;
        a->color_b[0] = 1.00f; a->color_b[1] = 0.42f; a->color_b[2] = 0.16f;
        a->intensity  = 1.65f;

        /* Companion ground ring converging inward */
        ToonVfxInst* g = alloc_inst();
        g->shader_kind = 4;
        g->geo         = VFX_GEO_GROUND_QUAD;
        g->pos[0] = x; g->pos[1] = -0.96f; g->pos[2] = z;
        g->scale_start = 2.60f * scale;
        g->scale_end   = 0.25f * scale;
        g->duration    = 0.72f;
        g->color_a[0] = 1.00f; g->color_a[1] = 0.92f; g->color_a[2] = 0.65f;
        g->color_b[0] = 1.00f; g->color_b[1] = 0.45f; g->color_b[2] = 0.15f;
        g->intensity  = 1.10f;
        break;
    }
    case TOON_VFX_MUZZLE_FLASH: {
        /* Punchy 3D crossed anime muzzle petals + bright core flare + 5 hot sparks */
        ToonVfxInst* m = alloc_inst();
        m->shader_kind = 3;
        m->geo         = VFX_GEO_MUZZLE;
        m->pos[0] = x; m->pos[1] = y; m->pos[2] = z;
        m->rot[0] = 0.45f; /* Aim forward-right toward camera 3/4 view */
        m->rot[1] = 0.0f;
        m->rot[2] = vfx_rand01() * 6.2831853f;
        m->scale_start = 0.70f * scale;
        m->scale_end   = 1.25f * scale;
        m->duration    = 0.16f;
        m->color_a[0] = 1.00f; m->color_a[1] = 0.95f; m->color_a[2] = 0.55f;
        m->color_b[0] = 1.00f; m->color_b[1] = 0.28f; m->color_b[2] = 0.06f;
        m->intensity  = 1.55f;

        /* Quick bright muzzle flash star glow */
        ToonVfxInst* f = alloc_inst();
        f->shader_kind = 1;
        f->geo         = VFX_GEO_BILLBOARD;
        f->pos[0] = x; f->pos[1] = y; f->pos[2] = z;
        f->scale_start = 0.75f * scale;
        f->scale_end   = 0.25f * scale;
        f->duration    = 0.13f;
        f->color_a[0] = 1.00f; f->color_a[1] = 0.96f; f->color_a[2] = 0.72f;
        f->color_b[0] = 1.00f; f->color_b[1] = 0.50f; f->color_b[2] = 0.12f;
        f->intensity  = 1.35f;

        /* Ejected muzzle sparks */
        for (int i = 0; i < 6; ++i) {
            ToonVfxInst* sp = alloc_inst();
            sp->shader_kind = 6;
            sp->geo         = VFX_GEO_BILLBOARD;
            sp->pos[0] = x; sp->pos[1] = y; sp->pos[2] = z;
            float spread_a = (vfx_rand01() - 0.5f) * 1.1f;
            float spread_e = (vfx_rand01() - 0.5f) * 0.7f;
            float spd      = (3.2f + vfx_rand01() * 3.5f) * scale;
            sp->vel[0] = sinf(0.45f + spread_a) * spd;
            sp->vel[1] = spread_e * spd;
            sp->vel[2] = cosf(0.45f + spread_a) * spd;
            sp->scale_start = (0.14f + vfx_rand01() * 0.12f) * scale;
            sp->scale_end   = 0.02f * scale;
            sp->duration    = 0.20f + vfx_rand01() * 0.14f;
            sp->color_a[0] = 1.00f; sp->color_a[1] = 0.95f; sp->color_a[2] = 0.60f;
            sp->color_b[0] = 1.00f; sp->color_b[1] = 0.42f; sp->color_b[2] = 0.10f;
            sp->intensity  = 1.40f;
        }
        break;
    }
    case TOON_VFX_GROUND_SHOCKWAVE: {
        /* Primary fast ground ring + delayed inner ripple */
        for (int r = 0; r < 2; ++r) {
            ToonVfxInst* g = alloc_inst();
            g->shader_kind = 4;
            g->geo         = VFX_GEO_GROUND_QUAD;
            g->pos[0] = x; g->pos[1] = -0.95f + (float)r * 0.02f; g->pos[2] = z;
            g->rot[0] = vfx_rand01() * 6.2831853f;
            g->scale_start = 0.35f * scale;
            g->scale_end   = (r == 0 ? 4.20f : 2.85f) * scale;
            g->duration    = (r == 0) ? 0.55f : 0.48f;
            g->delay       = (r == 0) ? 0.0f  : 0.07f;
            g->color_a[0] = 1.00f; g->color_a[1] = 0.96f; g->color_a[2] = 0.80f;
            g->color_b[0] = 0.98f; g->color_b[1] = 0.68f; g->color_b[2] = 0.28f;
            g->intensity  = (r == 0) ? 1.45f : 1.05f;
        }
        break;
    }
    case TOON_VFX_AIR_SHOCKWAVE: {
        /* Expanding 3D Fresnel energy dome */
        ToonVfxInst* d = alloc_inst();
        d->shader_kind = 5;
        d->geo         = VFX_GEO_SPHERE;
        d->pos[0] = x; d->pos[1] = y; d->pos[2] = z;
        d->scale_start = 0.22f * scale;
        d->scale_end   = 2.65f * scale;
        d->duration    = 0.52f;
        d->color_a[0] = 0.92f; d->color_a[1] = 0.98f; d->color_a[2] = 1.00f;
        d->color_b[0] = 0.36f; d->color_b[1] = 0.78f; d->color_b[2] = 1.00f;
        d->intensity  = 1.40f;

        /* Two tilted anime equatorial shock rings slicing through the air dome */
        for (int r = 0; r < 2; ++r) {
            ToonVfxInst* ring = alloc_inst();
            ring->shader_kind = 7;
            ring->geo         = VFX_GEO_GROUND_QUAD;
            ring->pos[0] = x; ring->pos[1] = y; ring->pos[2] = z;
            ring->rot[0] = (r == 0) ? 0.4f : -1.1f;
            ring->rot[1] = (r == 0) ? 0.45f : -0.55f;
            ring->rot[2] = (r == 0) ? 0.20f : 0.35f;
            ring->scale_start = 0.30f * scale;
            ring->scale_end   = (r == 0 ? 3.55f : 2.95f) * scale;
            ring->duration    = 0.46f + (float)r * 0.08f;
            ring->delay       = (float)r * 0.04f;
            ring->color_a[0] = 1.00f; ring->color_a[1] = 0.98f; ring->color_a[2] = 0.92f;
            ring->color_b[0] = 0.45f; ring->color_b[1] = 0.84f; ring->color_b[2] = 1.00f;
            ring->intensity  = 1.35f;
        }
        break;
    }
    case TOON_VFX_SPARKLING_STARS: {
        /* Burst of 18 drifting, twinkling 4-point kirakira anime stars */
        static const float palettes[4][3] = {
            { 1.00f, 0.90f, 0.35f }, /* Warm Anime Gold */
            { 0.55f, 0.92f, 1.00f }, /* Sky Cyan        */
            { 1.00f, 0.62f, 0.86f }, /* Sakura Pink     */
            { 0.85f, 1.00f, 0.55f }  /* Mint Starlight  */
        };
        for (int i = 0; i < 18; ++i) {
            ToonVfxInst* s = alloc_inst();
            s->shader_kind = 6;
            s->geo         = VFX_GEO_BILLBOARD;
            float ang  = vfx_rand01() * 6.2831853f;
            float rad  = (0.20f + vfx_rand01() * 1.45f) * scale;
            float elev = (vfx_rand01() - 0.35f) * 1.35f * scale;
            s->pos[0] = x + cosf(ang) * rad;
            s->pos[1] = y + elev;
            s->pos[2] = z + sinf(ang) * rad;
            s->vel[0] = cosf(ang) * (0.25f + vfx_rand01() * 0.55f);
            s->vel[1] = 0.35f + vfx_rand01() * 0.65f;
            s->vel[2] = sinf(ang) * (0.25f + vfx_rand01() * 0.55f);
            s->rot[2] = (vfx_rand01() - 0.5f) * 0.6f;
            float sz  = (0.22f + vfx_rand01() * 0.34f) * scale;
            s->scale_start = sz;
            s->scale_end   = sz * 0.85f;
            s->duration    = 0.75f + vfx_rand01() * 0.65f;
            s->delay       = vfx_rand01() * 0.28f;
            int pal = i % 4;
            s->color_a[0] = 1.00f; s->color_a[1] = 1.00f; s->color_a[2] = 0.95f;
            s->color_b[0] = palettes[pal][0];
            s->color_b[1] = palettes[pal][1];
            s->color_b[2] = palettes[pal][2];
            s->intensity  = 1.45f;
        }
        break;
    }
    default: break;
    }
}

void toon_vfx_update(float dt) {
    if (!g_vfx.initialized) return;
    if (dt <= 0.0f) return;
    if (dt > 0.1f) dt = 0.1f;

    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        ToonVfxInst* p = &g_vfx.pool[i];
        if (!p->active) continue;
        if (p->delay > 0.0f) {
            p->delay -= dt;
            continue;
        }
        p->age += dt;
        if (p->age >= p->duration) {
            p->active = false;
            continue;
        }
        p->pos[0] += p->vel[0] * dt;
        p->pos[1] += p->vel[1] * dt;
        p->pos[2] += p->vel[2] * dt;
        /* Gentle air drag on burst particles/stars */
        float drag = expf(-1.8f * dt);
        p->vel[0] *= drag;
        p->vel[1] *= drag;
        p->vel[2] *= drag;
    }
}

void toon_vfx_draw(const UberUniforms* uber) {
    if (!g_vfx.initialized || g_vfx.prog.pipeline.id == SG_INVALID_ID) return;

    bool any_active = false;
    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        if (g_vfx.pool[i].active && g_vfx.pool[i].delay <= 0.0f) {
            any_active = true;
            break;
        }
    }
    if (!any_active) return;

    sg_apply_pipeline(g_vfx.prog.pipeline);
    UberUniforms vfx_u = *uber;
    sg_range u_range = { .ptr = &vfx_u, .size = sizeof(vfx_u) };

    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        const ToonVfxInst* p = &g_vfx.pool[i];
        if (!p->active || p->delay > 0.0f) continue;

        float t = p->age / (p->duration > 0.001f ? p->duration : 0.001f);
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;

        /* Fast anime ease-out growth curve for shockwaves & flashes */
        float ease = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        float cur_scale = p->scale_start + (p->scale_end - p->scale_start) * ease;
        if (p->shader_kind == 4 && p->scale_end < p->scale_start) {
            /* Imploding ring uses ease-in */
            cur_scale = p->scale_start + (p->scale_end - p->scale_start) * (t * t);
        }

        mat4 m;
        glm_mat4_identity(m);
        glm_translate(m, (vec3){ p->pos[0], p->pos[1], p->pos[2] });
        if (p->geo != VFX_GEO_BILLBOARD) {
            if (p->rot[0] != 0.0f) glm_rotate_y(m, p->rot[0], m);
            if (p->rot[1] != 0.0f) glm_rotate_x(m, p->rot[1], m);
            if (p->rot[2] != 0.0f) glm_rotate_z(m, p->rot[2], m);
        }
        glm_scale_uni(m, cur_scale);
        memcpy(vfx_u.model, m, sizeof(mat4));

        /* Per-instance VFX payload inside local copy of play[3], play[4], play[6] */
        vfx_u.play[6][0] = (float)p->shader_kind;
        vfx_u.play[6][1] = t;
        vfx_u.play[6][2] = p->seed;
        vfx_u.play[6][3] = (p->geo == VFX_GEO_BILLBOARD) ? 1.0f : 0.0f;

        vfx_u.play[4][0] = p->color_a[0];
        vfx_u.play[4][1] = p->color_a[1];
        vfx_u.play[4][2] = p->color_a[2];
        vfx_u.play[4][3] = p->rot[2];

        vfx_u.play[3][0] = p->color_b[0];
        vfx_u.play[3][1] = p->color_b[1];
        vfx_u.play[3][2] = p->color_b[2];
        vfx_u.play[3][3] = p->intensity;

        sg_apply_uniforms(UB_SLOT_UBER, &u_range);

        const SandboxMesh* mesh = &g_vfx.quad_mesh;
        if      (p->geo == VFX_GEO_GROUND_QUAD) mesh = &g_vfx.ground_quad_mesh;
        else if (p->geo == VFX_GEO_MUZZLE)      mesh = &g_vfx.muzzle_mesh;
        else if (p->geo == VFX_GEO_SPHERE)      mesh = &g_vfx.sphere_mesh;

        if (!mesh->valid) continue;
        sg_bindings bind = {0};
        bind.vertex_buffers[0] = mesh->vbuf;
        bind.index_buffer      = mesh->ibuf;
        sg_apply_bindings(&bind);
        sg_draw(0, mesh->index_count, 1);
    }
}

void toon_vfx_destroy(void) {
    if (!g_vfx.initialized) return;
    hotreload_destroy(&g_vfx.prog);
    mesh_destroy(&g_vfx.quad_mesh);
    mesh_destroy(&g_vfx.ground_quad_mesh);
    mesh_destroy(&g_vfx.muzzle_mesh);
    mesh_destroy(&g_vfx.sphere_mesh);
    g_vfx.initialized = false;
}