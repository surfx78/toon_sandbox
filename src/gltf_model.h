#pragma once
#include "sokol_gfx.h"
#include "mesh_primitives.h"

#define GLTF_MAX_SUBMESHES 32

typedef struct {
    SandboxMesh mesh;
    sg_view albedo_view;
    bool alpha_mask;
    bool double_sided;
    bool is_foliage;
} GltfSubmesh;

typedef struct {
    GltfSubmesh submeshes[GLTF_MAX_SUBMESHES];
    int submesh_count;
    bool valid;
} GltfModel;

GltfModel gltf_model_load(const char* path, sg_view fallback_albedo_view);
void gltf_model_destroy(GltfModel* model);
void gltf_texture_cache_destroy(void);