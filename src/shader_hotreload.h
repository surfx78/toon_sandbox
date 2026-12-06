#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "sokol_gfx.h"

#define HOTRELOAD_MAX_ERR_LEN 4096

typedef sg_pipeline (*HotPipelineBuilderFn)(sg_shader shd, void* user_data);

typedef struct {
    const char* name;
    const char* vs_path;
    const char* fs_path;
    const char* cs_path; /* Non-NULL for compute shaders */
    uint64_t vs_mtime;
    uint64_t fs_mtime;
    uint64_t cs_mtime;
    uint64_t common_mtime;
    sg_shader shader;
    sg_pipeline pipeline;
    HotPipelineBuilderFn build_pip;
    void* user_data;
    bool has_error;
} HotShaderProgram;

void hotreload_logger_cb(const char* tag, uint32_t log_level, uint32_t log_item_id,
                         const char* message, uint32_t line_nr, const char* filename, void* user_data);

bool hotreload_init_program(HotShaderProgram* prog, const char* name,
                            const char* vs_path, const char* fs_path,
                            HotPipelineBuilderFn builder, void* user_data);

bool hotreload_init_compute(HotShaderProgram* prog, const char* name,
                            const char* cs_path,
                            HotPipelineBuilderFn builder, void* user_data);

/* Returns true if a reload occurred cleanly */
bool hotreload_poll_and_swap(HotShaderProgram* prog, bool force_reload);
void hotreload_destroy(HotShaderProgram* prog);

const char* hotreload_get_last_error(void);
void hotreload_clear_error(void);