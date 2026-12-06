#pragma once
#include "sokol_gfx.h"
#include "sandbox_types.h"

typedef enum {
    MESH_PRESET_SPHERE = 0,
    MESH_PRESET_TORUS  = 1,
    MESH_PRESET_GLTF   = 2,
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
SandboxMesh mesh_create_ground_plane(float half_size, float y_offset);
void mesh_destroy(SandboxMesh* m);