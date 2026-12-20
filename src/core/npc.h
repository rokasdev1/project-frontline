#ifndef FRONTLINE_NPC_H
#define FRONTLINE_NPC_H

#include "types.h"
#include "map.h"
#include "weapon.h"

/* 64x64 spatial hash grid (4x4 tiles per cell covering full 256x256 massive worlds!) */
#define SPATIAL_DIM 64
#define SPATIAL_CELLS (SPATIAL_DIM * SPATIAL_DIM)

typedef enum {
    AI_ADVANCE = 0,
    AI_ENGAGE,
    AI_SEEK_COVER,
    AI_IN_COVER,
    AI_DEFEND,
    AI_RETREAT,
    AI_DEAD
} NpcState;

typedef struct {
    int count;

    uint8_t active[MAX_NPCS];
    uint8_t side[MAX_NPCS];
    uint8_t state[MAX_NPCS];
    uint8_t weapon[MAX_NPCS];
    uint8_t ammo[MAX_NPCS];
    uint8_t squad[MAX_NPCS];
    uint8_t target_obj[MAX_NPCS];
    uint8_t crouching[MAX_NPCS];
    uint8_t helmet_off[MAX_NPCS];
    uint8_t is_bomber[MAX_NPCS]; /* Heavy Grenadier/Rocket Juggernaut (320 HP!) */
    uint8_t is_sniper[MAX_NPCS]; /* Boss Event: Rooftop Ace Sniper w/ gleaming scope glint! */

    int16_t target_id[MAX_NPCS];

    float x[MAX_NPCS];
    float y[MAX_NPCS];
    float z[MAX_NPCS];
    float vx[MAX_NPCS];
    float vy[MAX_NPCS];
    float yaw[MAX_NPCS];
    float hp[MAX_NPCS];
    float suppression[MAX_NPCS];
    float fire_cd[MAX_NPCS];
    float reload_t[MAX_NPCS];
    float anim_t[MAX_NPCS];
    float flash_t[MAX_NPCS];
    float hurt_t[MAX_NPCS];
    float state_t[MAX_NPCS];
    float cover_x[MAX_NPCS];
    float cover_y[MAX_NPCS];
    float dead_t[MAX_NPCS];
    float step_t[MAX_NPCS];
    float spotted_t[MAX_NPCS]; /* Battlefield 3D [Q] Spot timer */
    float last_seen_x[MAX_NPCS]; /* Smarter AI: remembers & actively chases player around corners! */
    float last_seen_y[MAX_NPCS];
    float chase_t[MAX_NPCS];

    int16_t grid_head[SPATIAL_CELLS];
    int16_t grid_next[MAX_NPCS];
} NpcPool;

struct GameState;

void npc_pool_reset(NpcPool *pool);
int  npc_spawn(NpcPool *pool, Side side, float x, float y, float yaw,
               WeaponId weap, uint8_t squad, uint8_t target_obj);
void npc_rebuild_spatial(NpcPool *pool);
void npc_update_all(struct GameState *g, float dt);

int  npc_raycast_hit(const NpcPool *pool, float x0, float y0, float dx, float dy,
                     float max_dist, Side ignore_side, int ignore_idx,
                     float *out_dist, bool *out_headshot, float aim_pitch, float shooter_z);

void npc_apply_damage(struct GameState *g, int idx, float dmg, float from_x, float from_y, bool by_player, bool headshot);

#endif /* FRONTLINE_NPC_H */
