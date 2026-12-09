#include "toon_vfx.h"
#include "sokol_gfx.h"
#include "mesh_primitives.h"
#include "shader_hotreload.h"
#include <cglm/cglm.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define TOON_VFX_MAX_INSTANCES 320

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
                           7=AirRing, 8=Fireball, 9=SmokePlume, 10=GroundScorch, 11=Debris, 12=AirStarburst */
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

#define TOON_VFX_MAX_FX_EVENTS 16

typedef struct {
    bool  active;
    float delay;
    float shake_trauma;
    float impact_dur;
    float world_pos[3];
} VfxFxEvent;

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
    ToonVfxParams params;
    VfxFxEvent fx_events[TOON_VFX_MAX_FX_EVENTS];
    float shake_trauma;
    float shake_clock;
    float impact_age;
    float impact_dur;
    float impact_pos[3];
    bool  click_down_valid;
    float click_down_x;
    float click_down_y;
    uint32_t rng;
} g_vfx = { .rng = 0x9E3779B9u };

static float vfx_rand01(void) {
    g_vfx.rng = g_vfx.rng * 1664525u + 1013904223u;
    return (float)((g_vfx.rng >> 8) & 0x00FFFFFFu) / 16777216.0f;
}

static float vfx_rand_range(float lo, float hi) {
    return lo + (hi - lo) * vfx_rand01();
}

static void vfx_rand_unit_sphere(float out[3]) {
    float z = vfx_rand_range(-1.0f, 1.0f);
    float a = vfx_rand01() * 6.2831853f;
    float r = sqrtf(fmaxf(0.0f, 1.0f - z * z));
    out[0] = r * cosf(a);
    out[1] = z;
    out[2] = r * sinf(a);
}

static void set_rgb(float dst[3], float r, float g, float b) {
    dst[0] = r; dst[1] = g; dst[2] = b;
}

static void copy_rgb(float dst[3], const float src[3], float mul) {
    dst[0] = src[0] * mul; dst[1] = src[1] * mul; dst[2] = src[2] * mul;
}

void toon_vfx_reset_params(void) {
    g_vfx.params.scale             = 1.0f;
    g_vfx.params.speed             = 1.0f;
    g_vfx.params.anticipation_mult = 1.0f;
    g_vfx.params.billow_amp        = 1.0f;
    g_vfx.params.glow_intensity    = 1.0f;
    g_vfx.params.smoke_underglow   = 1.0f;
    g_vfx.params.air_height        = 1.15f;
    set_rgb(g_vfx.params.color_core,  1.00f, 0.94f, 0.42f);
    set_rgb(g_vfx.params.color_flame, 0.98f, 0.30f, 0.08f);
    g_vfx.params.click_to_spawn  = 1;
    g_vfx.params.active_vfx      = TOON_VFX_GROUND_EXPLOSION_LARGE;
    g_vfx.params.shake_strength  = 1.0f;
    g_vfx.params.impact_strength = 1.0f;
    g_vfx.params.impact_style    = 0;
}

ToonVfxParams* toon_vfx_get_params(void) {
    if (g_vfx.params.scale <= 0.001f) {
        toon_vfx_reset_params();
    }
    return &g_vfx.params;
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
    toon_vfx_reset_params();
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
    memset(g_vfx.fx_events, 0, sizeof(g_vfx.fx_events));
    g_vfx.shake_trauma = 0.0f;
    g_vfx.impact_dur   = 0.0f;
}

int toon_vfx_active_count(void) {
    int n = 0;
    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        if (g_vfx.pool[i].active) n++;
    }
    return n;
}

static void schedule_fx_pulse(float delay, float trauma, float impact_dur, float x, float y, float z) {
    if (delay <= 0.001f) {
        g_vfx.shake_trauma = fminf(1.0f, g_vfx.shake_trauma + trauma);
        if (impact_dur > 0.001f && g_vfx.params.impact_strength > 0.01f) {
            g_vfx.impact_age    = 0.0f;
            g_vfx.impact_dur    = impact_dur;
            g_vfx.impact_pos[0] = x;
            g_vfx.impact_pos[1] = y;
            g_vfx.impact_pos[2] = z;
        }
        return;
    }
    for (int i = 0; i < TOON_VFX_MAX_FX_EVENTS; ++i) {
        if (!g_vfx.fx_events[i].active) {
            g_vfx.fx_events[i].active       = true;
            g_vfx.fx_events[i].delay        = delay;
            g_vfx.fx_events[i].shake_trauma = trauma;
            g_vfx.fx_events[i].impact_dur   = impact_dur;
            g_vfx.fx_events[i].world_pos[0] = x;
            g_vfx.fx_events[i].world_pos[1] = y;
            g_vfx.fx_events[i].world_pos[2] = z;
            return;
        }
    }
}

void toon_vfx_trigger_impact_test(float x, float y, float z) {
    schedule_fx_pulse(0.0f, 0.85f, 0.095f, x, y, z);
}

static void spawn_ballistic_sparks(float x, float y, float z, float scale, int count, float delay, float spd_lo, float spd_hi, bool spherical) {
    const ToonVfxParams* vp = &g_vfx.params;
    for (int i = 0; i < count; ++i) {
        ToonVfxInst* sp = alloc_inst();
        sp->shader_kind = 6;
        sp->geo         = VFX_GEO_BILLBOARD;
        sp->blend       = VFX_BLEND_ADDITIVE;
        float spd = vfx_rand_range(spd_lo, spd_hi) * scale;
        if (spherical) {
            float dir[3];
            vfx_rand_unit_sphere(dir);
            sp->pos[0] = x + dir[0] * 0.16f * scale;
            sp->pos[1] = y + dir[1] * 0.16f * scale;
            sp->pos[2] = z + dir[2] * 0.16f * scale;
            sp->vel[0] = dir[0] * spd;
            sp->vel[1] = dir[1] * spd;
            sp->vel[2] = dir[2] * spd;
            sp->gravity = 2.4f;
            sp->drag    = 1.25f;
        } else {
            float ang = vfx_rand01() * 6.2831853f;
            float up  = vfx_rand_range(0.55f, 1.35f) * spd;
            sp->pos[0] = x + cosf(ang) * 0.15f * scale;
            sp->pos[1] = y + 0.18f * scale;
            sp->pos[2] = z + sinf(ang) * 0.15f * scale;
            sp->vel[0] = cosf(ang) * spd;
            sp->vel[1] = up;
            sp->vel[2] = sinf(ang) * spd;
            sp->gravity = 9.8f;
            sp->drag    = 0.85f;
        }
        sp->delay       = delay + vfx_rand_range(0.0f, 0.08f);
        sp->duration    = vfx_rand_range(0.55f, 1.05f);
        sp->scale_start = vfx_rand_range(0.14f, 0.28f) * scale;
        sp->scale_end   = 0.04f * scale;
        sp->extra_w     = vfx_rand_range(-0.6f, 0.6f);
        copy_rgb(sp->color_a, vp->color_core, 1.05f);
        copy_rgb(sp->color_b, vp->color_flame, 1.05f);
        sp->intensity  = 1.55f;
    }
}

