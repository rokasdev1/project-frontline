#ifndef FRONTLINE_WEAPON_H
#define FRONTLINE_WEAPON_H

#include "types.h"

typedef enum {
    WEAP_RIFLE = 0,
    WEAP_SMG = 1,
    WEAP_PISTOL = 2,
    WEAP_MINIGUN = 3,
    WEAP_ROCKET = 4,
    WEAP_SHOTGUN = 5,   /* Chest-exclusive M1897 Trench Shotgun (8-pellet devastating CQB!) */
    WEAP_STG44 = 6,     /* Chest-exclusive STG-44 / BAR Assault Rifle (hard-hitting precision auto!) */
    WEAP_COUNT = 7
} WeaponId;

typedef struct {
    const char *name_attacker;
    const char *name_defender;
    float damage;
    float fire_interval;
    float reload_time;
    float spread_hip;
    float spread_ads;
    float recoil_kick;
    float range;
    int   mag_size;
    int   start_reserve;
    bool  automatic;
    int   sfx_id;
} WeaponDef;

const WeaponDef *weapon_get_def(WeaponId id);
const char      *weapon_name_for_side(WeaponId id, Side side);

#endif /* FRONTLINE_WEAPON_H */
