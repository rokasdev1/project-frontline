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
    CELL_FLAG_RAIL_NS       = 1 << 3,
    CELL_FLAG_RAIL_EW       = 1 << 4,
    CELL_FLAG_WATER         = 1 << 5,
    CELL_FLAG_DESTRUCTIBLE  = 1 << 6
};

/* 48 Cohesive True 128x128 DOOM/Ion-Fury Dense Pixel-Art Tiles (3 x 4x4 Nano Banana 3 sheets!) */
typedef enum {
    /* Sheet 1 (0..15): Kaunas & European Stone, Brick, Masonry, Storefronts, Roofs & Paving */
    TEX_KAUNAS_MOD = 0,
    TEX_KAUNAS_ARTDECO = 1,
    TEX_SOBORAS_STONE = 2,
    TEX_THEATRE_OCHRE = 3,
    TEX_BRICK_RED = 4,
    TEX_SHOPFRONT = 5,
    TEX_TENEMENT_WIN = 6,
    TEX_BUNKER_CONC = 7,
    TEX_LAISVES_PAVE = 8,
    TEX_WET_COBBLE = 9,
    TEX_ASPHALT = 10,
    TEX_OAK_PARQUET = 11,
    TEX_COPPER_DOME = 12,
    TEX_SLATE_ROOF = 13,
    TEX_SANDBAG = 14,
    TEX_SCORCH_RUBBLE = 15,

    /* Sheet 2 (16..31): Nature, Desert, Water, Tank/Jeep Armor, Chests & DOOM Gunmetal/Walnut */
    TEX_LINDEN_BARK = 16,
    TEX_LINDEN_LEAF = 17,
    TEX_FOREST_FLOOR = 18,
    TEX_OASIS_WATER = 19,
    TEX_DESERT_SAND = 20,
    TEX_KASBAH_PLASTER = 21,
    TEX_CANYON_ROCK = 22,
    TEX_INTERIOR_WALL = 23,
    TEX_TANK_ARMOR = 24,
    TEX_TANK_TREAD = 25,
    TEX_JEEP_BODY = 26,
    TEX_JEEP_TIRE = 27,
    TEX_CHEST_FRONT = 28,
    TEX_CHEST_LEGEND = 29,
    TEX_GUN_METAL = 30,
    TEX_GUN_WOOD = 31,

    /* Sheet 3 (32..47): DOOM Chiseled HUD Plate, Live WWII Soldier Portraits & Alpha-Keyed Sprites! */
    TEX_HUD_METAL = 32,
    TEX_FACE_OK = 33,
    TEX_FACE_HURT = 34,
    TEX_FACE_GRIN = 35,
    TEX_SPR_GER = 36,
    TEX_SPR_POL = 37,
    TEX_SPR_BOMBER = 38,
    TEX_SPR_DEAD = 39,
    TEX_SPR_EXP0 = 40,
    TEX_SPR_EXP1 = 41,
    TEX_SPR_EXP2 = 42,
    TEX_SPR_EXP3 = 43,
    TEX_SPR_FIRE0 = 44,
    TEX_SPR_FIRE1 = 45,
    TEX_SPR_FLASH = 46,
    TEX_SPR_SMOKE = 47,

    /* Sheet 4 (48..63): 8-Directional DOOM Soldiers (Side/BackDiag/Back/Fire) & Pixel-Art Props! */
    TEX_SPR_GER_SIDE = 48,
    TEX_SPR_GER_BACKDIAG = 49,
    TEX_SPR_GER_BACK = 50,
    TEX_SPR_GER_FIRE = 51,
    TEX_SPR_POL_SIDE = 52,
    TEX_SPR_POL_BACKDIAG = 53,
    TEX_SPR_POL_BACK = 54,
    TEX_SPR_POL_FIRE = 55,
    TEX_SPR_BOMB_SIDE = 56,
    TEX_SPR_BOMB_BACKDIAG = 57,
    TEX_SPR_BOMB_BACK = 58,
    TEX_SPR_BRAZIER0 = 59,
    TEX_SPR_BRAZIER1 = 60,
    TEX_SPR_TREE = 61,
    TEX_SPR_LAMP = 62,
    TEX_SPR_FOUNTAIN = 63,

    /* Sheet 5 (64..79): Hand-Drawn Classic DOOM First-Person Weapon Sprites (All 7 Guns + Heavy Tank 88mm!) */
    TEX_WP_RIFLE = 64,
    TEX_WP_RIFLE_F = 65,
    TEX_WP_SMG = 66,
    TEX_WP_SMG_F = 67,
    TEX_WP_PISTOL = 68,
    TEX_WP_PISTOL_F = 69,
    TEX_WP_MINIGUN = 70,
    TEX_WP_MINIGUN_F = 71,
    TEX_WP_RPG = 72,
    TEX_WP_RPG_F = 73,
    TEX_WP_SHOTGUN = 74,
    TEX_WP_SHOTGUN_F = 75,
    TEX_WP_STG44 = 76,
    TEX_WP_STG44_F = 77,
    TEX_WP_TANK88 = 78,
    TEX_WP_TANK88_F = 79,

    /* Sheet 6 (80..95): Maintenance Bunker Concrete/Vents/Blast Doors/Catwalks/Turbines + Centered Kar98k & MP40! */
    TEX_MAINT_WALL = 80,
    TEX_MAINT_VENT = 81,
    TEX_MAINT_DOOR = 82,
    TEX_MAINT_FLOOR = 83,
    TEX_MAINT_CEIL = 84,
    TEX_MAINT_GRATE = 85,
    TEX_MAINT_GEN = 86,
    TEX_MAINT_CRATE = 87,
    TEX_SPR_REDLIGHT = 88,
    TEX_SPR_CEILLAMP = 89,
    TEX_SPR_LADDER = 90,
    TEX_SPR_TURBINE = 91,
    TEX_WP_KAR_C = 92,
    TEX_WP_KAR_CF = 93,
    TEX_WP_MP40_C = 94,
    TEX_WP_MP40_CF = 95,

    TEX_COUNT = 96,

    /* Unified semantic aliases -> 100% cohesive DOOM pixel-art across all 4 maps! */
    TEX_PLASTER_OCHRE   = TEX_THEATRE_OCHRE,
    TEX_LIMESTONE       = TEX_KAUNAS_MOD,
    TEX_LIMESTONE_WIN   = TEX_KAUNAS_ARTDECO,
    TEX_RAIL_DEPOT      = TEX_BRICK_RED,
    TEX_PLASTER_CREAM   = TEX_KAUNAS_MOD,
    TEX_WOOD_DOOR       = TEX_SHOPFRONT,
    TEX_VEHICLE_STEEL   = TEX_BUNKER_CONC,
    TEX_TRAM_SIDE       = TEX_BUNKER_CONC,
    TEX_COBBLE          = TEX_WET_COBBLE,
    TEX_SIDEWALK        = TEX_LAISVES_PAVE,
    TEX_RAIL_GRAVEL     = TEX_SCORCH_RUBBLE,
    TEX_WOOD_FLOOR      = TEX_OAK_PARQUET,
    TEX_MUD_ROAD        = TEX_FOREST_FLOOR,
    TEX_PINE_BARK       = TEX_LINDEN_BARK,
    TEX_LOG_WALL        = TEX_OAK_PARQUET,
    TEX_HALF_TIMBER     = TEX_TENEMENT_WIN,
    TEX_CHAPEL_STONE    = TEX_SOBORAS_STONE,
    TEX_BRIDGE_STONE    = TEX_SOBORAS_STONE,
    TEX_RIVER_WATER     = TEX_OASIS_WATER,
    TEX_TRENCH_WOOD     = TEX_OAK_PARQUET,
    TEX_HEDGEROW        = TEX_LINDEN_LEAF,
    TEX_CABIN_FLOOR     = TEX_OAK_PARQUET,
    TEX_CLIFF_ROCK      = TEX_CANYON_ROCK,
    TEX_CHAPEL_WIN      = TEX_THEATRE_OCHRE,
    TEX_SANDSTONE       = TEX_KASBAH_PLASTER,
    TEX_ARAB_DOOR       = TEX_SHOPFRONT,
    TEX_BAZAAR_SHOP     = TEX_SHOPFRONT,
    TEX_DESERT_PARAPET  = TEX_SANDBAG,
    TEX_MARBLE_FACADE   = TEX_KAUNAS_ARTDECO,
    TEX_CATHEDRAL_WIN   = TEX_THEATRE_OCHRE,
    TEX_ARTDECO_STATION = TEX_KAUNAS_ARTDECO,
    TEX_HARBOR_PIER     = TEX_LAISVES_PAVE,
    TEX_CARGO_HULL      = TEX_BUNKER_CONC,
    TEX_DESERT_CRACKED  = TEX_DESERT_SAND,
    TEX_TRAVERTINE      = TEX_SOBORAS_STONE,
    TEX_SOLDIER_GER     = TEX_JEEP_BODY,
    TEX_SOLDIER_POL     = TEX_SANDBAG,
    TEX_SOLDIER_BOMBER  = TEX_TANK_ARMOR,
    TEX_HELMET_STEEL    = TEX_TANK_ARMOR,
    TEX_JEEP_GRILLE     = TEX_BUNKER_CONC,
    TEX_JEEP_INTERIOR   = TEX_OAK_PARQUET,
    TEX_CHEST_LID       = TEX_CHEST_FRONT,
    TEX_MEDKIT_CASE     = TEX_CHEST_FRONT,
    TEX_GUN_GOLD        = TEX_CHEST_LEGEND,
    TEX_AMMO_CRATE      = TEX_CHEST_FRONT,
    TEX_KAUNAS_BRICK    = TEX_BRICK_RED,
    TEX_LAISVES_SHOP    = TEX_SHOPFRONT,
    TEX_BONFIRE_LOGS    = TEX_LINDEN_BARK,
    TEX_BRICK_DAMAGED   = TEX_SCORCH_RUBBLE,
    TEX_BARRICADE       = TEX_SANDBAG,
    TEX_RUBBLE          = TEX_SCORCH_RUBBLE,
    TEX_MARBLE_FLOOR    = TEX_LAISVES_PAVE,
    TEX_PLASTER_CEIL    = TEX_BUNKER_CONC,
    TEX_DIRT_CRATER     = TEX_SCORCH_RUBBLE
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
    PROP_PALM,
    PROP_FOUNTAIN,
    PROP_BENCH,
    PROP_BRAZIER,
    PROP_CEILLAMP,
    PROP_TURBINE,
    PROP_LADDER,
    PROP_PANEL,
    PROP_COUNT
} PropKind;