static void spawn_debris_chunks(float x, float y, float z, float scale, int count, float delay, float spd_lo, float spd_hi, bool spherical) {
    for (int i = 0; i < count; ++i) {
        ToonVfxInst* d = alloc_inst();
        d->shader_kind = 11;
        d->geo         = VFX_GEO_SPHERE;
        d->blend       = VFX_BLEND_SOLID_CEL;
        float spd = vfx_rand_range(spd_lo, spd_hi) * scale;
        if (spherical) {
            float dir[3];
            vfx_rand_unit_sphere(dir);
            d->pos[0] = x + dir[0] * 0.22f * scale;
            d->pos[1] = y + dir[1] * 0.22f * scale;
            d->pos[2] = z + dir[2] * 0.22f * scale;
            d->vel[0] = dir[0] * spd;
            d->vel[1] = dir[1] * spd + 1.2f * scale;
            d->vel[2] = dir[2] * spd;
            d->gravity = 8.5f;
        } else {
            float ang = vfx_rand01() * 6.2831853f;
            d->pos[0] = x + cosf(ang) * 0.25f * scale;
            d->pos[1] = y + 0.12f * scale;
            d->pos[2] = z + sinf(ang) * 0.25f * scale;
            d->vel[0] = cosf(ang) * spd;
            d->vel[1] = vfx_rand_range(2.8f, 6.2f) * scale;
            d->vel[2] = sinf(ang) * spd;
            d->gravity = 13.5f;
        }
        d->spin[0] = vfx_rand_range(-8.0f, 8.0f);
        d->spin[1] = vfx_rand_range(-8.0f, 8.0f);
        d->spin[2] = vfx_rand_range(-6.0f, 6.0f);
        d->drag        = 0.35f;
        d->delay       = delay + vfx_rand_range(0.0f, 0.05f);
        d->duration    = vfx_rand_range(0.75f, 1.35f);
        float sz       = vfx_rand_range(0.07f, 0.16f) * scale;
        d->scale_start = sz;
        d->scale_end   = sz * 0.85f;
        d->extra_w     = 0.34f;
        set_rgb(d->color_a, 0.44f, 0.35f, 0.28f);
        set_rgb(d->color_b, 0.16f, 0.13f, 0.14f);
        d->intensity  = 1.0f;
    }
}

static void spawn_ground_explosion_small(float x, float y, float z, float scale) {
    const ToonVfxParams* vp = &g_vfx.params;
    const float t_boom = 0.15f * fmaxf(vp->anticipation_mult, 0.0f);

    if (t_boom > 0.01f) {
        ToonVfxInst* ant = alloc_inst();
        ant->shader_kind = 1;
        ant->geo         = VFX_GEO_BILLBOARD;
        ant->pos[0] = x; ant->pos[1] = y + 0.32f * scale; ant->pos[2] = z;
        ant->scale_start = 0.85f * scale;
        ant->scale_end   = 1.35f * scale;
        ant->duration    = t_boom + 0.05f;
        copy_rgb(ant->color_a, vp->color_core, 1.05f);
        copy_rgb(ant->color_b, vp->color_flame, 1.05f);
        ant->intensity   = 1.50f;
    }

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
    copy_rgb(sc->color_a, vp->color_flame, 1.05f);
    set_rgb(sc->color_b, 0.08f, 0.07f, 0.09f);
    sc->intensity  = 1.0f;

    ToonVfxInst* sw = alloc_inst();
    sw->shader_kind = 4;
    sw->geo         = VFX_GEO_GROUND_QUAD;
    sw->pos[0] = x; sw->pos[1] = y + 0.04f; sw->pos[2] = z;
    sw->rot[0] = vfx_rand01() * 6.2831853f;
    sw->scale_start = 0.30f * scale;
    sw->scale_end   = 3.15f * scale;
    sw->delay       = t_boom;
    sw->duration    = 0.44f;
    copy_rgb(sw->color_a, vp->color_core, 1.05f);
    copy_rgb(sw->color_b, vp->color_flame, 1.05f);
    sw->intensity  = 1.45f;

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
    copy_rgb(core->color_a, vp->color_core, 1.05f);
    copy_rgb(core->color_b, vp->color_flame, 1.00f);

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
        copy_rgb(fb->color_a, vp->color_core, 1.02f);
        copy_rgb(fb->color_b, vp->color_flame, 0.96f);
    }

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
        set_rgb(sm->color_a, 0.86f, 0.80f, 0.72f);
        set_rgb(sm->color_b, 0.34f, 0.31f, 0.38f);
        sm->intensity  = 0.85f;
    }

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
        set_rgb(pl->color_a, 0.82f, 0.79f, 0.76f);
        set_rgb(pl->color_b, 0.26f, 0.25f, 0.34f);
        pl->intensity  = 1.0f;
    }

    schedule_fx_pulse(t_boom, 0.52f, 0.045f, x, y + 0.35f * scale, z);
    spawn_ballistic_sparks(x, y, z, scale, 12, t_boom, 1.8f, 4.2f, false);
    spawn_debris_chunks(x, y, z, scale, 6, t_boom, 1.4f, 3.4f, false);
}

