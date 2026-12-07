#include "camera_rig.h"
#include <cglm/cglm.h>
#include <math.h>
#include <string.h>

void rig_init(CameraLightRig* rig) {
    memset(rig, 0, sizeof(*rig));
    rig->target[1] = -0.40f;
    rig->yaw = 0.42f;
    rig->pitch = 0.34f;
    rig->distance = 7.4f;
    rig->fov_deg = 45.0f;
    rig->light_azimuth = 0.8f;
    rig->light_elevation = 0.7f;
    rig->light_ortho_extent = 10.5f;
}

void rig_handle_event(CameraLightRig* rig, const sapp_event* ev, bool ui_captured_mouse) {
    if (ui_captured_mouse) {
        rig->dragging_orbit = rig->dragging_pan = rig->dragging_light = false;
        return;
    }
    switch (ev->type) {
        case SAPP_EVENTTYPE_MOUSE_DOWN:
            rig->last_mouse_x = ev->mouse_x;
            rig->last_mouse_y = ev->mouse_y;
            if (ev->mouse_button == SAPP_MOUSEBUTTON_LEFT)   rig->dragging_orbit = true;
            if (ev->mouse_button == SAPP_MOUSEBUTTON_MIDDLE) rig->dragging_pan   = true;
            if (ev->mouse_button == SAPP_MOUSEBUTTON_RIGHT)  rig->dragging_light = true;
            break;
        case SAPP_EVENTTYPE_MOUSE_UP:
            if (ev->mouse_button == SAPP_MOUSEBUTTON_LEFT)   rig->dragging_orbit = false;
            if (ev->mouse_button == SAPP_MOUSEBUTTON_MIDDLE) rig->dragging_pan   = false;
            if (ev->mouse_button == SAPP_MOUSEBUTTON_RIGHT)  rig->dragging_light = false;
            break;
        case SAPP_EVENTTYPE_MOUSE_MOVE: {
            float dx = ev->mouse_x - rig->last_mouse_x;
            float dy = ev->mouse_y - rig->last_mouse_y;
            rig->last_mouse_x = ev->mouse_x;
            rig->last_mouse_y = ev->mouse_y;

            if (rig->dragging_orbit) {
                rig->yaw   -= dx * 0.008f;
                rig->pitch += dy * 0.008f;
                if (rig->pitch >  1.45f) rig->pitch =  1.45f;
                if (rig->pitch < -1.45f) rig->pitch = -1.45f;
            }
            if (rig->dragging_light) {
                rig->light_azimuth   -= dx * 0.01f;
                rig->light_elevation += dy * 0.01f;
                if (rig->light_elevation >  1.50f) rig->light_elevation =  1.50f;
                if (rig->light_elevation < -0.50f) rig->light_elevation = -0.50f;
            }
            if (rig->dragging_pan) {
                float pan_speed = rig->distance * 0.002f;
                rig->target[0] -= cosf(rig->yaw) * dx * pan_speed;
                rig->target[2] += sinf(rig->yaw) * dx * pan_speed;
                rig->target[1] += dy * pan_speed;
            }
            break;
        }
        case SAPP_EVENTTYPE_MOUSE_SCROLL:
            rig->distance -= ev->scroll_y * 0.35f;
            if (rig->distance < 0.75f) rig->distance = 0.75f;
            if (rig->distance > 25.0f) rig->distance = 25.0f;
            break;
        default: break;
    }
}

void rig_update_uniforms(const CameraLightRig* rig, UberUniforms* uber, float aspect) {
    vec3 eye = {
        rig->target[0] + rig->distance * cosf(rig->pitch) * sinf(rig->yaw),
        rig->target[1] + rig->distance * sinf(rig->pitch),
        rig->target[2] + rig->distance * cosf(rig->pitch) * cosf(rig->yaw)
    };
    vec3 center = { rig->target[0], rig->target[1], rig->target[2] };
    vec3 up = { 0.0f, 1.0f, 0.0f };

    mat4 model, view, proj, vp, inv_vp;
    glm_mat4_identity(model);
    glm_lookat(eye, center, up, view);
    glm_perspective(glm_rad(rig->fov_deg), aspect > 0.01f ? aspect : 1.0f, 0.1f, 100.0f, proj);
    glm_mat4_mul(proj, view, vp);
    glm_mat4_inv(vp, inv_vp);

    memcpy(uber->model,         model,  sizeof(mat4));
    memcpy(uber->view,          view,   sizeof(mat4));
    memcpy(uber->proj,          proj,   sizeof(mat4));
    memcpy(uber->view_proj,     vp,     sizeof(mat4));
    memcpy(uber->inv_view_proj, inv_vp, sizeof(mat4));

    uber->camera_pos[0] = eye[0];
    uber->camera_pos[1] = eye[1];
    uber->camera_pos[2] = eye[2];
    uber->camera_pos[3] = 1.0f;

    /* Directional Light Vector & Orthographic Light-Space Matrix */
    vec3 ldir = {
        cosf(rig->light_elevation) * sinf(rig->light_azimuth),
        sinf(rig->light_elevation),
        cosf(rig->light_elevation) * cosf(rig->light_azimuth)
    };
    glm_vec3_normalize(ldir);
    uber->light_dir[0] = ldir[0];
    uber->light_dir[1] = ldir[1];
    uber->light_dir[2] = ldir[2];

    vec3 light_eye = { ldir[0] * 8.0f, ldir[1] * 8.0f, ldir[2] * 8.0f };
    vec3 origin = { 0.0f, 0.0f, 0.0f };
    mat4 lview, lproj, lspace;
    glm_lookat(light_eye, origin, up, lview);
    float e = rig->light_ortho_extent;
    glm_ortho(-e, e, -e, e, 0.5f, 24.0f, lproj);
    glm_mat4_mul(lproj, lview, lspace);
    memcpy(uber->light_space, lspace, sizeof(mat4));
}