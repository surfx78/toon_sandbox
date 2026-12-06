#pragma once
#include "sokol_gfx.h"
#include "mesh_primitives.h"

typedef enum {
    RAMP_PRESET_HARD_2TONE = 0,
    RAMP_PRESET_SOFT_3BAND = 1,
    RAMP_PRESET_ANIME_WARM = 2,
    RAMP_PRESET_COUNT
} RampPresetId;

typedef struct {
    sg_image albedo_default;
    sg_image ramps[RAMP_PRESET_COUNT];
    sg_image mask_default;
    sg_image noise_default;
    sg_view albedo_view;
    sg_view ramp_views[RAMP_PRESET_COUNT];
    sg_view mask_view;
    sg_view noise_view;
    int active_ramp;
} SandboxAssets;

void assets_init_defaults(SandboxAssets* assets);
void assets_destroy(SandboxAssets* assets);
sg_image assets_load_texture_2d(const char* path);
SandboxMesh assets_load_gltf_mesh(const char* path);