#pragma once
#include "sokol_gfx.h"
#include "sandbox_types.h"

typedef enum {
    MESH_PRESET_NATURE_MIX = 0,
    MESH_PRESET_FOREST     = 1,
    MESH_PRESET_MEADOW     = 2,
    MESH_PRESET_SPHERE     = 3,
    MESH_PRESET_TORUS      = 4,
    MESH_PRESET_CUBE       = 5,
    MESH_PRESET_GLTF       = 6,
    MESH_PRESET_COUNT
} MeshPresetId;

typedef struct {
    sg_buffer vbuf;
    sg_buffer ibuf;
    int index_count;
    bool valid;
} SandboxMesh;

SandboxMesh mesh_create_uv_sphere(int stacks, int slices, float radius);
SandboxMesh mesh_create_torus(int rings, int sides, float major_r, float minor_r);
SandboxMesh mesh_create_cube(float size);
SandboxMesh mesh_create_ground_plane(float half_size, float y_offset);
SandboxMesh mesh_create_grass_field(int blade_count, float half_extent, float y_offset);
void mesh_destroy(SandboxMesh* m);