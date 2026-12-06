#include "mesh_primitives.h"
#include <stdlib.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static SandboxMesh upload_mesh(const SandboxVertex* verts, int vcount, const uint32_t* indices, int icount) {
    SandboxMesh m = {0};
    m.vbuf = sg_make_buffer(&(sg_buffer_desc){
        .data = { .ptr = verts, .size = (size_t)vcount * sizeof(SandboxVertex) }
    });
    m.ibuf = sg_make_buffer(&(sg_buffer_desc){
        .type = SG_BUFFERTYPE_INDEXBUFFER,
        .data = { .ptr = indices, .size = (size_t)icount * sizeof(uint32_t) }
    });
    m.index_count = icount;
    m.valid = true;
    return m;
}

SandboxMesh mesh_create_uv_sphere(int stacks, int slices, float radius) {
    int vcount = (stacks + 1) * (slices + 1);
    int icount = stacks * slices * 6;
    SandboxVertex* verts = (SandboxVertex*)calloc((size_t)vcount, sizeof(SandboxVertex));
    uint32_t* idx = (uint32_t*)calloc((size_t)icount, sizeof(uint32_t));

    int v = 0;
    for (int i = 0; i <= stacks; ++i) {
        float phi = (float)M_PI * (float)i / (float)stacks;
        float y = cosf(phi), r = sinf(phi);
        for (int j = 0; j <= slices; ++j) {
            float theta = 2.0f * (float)M_PI * (float)j / (float)slices;
            float x = r * cosf(theta), z = r * sinf(theta);
            verts[v].pos[0] = x * radius; verts[v].pos[1] = y * radius; verts[v].pos[2] = z * radius;
            verts[v].normal[0] = x;       verts[v].normal[1] = y;       verts[v].normal[2] = z;
            verts[v].uv[0] = (float)j / (float)slices;
            verts[v].uv[1] = (float)i / (float)stacks;
            /* Vertex color RGBA: R = outline thickness weight */
            verts[v].color[0] = 1.0f; verts[v].color[1] = 1.0f; verts[v].color[2] = 1.0f; verts[v].color[3] = 1.0f;
            v++;
        }
    }
    int k = 0;
    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < slices; ++j) {
            uint32_t a = (uint32_t)(i * (slices + 1) + j);
            uint32_t b = a + (uint32_t)(slices + 1);
            idx[k++] = a; idx[k++] = b; idx[k++] = a + 1;
            idx[k++] = a + 1; idx[k++] = b; idx[k++] = b + 1;
        }
    }
    SandboxMesh m = upload_mesh(verts, vcount, idx, icount);
    free(verts); free(idx);
    return m;
}

SandboxMesh mesh_create_torus(int rings, int sides, float major_r, float minor_r) {
    int vcount = (rings + 1) * (sides + 1);
    int icount = rings * sides * 6;
    SandboxVertex* verts = (SandboxVertex*)calloc((size_t)vcount, sizeof(SandboxVertex));
    uint32_t* idx = (uint32_t*)calloc((size_t)icount, sizeof(uint32_t));

    int v = 0;
    for (int i = 0; i <= rings; ++i) {
        float u = 2.0f * (float)M_PI * (float)i / (float)rings;
        float cu = cosf(u), su = sinf(u);
        for (int j = 0; j <= sides; ++j) {
            float w = 2.0f * (float)M_PI * (float)j / (float)sides;
            float cw = cosf(w), sw = sinf(w);
            float rr = major_r + minor_r * cw;
            verts[v].pos[0] = rr * cu; verts[v].pos[1] = minor_r * sw; verts[v].pos[2] = rr * su;
            verts[v].normal[0] = cw * cu; verts[v].normal[1] = sw; verts[v].normal[2] = cw * su;
            verts[v].uv[0] = (float)i / (float)rings;
            verts[v].uv[1] = (float)j / (float)sides;
            verts[v].color[0] = 1.0f; verts[v].color[1] = 1.0f; verts[v].color[2] = 1.0f; verts[v].color[3] = 1.0f;
            v++;
        }
    }
    int k = 0;
    for (int i = 0; i < rings; ++i) {
        for (int j = 0; j < sides; ++j) {
            uint32_t a = (uint32_t)(i * (sides + 1) + j);
            uint32_t b = a + (uint32_t)(sides + 1);
            idx[k++] = a; idx[k++] = b; idx[k++] = a + 1;
            idx[k++] = a + 1; idx[k++] = b; idx[k++] = b + 1;
        }
    }
    SandboxMesh m = upload_mesh(verts, vcount, idx, icount);
    free(verts); free(idx);
    return m;
}

SandboxMesh mesh_create_ground_plane(float s, float y) {
    SandboxVertex verts[4] = {
        { {-s, y, -s}, {0,1,0}, {0,0}, {0.85f,0.85f,0.88f,1} },
        { { s, y, -s}, {0,1,0}, {1,0}, {0.85f,0.85f,0.88f,1} },
        { { s, y,  s}, {0,1,0}, {1,1}, {0.85f,0.85f,0.88f,1} },
        { {-s, y,  s}, {0,1,0}, {0,1}, {0.85f,0.85f,0.88f,1} }
    };
    uint32_t idx[6] = { 0, 2, 1, 0, 3, 2 };
    return upload_mesh(verts, 4, idx, 6);
}

void mesh_destroy(SandboxMesh* m) {
    if (!m->valid) return;
    sg_destroy_buffer(m->vbuf);
    sg_destroy_buffer(m->ibuf);
    m->valid = false;
}