#pragma once
#include <stdbool.h>
#include "sokol_app.h"
#include "sandbox_types.h"

typedef enum {
    TOON_VFX_NONE = 0,
    TOON_VFX_ANTICIPATION_SMALL,
    TOON_VFX_ANTICIPATION_LARGE,
    TOON_VFX_MUZZLE_FLASH,
    TOON_VFX_GROUND_SHOCKWAVE,
    TOON_VFX_AIR_SHOCKWAVE,
    TOON_VFX_SPARKLING_STARS,
    TOON_VFX_GROUND_EXPLOSION_SMALL,
    TOON_VFX_GROUND_EXPLOSION_LARGE,
    TOON_VFX_AIR_EXPLOSION_SMALL,
    TOON_VFX_AIR_EXPLOSION_LARGE,
    TOON_VFX_COUNT
} ToonVfxId;

typedef struct {
    float scale;
    float speed;
    float anticipation_mult;
    float billow_amp;
    float glow_intensity;
    float smoke_underglow;
    float air_height;
    float color_core[3];
    float color_flame[3];
    /* Phase 4: Viewport Click-to-Spawn, Camera Shake & Impact-Frame Flash */
    int   click_to_spawn;
    int   active_vfx;
    float shake_strength;
    float impact_strength;
    int   impact_style; /* 0 = Sakuga B&W Ink, 1 = Inverted Negative, 2 = White + Ink Spikes */
} ToonVfxParams;

void toon_vfx_init(void);
void toon_vfx_poll_hotreload(bool force);
void toon_vfx_update(float dt);
void toon_vfx_draw(const UberUniforms* uber);
void toon_vfx_destroy(void);

ToonVfxParams* toon_vfx_get_params(void);
void toon_vfx_reset_params(void);
void toon_vfx_trigger(ToonVfxId id, float x, float y, float z, float scale);
void toon_vfx_trigger_impact_test(float x, float y, float z);
void toon_vfx_handle_mouse_event(const sapp_event* ev, const UberUniforms* uber, bool ui_wants_mouse);
void toon_vfx_apply_camera_shake(UberUniforms* uber);
void toon_vfx_fill_post_uniforms(UberUniforms* uber);
void toon_vfx_clear(void);
int  toon_vfx_active_count(void);