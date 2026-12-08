#include "preset_io.h"
#include <stdio.h>

bool preset_save_binary(const char* path, const UberUniforms* uber) {
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(uber, sizeof(*uber), 1, f) == 1;
    fclose(f);
    return ok;
}

bool preset_load_binary(const char* path, UberUniforms* uber) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    bool ok = fread(uber, sizeof(*uber), 1, f) == 1;
    fclose(f);
    return ok;
}

#ifndef SHADER_PRESETS_IMPL
#define SHADER_PRESETS_IMPL
#include "preset_io.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

static const char* get_presets_dir(char* buf, size_t buf_sz) {
#ifdef _WIN32
    DWORD attr = GetFileAttributesA("shaders");
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        snprintf(buf, buf_sz, "presets");
        CreateDirectoryA(buf, NULL);
        return buf;
    }
    attr = GetFileAttributesA("../shaders");
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        snprintf(buf, buf_sz, "../presets");
        CreateDirectoryA(buf, NULL);
        return buf;
    }
    snprintf(buf, buf_sz, "presets");
    CreateDirectoryA(buf, NULL);
    return buf;
#else
    snprintf(buf, buf_sz, "presets");
    return buf;
#endif
}

static void sanitize_preset_name(const char* raw, char* out, size_t out_sz) {
    size_t j = 0;
    if (raw) {
        for (size_t i = 0; raw[i] && j + 1 < out_sz; ++i) {
            unsigned char c = (unsigned char)raw[i];
            if (isalnum(c) || c == '_' || c == '-') {
                out[j++] = (char)c;
            } else if (c == ' ') {
                out[j++] = '_';
            }
        }
    }
    out[j] = '\0';
    /* Strip trailing _preset or empty fallback */
    if (j == 0) {
        snprintf(out, out_sz, "custom_preset");
    }
}

static int cmp_preset_names(const void* a, const void* b) {
    return strcmp((const char*)a, (const char*)b);
}

static void write_vec4_line(FILE* f, const char* key, const float v[4]) {
    fprintf(f, "%s = %.6f %.6f %.6f %.6f\n", key, v[0], v[1], v[2], v[3]);
}

