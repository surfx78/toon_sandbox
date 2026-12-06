#include "shader_hotreload.h"
#include "sandbox_types.h"
#include "sokol_log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static char g_last_error[HOTRELOAD_MAX_ERR_LEN];
static bool g_capture_errors = false;

void hotreload_logger_cb(const char* tag, uint32_t log_level, uint32_t log_item_id,
                         const char* message, uint32_t line_nr, const char* filename, void* user_data) {
    slog_func(tag, log_level, log_item_id, message, line_nr, filename, user_data);
    if (g_capture_errors && log_level <= 2 && message) {
        size_t cur = strlen(g_last_error);
        if (cur + 2 < HOTRELOAD_MAX_ERR_LEN) {
            snprintf(g_last_error + cur, HOTRELOAD_MAX_ERR_LEN - cur, "%s\n", message);
        }
    }
}

const char* hotreload_get_last_error(void) { return g_last_error; }
void hotreload_clear_error(void) { g_last_error[0] = '\0'; }

static uint64_t get_file_mtime(const char* path) {
    if (!path) return 0;
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data)) return 0;
    ULARGE_INTEGER uli;
    uli.LowPart  = data.ftLastWriteTime.dwLowDateTime;
    uli.HighPart = data.ftLastWriteTime.dwHighDateTime;
    return uli.QuadPart;
#else
    return 0;
#endif
}

static char* read_text_file(const char* path) {
    if (!path) return NULL;
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* buf = (char*)malloc((size_t)len + 1);
    if (!buf) { fclose(f); return NULL; }
    fread(buf, 1, (size_t)len, f);
    buf[len] = '\0';
    fclose(f);
    return buf;
}

/* Expands #include "common_uber.glsl" inline so shaders stay DRY without sokol-shdc */
static char* preprocess_shader_source(const char* path) {
    char* src = read_text_file(path);
    if (!src) return NULL;
    const char* marker = "#include \"common_uber.glsl\"";
    char* pos = strstr(src, marker);
    if (!pos) return src;

    char* common = read_text_file("shaders/common_uber.glsl");
    if (!common) return src;

    size_t prefix_len = (size_t)(pos - src);
    size_t common_len = strlen(common);
    size_t suffix_len = strlen(pos + strlen(marker));
    char* out = (char*)malloc(prefix_len + common_len + suffix_len + 4);
    memcpy(out, src, prefix_len);
    memcpy(out + prefix_len, common, common_len);
    out[prefix_len + common_len] = '\n';
    memcpy(out + prefix_len + common_len + 1, pos + strlen(marker), suffix_len + 1);

    free(common);
    free(src);
    return out;
}

static sg_shader compile_raw_shader(const HotShaderProgram* prog) {
    sg_shader_desc desc;
    memset(&desc, 0, sizeof(desc));
    desc.label = prog->name;

    /* Bind fixed Uber-Uniform block at Slot 0 across stages */
    desc.uniform_blocks[UB_SLOT_UBER].size = sizeof(UberUniforms);
    desc.uniform_blocks[UB_SLOT_UBER].layout = SG_UNIFORMLAYOUT_STD140;
    desc.uniform_blocks[UB_SLOT_UBER].glsl_uniforms[0].type = SG_UNIFORMTYPE_FLOAT4;
    desc.uniform_blocks[UB_SLOT_UBER].glsl_uniforms[0].array_count = (uint16_t)(sizeof(UberUniforms) / 16);
    desc.uniform_blocks[UB_SLOT_UBER].glsl_uniforms[0].glsl_name = "UberBlock";

    char* vs_src = NULL;
    char* fs_src = NULL;
    char* cs_src = NULL;

    if (prog->cs_path) {
        cs_src = preprocess_shader_source(prog->cs_path);
        if (!cs_src) return (sg_shader){0};
        desc.compute_func.source = cs_src;
        desc.uniform_blocks[UB_SLOT_UBER].stage = SG_SHADERSTAGE_COMPUTE;
        // [[ANCHOR:COMPUTE_SHADER_DESC_BINDINGS]]
    } else {
        vs_src = preprocess_shader_source(prog->vs_path);
        fs_src = preprocess_shader_source(prog->fs_path);
        if (!vs_src || !fs_src) {
            free(vs_src); free(fs_src);
            return (sg_shader){0};
        }
        desc.vertex_func.source   = vs_src;
        desc.fragment_func.source = fs_src;
        desc.uniform_blocks[UB_SLOT_UBER].stage = SG_SHADERSTAGE_VERTEX;
        // [[ANCHOR:GFX_SHADER_DESC_BINDINGS]]
    }

    g_last_error[0] = '\0';
    g_capture_errors = true;
    sg_shader temp_shd = sg_make_shader(&desc);
    g_capture_errors = false;

    free(vs_src); free(fs_src); free(cs_src);

    if (sg_query_shader_state(temp_shd) != SG_RESOURCESTATE_VALID) {
        if (temp_shd.id != SG_INVALID_ID) sg_destroy_shader(temp_shd);
        return (sg_shader){0};
    }
    return temp_shd;
}

