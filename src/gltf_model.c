#include "gltf_model.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cgltf.h"
#include "stb_image.h"

#define GLTF_TEX_CACHE_MAX 64

typedef struct {
    char path[512];
    sg_image img;
    sg_view view;
} GltfTexEntry;

static GltfTexEntry g_tex_cache[GLTF_TEX_CACHE_MAX];
static int g_tex_cache_count = 0;

static sg_view load_cached_gltf_tex(const char* path, sg_view fallback) {
    if (!path || !path[0]) return fallback;
    for (int i = 0; i < g_tex_cache_count; ++i) {
        if (strcmp(g_tex_cache[i].path, path) == 0) {
            return g_tex_cache[i].view;
        }
    }
    stbi_set_flip_vertically_on_load(0);
    int w = 0, h = 0, comp = 0;
    unsigned char* px = stbi_load(path, &w, &h, &comp, 4);
    if (!px) {
        printf("[gltf] Texture missing: %s\n", path);
        return fallback;
    }
    sg_image img = sg_make_image(&(sg_image_desc){
        .width = w,
        .height = h,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .data = { .ptr = px, .size = (size_t)(w * h * 4) },
        .label = "gltf_albedo_tex"
    });
    stbi_image_free(px);
    if (img.id == SG_INVALID_ID) return fallback;

    sg_view view = sg_make_view(&(sg_view_desc){ .texture.image = img });
    if (g_tex_cache_count < GLTF_TEX_CACHE_MAX) {
        snprintf(g_tex_cache[g_tex_cache_count].path, sizeof(g_tex_cache[0].path), "%s", path);
        g_tex_cache[g_tex_cache_count].img  = img;
        g_tex_cache[g_tex_cache_count].view = view;
        g_tex_cache_count++;
    }
    return view;
}

void gltf_texture_cache_destroy(void) {
    for (int i = 0; i < g_tex_cache_count; ++i) {
        if (g_tex_cache[i].view.id != SG_INVALID_ID) sg_destroy_view(g_tex_cache[i].view);
        if (g_tex_cache[i].img.id  != SG_INVALID_ID) sg_destroy_image(g_tex_cache[i].img);
    }
    g_tex_cache_count = 0;
}

static SandboxMesh upload_gltf_submesh(const SandboxVertex* verts, int vcount, const uint32_t* idx, int icount) {
    SandboxMesh m = {0};
    if (vcount <= 0 || icount <= 0) return m;
    m.vbuf = sg_make_buffer(&(sg_buffer_desc){
        .usage.vertex_buffer = true,
        .data = { .ptr = verts, .size = (size_t)vcount * sizeof(SandboxVertex) },
        .label = "gltf_vbuf"
    });
    m.ibuf = sg_make_buffer(&(sg_buffer_desc){
        .usage.index_buffer = true,
        .data = { .ptr = idx, .size = (size_t)icount * sizeof(uint32_t) },
        .label = "gltf_ibuf"
    });
    m.index_count = icount;
    m.valid = (m.vbuf.id != SG_INVALID_ID && m.ibuf.id != SG_INVALID_ID);
    return m;
}

static bool str_icontains(const char* hay, const char* needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (; *hay; ++hay) {
        size_t i = 0;
        while (i < nlen && hay[i]) {
            char a = hay[i]; if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            char b = needle[i]; if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
            ++i;
        }
        if (i == nlen) return true;
    }
    return false;
}