void shader_preset_refresh(ShaderPresetManager* mgr) {
    if (!mgr) return;
    char prev_sel[SHADER_PRESET_NAME_MAX] = {0};
    if (mgr->selected >= 0 && mgr->selected < mgr->count) {
        snprintf(prev_sel, sizeof(prev_sel), "%s", mgr->names[mgr->selected]);
    }

    mgr->count = 0;
    char dir[256];
    get_presets_dir(dir, sizeof(dir));

#ifdef _WIN32
    char pattern[320];
    snprintf(pattern, sizeof(pattern), "%s/*.preset", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (mgr->count >= SHADER_PRESET_MAX_LIST) break;
            char name[SHADER_PRESET_NAME_MAX];
            snprintf(name, sizeof(name), "%s", fd.cFileName);
            char* dot = strrchr(name, '.');
            if (dot && strcmp(dot, ".preset") == 0) *dot = '\0';
            if (name[0]) {
                snprintf(mgr->names[mgr->count], SHADER_PRESET_NAME_MAX, "%s", name);
                mgr->count++;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#endif

    if (mgr->count > 1) {
        qsort(mgr->names, (size_t)mgr->count, SHADER_PRESET_NAME_MAX, cmp_preset_names);
    }
    mgr->selected = 0;
    for (int i = 0; i < mgr->count; ++i) {
        mgr->name_ptrs[i] = mgr->names[i];
        if (prev_sel[0] && strcmp(mgr->names[i], prev_sel) == 0) {
            mgr->selected = i;
        }
    }
}

bool shader_preset_save(ShaderPresetManager* mgr, const char* name, const UberUniforms* u) {
    if (!mgr || !u) return false;
    char clean[SHADER_PRESET_NAME_MAX];
    sanitize_preset_name(name, clean, sizeof(clean));

    char dir[256], path[384];
    get_presets_dir(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/%s.preset", dir, clean);

    FILE* f = fopen(path, "wb");
    if (!f) {
        snprintf(mgr->status_msg, sizeof(mgr->status_msg), "Save failed: %s", clean);
        return false;
    }
    fprintf(f, "# Sokol Toon & Anime VFX Sandbox Shader Preset\n");
    write_vec4_line(f, "light_color",    u->light_color);
    write_vec4_line(f, "shadow_tint",    u->shadow_tint);
    write_vec4_line(f, "shadow_params",  u->shadow_params);
    write_vec4_line(f, "toon_params",    u->toon_params);
    write_vec4_line(f, "outline_params", u->outline_params);
    write_vec4_line(f, "outline_color",  u->outline_color);
    write_vec4_line(f, "debug_params",   u->debug_params);
    for (int i = 0; i < 8; ++i) {
        char key[16];
        snprintf(key, sizeof(key), "play_%d", i);
        write_vec4_line(f, key, u->play[i]);
    }
    fclose(f);

    shader_preset_refresh(mgr);
    for (int i = 0; i < mgr->count; ++i) {
        if (strcmp(mgr->names[i], clean) == 0) {
            mgr->selected = i;
            break;
        }
    }
    snprintf(mgr->input_name, sizeof(mgr->input_name), "%s", clean);
    snprintf(mgr->status_msg, sizeof(mgr->status_msg), "Saved: %s.preset", clean);
    printf("[preset] Saved %s\n", path);
    fflush(stdout);
    return true;
}

bool shader_preset_load(ShaderPresetManager* mgr, const char* name, UberUniforms* u) {
    if (!mgr || !name || !name[0] || !u) return false;
    char dir[256], path[384];
    get_presets_dir(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/%s.preset", dir, name);

    FILE* f = fopen(path, "rb");
    if (!f) {
        snprintf(mgr->status_msg, sizeof(mgr->status_msg), "Load failed: %s", name);
        return false;
    }

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char key[32];
        float v[4];
        if (sscanf(line, "%31s = %f %f %f %f", key, &v[0], &v[1], &v[2], &v[3]) != 5) continue;

        if      (strcmp(key, "light_color")    == 0) memcpy(u->light_color,    v, sizeof(v));
        else if (strcmp(key, "shadow_tint")    == 0) memcpy(u->shadow_tint,    v, sizeof(v));
        else if (strcmp(key, "shadow_params")  == 0) memcpy(u->shadow_params,  v, sizeof(v));
        else if (strcmp(key, "toon_params")    == 0) memcpy(u->toon_params,    v, sizeof(v));
        else if (strcmp(key, "outline_params") == 0) memcpy(u->outline_params, v, sizeof(v));
        else if (strcmp(key, "outline_color")  == 0) memcpy(u->outline_color,  v, sizeof(v));
        else if (strcmp(key, "debug_params")   == 0) memcpy(u->debug_params,   v, sizeof(v));
        else if (strncmp(key, "play_", 5) == 0 && key[5] >= '0' && key[5] <= '7' && key[6] == '\0') {
            int idx = key[5] - '0';
            memcpy(u->play[idx], v, sizeof(v));
        }
    }
    fclose(f);

    snprintf(mgr->input_name, sizeof(mgr->input_name), "%s", name);
    snprintf(mgr->status_msg, sizeof(mgr->status_msg), "Loaded: %s", name);
    printf("[preset] Loaded %s\n", path);
    fflush(stdout);
    return true;
}

bool shader_preset_delete(ShaderPresetManager* mgr, const char* name) {
    if (!mgr || !name || !name[0]) return false;
    char dir[256], path[384];
    get_presets_dir(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/%s.preset", dir, name);

    bool ok = (remove(path) == 0);
    shader_preset_refresh(mgr);
    snprintf(mgr->status_msg, sizeof(mgr->status_msg), ok ? "Deleted: %s" : "Delete failed: %s", name);
    return ok;
}

void shader_preset_capture_defaults(ShaderPresetManager* mgr, const UberUniforms* u) {
    if (!mgr || !u || mgr->has_defaults) return;
    mgr->defaults = *u;
    mgr->has_defaults = true;
}

void shader_preset_reset_defaults(ShaderPresetManager* mgr, UberUniforms* u) {
    if (!mgr || !u || !mgr->has_defaults) return;
    memcpy(u->light_color,    mgr->defaults.light_color,    sizeof(u->light_color));
    memcpy(u->shadow_tint,    mgr->defaults.shadow_tint,    sizeof(u->shadow_tint));
    memcpy(u->shadow_params,  mgr->defaults.shadow_params,  sizeof(u->shadow_params));
    memcpy(u->toon_params,    mgr->defaults.toon_params,    sizeof(u->toon_params));
    memcpy(u->outline_params, mgr->defaults.outline_params, sizeof(u->outline_params));
    memcpy(u->outline_color,  mgr->defaults.outline_color,  sizeof(u->outline_color));
    memcpy(u->debug_params,   mgr->defaults.debug_params,   sizeof(u->debug_params));
    memcpy(u->play,           mgr->defaults.play,           sizeof(u->play));
    snprintf(mgr->status_msg, sizeof(mgr->status_msg), "Reset to startup defaults");
}
#endif