static void spawn_ground_explosion_large(float x, float y, float z, float scale) {
    const ToonVfxParams* vp = &g_vfx.params;
    const float t_boom = 0.36f * fmaxf(vp->anticipation_mult, 0.0f);

    if (t_boom > 0.01f) {
        ToonVfxInst* ant = alloc_inst();
        ant->shader_kind = 2;
        ant->geo         = VFX_GEO_BILLBOARD;
        ant->pos[0] = x; ant->pos[1] = y + 0.55f * scale; ant->pos[2] = z;
        ant->scale_start = 1.65f * scale;
        ant->scale_end   = 2.60f * scale;
        ant->duration    = t_boom + 0.06f;
        copy_rgb(ant->color_a, vp->color_core, 1.05f);
        copy_rgb(ant->color_b, vp->color_flame, 1.05f);
        ant->intensity   = 1.75f;

        ToonVfxInst* impl = alloc_inst();
        impl->shader_kind = 4;
        impl->geo         = VFX_GEO_GROUND_QUAD;
        impl->pos[0] = x; impl->pos[1] = y + 0.03f; impl->pos[2] = z;
        impl->scale_start = 3.20f * scale;
        impl->scale_end   = 0.22f * scale;
        impl->duration    = t_boom;
        copy_rgb(impl->color_a, vp->color_core, 1.00f);
        copy_rgb(impl->color_b, vp->color_flame, 1.00f);
        impl->intensity   = 1.15f;
    }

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
    copy_rgb(sc->color_a, vp->color_flame, 1.15f);
    set_rgb(sc->color_b, 0.06f, 0.05f, 0.08f);
    sc->intensity  = 1.25f;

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
        copy_rgb(sw->color_a, vp->color_core, 1.05f);
        copy_rgb(sw->color_b, vp->color_flame, 1.05f);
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
    copy_rgb(dome->color_a, vp->color_core, 1.05f);
    copy_rgb(dome->color_b, vp->color_flame, 1.00f);
    dome->intensity  = 1.35f;

    ToonVfxInst* flash = alloc_inst();
    flash->shader_kind = 12;
    flash->geo         = VFX_GEO_BILLBOARD;
    flash->pos[0] = x; flash->pos[1] = y + 0.65f * scale; flash->pos[2] = z;
    flash->scale_start = 1.40f * scale;
    flash->scale_end   = 2.65f * scale;
    flash->delay       = t_boom;
    flash->duration    = 0.24f;
    copy_rgb(flash->color_a, vp->color_core, 1.10f);
    copy_rgb(flash->color_b, vp->color_flame, 1.05f);
    flash->intensity  = 1.75f;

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
    copy_rgb(core->color_a, vp->color_core, 1.08f);
    copy_rgb(core->color_b, vp->color_flame, 1.00f);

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
        copy_rgb(fb->color_a, vp->color_core, 1.06f);
        copy_rgb(fb->color_b, vp->color_flame, 0.98f);
    }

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
            copy_rgb(st->color_a, vp->color_core, 1.04f);
            copy_rgb(st->color_b, vp->color_flame, 0.95f);
        } else {
            set_rgb(st->color_a, 0.86f, 0.80f, 0.76f);
            set_rgb(st->color_b, 0.25f, 0.23f, 0.33f);
            st->intensity  = 1.35f;
        }
    }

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
        set_rgb(cap->color_a, 0.90f, 0.85f, 0.80f);
        set_rgb(cap->color_b, 0.24f, 0.23f, 0.34f);
        cap->intensity  = 1.40f;
    }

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
        set_rgb(dc->color_a, 0.88f, 0.81f, 0.72f);
        set_rgb(dc->color_b, 0.35f, 0.31f, 0.38f);
        dc->intensity  = 1.05f;
    }

    if (t_boom > 0.05f) schedule_fx_pulse(0.0f, 0.16f, 0.0f, x, y + 0.55f * scale, z);
    schedule_fx_pulse(t_boom, 1.00f, 0.095f, x, y + 0.65f * scale, z);
    spawn_ballistic_sparks(x, y, z, scale, 22, t_boom, 2.8f, 6.2f, false);
    spawn_debris_chunks(x, y, z, scale, 14, t_boom, 2.2f, 5.2f, false);
}

