#include "asset_loader.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

static sg_image make_rgba8_image(int w, int h, const uint8_t* pixels, const char* label) {
    return sg_make_image(&(sg_image_desc){
        .width = w, .height = h,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .data = { .ptr = pixels, .size = (size_t)(w * h * 4) },
        .label = label
    });
}

static sg_image make_ramp_1d(int preset) {
    uint8_t px[256 * 4];
    for (int i = 0; i < 256; ++i) {
        float t = (float)i / 255.0f;
        float r = t, g = t, b = t;
        if (preset == RAMP_PRESET_HARD_2TONE) {
            float s = (t > 0.5f) ? 1.0f : 0.35f;
            r = g = b = s;
        } else if (preset == RAMP_PRESET_SOFT_3BAND) {
            float s = (t > 0.72f) ? 1.0f : (t > 0.38f ? 0.68f : 0.30f);
            r = s; g = s * 0.96f; b = s * 1.05f;
        } else {
            /* Warm skin/anime hue shift in midtone terminator */
            if (t > 0.60f)      { r = 1.00f; g = 0.98f; b = 0.95f; }
            else if (t > 0.48f) { r = 0.92f; g = 0.62f; b = 0.52f; }
            else                { r = 0.42f; g = 0.38f; b = 0.58f; }
        }
        px[i*4+0] = (uint8_t)(fminf(r, 1.0f) * 255.0f);
        px[i*4+1] = (uint8_t)(fminf(g, 1.0f) * 255.0f);
        px[i*4+2] = (uint8_t)(fminf(b, 1.0f) * 255.0f);
        px[i*4+3] = 255;
    }
    return make_rgba8_image(256, 1, px, "toon_ramp");
}

static sg_image make_procedural_noise(void) {
    const int N = 256;
    const float TAU = 6.2831853f;
    uint8_t* px = (uint8_t*)malloc((size_t)(N * N * 4));
    for (int y = 0; y < N; ++y) {
        float v = (float)y / (float)N;
        for (int x = 0; x < N; ++x) {
            float u = (float)x / (float)N;

            /* R: Seamless 6x6 halftone dot field (1 at dot center, 0 at cell corners) */
            float du = fmodf(u * 6.0f, 1.0f) - 0.5f;
            float dv = fmodf(v * 6.0f, 1.0f) - 0.5f;
            float r_val = 1.0f - fminf(sqrtf(du * du + dv * dv) * 1.4142135f, 1.0f);

            /* G: Seamless +45 deg hand-drawn ink hatch ramp (6 strokes/tile + slight wobble) */
            float w1 = 0.06f * sinf(TAU * (u - v) * 2.0f);
            float d1 = fmodf((u + v + 10.0f) * 6.0f + w1, 1.0f);
            float g_val = 1.0f - fabsf(d1 * 2.0f - 1.0f);

            /* B: Seamless -45 deg cross-hatch ramp */
            float w2 = 0.06f * sinf(TAU * (u + v) * 2.0f);
            float d2 = fmodf((u - v + 10.0f) * 6.0f + w2, 1.0f);
            float b_val = 1.0f - fabsf(d2 * 2.0f - 1.0f);

            /* A: Seamless paper / ink grain roughness */
            float a_val = 0.5f
                + 0.25f * sinf(TAU * (u * 7.0f + v * 3.0f)) * cosf(TAU * (v * 9.0f - u * 5.0f))
                + 0.25f * sinf(TAU * (u * 13.0f - v * 11.0f));

            int idx = (y * N + x) * 4;
            px[idx + 0] = (uint8_t)(fmaxf(0.0f, fminf(1.0f, r_val)) * 255.0f);
            px[idx + 1] = (uint8_t)(fmaxf(0.0f, fminf(1.0f, g_val)) * 255.0f);
            px[idx + 2] = (uint8_t)(fmaxf(0.0f, fminf(1.0f, b_val)) * 255.0f);
            px[idx + 3] = (uint8_t)(fmaxf(0.0f, fminf(1.0f, a_val)) * 255.0f);
        }
    }
    sg_image img = make_rgba8_image(N, N, px, "shadow_pattern_rgba");
    free(px);
    return img;
}

