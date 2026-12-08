#pragma once
#include <stdbool.h>
#include "sandbox_types.h"

bool preset_save_binary(const char* path, const UberUniforms* uber);
bool preset_load_binary(const char* path, UberUniforms* uber);

#ifndef SHADER_PRESETS_API
#define SHADER_PRESETS_API
#include <stdbool.h>
#include "sandbox_types.h"

#define SHADER_PRESET_MAX_LIST 64
#define SHADER_PRESET_NAME_MAX 64

typedef struct {
    char names[SHADER_PRESET_MAX_LIST][SHADER_PRESET_NAME_MAX];
    const char* name_ptrs[SHADER_PRESET_MAX_LIST];
    int count;
    int selected;
    char input_name[SHADER_PRESET_NAME_MAX];
    char status_msg[128];
    bool initialized;
    bool has_defaults;
    UberUniforms defaults;
} ShaderPresetManager;

void shader_preset_refresh(ShaderPresetManager* mgr);
bool shader_preset_save(ShaderPresetManager* mgr, const char* name, const UberUniforms* u);
bool shader_preset_load(ShaderPresetManager* mgr, const char* name, UberUniforms* u);
bool shader_preset_delete(ShaderPresetManager* mgr, const char* name);
void shader_preset_capture_defaults(ShaderPresetManager* mgr, const UberUniforms* u);
void shader_preset_reset_defaults(ShaderPresetManager* mgr, UberUniforms* u);
#endif
