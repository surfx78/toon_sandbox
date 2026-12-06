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