bool hotreload_poll_and_swap(HotShaderProgram* prog, bool force_reload) {
    uint64_t vs_t = get_file_mtime(prog->vs_path);
    uint64_t fs_t = get_file_mtime(prog->fs_path);
    uint64_t cs_t = get_file_mtime(prog->cs_path);
    uint64_t cm_t = get_file_mtime("shaders/common_uber.glsl");

    bool changed = force_reload ||
                   (vs_t != prog->vs_mtime) ||
                   (fs_t != prog->fs_mtime) ||
                   (cs_t != prog->cs_mtime) ||
                   (cm_t != prog->common_mtime);
    if (!changed) return false;

    prog->vs_mtime = vs_t;
    prog->fs_mtime = fs_t;
    prog->cs_mtime = cs_t;
    prog->common_mtime = cm_t;

    /* Safe Swap Step 1: Compile into temp handle */
    sg_shader new_shd = compile_raw_shader(prog);
    if (new_shd.id == SG_INVALID_ID) {
        prog->has_error = true;
        return false; /* Keep previous working shader & pipeline alive */
    }

    /* Safe Swap Step 2: Build new immutable pipeline */
    sg_pipeline new_pip = prog->build_pip ? prog->build_pip(new_shd, prog->user_data) : (sg_pipeline){0};
    if (prog->build_pip && sg_query_pipeline_state(new_pip) != SG_RESOURCESTATE_VALID) {
        sg_destroy_shader(new_shd);
        if (new_pip.id != SG_INVALID_ID) sg_destroy_pipeline(new_pip);
        prog->has_error = true;
        return false;
    }

    /* Safe Swap Step 3: Destroy old handles & swap */
    if (prog->pipeline.id != SG_INVALID_ID) sg_destroy_pipeline(prog->pipeline);
    if (prog->shader.id != SG_INVALID_ID)   sg_destroy_shader(prog->shader);
    prog->shader = new_shd;
    prog->pipeline = new_pip;
    prog->has_error = false;
    return true;
}

bool hotreload_init_program(HotShaderProgram* prog, const char* name,
                            const char* vs_path, const char* fs_path,
                            HotPipelineBuilderFn builder, void* user_data) {
    memset(prog, 0, sizeof(*prog));
    prog->name = name;
    prog->vs_path = vs_path;
    prog->fs_path = fs_path;
    prog->build_pip = builder;
    prog->user_data = user_data;
    return hotreload_poll_and_swap(prog, true);
}

bool hotreload_init_compute(HotShaderProgram* prog, const char* name,
                            const char* cs_path,
                            HotPipelineBuilderFn builder, void* user_data) {
    memset(prog, 0, sizeof(*prog));
    prog->name = name;
    prog->cs_path = cs_path;
    prog->build_pip = builder;
    prog->user_data = user_data;
    return hotreload_poll_and_swap(prog, true);
}

void hotreload_destroy(HotShaderProgram* prog) {
    if (prog->pipeline.id != SG_INVALID_ID) sg_destroy_pipeline(prog->pipeline);
    if (prog->shader.id != SG_INVALID_ID)   sg_destroy_shader(prog->shader);
    memset(prog, 0, sizeof(*prog));
}