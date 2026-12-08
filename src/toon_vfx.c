#include "toon_vfx.h"
#include "sokol_gfx.h"
#include "mesh_primitives.h"
#include "shader_hotreload.h"
#include <cglm/cglm.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define TOON_VFX_MAX_INSTANCES 256

typedef enum {
    VFX_GEO_BILLBOARD = 0,
    VFX_GEO_GROUND_QUAD,
    VFX_GEO_MUZZLE,
    VFX_GEO_SPHERE
} VfxGeoKind;

typedef enum {
    VFX_BLEND_ADDITIVE = 0,
    VFX_BLEND_SOLID_CEL,
    VFX_BLEND_ALPHA_DECAL
} VfxBlendMode;

typedef struct {
    bool active;
    int  shader_kind;   /* 1=AnticS, 2=AnticL, 3=Muzzle, 4=GndShock, 5=AirDome, 6=Star/Spark,
                           7=AirRing, 8=Fireball, 9=SmokePlume, 10=GroundScorch, 11=Debris */
    VfxGeoKind   geo;
    VfxBlendMode blend;
    float pos[3];
    float vel[3];
    float rot[3];
    float spin[3];
    float scale_start;
    float scale_end;
    float age;
    float duration;
    float delay;
    float seed;
    float gravity;
    float drag;
    float ground_y;
    float color_a[3];
    float color_b[3];
    float intensity;
    float extra_w;      /* Billboard spin OR 3D vertex displacement amplitude */
} ToonVfxInst;

static struct {
    bool initialized;
    HotShaderProgram prog;
    sg_pipeline solid_pip;
    sg_pipeline alpha_pip;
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

static float vfx_rand_range(float lo, float hi) {
    return lo + (hi - lo) * vfx_rand01();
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

static SandboxMesh make_muzzle_mesh(void) {
    SandboxVertex verts[16];
    uint32_t idx[24];
    int vc = 0, ic = 0;

    for (int p = 0; p < 3; ++p) {
        float a  = (float)p * 1.04719755f;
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

static sg_pipeline build_toon_vfx_solid_pip(sg_shader shd) {
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = make_vfx_vlayout(),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .colors[0].pixel_format = SG_PIXELFORMAT_RGBA8,
        .depth = {
            .pixel_format = SG_PIXELFORMAT_DEPTH,
            .compare = SG_COMPAREFUNC_LESS_EQUAL,
            .write_enabled = true
        },
        .sample_count = 1,
        .label = "toon_vfx_solid_cel_pip"
    });
}

static sg_pipeline build_toon_vfx_alpha_pip(sg_shader shd) {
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
                .dst_factor_rgb   = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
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
        .label = "toon_vfx_alpha_decal_pip"
    });
}

static void rebuild_extra_vfx_pips(void) {
    if (g_vfx.solid_pip.id != SG_INVALID_ID) sg_destroy_pipeline(g_vfx.solid_pip);
    if (g_vfx.alpha_pip.id != SG_INVALID_ID) sg_destroy_pipeline(g_vfx.alpha_pip);
    g_vfx.solid_pip.id = SG_INVALID_ID;
    g_vfx.alpha_pip.id = SG_INVALID_ID;
    if (g_vfx.prog.shader.id != SG_INVALID_ID) {
        g_vfx.solid_pip = build_toon_vfx_solid_pip(g_vfx.prog.shader);
        g_vfx.alpha_pip = build_toon_vfx_alpha_pip(g_vfx.prog.shader);
    }
}

static ToonVfxInst* alloc_inst(void) {
    int slot = -1;
    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        if (!g_vfx.pool[i].active) { slot = i; break; }
    }
    if (slot < 0) {
        slot = 0;
        for (int i = 1; i < TOON_VFX_MAX_INSTANCES; ++i) {
            if (g_vfx.pool[i].age > g_vfx.pool[slot].age) slot = i;
        }
    }
    ToonVfxInst* p = &g_vfx.pool[slot];
    memset(p, 0, sizeof(*p));
    p->active    = true;
    p->blend     = VFX_BLEND_ADDITIVE;
    p->seed      = vfx_rand01();
    p->drag      = 1.8f;
    p->ground_y  = -0.96f;
    p->intensity = 1.0f;
    return p;
}

void toon_vfx_init(void) {
    if (g_vfx.initialized) return;
    g_vfx.quad_mesh        = make_unit_quad_xy();
    g_vfx.ground_quad_mesh = make_unit_quad_xz();
    g_vfx.muzzle_mesh      = make_muzzle_mesh();
    g_vfx.sphere_mesh      = mesh_create_uv_sphere(20, 28, 1.0f);
    hotreload_init_program(&g_vfx.prog, "toon_vfx", "shaders/toon_vfx.vert", "shaders/toon_vfx.frag", build_toon_vfx_pip, NULL);
    rebuild_extra_vfx_pips();
    g_vfx.initialized = true;
}