/* --- PHASE 3: SMALL AIR EXPLOSION (360-deg Mid-Air Detonation) --- */
static void spawn_air_explosion_small(float x, float y, float z, float scale) {
    const ToonVfxParams* vp = &g_vfx.params;
    const float t_boom = 0.14f * fmaxf(vp->anticipation_mult, 0.0f);

    /* Stage 0: Snappy Mid-Air Pre-Explosion Pinch */
    if (t_boom > 0.01f) {
        ToonVfxInst* ant = alloc_inst();
        ant->shader_kind = 1;
        ant->geo         = VFX_GEO_BILLBOARD;
        ant->pos[0] = x; ant->pos[1] = y; ant->pos[2] = z;
        ant->scale_start = 0.85f * scale;
        ant->scale_end   = 1.35f * scale;
        ant->duration    = t_boom + 0.05f;
        copy_rgb(ant->color_a, vp->color_core, 1.05f);
        copy_rgb(ant->color_b, vp->color_flame, 1.05f);
        ant->intensity   = 1.55f;
    }

    /* Stage 1a: Anime Spiked Starburst Core Flash */
    ToonVfxInst* sb = alloc_inst();
    sb->shader_kind = 12;
    sb->geo         = VFX_GEO_BILLBOARD;
    sb->pos[0] = x; sb->pos[1] = y; sb->pos[2] = z;
    sb->scale_start = 0.55f * scale;
    sb->scale_end   = 1.85f * scale;
    sb->delay       = t_boom;
    sb->duration    = 0.24f;
    sb->extra_w     = vfx_rand01() * 6.2831853f;
    copy_rgb(sb->color_a, vp->color_core, 1.15f);
    copy_rgb(sb->color_b, vp->color_flame, 1.05f);
    sb->intensity   = 1.65f;

    /* Stage 1b: Spherical Air Shockwave Dome + Tilted Equatorial Ring */
    ToonVfxInst* dome = alloc_inst();
    dome->shader_kind = 5;
    dome->geo         = VFX_GEO_SPHERE;
    dome->pos[0] = x; dome->pos[1] = y; dome->pos[2] = z;
    dome->scale_start = 0.22f * scale;
    dome->scale_end   = 2.15f * scale;
    dome->delay       = t_boom;
    dome->duration    = 0.42f;
    copy_rgb(dome->color_a, vp->color_core, 1.05f);
    copy_rgb(dome->color_b, vp->color_flame, 1.00f);
    dome->intensity  = 1.35f;

    ToonVfxInst* ring = alloc_inst();
    ring->shader_kind = 7;
    ring->geo         = VFX_GEO_GROUND_QUAD;
    ring->pos[0] = x; ring->pos[1] = y; ring->pos[2] = z;
    ring->rot[0] = vfx_rand_range(-1.5f, 1.5f);
    ring->rot[1] = vfx_rand_range(-0.65f, 0.65f);
    ring->rot[2] = vfx_rand_range(-0.45f, 0.45f);
    ring->scale_start = 0.28f * scale;
    ring->scale_end   = 2.75f * scale;
    ring->delay       = t_boom;
    ring->duration    = 0.40f;
    copy_rgb(ring->color_a, vp->color_core, 1.08f);
    copy_rgb(ring->color_b, vp->color_flame, 1.00f);
    ring->intensity  = 1.40f;

    /* Stage 2: 360-deg Spherical Cel Fireball Core + 4 Boiling Lobes */
    ToonVfxInst* core = alloc_inst();
    core->shader_kind = 8;
    core->geo         = VFX_GEO_SPHERE;
    core->blend       = VFX_BLEND_SOLID_CEL;
    core->pos[0] = x; core->pos[1] = y; core->pos[2] = z;
    core->drag   = 2.2f;
    core->scale_start = 0.22f * scale;
    core->scale_end   = 0.88f * scale;
    core->delay       = t_boom;
    core->duration    = 0.56f;
    core->extra_w     = 0.28f;
    copy_rgb(core->color_a, vp->color_core, 1.08f);
    copy_rgb(core->color_b, vp->color_flame, 1.00f);

    for (int i = 0; i < 4; ++i) {
        ToonVfxInst* fb = alloc_inst();
        fb->shader_kind = 8;
        fb->geo         = VFX_GEO_SPHERE;
        fb->blend       = VFX_BLEND_SOLID_CEL;
        float dir[3];
        vfx_rand_unit_sphere(dir);
        fb->pos[0] = x + dir[0] * 0.20f * scale;
        fb->pos[1] = y + dir[1] * 0.20f * scale;
        fb->pos[2] = z + dir[2] * 0.20f * scale;
        float spd  = vfx_rand_range(0.85f, 1.45f) * scale;
        fb->vel[0] = dir[0] * spd;
        fb->vel[1] = dir[1] * spd;
        fb->vel[2] = dir[2] * spd;
        fb->drag   = 2.6f;
        fb->scale_start = 0.18f * scale;
        fb->scale_end   = vfx_rand_range(0.54f, 0.76f) * scale;
        fb->delay       = t_boom + vfx_rand_range(0.01f, 0.05f);
        fb->duration    = vfx_rand_range(0.48f, 0.64f);
        fb->extra_w     = 0.30f;
        copy_rgb(fb->color_a, vp->color_core, 1.05f);
        copy_rgb(fb->color_b, vp->color_flame, 0.96f);
    }

    /* Stage 3: 360-deg Floating Anime Smoke Sphere (7 weightless billowing puffs) */
    for (int i = 0; i < 7; ++i) {
        ToonVfxInst* sm = alloc_inst();
        sm->shader_kind = 9;
        sm->geo         = VFX_GEO_SPHERE;
        sm->blend       = VFX_BLEND_SOLID_CEL;
        float dir[3];
        vfx_rand_unit_sphere(dir);
        sm->pos[0] = x + dir[0] * 0.26f * scale;
        sm->pos[1] = y + dir[1] * 0.26f * scale;
        sm->pos[2] = z + dir[2] * 0.26f * scale;
        float spd  = vfx_rand_range(1.10f, 1.85f) * scale;
        sm->vel[0] = dir[0] * spd;
        sm->vel[1] = dir[1] * spd + 0.28f * scale;
        sm->vel[2] = dir[2] * spd;
        sm->drag   = 2.3f;
        sm->scale_start = 0.22f * scale;
        sm->scale_end   = vfx_rand_range(0.58f, 0.84f) * scale;
        sm->delay       = t_boom + vfx_rand_range(0.06f, 0.15f);
        sm->duration    = vfx_rand_range(0.88f, 1.18f);
        sm->extra_w     = 0.28f;
        set_rgb(sm->color_a, 0.88f, 0.86f, 0.84f);
        set_rgb(sm->color_b, 0.28f, 0.27f, 0.38f);
        sm->intensity  = 1.15f;
    }

    /* Stage 4: 360-deg Radiating Mid-Air Sparks */
    schedule_fx_pulse(t_boom, 0.48f, 0.045f, x, y, z);
    spawn_ballistic_sparks(x, y, z, scale, 14, t_boom, 2.2f, 4.6f, true);
}

