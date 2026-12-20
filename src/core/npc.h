#ifndef FRONTLINE_NPC_H
#define FRONTLINE_NPC_H

#include "types.h"
#include "map.h"
#include "weapon.h"

#define SPATIAL_DIM 32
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

/* Structure-of-Arrays fixed-capacity pool for cache-friendly 512+ NPC simulation */
typedef struct {
    int count; /* high-water mark */

    uint8_t active[MAX_NPCS];
    uint8_t side[MAX_NPCS];
    uint8_t state[MAX_NPCS];
    uint8_t weapon[MAX_NPCS];
    uint8_t ammo[MAX_NPCS];
    uint8_t squad[MAX_NPCS];
    uint8_t target_obj[MAX_NPCS];
    uint8_t crouching[MAX_NPCS];
    uint8_t helmet_off[MAX_NPCS]; /* popped off by a crisp headshot! */

    int16_t target_id[MAX_NPCS]; /* -1=none, -2=player, >=0=npc index */

    float x[MAX_NPCS];
    float y[MAX_NPCS];
    float z[MAX_NPCS];           /* smooth walkable elevation height! */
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

    /* Intrusive spatial hash grid (4x4 tiles per cell) */
    int16_t grid_head[SPATIAL_CELLS];
    int16_t grid_next[MAX_NPCS];
} NpcPool;

struct GameState;

void npc_pool_reset(NpcPool *pool);
int  npc_spawn(NpcPool *pool, Side side, float x, float y, float yaw,
               WeaponId weap, uint8_t squad, uint8_t target_obj);
void npc_rebuild_spatial(NpcPool *pool);
void npc_update_all(struct GameState *g, float dt);

/* Fast ray-vs-NPC hitscan test using spatial proximity */
int  npc_raycast_hit(const NpcPool *pool, float x0, float y0, float dx, float dy,
                     float max_dist, Side ignore_side, int ignore_idx,
                     float *out_dist, bool *out_headshot, float aim_pitch);

void npc_apply_damage(struct GameState *g, int idx, float dmg, float from_x, float from_y, bool by_player, bool headshot);

#endif /* FRONTLINE_NPC_H */