GltfModel gltf_model_load(const char* path, sg_view fallback_albedo_view) {
    GltfModel model = {0};
    if (!path || !path[0]) return model;

    cgltf_options options = {0};
    cgltf_data* data = NULL;
    if (cgltf_parse_file(&options, path, &data) != cgltf_result_success) {
        printf("[gltf] Could not parse: %s\n", path);
        return model;
    }
    if (cgltf_load_buffers(&options, data, path) != cgltf_result_success) {
        printf("[gltf] Could not load buffers: %s\n", path);
        cgltf_free(data);
        return model;
    }

    /* Extract base directory for relative PNG URIs */
    char dir[512] = {0};
    const char* last_sep = NULL;
    for (const char* c = path; *c; ++c) {
        if (*c == '/' || *c == '\\') last_sep = c;
    }
    if (last_sep) {
        size_t dlen = (size_t)(last_sep - path + 1);
        if (dlen >= sizeof(dir)) dlen = sizeof(dir) - 1;
        memcpy(dir, path, dlen);
        dir[dlen] = '\0';
    }

    for (cgltf_size n = 0; n < data->nodes_count; ++n) {
        const cgltf_node* node = &data->nodes[n];
        if (!node->mesh) continue;

        cgltf_float wm[16];
        cgltf_node_transform_world(node, wm);

        /* Upper-3x3 cofactor matrix for accurate normal transforms under any scale */
        float m00 = wm[0], m10 = wm[1], m20 = wm[2];
        float m01 = wm[4], m11 = wm[5], m21 = wm[6];
        float m02 = wm[8], m12 = wm[9], m22 = wm[10];
        float c00 =  (m11 * m22 - m12 * m21);
        float c01 = -(m10 * m22 - m12 * m20);
        float c02 =  (m10 * m21 - m11 * m20);
        float c10 = -(m01 * m22 - m02 * m21);
        float c11 =  (m00 * m22 - m02 * m20);
        float c12 = -(m00 * m21 - m01 * m20);
        float c20 =  (m01 * m12 - m02 * m11);
        float c21 = -(m00 * m12 - m02 * m10);
        float c22 =  (m00 * m11 - m01 * m10);
        float det = m00 * c00 + m01 * c01 + m02 * c02;
        float nsign = (det < 0.0f) ? -1.0f : 1.0f;

        const cgltf_mesh* gmesh = node->mesh;
        for (cgltf_size p = 0; p < gmesh->primitives_count; ++p) {
            if (model.submesh_count >= GLTF_MAX_SUBMESHES) break;
            const cgltf_primitive* prim = &gmesh->primitives[p];
            if (prim->type != cgltf_primitive_type_triangles) continue;

            const cgltf_accessor* acc_pos = NULL;
            const cgltf_accessor* acc_nrm = NULL;
            const cgltf_accessor* acc_uv  = NULL;
            const cgltf_accessor* acc_col = NULL;
            for (cgltf_size a = 0; a < prim->attributes_count; ++a) {
                const cgltf_attribute* attr = &prim->attributes[a];
                if (attr->type == cgltf_attribute_type_position) acc_pos = attr->data;
                else if (attr->type == cgltf_attribute_type_normal) acc_nrm = attr->data;
                else if (attr->type == cgltf_attribute_type_texcoord && attr->index == 0) acc_uv = attr->data;
                else if (attr->type == cgltf_attribute_type_color && attr->index == 0) acc_col = attr->data;
            }
            if (!acc_pos || acc_pos->count == 0) continue;

            float mat_col[4] = {1.0f, 1.0f, 1.0f, 1.0f};
            bool alpha_mask = false;
            bool double_sided = false;
            bool is_foliage = false;
            sg_view tex_view = fallback_albedo_view;

            if (prim->material) {
                const cgltf_material* mat = prim->material;
                const char* mname = mat->name ? mat->name : "";
                const char* turi  = "";
                alpha_mask   = (mat->alpha_mode == cgltf_alpha_mode_mask);
                double_sided = mat->double_sided || alpha_mask;
                if (mat->has_pbr_metallic_roughness) {
                    for (int c = 0; c < 4; ++c) {
                        mat_col[c] = mat->pbr_metallic_roughness.base_color_factor[c];
                    }
                    const cgltf_texture* tex = mat->pbr_metallic_roughness.base_color_texture.texture;
                    if (tex && tex->image && tex->image->uri) {
                        turi = tex->image->uri;
                        char tex_path[768];
                        snprintf(tex_path, sizeof(tex_path), "%s%s", dir, turi);
                        tex_view = load_cached_gltf_tex(tex_path, fallback_albedo_view);
                    }
                }
                is_foliage = alpha_mask
                    || str_icontains(mname, "leaf")   || str_icontains(mname, "leaves")
                    || str_icontains(mname, "flower") || str_icontains(mname, "petal")
                    || str_icontains(mname, "grass")  || str_icontains(mname, "fern")
                    || str_icontains(mname, "clover") || str_icontains(turi,  "leaf")
                    || str_icontains(turi,  "leaves") || str_icontains(turi,  "flower")
                    || str_icontains(turi,  "grass");
                if (str_icontains(mname, "bark")  || str_icontains(mname, "trunk") ||
                    str_icontains(mname, "wood")  || str_icontains(mname, "rock")  ||
                    str_icontains(mname, "stone") || str_icontains(mname, "mushroom") ||
                    str_icontains(turi,  "bark")  || str_icontains(turi,  "rock")  ||
                    str_icontains(turi,  "mushroom")) {
                    is_foliage = false;
                }
            }

            int vcount = (int)acc_pos->count;
            SandboxVertex* verts = (SandboxVertex*)calloc((size_t)vcount, sizeof(SandboxVertex));
            for (int v = 0; v < vcount; ++v) {
                float pos[3] = {0, 0, 0};
                float nrm[3] = {0, 1, 0};
                float uv[2]  = {0, 0};
                float col[4] = {1, 1, 1, 1};

                cgltf_accessor_read_float(acc_pos, (cgltf_size)v, pos, 3);
                if (acc_nrm) cgltf_accessor_read_float(acc_nrm, (cgltf_size)v, nrm, 3);
                if (acc_uv)  cgltf_accessor_read_float(acc_uv,  (cgltf_size)v, uv,  2);
                if (acc_col) {
                    int comps = (acc_col->type == cgltf_type_vec3) ? 3 : 4;
                    cgltf_accessor_read_float(acc_col, (cgltf_size)v, col, (cgltf_size)comps);
                }

                verts[v].pos[0] = wm[0]*pos[0] + wm[4]*pos[1] + wm[8]*pos[2]  + wm[12];
                verts[v].pos[1] = wm[1]*pos[0] + wm[5]*pos[1] + wm[9]*pos[2]  + wm[13];
                verts[v].pos[2] = wm[2]*pos[0] + wm[6]*pos[1] + wm[10]*pos[2] + wm[14];

                float nx = (c00*nrm[0] + c01*nrm[1] + c02*nrm[2]) * nsign;
                float ny = (c10*nrm[0] + c11*nrm[1] + c12*nrm[2]) * nsign;
                float nz = (c20*nrm[0] + c21*nrm[1] + c22*nrm[2]) * nsign;
                float nl = sqrtf(nx*nx + ny*ny + nz*nz);
                if (nl > 1e-6f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0; ny = 1; nz = 0; }
                verts[v].normal[0] = nx; verts[v].normal[1] = ny; verts[v].normal[2] = nz;

                verts[v].uv[0] = uv[0]; verts[v].uv[1] = uv[1];
                verts[v].color[0] = col[0] * mat_col[0];
                verts[v].color[1] = col[1] * mat_col[1];
                verts[v].color[2] = col[2] * mat_col[2];
                verts[v].color[3] = 1.0f;
            }

            int icount = prim->indices ? (int)prim->indices->count : vcount;
            uint32_t* idx = (uint32_t*)malloc((size_t)icount * sizeof(uint32_t));
            for (int i = 0; i < icount; ++i) {
                idx[i] = prim->indices ? (uint32_t)cgltf_accessor_read_index(prim->indices, (cgltf_size)i) : (uint32_t)i;
            }
            /* Convert glTF CCW triangles to Sokol default CW outward winding */
            if (det >= 0.0f) {
                for (int i = 0; i + 2 < icount; i += 3) {
                    uint32_t tmp = idx[i + 1];
                    idx[i + 1] = idx[i + 2];
                    idx[i + 2] = tmp;
                }
            }

            GltfSubmesh* sm = &model.submeshes[model.submesh_count];
            sm->mesh = upload_gltf_submesh(verts, vcount, idx, icount);
            sm->albedo_view  = tex_view;
            sm->alpha_mask   = alpha_mask;
            sm->double_sided = double_sided;
            sm->is_foliage   = is_foliage;
            if (sm->mesh.valid) {
                model.submesh_count++;
            }
            free(verts);
            free(idx);
        }
    }

    cgltf_free(data);
    model.valid = (model.submesh_count > 0);
    return model;
}

void gltf_model_destroy(GltfModel* model) {
    if (!model) return;
    for (int i = 0; i < model->submesh_count; ++i) {
        mesh_destroy(&model->submeshes[i].mesh);
    }
    memset(model, 0, sizeof(*model));
}