/* --- PHASE 3: LARGE AIR EXPLOSION (Massive Boss-Tier 360-deg Sakuga Burst) --- */
static void spawn_air_explosion_large(float x, float y, float z, float scale) {
    const ToonVfxParams* vp = &g_vfx.params;
    const float t_boom = 0.36f * fmaxf(vp->anticipation_mult, 0.0f);

    /* Stage 0: Dramatic Mid-Air Anticipation Flare + Imploding Air Pressure Sphere */
    if (t_boom > 0.01f) {
        ToonVfxInst* ant = alloc_inst();
        ant->shader_kind = 2;
        ant->geo         = VFX_GEO_BILLBOARD;
        ant->pos[0] = x; ant->pos[1] = y; ant->pos[2] = z;
        ant->scale_start = 1.75f * scale;
        ant->scale_end   = 2.75f * scale;
        ant->duration    = t_boom + 0.06f;
        copy_rgb(ant->color_a, vp->color_core, 1.10f);
        copy_rgb(ant->color_b, vp->color_flame, 1.05f);
        ant->intensity   = 1.80f;

        /* Imploding air pressure sphere sucks inward to zero right before detonation */
        ToonVfxInst* imp_dome = alloc_inst();
        imp_dome->shader_kind = 5;
        imp_dome->geo         = VFX_GEO_SPHERE;
        imp_dome->pos[0] = x; imp_dome->pos[1] = y; imp_dome->pos[2] = z;
        imp_dome->scale_start = 2.65f * scale;
        imp_dome->scale_end   = 0.18f * scale;
        imp_dome->duration    = t_boom;
        copy_rgb(imp_dome->color_a, vp->color_core, 1.00f);
        copy_rgb(imp_dome->color_b, vp->color_flame, 0.95f);
        imp_dome->intensity   = 1.05f;
    }

    /* Stage 1a: Blinding Multi-Spike Anime Starburst Core */
    ToonVfxInst* sb = alloc_inst();
    sb->shader_kind = 12;
    sb->geo         = VFX_GEO_BILLBOARD;
    sb->pos[0] = x; sb->pos[1] = y; sb->pos[2] = z;
    sb->scale_start = 1.10f * scale;
    sb->scale_end   = 3.45f * scale;
    sb->delay       = t_boom;
    sb->duration    = 0.34f;
    sb->extra_w     = vfx_rand01() * 6.2831853f;
    copy_rgb(sb->color_a, vp->color_core, 1.20f);
    copy_rgb(sb->color_b, vp->color_flame, 1.10f);
    sb->intensity   = 1.85f;

    /* Stage 1b: Dual Expanding Spherical Air Shockwaves (inner hot + outer crisp white/cyan shell) */
    for (int d = 0; d < 2; ++d) {
        ToonVfxInst* dome = alloc_inst();
        dome->shader_kind = 5;
        dome->geo         = VFX_GEO_SPHERE;
        dome->pos[0] = x; dome->pos[1] = y; dome->pos[2] = z;
        dome->scale_start = 0.35f * scale;
        dome->scale_end   = (d == 0 ? 4.40f : 3.25f) * scale;
        dome->delay       = t_boom + (float)d * 0.06f;
        dome->duration    = (d == 0) ? 0.62f : 0.52f;
        if (d == 0) {
            set_rgb(dome->color_a, 0.96f, 0.98f, 1.00f);
            copy_rgb(dome->color_b, vp->color_core, 1.00f);
        } else {
            copy_rgb(dome->color_a, vp->color_core, 1.10f);
            copy_rgb(dome->color_b, vp->color_flame, 1.05f);
        }
        dome->intensity = (d == 0) ? 1.55f : 1.25f;
    }

    /* Stage 1c: 3 Crossed Tilted Equatorial Shock Rings slicing in 3D */
    static const float ring_tilts[3][3] = {
        {  0.25f,  0.35f,  0.12f },
        { -1.10f, -0.58f,  0.42f },
        {  1.65f,  0.82f, -0.52f }
    };
    for (int r = 0; r < 3; ++r) {
        ToonVfxInst* ring = alloc_inst();
        ring->shader_kind = 7;
        ring->geo         = VFX_GEO_GROUND_QUAD;
        ring->pos[0] = x; ring->pos[1] = y; ring->pos[2] = z;
        ring->rot[0] = ring_tilts[r][0];
        ring->rot[1] = ring_tilts[r][1];
        ring->rot[2] = ring_tilts[r][2];
        ring->scale_start = 0.40f * scale;
        ring->scale_end   = (r == 0 ? 5.60f : (r == 1 ? 4.70f : 3.95f)) * scale;
        ring->delay       = t_boom + (float)r * 0.045f;
        ring->duration    = 0.56f + (float)r * 0.06f;
        copy_rgb(ring->color_a, vp->color_core, 1.10f);
        copy_rgb(ring->color_b, vp->color_flame, 1.05f);
        ring->intensity  = (r == 0) ? 1.65f : 1.25f;
    }

    /* Stage 2: Massive 360-deg Cel Fireball Core + 8 Boiling Spherical Lobes */
    ToonVfxInst* core = alloc_inst();
    core->shader_kind = 8;
    core->geo         = VFX_GEO_SPHERE;
    core->blend       = VFX_BLEND_SOLID_CEL;
    core->pos[0] = x; core->pos[1] = y; core->pos[2] = z;
    core->drag   = 1.6f;
    core->scale_start = 0.42f * scale;
    core->scale_end   = 1.72f * scale;
    core->delay       = t_boom;
    core->duration    = 1.02f;
    core->extra_w     = 0.32f;
    copy_rgb(core->color_a, vp->color_core, 1.10f);
    copy_rgb(core->color_b, vp->color_flame, 1.00f);

    /* Deterministic golden-spiral spherical distribution for even, lush anime volume */
    for (int i = 0; i < 8; ++i) {
        ToonVfxInst* fb = alloc_inst();
        fb->shader_kind = 8;
        fb->geo         = VFX_GEO_SPHERE;
        fb->blend       = VFX_BLEND_SOLID_CEL;
        float fy  = 1.0f - (2.0f * ((float)i + 0.5f) / 8.0f);
        float rad = sqrtf(fmaxf(0.0f, 1.0f - fy * fy));
        float th  = (float)i * 2.3999632f + vfx_rand_range(-0.25f, 0.25f);
        float dx  = cosf(th) * rad, dy = fy, dz = sinf(th) * rad;
        fb->pos[0] = x + dx * 0.42f * scale;
        fb->pos[1] = y + dy * 0.42f * scale;
        fb->pos[2] = z + dz * 0.42f * scale;
        float spd  = vfx_rand_range(1.45f, 2.35f) * scale;
        fb->vel[0] = dx * spd;
        fb->vel[1] = dy * spd;
        fb->vel[2] = dz * spd;
        fb->drag   = 2.0f;
        fb->scale_start = 0.34f * scale;
        fb->scale_end   = vfx_rand_range(1.05f, 1.42f) * scale;
        fb->delay       = t_boom + vfx_rand_range(0.01f, 0.08f);
        fb->duration    = vfx_rand_range(0.86f, 1.16f);
        fb->extra_w     = 0.32f;
        copy_rgb(fb->color_a, vp->color_core, 1.06f);
        copy_rgb(fb->color_b, vp->color_flame, 0.98f);
    }

    /* Stage 3: 14 Huge 360-deg Billowing Mid-Air Smoke Clouds with Fiery Inner Glow */
    for (int i = 0; i < 14; ++i) {
        ToonVfxInst* sm = alloc_inst();
        sm->shader_kind = 9;
        sm->geo         = VFX_GEO_SPHERE;
        sm->blend       = VFX_BLEND_SOLID_CEL;
        float fy  = 1.0f - (2.0f * ((float)i + 0.5f) / 14.0f);
        float rad = sqrtf(fmaxf(0.0f, 1.0f - fy * fy));
        float th  = (float)i * 2.3999632f + vfx_rand_range(-0.22f, 0.22f);
        float dx  = cosf(th) * rad, dy = fy, dz = sinf(th) * rad;
        sm->pos[0] = x + dx * 0.58f * scale;
        sm->pos[1] = y + dy * 0.58f * scale;
        sm->pos[2] = z + dz * 0.58f * scale;
        float spd  = vfx_rand_range(1.90f, 3.10f) * scale;
        sm->vel[0] = dx * spd;
        sm->vel[1] = dy * spd + 0.42f * scale;
        sm->vel[2] = dz * spd;
        sm->drag   = 1.75f;
        sm->scale_start = 0.42f * scale;
        sm->scale_end   = vfx_rand_range(1.18f, 1.65f) * scale;
        sm->delay       = t_boom + vfx_rand_range(0.08f, 0.24f);
        sm->duration    = vfx_rand_range(1.55f, 2.15f);
        sm->extra_w     = 0.30f;
        set_rgb(sm->color_a, 0.90f, 0.87f, 0.84f);
        set_rgb(sm->color_b, 0.24f, 0.23f, 0.36f);
        sm->intensity  = 1.50f;
    }

    /* Stage 4: 360-deg Spark Storm & Tumbling Shrapnel */
    if (t_boom > 0.05f) schedule_fx_pulse(0.0f, 0.16f, 0.0f, x, y, z);
    schedule_fx_pulse(t_boom, 0.98f, 0.095f, x, y, z);
    spawn_ballistic_sparks(x, y, z, scale, 26, t_boom, 3.0f, 6.8f, true);
    spawn_debris_chunks(x, y, z, scale, 10, t_boom, 2.4f, 5.4f, true);
}

