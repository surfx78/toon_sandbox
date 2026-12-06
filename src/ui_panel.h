#pragma once
#include <stdbool.h>
#include "sokol_app.h"
#include "sandbox_types.h"
#include "asset_loader.h"

typedef struct {
    UberUniforms* uber;
    SandboxAssets* assets;
    int* active_mesh;
    bool* paused;
    bool request_force_reload;
    // [[ANCHOR:UI_CTX_FIELDS]]
} SandboxUiState;

void ui_init(void);
void ui_shutdown(void);
bool ui_handle_event(const sapp_event* ev);
void ui_build_frame(SandboxUiState* ui);
void ui_render(void);