void toon_vfx_poll_hotreload(bool force) {
    if (!g_vfx.initialized) return;
    bool swapped = hotreload_poll_and_swap(&g_vfx.prog, force);
    if (swapped || g_vfx.solid_pip.id == SG_INVALID_ID || g_vfx.alpha_pip.id == SG_INVALID_ID) {
        rebuild_extra_vfx_pips();
    }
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

static void spawn_ballistic_sparks(float x, float y, float z, float scale, int count, float delay, float spd_lo, float spd_hi) {
    for (int i = 0; i < count; ++i) {
        ToonVfxInst* sp = alloc_inst();
        sp->shader_kind = 6;
        sp->geo         = VFX_GEO_BILLBOARD;
        sp->blend       = VFX_BLEND_ADDITIVE;
        float ang = vfx_rand01() * 6.2831853f;
        float spd = vfx_rand_range(spd_lo, spd_hi) * scale;
        float up  = vfx_rand_range(0.55f, 1.35f) * spd;
        sp->pos[0] = x + cosf(ang) * 0.15f * scale;
        sp->pos[1] = y + 0.18f * scale;
        sp->pos[2] = z + sinf(ang) * 0.15f * scale;
        sp->vel[0] = cosf(ang) * spd;
        sp->vel[1] = up;
        sp->vel[2] = sinf(ang) * spd;
        sp->gravity     = 9.8f;
        sp->drag        = 0.85f;
        sp->delay       = delay + vfx_rand_range(0.0f, 0.08f);
        sp->duration    = vfx_rand_range(0.55f, 1.05f);
        sp->scale_start = vfx_rand_range(0.14f, 0.28f) * scale;
        sp->scale_end   = 0.04f * scale;
        sp->extra_w     = vfx_rand_range(-0.6f, 0.6f);
        sp->color_a[0] = 1.00f; sp->color_a[1] = 0.98f; sp->color_a[2] = 0.78f;
        sp->color_b[0] = 1.00f; sp->color_b[1] = vfx_rand_range(0.32f, 0.62f); sp->color_b[2] = 0.08f;
        sp->intensity  = 1.55f;
    }
}

static void spawn_debris_chunks(float x, float y, float z, float scale, int count, float delay, float spd_lo, float spd_hi) {
    for (int i = 0; i < count; ++i) {
        ToonVfxInst* d = alloc_inst();
        d->shader_kind = 11;
        d->geo         = VFX_GEO_SPHERE;
        d->blend       = VFX_BLEND_SOLID_CEL;
        float ang = vfx_rand01() * 6.2831853f;
        float spd = vfx_rand_range(spd_lo, spd_hi) * scale;
        d->pos[0] = x + cosf(ang) * 0.25f * scale;
        d->pos[1] = y + 0.12f * scale;
        d->pos[2] = z + sinf(ang) * 0.25f * scale;
        d->vel[0] = cosf(ang) * spd;
        d->vel[1] = vfx_rand_range(2.8f, 6.2f) * scale;
        d->vel[2] = sinf(ang) * spd;
        d->spin[0] = vfx_rand_range(-8.0f, 8.0f);
        d->spin[1] = vfx_rand_range(-8.0f, 8.0f);
        d->spin[2] = vfx_rand_range(-6.0f, 6.0f);
        d->gravity     = 13.5f;
        d->drag        = 0.35f;
        d->delay       = delay + vfx_rand_range(0.0f, 0.05f);
        d->duration    = vfx_rand_range(0.75f, 1.35f);
        float sz       = vfx_rand_range(0.07f, 0.16f) * scale;
        d->scale_start = sz;
        d->scale_end   = sz * 0.85f;
        d->extra_w     = 0.34f; /* Angular rocky displacement */
        /* Rich dark soil & charred stone tones */
        d->color_a[0] = 0.44f; d->color_a[1] = 0.35f; d->color_a[2] = 0.28f;
        d->color_b[0] = 0.16f; d->color_b[1] = 0.13f; d->color_b[2] = 0.14f;
        d->intensity  = 1.0f;
    }
}

static void spawn_ground_explosion_small(float x, float y, float z, float scale) {
    const float t_boom = 0.15f;

    /* Stage 0: Quick anime pre-explosion anticipation light */
    ToonVfxInst* ant = alloc_inst();
    ant->shader_kind = 1;
    ant->geo         = VFX_GEO_BILLBOARD;
    ant->pos[0] = x; ant->pos[1] = y + 0.32f * scale; ant->pos[2] = z;
    ant->scale_start = 0.85f * scale;
    ant->scale_end   = 1.35f * scale;
    ant->duration    = 0.20f;
    ant->color_a[0] = 1.00f; ant->color_a[1] = 0.96f; ant->color_a[2] = 0.78f;
    ant->color_b[0] = 1.00f; ant->color_b[1] = 0.50f; ant->color_b[2] = 0.14f;
    ant->intensity  = 1.50f;

    /* Stage 1a: Ground scorch & molten crater decal */
    ToonVfxInst* sc = alloc_inst();
    sc->shader_kind = 10;
    sc->geo         = VFX_GEO_GROUND_QUAD;
    sc->blend       = VFX_BLEND_ALPHA_DECAL;
    sc->pos[0] = x; sc->pos[1] = y + 0.02f; sc->pos[2] = z;
    sc->rot[0] = vfx_rand01() * 6.2831853f;
    sc->scale_start = 0.55f * scale;
    sc->scale_end   = 1.95f * scale;
    sc->delay       = t_boom;
    sc->duration    = 1.75f;
    sc->color_a[0] = 1.00f; sc->color_a[1] = 0.52f; sc->color_a[2] = 0.12f;
    sc->color_b[0] = 0.08f; sc->color_b[1] = 0.07f; sc->color_b[2] = 0.09f;
    sc->intensity  = 1.0f;

    /* Stage 1b: Ground shockwave ring */
    ToonVfxInst* sw = alloc_inst();
    sw->shader_kind = 4;
    sw->geo         = VFX_GEO_GROUND_QUAD;
    sw->pos[0] = x; sw->pos[1] = y + 0.04f; sw->pos[2] = z;
    sw->rot[0] = vfx_rand01() * 6.2831853f;
    sw->scale_start = 0.30f * scale;
    sw->scale_end   = 3.15f * scale;
    sw->delay       = t_boom;
    sw->duration    = 0.44f;
    sw->color_a[0] = 1.00f; sw->color_a[1] = 0.96f; sw->color_a[2] = 0.78f;
    sw->color_b[0] = 1.00f; sw->color_b[1] = 0.62f; sw->color_b[2] = 0.22f;
    sw->intensity  = 1.45f;

    /* Stage 2: Volumetric Cel-Shaded Fireball Core + 4 Boiling Flame Lobes */
    ToonVfxInst* core = alloc_inst();
    core->shader_kind = 8;
    core->geo         = VFX_GEO_SPHERE;
    core->blend       = VFX_BLEND_SOLID_CEL;
    core->pos[0] = x; core->pos[1] = y + 0.35f * scale; core->pos[2] = z;
    core->vel[1] = 0.75f * scale;
    core->drag   = 2.0f;
    core->scale_start = 0.22f * scale;
    core->scale_end   = 0.92f * scale;
    core->delay       = t_boom;
    core->duration    = 0.62f;
    core->extra_w     = 0.28f;
    core->color_a[0] = 1.05f; core->color_a[1] = 0.92f; core->color_a[2] = 0.36f;
    core->color_b[0] = 0.96f; core->color_b[1] = 0.28f; core->color_b[2] = 0.08f;

    for (int i = 0; i < 4; ++i) {
        ToonVfxInst* fb = alloc_inst();
        fb->shader_kind = 8;
        fb->geo         = VFX_GEO_SPHERE;
        fb->blend       = VFX_BLEND_SOLID_CEL;
        float a = (float)i * 1.5707963f + vfx_rand_range(-0.35f, 0.35f);
        fb->pos[0] = x + cosf(a) * 0.24f * scale;
        fb->pos[1] = y + vfx_rand_range(0.24f, 0.48f) * scale;
        fb->pos[2] = z + sinf(a) * 0.24f * scale;
        fb->vel[0] = cosf(a) * vfx_rand_range(0.65f, 1.15f) * scale;
        fb->vel[1] = vfx_rand_range(0.85f, 1.55f) * scale;
        fb->vel[2] = sinf(a) * vfx_rand_range(0.65f, 1.15f) * scale;
        fb->drag   = 2.6f;
        fb->scale_start = 0.18f * scale;
        fb->scale_end   = vfx_rand_range(0.58f, 0.78f) * scale;
        fb->delay       = t_boom + vfx_rand_range(0.01f, 0.06f);
        fb->duration    = vfx_rand_range(0.52f, 0.68f);
        fb->extra_w     = 0.30f;
        fb->color_a[0] = 1.05f; fb->color_a[1] = 0.88f; fb->color_a[2] = 0.32f;
        fb->color_b[0] = 0.94f; fb->color_b[1] = 0.26f; fb->color_b[2] = 0.08f;
    }

    /* Stage 3a: Radial Ground Dust Collar (8 cel-shaded billowing puffs) */
    for (int i = 0; i < 8; ++i) {
        ToonVfxInst* sm = alloc_inst();
        sm->shader_kind = 9;
        sm->geo         = VFX_GEO_SPHERE;
        sm->blend       = VFX_BLEND_SOLID_CEL;
        float a = (float)i * (6.2831853f / 8.0f) + vfx_rand_range(-0.22f, 0.22f);
        sm->pos[0] = x + cosf(a) * 0.30f * scale;
        sm->pos[1] = y + 0.16f * scale;
        sm->pos[2] = z + sinf(a) * 0.30f * scale;
        float out_spd = vfx_rand_range(1.6f, 2.5f) * scale;
        sm->vel[0] = cosf(a) * out_spd;
        sm->vel[1] = vfx_rand_range(0.35f, 0.70f) * scale;
        sm->vel[2] = sinf(a) * out_spd;
        sm->drag   = 2.8f;
        sm->scale_start = 0.18f * scale;
        sm->scale_end   = vfx_rand_range(0.48f, 0.68f) * scale;
        sm->delay       = t_boom + vfx_rand_range(0.04f, 0.12f);
        sm->duration    = vfx_rand_range(0.85f, 1.15f);
        sm->extra_w     = 0.26f;
        sm->color_a[0] = 0.86f; sm->color_a[1] = 0.80f; sm->color_a[2] = 0.72f;
        sm->color_b[0] = 0.34f; sm->color_b[1] = 0.31f; sm->color_b[2] = 0.38f;
        sm->intensity  = 0.85f; /* Warm early fire under-glow strength */
    }

    /* Stage 3b: Rising Top Smoke Plumes (4 billowing clouds) */
    for (int i = 0; i < 4; ++i) {
        ToonVfxInst* pl = alloc_inst();
        pl->shader_kind = 9;
        pl->geo         = VFX_GEO_SPHERE;
        pl->blend       = VFX_BLEND_SOLID_CEL;
        float a = (float)i * 1.5707963f + vfx_rand_range(-0.4f, 0.4f);
        pl->pos[0] = x + cosf(a) * 0.22f * scale;
        pl->pos[1] = y + vfx_rand_range(0.45f, 0.80f) * scale;
        pl->pos[2] = z + sinf(a) * 0.22f * scale;
        pl->vel[0] = cosf(a) * 0.45f * scale;
        pl->vel[1] = vfx_rand_range(1.15f, 1.80f) * scale;
        pl->vel[2] = sinf(a) * 0.45f * scale;
        pl->drag   = 1.6f;
        pl->scale_start = 0.28f * scale;
        pl->scale_end   = vfx_rand_range(0.72f, 0.96f) * scale;
        pl->delay       = t_boom + 0.14f + (float)i * 0.04f;
        pl->duration    = vfx_rand_range(1.00f, 1.30f);
        pl->extra_w     = 0.28f;
        pl->color_a[0] = 0.82f; pl->color_a[1] = 0.79f; pl->color_a[2] = 0.76f;
        pl->color_b[0] = 0.26f; pl->color_b[1] = 0.25f; pl->color_b[2] = 0.34f;
        pl->intensity  = 1.0f;
    }

    /* Stage 4: Ballistic Sparks & Tumbling Dirt Clods */
    spawn_ballistic_sparks(x, y, z, scale, 12, t_boom, 1.8f, 4.2f);
    spawn_debris_chunks(x, y, z, scale, 6, t_boom, 1.4f, 3.4f);
}

static void spawn_ground_explosion_large(float x, float y, float z, float scale) {
    const float t_boom = 0.36f;

    /* Stage 0: Dramatic Boss-Tier Pre-Explosion Light + Converging Ground Ring */
    ToonVfxInst* ant = alloc_inst();
    ant->shader_kind = 2;
    ant->geo         = VFX_GEO_BILLBOARD;
    ant->pos[0] = x; ant->pos[1] = y + 0.55f * scale; ant->pos[2] = z;
    ant->scale_start = 1.65f * scale;
    ant->scale_end   = 2.60f * scale;
    ant->duration    = 0.42f;
    ant->color_a[0] = 1.00f; ant->color_a[1] = 0.98f; ant->color_a[2] = 0.88f;
    ant->color_b[0] = 1.00f; ant->color_b[1] = 0.44f; ant->color_b[2] = 0.14f;
    ant->intensity  = 1.75f;

    ToonVfxInst* impl = alloc_inst();
    impl->shader_kind = 4;
    impl->geo         = VFX_GEO_GROUND_QUAD;
    impl->pos[0] = x; impl->pos[1] = y + 0.03f; impl->pos[2] = z;
    impl->scale_start = 3.20f * scale;
    impl->scale_end   = 0.22f * scale;
    impl->duration    = t_boom;
    impl->color_a[0] = 1.00f; impl->color_a[1] = 0.92f; impl->color_a[2] = 0.65f;
    impl->color_b[0] = 1.00f; impl->color_b[1] = 0.45f; impl->color_b[2] = 0.14f;
    impl->intensity  = 1.15f;

    /* Stage 1a: Wide Molten Scorch Crater */
    ToonVfxInst* sc = alloc_inst();
    sc->shader_kind = 10;
    sc->geo         = VFX_GEO_GROUND_QUAD;
    sc->blend       = VFX_BLEND_ALPHA_DECAL;
    sc->pos[0] = x; sc->pos[1] = y + 0.02f; sc->pos[2] = z;
    sc->rot[0] = vfx_rand01() * 6.2831853f;
    sc->scale_start = 0.90f * scale;
    sc->scale_end   = 3.85f * scale;
    sc->delay       = t_boom;
    sc->duration    = 2.85f;
    sc->color_a[0] = 1.05f; sc->color_a[1] = 0.56f; sc->color_a[2] = 0.14f;
    sc->color_b[0] = 0.06f; sc->color_b[1] = 0.05f; sc->color_b[2] = 0.08f;
    sc->intensity  = 1.25f;

    /* Stage 1b: Dual Expanding Ground Shockwaves + Warm Air Blast Dome + Snap Flash */
    for (int r = 0; r < 2; ++r) {
        ToonVfxInst* sw = alloc_inst();
        sw->shader_kind = 4;
        sw->geo         = VFX_GEO_GROUND_QUAD;
        sw->pos[0] = x; sw->pos[1] = y + 0.04f + (float)r * 0.02f; sw->pos[2] = z;
        sw->rot[0] = vfx_rand01() * 6.2831853f;
        sw->scale_start = 0.45f * scale;
        sw->scale_end   = (r == 0 ? 6.40f : 4.65f) * scale;
        sw->delay       = t_boom + (float)r * 0.09f;
        sw->duration    = (r == 0) ? 0.68f : 0.58f;
        sw->color_a[0] = 1.00f; sw->color_a[1] = 0.96f; sw->color_a[2] = 0.80f;
        sw->color_b[0] = 1.00f; sw->color_b[1] = 0.58f; sw->color_b[2] = 0.18f;
        sw->intensity  = (r == 0) ? 1.65f : 1.15f;
    }

    ToonVfxInst* dome = alloc_inst();
    dome->shader_kind = 5;
    dome->geo         = VFX_GEO_SPHERE;
    dome->pos[0] = x; dome->pos[1] = y + 0.10f * scale; dome->pos[2] = z;
    dome->scale_start = 0.35f * scale;
    dome->scale_end   = 4.20f * scale;
    dome->delay       = t_boom;
    dome->duration    = 0.56f;
    dome->color_a[0] = 1.00f; dome->color_a[1] = 0.96f; dome->color_a[2] = 0.82f;
    dome->color_b[0] = 1.00f; dome->color_b[1] = 0.56f; dome->color_b[2] = 0.22f;
    dome->intensity  = 1.35f;

    ToonVfxInst* flash = alloc_inst();
    flash->shader_kind = 1;
    flash->geo         = VFX_GEO_BILLBOARD;
    flash->pos[0] = x; flash->pos[1] = y + 0.65f * scale; flash->pos[2] = z;
    flash->scale_start = 2.60f * scale;
    flash->scale_end   = 1.20f * scale;
    flash->delay       = t_boom;
    flash->duration    = 0.24f;
    flash->color_a[0] = 1.00f; flash->color_a[1] = 0.98f; flash->color_a[2] = 0.88f;
    flash->color_b[0] = 1.00f; flash->color_b[1] = 0.58f; flash->color_b[2] = 0.16f;
    flash->intensity  = 1.85f;

    /* Stage 2: Massive Central Fireball + 6 Boiling Lower Fireball Lobes */
    ToonVfxInst* core = alloc_inst();
    core->shader_kind = 8;
    core->geo         = VFX_GEO_SPHERE;
    core->blend       = VFX_BLEND_SOLID_CEL;
    core->pos[0] = x; core->pos[1] = y + 0.60f * scale; core->pos[2] = z;
    core->vel[1] = 1.45f * scale;
    core->drag   = 1.5f;
    core->scale_start = 0.38f * scale;
    core->scale_end   = 1.65f * scale;
    core->delay       = t_boom;
    core->duration    = 1.05f;
    core->extra_w     = 0.30f;
    core->color_a[0] = 1.08f; core->color_a[1] = 0.94f; core->color_a[2] = 0.38f;
    core->color_b[0] = 0.98f; core->color_b[1] = 0.26f; core->color_b[2] = 0.06f;

    for (int i = 0; i < 6; ++i) {
        ToonVfxInst* fb = alloc_inst();
        fb->shader_kind = 8;
        fb->geo         = VFX_GEO_SPHERE;
        fb->blend       = VFX_BLEND_SOLID_CEL;
        float a = (float)i * (6.2831853f / 6.0f) + vfx_rand_range(-0.25f, 0.25f);
        fb->pos[0] = x + cosf(a) * 0.45f * scale;
        fb->pos[1] = y + vfx_rand_range(0.35f, 0.80f) * scale;
        fb->pos[2] = z + sinf(a) * 0.45f * scale;
        fb->vel[0] = cosf(a) * vfx_rand_range(1.0f, 1.8f) * scale;
        fb->vel[1] = vfx_rand_range(1.2f, 2.2f) * scale;
        fb->vel[2] = sinf(a) * vfx_rand_range(1.0f, 1.8f) * scale;
        fb->drag   = 2.1f;
        fb->scale_start = 0.32f * scale;
        fb->scale_end   = vfx_rand_range(1.05f, 1.38f) * scale;
        fb->delay       = t_boom + vfx_rand_range(0.01f, 0.08f);
        fb->duration    = vfx_rand_range(0.85f, 1.15f);
        fb->extra_w     = 0.32f;
        fb->color_a[0] = 1.06f; fb->color_a[1] = 0.90f; fb->color_a[2] = 0.34f;
        fb->color_b[0] = 0.96f; fb->color_b[1] = 0.24f; fb->color_b[2] = 0.06f;
    }

    /* Stage 3a: Rising Fire-to-Smoke Mushroom Stem (5 climbing plumes) */
    for (int i = 0; i < 5; ++i) {
        ToonVfxInst* st = alloc_inst();
        st->shader_kind = (i < 2) ? 8 : 9;
        st->geo         = VFX_GEO_SPHERE;
        st->blend       = VFX_BLEND_SOLID_CEL;
        float a = vfx_rand01() * 6.2831853f;
        st->pos[0] = x + cosf(a) * 0.22f * scale;
        st->pos[1] = y + (0.45f + (float)i * 0.42f) * scale;
        st->pos[2] = z + sinf(a) * 0.22f * scale;
        st->vel[0] = cosf(a) * 0.22f * scale;
        st->vel[1] = vfx_rand_range(1.65f, 2.45f) * scale;
        st->vel[2] = sinf(a) * 0.22f * scale;
        st->drag   = 1.25f;
        st->scale_start = 0.36f * scale;
        st->scale_end   = vfx_rand_range(0.95f, 1.25f) * scale;
        st->delay       = t_boom + 0.06f + (float)i * 0.07f;
        st->duration    = (i < 2) ? 0.98f : vfx_rand_range(1.55f, 1.95f);
        st->extra_w     = 0.28f;
        if (i < 2) {
            st->color_a[0] = 1.04f; st->color_a[1] = 0.86f; st->color_a[2] = 0.30f;
            st->color_b[0] = 0.92f; st->color_b[1] = 0.22f; st->color_b[2] = 0.06f;
        } else {
            st->color_a[0] = 0.86f; st->color_a[1] = 0.80f; st->color_a[2] = 0.76f;
            st->color_b[0] = 0.25f; st->color_b[1] = 0.23f; st->color_b[2] = 0.33f;
            st->intensity  = 1.35f;
        }
    }

    /* Stage 3b: Wide Billowing Mushroom Cap Canopy (10 massive cel-shaded clouds) */
    for (int i = 0; i < 10; ++i) {
        ToonVfxInst* cap = alloc_inst();
        cap->shader_kind = 9;
        cap->geo         = VFX_GEO_SPHERE;
        cap->blend       = VFX_BLEND_SOLID_CEL;
        float a = (float)i * (6.2831853f / 10.0f) + vfx_rand_range(-0.20f, 0.20f);
        bool is_crown = (i >= 8);
        float rad = is_crown ? 0.28f : vfx_rand_range(0.65f, 1.15f);
        cap->pos[0] = x + cosf(a) * rad * scale;
        cap->pos[1] = y + (is_crown ? 2.55f : vfx_rand_range(1.75f, 2.25f)) * scale;
        cap->pos[2] = z + sinf(a) * rad * scale;
        cap->vel[0] = cosf(a) * (is_crown ? 0.25f : vfx_rand_range(0.95f, 1.55f)) * scale;
        cap->vel[1] = vfx_rand_range(1.10f, 1.85f) * scale;
        cap->vel[2] = sinf(a) * (is_crown ? 0.25f : vfx_rand_range(0.95f, 1.55f)) * scale;
        cap->drag   = 1.45f;
        cap->scale_start = 0.42f * scale;
        cap->scale_end   = vfx_rand_range(1.25f, 1.70f) * scale;
        cap->delay       = t_boom + 0.16f + vfx_rand_range(0.0f, 0.18f);
        cap->duration    = vfx_rand_range(1.80f, 2.35f);
        cap->extra_w     = 0.30f;
        cap->color_a[0] = 0.90f; cap->color_a[1] = 0.85f; cap->color_a[2] = 0.80f;
        cap->color_b[0] = 0.24f; cap->color_b[1] = 0.23f; cap->color_b[2] = 0.34f;
        cap->intensity  = 1.40f; /* Strong fiery under-glow on mushroom cap underside */
    }

    /* Stage 3c: 360-deg Rolling Ground Dust Collar (14 billowing dust clouds) */
    for (int i = 0; i < 14; ++i) {
        ToonVfxInst* dc = alloc_inst();
        dc->shader_kind = 9;
        dc->geo         = VFX_GEO_SPHERE;
        dc->blend       = VFX_BLEND_SOLID_CEL;
        float a = (float)i * (6.2831853f / 14.0f) + vfx_rand_range(-0.16f, 0.16f);
        dc->pos[0] = x + cosf(a) * 0.55f * scale;
        dc->pos[1] = y + 0.24f * scale;
        dc->pos[2] = z + sinf(a) * 0.55f * scale;
        float out_spd = vfx_rand_range(2.6f, 4.2f) * scale;
        dc->vel[0] = cosf(a) * out_spd;
        dc->vel[1] = vfx_rand_range(0.45f, 0.95f) * scale;
        dc->vel[2] = sinf(a) * out_spd;
        dc->drag   = 2.25f;
        dc->scale_start = 0.28f * scale;
        dc->scale_end   = vfx_rand_range(0.82f, 1.18f) * scale;
        dc->delay       = t_boom + vfx_rand_range(0.04f, 0.14f);
        dc->duration    = vfx_rand_range(1.45f, 1.95f);
        dc->extra_w     = 0.26f;
        dc->color_a[0] = 0.88f; dc->color_a[1] = 0.81f; dc->color_a[2] = 0.72f;
        dc->color_b[0] = 0.35f; dc->color_b[1] = 0.31f; dc->color_b[2] = 0.38f;
        dc->intensity  = 1.05f;
    }

    /* Stage 4: Heavy Ballistic Sparks & Rock Debris Barrage */
    spawn_ballistic_sparks(x, y, z, scale, 22, t_boom, 2.8f, 6.2f);
    spawn_debris_chunks(x, y, z, scale, 14, t_boom, 2.2f, 5.2f);
}

void toon_vfx_trigger(ToonVfxId id, float x, float y, float z, float scale) {
    if (!g_vfx.initialized) return;
    if (scale < 0.1f) scale = 1.0f;

    switch (id) {
    case TOON_VFX_ANTICIPATION_SMALL: {
        ToonVfxInst* a = alloc_inst();
        a->shader_kind = 1;
        a->geo         = VFX_GEO_BILLBOARD;
        a->pos[0] = x; a->pos[1] = y; a->pos[2] = z;
        a->scale_start = 0.85f * scale;
        a->scale_end   = 1.25f * scale;
        a->duration    = 0.42f;
        a->extra_w     = (vfx_rand01() - 0.5f) * 0.35f;
        a->color_a[0] = 1.00f; a->color_a[1] = 0.96f; a->color_a[2] = 0.78f;
        a->color_b[0] = 1.00f; a->color_b[1] = 0.52f; a->color_b[2] = 0.18f;
        a->intensity  = 1.35f;
        break;
    }
    case TOON_VFX_ANTICIPATION_LARGE: {
        ToonVfxInst* a = alloc_inst();
        a->shader_kind = 2;
        a->geo         = VFX_GEO_BILLBOARD;
        a->pos[0] = x; a->pos[1] = y; a->pos[2] = z;
        a->scale_start = 1.80f * scale;
        a->scale_end   = 2.65f * scale;
        a->duration    = 0.78f;
        a->color_a[0] = 1.00f; a->color_a[1] = 0.98f; a->color_a[2] = 0.88f;
        a->color_b[0] = 1.00f; a->color_b[1] = 0.42f; a->color_b[2] = 0.16f;
        a->intensity  = 1.65f;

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
        ToonVfxInst* m = alloc_inst();
        m->shader_kind = 3;
        m->geo         = VFX_GEO_MUZZLE;
        m->pos[0] = x; m->pos[1] = y; m->pos[2] = z;
        m->rot[0] = 0.45f; m->rot[1] = 0.0f; m->rot[2] = vfx_rand01() * 6.2831853f;
        m->scale_start = 0.70f * scale;
        m->scale_end   = 1.25f * scale;
        m->duration    = 0.16f;
        m->color_a[0] = 1.00f; m->color_a[1] = 0.95f; m->color_a[2] = 0.55f;
        m->color_b[0] = 1.00f; m->color_b[1] = 0.28f; m->color_b[2] = 0.06f;
        m->intensity  = 1.55f;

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
        static const float palettes[4][3] = {
            { 1.00f, 0.90f, 0.35f },
            { 0.55f, 0.92f, 1.00f },
            { 1.00f, 0.62f, 0.86f },
            { 0.85f, 1.00f, 0.55f }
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
            s->extra_w = (vfx_rand01() - 0.5f) * 0.6f;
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
    case TOON_VFX_GROUND_EXPLOSION_SMALL:
        spawn_ground_explosion_small(x, y, z, scale);
        break;
    case TOON_VFX_GROUND_EXPLOSION_LARGE:
        spawn_ground_explosion_large(x, y, z, scale);
        break;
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

        if (p->gravity > 0.0f) {
            p->vel[1] -= p->gravity * dt;
        }
        p->pos[0] += p->vel[0] * dt;
        p->pos[1] += p->vel[1] * dt;
        p->pos[2] += p->vel[2] * dt;

        if (p->gravity > 0.0f && p->pos[1] < p->ground_y) {
            p->pos[1] = p->ground_y;
            p->vel[1] = fabsf(p->vel[1]) * 0.32f;
            p->vel[0] *= 0.62f;
            p->vel[2] *= 0.62f;
        }

        p->rot[0] += p->spin[0] * dt;
        p->rot[1] += p->spin[1] * dt;
        p->rot[2] += p->spin[2] * dt;

        float drag_f = expf(-p->drag * dt);
        p->vel[0] *= drag_f;
        if (p->gravity <= 0.0f) p->vel[1] *= drag_f;
        p->vel[2] *= drag_f;
    }
}

static void draw_vfx_pass(const UberUniforms* uber, VfxBlendMode mode, sg_pipeline pip) {
    if (pip.id == SG_INVALID_ID) return;
    bool any = false;
    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        const ToonVfxInst* p = &g_vfx.pool[i];
        if (p->active && p->delay <= 0.0f && p->blend == mode) { any = true; break; }
    }
    if (!any) return;

    sg_apply_pipeline(pip);
    UberUniforms vfx_u = *uber;
    sg_range u_range = { .ptr = &vfx_u, .size = sizeof(vfx_u) };

    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        const ToonVfxInst* p = &g_vfx.pool[i];
        if (!p->active || p->delay > 0.0f || p->blend != mode) continue;

        float t = p->age / (p->duration > 0.001f ? p->duration : 0.001f);
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;

        float ease = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        float cur_scale = p->scale_start + (p->scale_end - p->scale_start) * ease;
        if (p->shader_kind == 4 && p->scale_end < p->scale_start) {
            cur_scale = p->scale_start + (p->scale_end - p->scale_start) * (t * t);
        } else if (p->shader_kind == 11) {
            /* Debris pops in full size and shrinks out cleanly in last 25% */
            float shrink = (t > 0.72f) ? (1.0f - (t - 0.72f) / 0.28f) : 1.0f;
            cur_scale = p->scale_start * shrink;
        }
        if (cur_scale < 0.001f) continue;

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

        vfx_u.play[6][0] = (float)p->shader_kind;
        vfx_u.play[6][1] = t;
        vfx_u.play[6][2] = p->seed;
        vfx_u.play[6][3] = (p->geo == VFX_GEO_BILLBOARD) ? 1.0f : 0.0f;

        vfx_u.play[4][0] = p->color_a[0];
        vfx_u.play[4][1] = p->color_a[1];
        vfx_u.play[4][2] = p->color_a[2];
        vfx_u.play[4][3] = p->extra_w;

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

void toon_vfx_draw(const UberUniforms* uber) {
    if (!g_vfx.initialized) return;
    /* 1) Solid volumetric cel fireballs, billowing smoke, and tumbling debris (depth-write ON) */
    draw_vfx_pass(uber, VFX_BLEND_SOLID_CEL, g_vfx.solid_pip);
    /* 2) Ground scorch / crater decals (alpha blend) */
    draw_vfx_pass(uber, VFX_BLEND_ALPHA_DECAL, g_vfx.alpha_pip);
    /* 3) Additive flashes, shockwaves, blast domes, muzzle flashes & sparks */
    draw_vfx_pass(uber, VFX_BLEND_ADDITIVE, g_vfx.prog.pipeline);
}

void toon_vfx_destroy(void) {
    if (!g_vfx.initialized) return;
    if (g_vfx.solid_pip.id != SG_INVALID_ID) sg_destroy_pipeline(g_vfx.solid_pip);
    if (g_vfx.alpha_pip.id != SG_INVALID_ID) sg_destroy_pipeline(g_vfx.alpha_pip);
    hotreload_destroy(&g_vfx.prog);
    mesh_destroy(&g_vfx.quad_mesh);
    mesh_destroy(&g_vfx.ground_quad_mesh);
    mesh_destroy(&g_vfx.muzzle_mesh);
    mesh_destroy(&g_vfx.sphere_mesh);
    g_vfx.initialized = false;
}