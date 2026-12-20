#ifndef FRONTLINE_MAP_H
#define FRONTLINE_MAP_H

#include "types.h"
#include "config.h"

typedef enum {
    CELL_OPEN = 0,
    CELL_SOLID = 1,
    CELL_WINDOW = 2,
    CELL_DOORWAY = 3,
    CELL_LOW_COVER = 4,
    CELL_PILLAR = 5
} CellKind;

enum {
    CELL_FLAG_INDOOR     = 1 << 0,
    CELL_FLAG_COVER_SPOT = 1 << 1,
    CELL_FLAG_DAMAGED    = 1 << 2,
    CELL_FLAG_RAIL_NS    = 1 << 3,
    CELL_FLAG_RAIL_EW    = 1 << 4
};

/* Procedural texture IDs */
typedef enum {
    TEX_BRICK_RED = 0,
    TEX_PLASTER_OCHRE,
    TEX_PLASTER_CREAM,
    TEX_BRICK_DAMAGED,
    TEX_SHOPFRONT,
    TEX_TENEMENT_WIN,
    TEX_LIMESTONE,
    TEX_LIMESTONE_WIN,
    TEX_RAIL_DEPOT,
    TEX_WOOD_DOOR,
    TEX_SANDBAG,
    TEX_BARRICADE,
    TEX_RUBBLE,
    TEX_VEHICLE_STEEL,
    TEX_TRAM_SIDE,
    TEX_COBBLE,
    TEX_SIDEWALK,
    TEX_RAIL_GRAVEL,
    TEX_WOOD_FLOOR,
    TEX_MARBLE_FLOOR,
    TEX_PLASTER_CEIL,
    TEX_DIRT_CRATER,
    TEX_COUNT
} TexId;

typedef enum {
    PROP_LAMP = 0,
    PROP_TREE,
    PROP_RUBBLE_PILE,
    PROP_CRATE,
    PROP_SMOKE_FIRE,
    PROP_FLAG_POL,
    PROP_FLAG_GER,
    PROP_SANDBAG_PROP,
    PROP_BARREL,
    PROP_COUNT
} PropKind;

typedef struct {
    uint8_t kind;
    uint8_t wall_tex;
    uint8_t upper_tex;
    uint8_t floor_tex;
    uint8_t height_q;   /* ceiling/wall top height in 1/32 units (32 = 1.0 story) */
    uint8_t floor_h_q;  /* walkable floor elevation in 1/32 units (0=street, 24=0.75 elevated!) */
    uint8_t flags;
    uint8_t light;      /* 0..255 ambient occlusion / indoor light */
    uint8_t district;   /* 0=Airfield, 1=BunkerHill, 2=Foundry, 3=Viaduct, 4=OldTown, 5=Citadel */
} MapCell;

typedef struct {
    float x, y;
    uint8_t kind;
    uint8_t pad;
    float scale;
} MapProp;

typedef struct {
    char  name[40];
    float x, y;
    float radius;
    float capture;      /* -1.0 = full defender, +1.0 = full attacker */
    Side  owner;
    int   attacker_count;
    int   defender_count;
} Objective;

/* 5 precomputed BFS flow fields: 0..2 = objectives, 3 = attacker base, 4 = defender base */
#define FLOW_COUNT 5

typedef struct {
    MapCell   cells[MAP_CELLS];
    uint16_t  flow_dist[FLOW_COUNT][MAP_CELLS];
    int8_t    flow_dx[FLOW_COUNT][MAP_CELLS];
    int8_t    flow_dy[FLOW_COUNT][MAP_CELLS];

    Objective objectives[MAX_OBJECTIVES];
    MapProp   props[MAX_PROPS];
    int       prop_count;

    Vec2      attacker_spawns[6];
    int       attacker_spawn_count;
    Vec2      defender_spawns[6];
    int       defender_spawn_count;

    /* Cover spot lookup list for fast AI cover queries */
    uint16_t  cover_tiles[3072];
    int       cover_tile_count;

    /* Fortnite-style Loot Chest candidate spawns across all 6 map zones */
    Vec2      chest_spawns[32];
    int       chest_spawn_count;
} GameMap;

void map_build_warsaw(GameMap *m, uint32_t seed, int fortification);
void map_build_flow_fields(GameMap *m);

static inline bool map_in_bounds(int x, int y) {
    return (unsigned)x < MAP_W && (unsigned)y < MAP_H;
}

static inline const MapCell *map_at(const GameMap *m, int x, int y) {
    if (!map_in_bounds(x, y)) return &m->cells[0];
    return &m->cells[y * MAP_W + x];
}

static inline bool map_is_walkable(const GameMap *m, int x, int y) {
    if (!map_in_bounds(x, y)) return false;
    uint8_t k = m->cells[y * MAP_W + x].kind;
    return (k == CELL_OPEN || k == CELL_DOORWAY);
}

static inline float map_cell_height(const MapCell *c) {
    return (float)c->height_q * (1.0f / 32.0f);
}

static inline float map_floor_height(const MapCell *c) {
    return (float)c->floor_h_q * (1.0f / 32.0f);
}

/* Circle-vs-grid collision resolution; if jump_z > 0.24f, allows vaulting over low sandbags/barricades */
bool map_resolve_circle_z(const GameMap *m, float *x, float *y, float radius, float jump_z);
static inline bool map_resolve_circle(const GameMap *m, float *x, float *y, float radius) {
    return map_resolve_circle_z(m, x, y, radius, 0.0f);
}

/* Fast DDA line-of-sight & bullet raycast.
   If ignore_low_cover is true, rays above waist height pass over CELL_LOW_COVER and through CELL_WINDOW. */
bool map_raycast(const GameMap *m, float x0, float y0, float x1, float y1,
                 bool bullet_mode, float *hit_dist, float *hit_x, float *hit_y, uint8_t *hit_kind);

/* Sample flow direction toward target_idx (0..4) */
void map_sample_flow(const GameMap *m, int target_idx, float x, float y, float *out_dx, float *out_dy);

/* Find best nearby cover tile facing away from threat (tx, ty) */
bool map_find_cover(const GameMap *m, float x, float y, float threat_x, float threat_y,
                    float max_dist, float *out_x, float *out_y);

#endif /* FRONTLINE_MAP_H */
