#include "weapon.h"
#include "audio.h"

static const WeaponDef WEAPON_DEFS[WEAP_COUNT] = {
    [WEAP_RIFLE] = {
        .name_attacker = "KARABINER 98K",
        .name_defender = "KBK WZ. 29",
        .damage        = 68.0f,
        .fire_interval = 0.88f,
        .reload_time   = 1.95f,
        .spread_hip    = 0.022f,
        .spread_ads    = 0.004f,
        .recoil_kick   = 0.048f,
        .range         = 44.0f,
        .mag_size      = 5,
        .start_reserve = 55,
        .automatic     = false,
        .sfx_id        = SFX_RIFLE
    },
    [WEAP_SMG] = {
        .name_attacker = "MP 38",
        .name_defender = "PM WZ. 39 MORS",
        .damage        = 25.0f,
        .fire_interval = 0.105f,
        .reload_time   = 1.80f,
        .spread_hip    = 0.052f,
        .spread_ads    = 0.020f,
        .recoil_kick   = 0.016f,
        .range         = 26.0f,
        .mag_size      = 32,
        .start_reserve = 128,
        .automatic     = true,
        .sfx_id        = SFX_SMG
    },
    [WEAP_PISTOL] = {
        .name_attacker = "P08 LUGER",
        .name_defender = "VIS WZ. 35",
        .damage        = 34.0f,
        .fire_interval = 0.24f,
        .reload_time   = 1.30f,
        .spread_hip    = 0.034f,
        .spread_ads    = 0.012f,
        .recoil_kick   = 0.024f,
        .range         = 21.0f,
        .mag_size      = 8,
        .start_reserve = 40,
        .automatic     = false,
        .sfx_id        = SFX_PISTOL
    },
    [WEAP_MINIGUN] = {
        .name_attacker = "MG-134 ROTARY",
        .name_defender = "CKM-6 ROTARY",
        .damage        = 24.0f,
        .fire_interval = 0.048f,
        .reload_time   = 2.60f,
        .spread_hip    = 0.064f,
        .spread_ads    = 0.032f,
        .recoil_kick   = 0.011f,
        .range         = 34.0f,
        .mag_size      = 150,
        .start_reserve = 300,
        .automatic     = true,
        .sfx_id        = SFX_MINIGUN
    },
    [WEAP_ROCKET] = {
        .name_attacker = "PANZERFAUST 60",
        .name_defender = "PIAT LAUNCHER",
        .damage        = 260.0f,
        .fire_interval = 1.15f,
        .reload_time   = 1.65f,
        .spread_hip    = 0.008f,
        .spread_ads    = 0.002f,
        .recoil_kick   = 0.075f,
        .range         = 85.0f,
        .mag_size      = 1,
        .start_reserve = 5,
        .automatic     = false,
        .sfx_id        = SFX_ROCKET_FIRE
    },
    [WEAP_SHOTGUN] = {
        .name_attacker = "M1897 TRENCH",
        .name_defender = "TRENCH SHOTGUN",
        .damage        = 28.0f, /* x8 pellets = 224 point-blank street devastation! */
        .fire_interval = 0.72f,
        .reload_time   = 1.75f,
        .spread_hip    = 0.095f,
        .spread_ads    = 0.055f,
        .recoil_kick   = 0.062f,
        .range         = 19.0f,
        .mag_size      = 6,
        .start_reserve = 36,
        .automatic     = false,
        .sfx_id        = SFX_RIFLE
    },
    [WEAP_STG44] = {
        .name_attacker = "STG-44 ASSAULT",
        .name_defender = "BROWNING BAR",
        .damage        = 46.0f,
        .fire_interval = 0.115f,
        .reload_time   = 1.85f,
        .spread_hip    = 0.032f,
        .spread_ads    = 0.009f,
        .recoil_kick   = 0.020f,
        .range         = 44.0f,
        .mag_size      = 30,
        .start_reserve = 150,
        .automatic     = true,
        .sfx_id        = SFX_SMG
    }
};

const WeaponDef *weapon_get_def(WeaponId id) {
    if ((unsigned)id >= WEAP_COUNT) return &WEAPON_DEFS[0];
    return &WEAPON_DEFS[id];
}

const char *weapon_name_for_side(WeaponId id, Side side) {
    const WeaponDef *d = weapon_get_def(id);
    return (side == SIDE_ATTACKER) ? d->name_attacker : d->name_defender;
}
