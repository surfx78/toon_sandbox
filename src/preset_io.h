#pragma once
#include <stdbool.h>
#include "sandbox_types.h"

bool preset_save_binary(const char* path, const UberUniforms* uber);
bool preset_load_binary(const char* path, UberUniforms* uber);