#define MAX_BUILDINGS 64

typedef struct {
    uint8_t kind;
    uint8_t wall_tex;
    uint8_t upper_tex;
    uint8_t floor_tex;
    uint8_t height_q;   /* wall top height in 1/32 units (32 = 1.0 story) */
    uint8_t floor_h_q;  /* walkable elevation height in 1/32 units (stairs/2nd floors/bridges!) */
    uint8_t flags;
    uint8_t light;      /* 0..255 real-time raytraced sun shadow + radiosity bounce light! */
    uint8_t district;
    uint8_t bld_id;     /* 1..63 building group ID for structural collapse! */
    uint8_t scorch;     /* 0..255 persistent tire tracks / tank treads / scorch scars! */
    uint8_t roof_tex;   /* roof material for WebGL2 3D roofs & copper domes! */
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

/* 7 precomputed BFS flow fields: 0..4 = objectives, 5 = attacker base, 6 = defender base */
#define FLOW_COUNT 7

typedef struct {
    MapId     id;
    int       width;
    int       height;
    int       obj_count; /* 3 on Operation Citadel, 5 on massive 256x256 maps! */

    MapCell   cells[MAP_CELLS];
    uint16_t  flow_dist[FLOW_COUNT][MAP_CELLS];
    int8_t    flow_dx[FLOW_COUNT][MAP_CELLS];
    int8_t    flow_dy[FLOW_COUNT][MAP_CELLS];

    Objective objectives[MAX_OBJECTIVES];
    MapProp   props[MAX_PROPS];
    int       prop_count;

    Vec2      attacker_spawns[8];
    int       attacker_spawn_count;
    Vec2      defender_spawns[8];
    int       defender_spawn_count;

    /* Cover spot lookup list for fast AI cover queries */
    uint32_t  cover_tiles[6144];
    int       cover_tile_count;

    /* Fortnite-style Loot Chest candidate spawns */
    Vec2      chest_spawns[48];
    int       chest_spawn_count;

    /* Motorized WWII Vehicles (Scout Jeeps + Heavy Tanks!) */
    Vec2      vehicle_spawns[MAX_VEHICLES];
    float     vehicle_yaws[MAX_VEHICLES];
    uint8_t   vehicle_kinds[MAX_VEHICLES]; /* 0 = Scout Jeep, 1 = Heavy WWII Tank */
    int       vehicle_spawn_count;

    /* Structural Collapse tracking per building block */
    uint16_t  bld_walls_init[MAX_BUILDINGS];
    uint16_t  bld_walls_rem[MAX_BUILDINGS];
    uint8_t   bld_collapsed[MAX_BUILDINGS];
    int       buildings_collapsed;
    int       walls_destroyed;

    /* Openable Sliding Steel Bunker Blast Doors (press [E] or approach!) */
    int       door_tx[64];
    int       door_ty[64];
    uint8_t   door_ew[64];     /* 1 = spans East-West (blocks N-S passage), 0 = spans North-South (blocks E-W passage) */
    float     door_open[64];   /* 0.0 = closed, 1.0 = slid fully open into concrete lintel! */
    float     door_hold[64];   /* seconds remaining before smooth auto-close */
    int       door_count;
} GameMap;

int map_theme_base(MapId id);
void map_build(GameMap *m, MapId map_id, uint32_t seed, int fortification);
void map_build_warsaw(GameMap *m, uint32_t seed, int fortification);
void map_build_flow_fields(GameMap *m);
void map_bake_sunlight(GameMap *m, int x0, int y0, int x1, int y1);
void map_stamp_track(GameMap *m, float wx, float wy, uint8_t amount);
int  map_blast_radius(GameMap *m, float wx, float wy, float radius, Vec2 *out_tiles, int max_out, int *out_collapsed_bld);

static inline bool map_in_bounds(int x, int y) {
    return (unsigned)x < MAP_W && (unsigned)y < MAP_H;
}

static inline bool map_in_world(const GameMap *m, int x, int y) {
    return (unsigned)x < (unsigned)m->width && (unsigned)y < (unsigned)m->height;
}

static inline const MapCell *map_at(const GameMap *m, int x, int y) {
    if (!map_in_world(m, x, y)) return &m->cells[0];
    return &m->cells[y * MAP_W + x];
}

static inline bool map_is_walkable(const GameMap *m, int x, int y) {
    if (!map_in_world(m, x, y)) return false;
    const MapCell *c = &m->cells[y * MAP_W + x];
    if (c->flags & CELL_FLAG_WATER) return false;
    return (c->kind == CELL_OPEN || c->kind == CELL_DOORWAY);
}

static inline float map_cell_height(const MapCell *c) {
    return (float)c->height_q * (1.0f / 32.0f);
}

static inline float map_floor_height(const MapCell *c) {
    return (float)c->floor_h_q * (1.0f / 32.0f);
}

/* Bunker ceiling elevation is independent of machinery and floor height. */
static inline float map_ceiling_height(const GameMap *m, int x, int y) {
    if(m->id==MAP_FORTRESS)return (x>=41&&x<=71&&y>=43&&y<=67)?4.125f:2.375f;
    return 2.375f;
}

/* Doors span the entire two/three-tile corridor, including adjacent open cells. */
static inline void map_door_bounds(const GameMap *m, int d, int *x0, int *y0, int *x1, int *y1) {
    *x0 = *x1 = m->door_tx[d]; *y0 = *y1 = m->door_ty[d];
    int dx = m->door_ew[d] ? 1 : 0, dy = m->door_ew[d] ? 0 : 1;
    for (int k=0;k<3 && map_is_walkable(m,*x0-dx,*y0-dy);k++) { *x0-=dx; *y0-=dy; }
    for (int k=0;k<3 && map_is_walkable(m,*x1+dx,*y1+dy);k++) { *x1+=dx; *y1+=dy; }
}

static inline bool map_door_blocks(const GameMap *m, int x, int y) {
    for (int d = 0; d < m->door_count; d++) {
        if (m->door_open[d] >= 0.55f) continue;
        if (m->door_ew[d] ? y != m->door_ty[d] : x != m->door_tx[d]) continue;
        int x0,y0,x1,y1;map_door_bounds(m,d,&x0,&y0,&x1,&y1);
        if (x >= x0 && x <= x1 && y >= y0 && y <= y1) return true;
    }
    return false;
}

bool map_resolve_circle_z(const GameMap *m, float *x, float *y, float radius, float jump_z);
static inline bool map_resolve_circle(const GameMap *m, float *x, float *y, float radius) {
    return map_resolve_circle_z(m, x, y, radius, 0.0f);
}

bool map_raycast(const GameMap *m, float x0, float y0, float x1, float y1,
                 bool bullet_mode, float *hit_dist, float *hit_x, float *hit_y, uint8_t *hit_kind);

void map_sample_flow(const GameMap *m, int target_idx, float x, float y, float *out_dx, float *out_dy);

bool map_find_cover(const GameMap *m, float x, float y, float threat_x, float threat_y,
                    float max_dist, float *out_x, float *out_y);

#endif /* FRONTLINE_MAP_H */
