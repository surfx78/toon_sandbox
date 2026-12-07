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
        .usage.index_buffer = true,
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
        { {-s, y, -s}, {0,1,0}, {0,0}, {0.30f,0.58f,0.24f,1} },
        { { s, y, -s}, {0,1,0}, {1,0}, {0.30f,0.58f,0.24f,1} },
        { { s, y,  s}, {0,1,0}, {1,1}, {0.30f,0.58f,0.24f,1} },
        { {-s, y,  s}, {0,1,0}, {0,1}, {0.30f,0.58f,0.24f,1} }
    };
    uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    return upload_mesh(verts, 4, idx, 6);
}

void mesh_destroy(SandboxMesh* m) {
    if (!m->valid) return;
    sg_destroy_buffer(m->vbuf);
    sg_destroy_buffer(m->ibuf);
    m->valid = false;
}

SandboxMesh mesh_create_cube(float size) {
    float h = size * 0.5f;
    /* Basis (T, B) per face with T x B = N; CW outward winding uses {0, 2, 1, 0, 3, 2} */
    static const float faces[6][9] = {
        {  0,  0,  1,   1,  0,  0,   0,  1,  0 }, /* +Z front  */
        {  0,  0, -1,  -1,  0,  0,   0,  1,  0 }, /* -Z back   */
        {  1,  0,  0,   0,  0, -1,   0,  1,  0 }, /* +X right  */
        { -1,  0,  0,   0,  0,  1,   0,  1,  0 }, /* -X left   */
        {  0,  1,  0,   1,  0,  0,   0,  0, -1 }, /* +Y top    */
        {  0, -1,  0,   1,  0,  0,   0,  0,  1 }  /* -Y bottom */
    };
    static const float signs[4][2] = { {-1,-1}, {1,-1}, {1,1}, {-1,1} };
    static const float uvs[4][2]   = { {0,0},   {1,0},  {1,1}, {0,1}  };

    SandboxVertex verts[24];
    uint32_t idx[36];
    for (int f = 0; f < 6; ++f) {
        const float* n = &faces[f][0];
        const float* t = &faces[f][3];
        const float* b = &faces[f][6];
        for (int c = 0; c < 4; ++c) {
            int v = f * 4 + c;
            for (int a = 0; a < 3; ++a) {
                verts[v].pos[a]    = (n[a] + signs[c][0] * t[a] + signs[c][1] * b[a]) * h;
                verts[v].normal[a] = n[a];
            }
            verts[v].uv[0] = uvs[c][0];
            verts[v].uv[1] = uvs[c][1];
            /* Warm sandstone tint (high R keeps inverted-hull outlines crisp) */
            verts[v].color[0] = 0.94f; verts[v].color[1] = 0.80f; verts[v].color[2] = 0.68f; verts[v].color[3] = 1.0f;
        }
        uint32_t base = (uint32_t)(f * 4);
        idx[f * 6 + 0] = base + 0; idx[f * 6 + 1] = base + 2; idx[f * 6 + 2] = base + 1;
        idx[f * 6 + 3] = base + 0; idx[f * 6 + 4] = base + 3; idx[f * 6 + 5] = base + 2;
    }
    return upload_mesh(verts, 24, idx, 36);
}

static float grass_rand01(uint32_t* seed) {
    *seed = (*seed * 1664525u) + 1013904223u;
    return (float)((*seed >> 8) & 0x00FFFFFFu) / 16777216.0f;
}

SandboxMesh mesh_create_grass_field(int blade_count, float half_extent, float y_offset) {
    int vcount = blade_count * 5;
    int icount = blade_count * 9;
    SandboxVertex* verts = (SandboxVertex*)calloc((size_t)vcount, sizeof(SandboxVertex));
    uint32_t* idx = (uint32_t*)calloc((size_t)icount, sizeof(uint32_t));
    uint32_t rng = 0x51A7F321u;

    for (int b = 0; b < blade_count; ++b) {
        float gx = 0.0f, gz = 0.0f;
        /* Reject directly inside the sphere & cube solid footprints so blades hug their bases */
        for (int tries = 0; tries < 6; ++tries) {
            gx = (grass_rand01(&rng) * 2.0f - 1.0f) * half_extent;
            gz = (grass_rand01(&rng) * 2.0f - 1.0f) * half_extent;
            float d_sph = hypotf(gx - (-1.35f), gz - 0.35f);
            float d_cub = hypotf(gx - 0.15f,    gz - (-1.55f));
            if (d_sph > 0.62f && d_cub > 0.68f) break;
        }

        float yaw    = grass_rand01(&rng) * 6.2831853f;
        float height = 0.24f + grass_rand01(&rng) * 0.36f;
        float width  = 0.042f + grass_rand01(&rng) * 0.032f;
        float bend   = 0.06f + grass_rand01(&rng) * 0.14f;
        float phase  = grass_rand01(&rng);

        float cx = cosf(yaw), sz = sinf(yaw);
        float rx = cx * width * 0.5f, rz = sz * width * 0.5f;   /* right vector */
        float fx = -sz,               fz = cx;                  /* lean forward */

        /* Lush Ghibli/anime meadow color variation */
        float tint = grass_rand01(&rng);
        float cr = 0.24f + tint * 0.16f;
        float cg = 0.54f + tint * 0.22f;
        float cb = 0.20f + (1.0f - tint) * 0.10f;

        /* Mostly upward normal so grass blends smoothly with meadow turf */
        float nx = fx * 0.22f, ny = 0.97f, nz = fz * 0.22f;

        int bv = b * 5;
        float px[5] = { gx - rx,          gx + rx,          gx - rx * 0.6f + fx * bend * 0.35f, gx + rx * 0.6f + fx * bend * 0.35f, gx + fx * bend };
        float py[5] = { y_offset - 0.02f, y_offset - 0.02f, y_offset + height * 0.52f,          y_offset + height * 0.52f,          y_offset + height };
        float pz[5] = { gz - rz,          gz + rz,          gz - rz * 0.6f + fz * bend * 0.35f, gz + rz * 0.6f + fz * bend * 0.35f, gz + fz * bend };
        float vu[5] = { 0.0f, 1.0f, 0.0f, 1.0f, 0.5f };
        float vv[5] = { 0.0f, 0.0f, 0.5f, 0.5f, 1.0f };

        for (int k = 0; k < 5; ++k) {
            verts[bv + k].pos[0] = px[k]; verts[bv + k].pos[1] = py[k]; verts[bv + k].pos[2] = pz[k];
            verts[bv + k].normal[0] = nx; verts[bv + k].normal[1] = ny; verts[bv + k].normal[2] = nz;
            verts[bv + k].uv[0] = vu[k];  verts[bv + k].uv[1] = vv[k];
            verts[bv + k].color[0] = cr;  verts[bv + k].color[1] = cg;  verts[bv + k].color[2] = cb;  verts[bv + k].color[3] = phase;
        }

        int bi = b * 9;
        uint32_t o = (uint32_t)bv;
        idx[bi + 0] = o + 0; idx[bi + 1] = o + 1; idx[bi + 2] = o + 2;
        idx[bi + 3] = o + 1; idx[bi + 4] = o + 3; idx[bi + 5] = o + 2;
        idx[bi + 6] = o + 2; idx[bi + 7] = o + 3; idx[bi + 8] = o + 4;
    }

    SandboxMesh m = upload_mesh(verts, vcount, idx, icount);
    free(verts); free(idx);
    return m;
}