void assets_init_defaults(SandboxAssets* assets) {
    memset(assets, 0, sizeof(*assets));
    uint8_t white[4] = { 235, 232, 240, 255 };
    assets->albedo_default = make_rgba8_image(1, 1, white, "albedo_default");

    /* Default mask: R=0.5 (SDF mid), G=0.3 (spec), B=1.0 (rim), A=0.0 (emission) */
    uint8_t mask[4] = { 128, 76, 255, 0 };
    assets->mask_default = make_rgba8_image(1, 1, mask, "mask_default");

    for (int i = 0; i < RAMP_PRESET_COUNT; ++i) {
        assets->ramps[i] = make_ramp_1d(i);
    }
    assets->noise_default = assets_load_texture_2d("assets/masks/shadow_pattern.png");
    if (assets->noise_default.id == 0) assets->noise_default = make_procedural_noise();
    assets->albedo_view = sg_make_view(&(sg_view_desc){ .texture.image = assets->albedo_default });
    assets->mask_view   = sg_make_view(&(sg_view_desc){ .texture.image = assets->mask_default });
    assets->noise_view  = sg_make_view(&(sg_view_desc){ .texture.image = assets->noise_default });
    for (int i = 0; i < RAMP_PRESET_COUNT; ++i) {
        assets->ramp_views[i] = sg_make_view(&(sg_view_desc){ .texture.image = assets->ramps[i] });
    }
    assets->active_ramp = RAMP_PRESET_ANIME_WARM;
}

void assets_destroy(SandboxAssets* assets) {
    sg_destroy_view(assets->albedo_view);
    sg_destroy_view(assets->mask_view);
    sg_destroy_view(assets->noise_view);
    for (int i = 0; i < RAMP_PRESET_COUNT; ++i) sg_destroy_view(assets->ramp_views[i]);
    sg_destroy_image(assets->albedo_default);
    sg_destroy_image(assets->mask_default);
    sg_destroy_image(assets->noise_default);
    for (int i = 0; i < RAMP_PRESET_COUNT; ++i) sg_destroy_image(assets->ramps[i]);
}

sg_image assets_load_texture_2d(const char* path) {
    int w = 0, h = 0, ch = 0;
    uint8_t* data = stbi_load(path, &w, &h, &ch, 4);
    if (!data) return (sg_image){0};
    sg_image img = make_rgba8_image(w, h, data, path);
    stbi_image_free(data);
    return img;
}

SandboxMesh assets_load_gltf_mesh(const char* path) {
    SandboxMesh out = {0};
    cgltf_options opts = {0};
    cgltf_data* data = NULL;
    if (cgltf_parse_file(&opts, path, &data) != cgltf_result_success) return out;
    if (cgltf_load_buffers(&opts, data, path) != cgltf_result_success) {
        cgltf_free(data);
        return out;
    }
    if (data->meshes_count == 0 || data->meshes[0].primitives_count == 0) {
        cgltf_free(data);
        return out;
    }
    const cgltf_primitive* prim = &data->meshes[0].primitives[0];
    const cgltf_accessor *pos_acc = NULL, *nrm_acc = NULL, *uv_acc = NULL, *col_acc = NULL;
    for (cgltf_size i = 0; i < prim->attributes_count; ++i) {
        const cgltf_attribute* a = &prim->attributes[i];
        if (a->type == cgltf_attribute_type_position) pos_acc = a->data;
        if (a->type == cgltf_attribute_type_normal)   nrm_acc = a->data;
        if (a->type == cgltf_attribute_type_texcoord && a->index == 0) uv_acc = a->data;
        if (a->type == cgltf_attribute_type_color    && a->index == 0) col_acc = a->data;
    }
    if (!pos_acc) { cgltf_free(data); return out; }

    int vcount = (int)pos_acc->count;
    SandboxVertex* verts = (SandboxVertex*)calloc((size_t)vcount, sizeof(SandboxVertex));
    for (int i = 0; i < vcount; ++i) {
        cgltf_accessor_read_float(pos_acc, (cgltf_size)i, verts[i].pos, 3);
        if (nrm_acc) cgltf_accessor_read_float(nrm_acc, (cgltf_size)i, verts[i].normal, 3);
        else { verts[i].normal[1] = 1.0f; }
        if (uv_acc)  cgltf_accessor_read_float(uv_acc, (cgltf_size)i, verts[i].uv, 2);
        if (col_acc) cgltf_accessor_read_float(col_acc, (cgltf_size)i, verts[i].color, 4);
        else { verts[i].color[0]=verts[i].color[1]=verts[i].color[2]=verts[i].color[3]=1.0f; }
    }

    int icount = prim->indices ? (int)prim->indices->count : vcount;
    uint32_t* indices = (uint32_t*)calloc((size_t)icount, sizeof(uint32_t));
    for (int i = 0; i < icount; ++i) {
        indices[i] = prim->indices ? (uint32_t)cgltf_accessor_read_index(prim->indices, (cgltf_size)i) : (uint32_t)i;
    }

    out.vbuf = sg_make_buffer(&(sg_buffer_desc){ .data = { .ptr = verts, .size = (size_t)vcount * sizeof(SandboxVertex) } });
    out.ibuf = sg_make_buffer(&(sg_buffer_desc){ .usage.index_buffer = true, .data = { .ptr = indices, .size = (size_t)icount * sizeof(uint32_t) } });
    out.index_count = icount;
    out.valid = true;

    free(verts); free(indices);
    cgltf_free(data);
    return out;
}