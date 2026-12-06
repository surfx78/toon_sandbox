#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "sokol_gfx.h"

/* Fixed Uniform Block Slot */
#define UB_SLOT_UBER 0

/* Fixed Texture Image Slots (0..6) */
typedef enum {
    TEX_SLOT_ALBEDO        = 0,
    TEX_SLOT_TOON_RAMP     = 1,
    TEX_SLOT_MATERIAL_MASK = 2, /* R=SDF face/outline mask, G=spec, B=rim, A=emission */
    TEX_SLOT_VFX_NOISE     = 3,
    TEX_SLOT_SHADOW_MAP    = 4,
    TEX_SLOT_SCENE_AUX     = 5, /* Offscreen Depth + Normals */
    TEX_SLOT_COMPUTE_IMG   = 6, /* Writable compute storage image */
    TEX_SLOT_COUNT
} SandboxTexSlot;

/* Fixed Global Sampler Slots (0..2) */
typedef enum {
    SMP_SLOT_LINEAR_REPEAT = 0,
    SMP_SLOT_LINEAR_CLAMP  = 1,
    SMP_SLOT_NEAREST_CLAMP = 2,
    SMP_SLOT_COUNT
} SandboxSamplerSlot;

/* Fixed Compute & Storage Buffer Slots (0..2) */
typedef enum {
    SBUF_SLOT_PARTICLES = 0,
    SBUF_SLOT_SCRATCH   = 1,
    SBUF_SLOT_MESH_VFX  = 2,
    SBUF_SLOT_COUNT
} SandboxStorageBufSlot;

/* Debug View Modes */
typedef enum {
    DEBUG_VIEW_FINAL         = 0,
    DEBUG_VIEW_WORLD_NORMALS = 1,
    DEBUG_VIEW_VERTEX_COLORS = 2,
    DEBUG_VIEW_UVS           = 3,
    DEBUG_VIEW_DEPTH         = 4,
    DEBUG_VIEW_SHADOW_MAP    = 5,
    DEBUG_VIEW_COUNT
} SandboxDebugView;

/* Outline Modes */
typedef enum {
    OUTLINE_MODE_NONE          = 0,
    OUTLINE_MODE_INVERTED_HULL = 1,
    OUTLINE_MODE_SCREEN_SPACE  = 2,
    OUTLINE_MODE_BOTH          = 3
} SandboxOutlineMode;

/*
 * 16-byte aligned Uber-Uniform Block (std140 compatible across C and GLSL 430).
 * Every field is mat4 (64B) or vec4 (16B) to eliminate cross-language padding bugs.
 */
typedef struct {
    /* Transforms */
    float model[16];
    float view[16];
    float proj[16];
    float view_proj[16];
    float inv_view_proj[16];
    float light_space[16];

    /* Camera & Screen */
    float camera_pos[4];      /* xyz = world pos, w = unused */
    float viewport[4];        /* x = w, y = h, z = 1/w, w = 1/h */

    /* Time & Playback */
    float time_params[4];     /* x = total_time, y = dt, z = frame_count, w = time_scale */

    /* Lighting & Shadows */
    float light_dir[4];       /* xyz = normalized dir toward light, w = unused */
    float light_color[4];     /* rgb = color, w = intensity */
    float shadow_tint[4];     /* rgb = shadow tint, w = shadow_bias */
    float shadow_params[4];   /* x = shadow_softness, y = shadow_strength, z = sdf_flip, w = use_sdf_face */

    /* Toon & Outlines */
    float toon_params[4];     /* x = threshold, y = feather, z = rim_power, w = rim_intensity */
    float outline_params[4];  /* x = thickness, y = dist_scale, z = outline_mode, w = edge_threshold */
    float outline_color[4];   /* rgba */

    /* Debug & Ramp */
    float debug_params[4];    /* x = active_debug_view, y = use_ramp_tex, z = vfx_enable, w = impact_frame */

    /* 8 Spare Playground vec4 Slots wired directly to UI sliders/pickers */
    float play[8][4];
} UberUniforms;

typedef struct {
    float pos[3];
    float normal[3];
    float uv[2];
    float color[4];
} SandboxVertex;

// [[ANCHOR:SANDBOX_TYPES_EXTRA]]