void toon_vfx_trigger(ToonVfxId id, float x, float y, float z, float scale) {
    if (!g_vfx.initialized) return;
    const ToonVfxParams* vp = &g_vfx.params;
    if (scale < 0.1f) scale = vp->scale;

    switch (id) {
    case TOON_VFX_ANTICIPATION_SMALL: {
        ToonVfxInst* a = alloc_inst();
        a->shader_kind = 1;
        a->geo         = VFX_GEO_BILLBOARD;
        a->pos[0] = x; a->pos[1] = y; a->pos[2] = z;
        a->scale_start = 0.85f * scale;
        a->scale_end   = 1.25f * scale;
        a->duration    = 0.42f * fmaxf(vp->anticipation_mult, 0.2f);
        a->extra_w     = (vfx_rand01() - 0.5f) * 0.35f;
        copy_rgb(a->color_a, vp->color_core, 1.05f);
        copy_rgb(a->color_b, vp->color_flame, 1.05f);
        a->intensity   = 1.35f;
        break;
    }
    case TOON_VFX_ANTICIPATION_LARGE: {
        float dur = 0.78f * fmaxf(vp->anticipation_mult, 0.2f);
        ToonVfxInst* a = alloc_inst();
        a->shader_kind = 2;
        a->geo         = VFX_GEO_BILLBOARD;
        a->pos[0] = x; a->pos[1] = y; a->pos[2] = z;
        a->scale_start = 1.80f * scale;
        a->scale_end   = 2.65f * scale;
        a->duration    = dur;
        copy_rgb(a->color_a, vp->color_core, 1.05f);
        copy_rgb(a->color_b, vp->color_flame, 1.05f);
        a->intensity   = 1.65f;

        ToonVfxInst* g = alloc_inst();
        g->shader_kind = 4;
        g->geo         = VFX_GEO_GROUND_QUAD;
        g->pos[0] = x; g->pos[1] = -0.96f; g->pos[2] = z;
        g->scale_start = 2.60f * scale;
        g->scale_end   = 0.25f * scale;
        g->duration    = dur * 0.92f;
        copy_rgb(g->color_a, vp->color_core, 1.00f);
        copy_rgb(g->color_b, vp->color_flame, 1.00f);
        g->intensity   = 1.10f;
        break;
    }
    case TOON_VFX_MUZZLE_FLASH: {
        schedule_fx_pulse(0.0f, 0.22f, 0.0f, x, y, z);
        ToonVfxInst* m = alloc_inst();
        m->shader_kind = 3;
        m->geo         = VFX_GEO_MUZZLE;
        m->pos[0] = x; m->pos[1] = y; m->pos[2] = z;
        m->rot[0] = 0.45f; m->rot[1] = 0.0f; m->rot[2] = vfx_rand01() * 6.2831853f;
        m->scale_start = 0.70f * scale;
        m->scale_end   = 1.25f * scale;
        m->duration    = 0.16f;
        copy_rgb(m->color_a, vp->color_core, 1.05f);
        copy_rgb(m->color_b, vp->color_flame, 1.05f);
        m->intensity   = 1.55f;

        ToonVfxInst* f = alloc_inst();
        f->shader_kind = 1;
        f->geo         = VFX_GEO_BILLBOARD;
        f->pos[0] = x; f->pos[1] = y; f->pos[2] = z;
        f->scale_start = 0.75f * scale;
        f->scale_end   = 0.25f * scale;
        f->duration    = 0.13f;
        copy_rgb(f->color_a, vp->color_core, 1.05f);
        copy_rgb(f->color_b, vp->color_flame, 1.05f);
        f->intensity   = 1.35f;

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
            copy_rgb(sp->color_a, vp->color_core, 1.05f);
            copy_rgb(sp->color_b, vp->color_flame, 1.05f);
            sp->intensity   = 1.40f;
        }
        break;
    }
    case TOON_VFX_GROUND_SHOCKWAVE: {
        schedule_fx_pulse(0.0f, 0.42f, 0.032f, x, y + 0.1f, z);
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
            copy_rgb(g->color_a, vp->color_core, 1.05f);
            copy_rgb(g->color_b, vp->color_flame, 1.00f);
            g->intensity  = (r == 0) ? 1.45f : 1.05f;
        }
        break;
    }
    case TOON_VFX_AIR_SHOCKWAVE: {
        schedule_fx_pulse(0.0f, 0.40f, 0.032f, x, y, z);
        ToonVfxInst* d = alloc_inst();
        d->shader_kind = 5;
        d->geo         = VFX_GEO_SPHERE;
        d->pos[0] = x; d->pos[1] = y; d->pos[2] = z;
        d->scale_start = 0.22f * scale;
        d->scale_end   = 2.65f * scale;
        d->duration    = 0.52f;
        set_rgb(d->color_a, 0.92f, 0.98f, 1.00f);
        set_rgb(d->color_b, 0.36f, 0.78f, 1.00f);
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
            set_rgb(ring->color_a, 1.00f, 0.98f, 0.92f);
            set_rgb(ring->color_b, 0.45f, 0.84f, 1.00f);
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
            set_rgb(s->color_a, 1.00f, 1.00f, 0.95f);
            set_rgb(s->color_b, palettes[pal][0], palettes[pal][1], palettes[pal][2]);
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
    case TOON_VFX_AIR_EXPLOSION_SMALL:
        spawn_air_explosion_small(x, y, z, scale);
        break;
    case TOON_VFX_AIR_EXPLOSION_LARGE:
        spawn_air_explosion_large(x, y, z, scale);
        break;
    default: break;
    }
}

