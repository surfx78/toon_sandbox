#pragma once
#include <stdbool.h>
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
} ToonVfxParams;

void toon_vfx_init(void);
void toon_vfx_poll_hotreload(bool force);
void toon_vfx_update(float dt);
void toon_vfx_draw(const UberUniforms* uber);
void toon_vfx_destroy(void);

ToonVfxParams* toon_vfx_get_params(void);
void toon_vfx_reset_params(void);
void toon_vfx_trigger(ToonVfxId id, float x, float y, float z, float scale);
void toon_vfx_clear(void);
int  toon_vfx_active_count(void);