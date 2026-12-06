#pragma once
#include "sokol_app.h"
#include "sandbox_types.h"

typedef struct {
    float target[3];
    float yaw;
    float pitch;
    float distance;
    float fov_deg;

    /* Separate directional light rig angles */
    float light_azimuth;
    float light_elevation;
    float light_ortho_extent;

    bool dragging_orbit;
    bool dragging_pan;
    bool dragging_light;
    float last_mouse_x;
    float last_mouse_y;
} CameraLightRig;

void rig_init(CameraLightRig* rig);
void rig_handle_event(CameraLightRig* rig, const sapp_event* ev, bool ui_captured_mouse);
void rig_update_uniforms(const CameraLightRig* rig, UberUniforms* uber, float aspect);