void toon_vfx_update(float dt) {
    if (!g_vfx.initialized) return;
    if (dt <= 0.0f) return;
    float raw_dt = (dt > 0.1f) ? 0.1f : dt;
    g_vfx.shake_clock += raw_dt;
    if (g_vfx.shake_trauma > 0.0f) {
        g_vfx.shake_trauma = fmaxf(0.0f, g_vfx.shake_trauma - raw_dt * 1.95f);
    }
    if (g_vfx.impact_dur > 0.0f) {
        g_vfx.impact_age += raw_dt;
        if (g_vfx.impact_age >= g_vfx.impact_dur) {
            g_vfx.impact_dur = 0.0f;
            g_vfx.impact_age = 0.0f;
        }
    }
    float spd = g_vfx.params.speed;
    if (spd < 0.05f) spd = 0.05f;
    if (spd > 3.0f)  spd = 3.0f;
    dt *= spd;
    if (dt > 0.1f) dt = 0.1f;

    for (int i = 0; i < TOON_VFX_MAX_FX_EVENTS; ++i) {
        VfxFxEvent* ev = &g_vfx.fx_events[i];
        if (!ev->active) continue;
        ev->delay -= dt;
        if (ev->delay <= 0.0f) {
            ev->active = false;
            schedule_fx_pulse(0.0f, ev->shake_trauma, ev->impact_dur, ev->world_pos[0], ev->world_pos[1], ev->world_pos[2]);
        }
    }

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

    const ToonVfxParams* vp = &g_vfx.params;
    sg_apply_pipeline(pip);
    UberUniforms vfx_u = *uber;
    sg_range u_range = { .ptr = &vfx_u, .size = sizeof(vfx_u) };

    /* Pass live flame accent tint in play[2] so smoke under-glow & debris rims follow UI theme */
    vfx_u.play[2][0] = vp->color_flame[0];
    vfx_u.play[2][1] = vp->color_flame[1];
    vfx_u.play[2][2] = vp->color_flame[2];
    vfx_u.play[2][3] = vp->smoke_underglow;

    for (int i = 0; i < TOON_VFX_MAX_INSTANCES; ++i) {
        const ToonVfxInst* p = &g_vfx.pool[i];
        if (!p->active || p->delay > 0.0f || p->blend != mode) continue;

        float t = p->age / (p->duration > 0.001f ? p->duration : 0.001f);
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;

        float ease = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        float cur_scale = p->scale_start + (p->scale_end - p->scale_start) * ease;
        if ((p->shader_kind == 4 || p->shader_kind == 5) && p->scale_end < p->scale_start) {
            /* Imploding ground ring or air pressure dome accelerates inward */
            cur_scale = p->scale_start + (p->scale_end - p->scale_start) * (t * t);
        } else if (p->shader_kind == 11) {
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

        bool is_volumetric = (p->shader_kind == 8 || p->shader_kind == 9 || p->shader_kind == 11);
        float eff_extra    = is_volumetric ? (p->extra_w * vp->billow_amp) : p->extra_w;
        float eff_inten    = (p->shader_kind == 9)
                             ? (p->intensity * vp->smoke_underglow)
                             : ((mode == VFX_BLEND_ADDITIVE) ? (p->intensity * vp->glow_intensity) : p->intensity);

        vfx_u.play[6][0] = (float)p->shader_kind;
        vfx_u.play[6][1] = t;
        vfx_u.play[6][2] = p->seed;
        vfx_u.play[6][3] = (p->geo == VFX_GEO_BILLBOARD) ? 1.0f : 0.0f;

        vfx_u.play[4][0] = p->color_a[0];
        vfx_u.play[4][1] = p->color_a[1];
        vfx_u.play[4][2] = p->color_a[2];
        vfx_u.play[4][3] = eff_extra;

        vfx_u.play[3][0] = p->color_b[0];
        vfx_u.play[3][1] = p->color_b[1];
        vfx_u.play[3][2] = p->color_b[2];
        vfx_u.play[3][3] = eff_inten;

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
    draw_vfx_pass(uber, VFX_BLEND_SOLID_CEL, g_vfx.solid_pip);
    draw_vfx_pass(uber, VFX_BLEND_ALPHA_DECAL, g_vfx.alpha_pip);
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

static bool is_ground_vfx_id(int id) {
    return id == TOON_VFX_GROUND_EXPLOSION_SMALL
        || id == TOON_VFX_GROUND_EXPLOSION_LARGE
        || id == TOON_VFX_GROUND_SHOCKWAVE;
}

void toon_vfx_handle_mouse_event(const sapp_event* ev, const UberUniforms* uber, bool ui_wants_mouse) {
    if (!g_vfx.initialized || !ev || !uber) return;
    if (ui_wants_mouse) {
        g_vfx.click_down_valid = false;
        return;
    }
    if (ev->type == SAPP_EVENTTYPE_MOUSE_DOWN && ev->mouse_button == SAPP_MOUSEBUTTON_LEFT) {
        g_vfx.click_down_valid = true;
        g_vfx.click_down_x     = ev->mouse_x;
        g_vfx.click_down_y     = ev->mouse_y;
        return;
    }
    if (ev->type == SAPP_EVENTTYPE_MOUSE_UP && ev->mouse_button == SAPP_MOUSEBUTTON_LEFT) {
        if (!g_vfx.click_down_valid) return;
        g_vfx.click_down_valid = false;

        const ToonVfxParams* vp = &g_vfx.params;
        bool shift_held = (ev->modifiers & SAPP_MODIFIER_SHIFT) != 0;
        if (!vp->click_to_spawn && !shift_held) return;

        float dx = ev->mouse_x - g_vfx.click_down_x;
        float dy = ev->mouse_y - g_vfx.click_down_y;
        if ((dx * dx + dy * dy) > 36.0f) return;

        float w = sapp_widthf();
        float h = sapp_heightf();
        if (w < 1.0f || h < 1.0f) return;

        float ndc_x = (ev->mouse_x / w) * 2.0f - 1.0f;
        float ndc_y = 1.0f - (ev->mouse_y / h) * 2.0f;

        mat4 inv_vp;
        memcpy(inv_vp, uber->inv_view_proj, sizeof(mat4));
        vec4 p_near = { ndc_x, ndc_y, -1.0f, 1.0f };
        vec4 p_far  = { ndc_x, ndc_y,  1.0f, 1.0f };
        glm_mat4_mulv(inv_vp, p_near, p_near);
        glm_mat4_mulv(inv_vp, p_far,  p_far);
        if (fabsf(p_near[3]) < 1e-6f || fabsf(p_far[3]) < 1e-6f) return;

        vec3 ro = { p_near[0] / p_near[3], p_near[1] / p_near[3], p_near[2] / p_near[3] };
        vec3 rf = { p_far[0]  / p_far[3],  p_far[1]  / p_far[3],  p_far[2]  / p_far[3]  };
        vec3 rd;
        glm_vec3_sub(rf, ro, rd);
        glm_vec3_normalize(rd);

        const float ground_y = -0.98f;
        bool  hit_ground = false;
        float t_hit      = 0.0f;
        if (rd[1] < -0.015f) {
            t_hit = (ground_y - ro[1]) / rd[1];
            if (t_hit > 0.25f && t_hit < 35.0f) hit_ground = true;
        }

        int id = vp->active_vfx;
        if (id <= TOON_VFX_NONE || id >= TOON_VFX_COUNT) id = TOON_VFX_GROUND_EXPLOSION_LARGE;

        float sx = 0.0f, sy = ground_y, sz = 0.0f;
        if (is_ground_vfx_id(id)) {
            if (!hit_ground) return;
            if (t_hit > 18.0f) t_hit = 18.0f;
            sx = ro[0] + rd[0] * t_hit;
            sy = (id == TOON_VFX_GROUND_SHOCKWAVE) ? -0.95f : ground_y;
            sz = ro[2] + rd[2] * t_hit;
            float rad = hypotf(sx, sz);
            if (rad > 14.0f) { sx *= (14.0f / rad); sz *= (14.0f / rad); }
        } else {
            if (hit_ground && t_hit < 13.5f) {
                sx = ro[0] + rd[0] * t_hit;
                sz = ro[2] + rd[2] * t_hit;
                sy = (id == TOON_VFX_AIR_EXPLOSION_SMALL || id == TOON_VFX_AIR_EXPLOSION_LARGE || id == TOON_VFX_AIR_SHOCKWAVE)
                     ? vp->air_height : 0.25f;
            } else {
                float sky_dist = 8.2f;
                sx = ro[0] + rd[0] * sky_dist;
                sy = fmaxf(ro[1] + rd[1] * sky_dist, -0.15f);
                sz = ro[2] + rd[2] * sky_dist;
            }
        }

        toon_vfx_trigger((ToonVfxId)id, sx, sy, sz, vp->scale);
    }
}

void toon_vfx_apply_camera_shake(UberUniforms* uber) {
    if (!g_vfx.initialized || !uber) return;
    float tr  = g_vfx.shake_trauma;
    float str = g_vfx.params.shake_strength;
    if (tr <= 0.001f || str <= 0.001f) return;

    float shake = tr * tr * str;
    float t     = g_vfx.shake_clock;

    float ox   = (sinf(t * 59.0f) * 0.65f + cosf(t * 97.0f + 1.3f) * 0.35f) * 0.26f * shake;
    float oy   = (cosf(t * 67.0f + 0.7f) * 0.65f + sinf(t * 113.0f) * 0.35f) * 0.22f * shake;
    float roll = (sinf(t * 47.0f + 2.1f) * 0.60f + cosf(t * 83.0f) * 0.40f) * 0.055f * shake;

    mat4 view, proj, shake_m, shaken_view, shaken_vp, shaken_inv_vp;
    memcpy(view, uber->view, sizeof(mat4));
    memcpy(proj, uber->proj, sizeof(mat4));

    glm_mat4_identity(shake_m);
    glm_translate(shake_m, (vec3){ ox, oy, 0.0f });
    glm_rotate_z(shake_m, roll, shake_m);

    glm_mat4_mul(shake_m, view, shaken_view);
    glm_mat4_mul(proj, shaken_view, shaken_vp);
    glm_mat4_inv(shaken_vp, shaken_inv_vp);

    memcpy(uber->view,          shaken_view,   sizeof(mat4));
    memcpy(uber->view_proj,     shaken_vp,     sizeof(mat4));
    memcpy(uber->inv_view_proj, shaken_inv_vp, sizeof(mat4));
}

void toon_vfx_fill_post_uniforms(UberUniforms* uber) {
    if (!uber) return;
    uber->play[6][0] = 0.0f;
    uber->play[6][1] = 0.0f;
    uber->play[6][2] = 0.5f;
    uber->play[6][3] = 0.5f;

    if (!g_vfx.initialized || g_vfx.impact_dur <= 0.001f || g_vfx.params.impact_strength <= 0.01f) {
        return;
    }

    float phase = g_vfx.impact_age / g_vfx.impact_dur;
    if (phase < 0.0f) phase = 0.0f;
    if (phase > 0.995f) phase = 0.995f;

    float env = (phase < 0.80f) ? 1.0f : (1.0f - (phase - 0.80f) / 0.20f);
    float amt = env * g_vfx.params.impact_strength;

    float su = 0.5f, sv = 0.5f;
    mat4 vp;
    memcpy(vp, uber->view_proj, sizeof(mat4));
    vec4 wp = { g_vfx.impact_pos[0], g_vfx.impact_pos[1], g_vfx.impact_pos[2], 1.0f };
    vec4 clip;
    glm_mat4_mulv(vp, wp, clip);
    if (clip[3] > 0.05f) {
        su = (clip[0] / clip[3]) * 0.5f + 0.5f;
        sv = (clip[1] / clip[3]) * 0.5f + 0.5f;
        if (su < -0.15f) su = -0.15f; if (su > 1.15f) su = 1.15f;
        if (sv < -0.15f) sv = -0.15f; if (sv > 1.15f) sv = 1.15f;
    }

    int style = g_vfx.params.impact_style;
    if (style < 0) style = 0; if (style > 2) style = 2;

    uber->play[6][0] = amt;
    uber->play[6][1] = (float)style + phase;
    uber->play[6][2] = su;
    uber->play[6][3] = sv;
}
