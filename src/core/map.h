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

/* 48 Bespoke Nano Banana 3 Textures (3 x 4x4 sheets, 97.5 KB compressed!) */
typedef enum {
    /* Sheet 1 (0..15): European Citadel & Urban */
    TEX_BRICK_RED = 0,
    TEX_PLASTER_OCHRE = 1,
    TEX_LIMESTONE = 2,
    TEX_SHOPFRONT = 3,
    TEX_TENEMENT_WIN = 4,
    TEX_LIMESTONE_WIN = 5,
    TEX_RAIL_DEPOT = 6,
    TEX_PLASTER_CREAM = 7,
    TEX_SANDBAG = 8,
    TEX_WOOD_DOOR = 9,
    TEX_VEHICLE_STEEL = 10,
    TEX_TRAM_SIDE = 11,
    TEX_COBBLE = 12,
    TEX_SIDEWALK = 13,
    TEX_RAIL_GRAVEL = 14,
    TEX_WOOD_FLOOR = 15,

    /* Sheet 2 (16..31): Ardennes Forest, River, Bunkers & Asphalt */
    TEX_FOREST_FLOOR = 16,
    TEX_MUD_ROAD = 17,
    TEX_PINE_BARK = 18,
    TEX_LOG_WALL = 19,
    TEX_HALF_TIMBER = 20,
    TEX_CHAPEL_STONE = 21,
    TEX_BRIDGE_STONE = 22,
    TEX_RIVER_WATER = 23,
    TEX_TRENCH_WOOD = 24,
    TEX_BUNKER_CONC = 25,
    TEX_HEDGEROW = 26,
    TEX_CABIN_FLOOR = 27,
    TEX_SLATE_ROOF = 28,
    TEX_CLIFF_ROCK = 29,
    TEX_CHAPEL_WIN = 30,
    TEX_ASPHALT = 31,

    /* Sheet 3 (32..47): Sunscorch Desert, Oasis Harbor & Grand Metropolis */
    TEX_DESERT_SAND = 32,
    TEX_SANDSTONE = 33,
    TEX_CANYON_ROCK = 34,
    TEX_KASBAH_PLASTER = 35,
    TEX_ARAB_DOOR = 36,
    TEX_BAZAAR_SHOP = 37,
    TEX_DESERT_PARAPET = 38,
    TEX_OASIS_WATER = 39,
    TEX_MARBLE_FACADE = 40,
    TEX_CATHEDRAL_WIN = 41,
    TEX_ARTDECO_STATION = 42,
    TEX_HARBOR_PIER = 43,
    TEX_CARGO_HULL = 44,
    TEX_DESERT_CRACKED = 45,
    TEX_TRAVERTINE = 46,
    TEX_SCORCH_RUBBLE = 47,

    /* Sheet 4 (48..63): Nano Banana 3 3D Entity Atlas (Soldiers, Jeeps, Chests & Weapons!) */
    TEX_SOLDIER_GER = 48,
    TEX_SOLDIER_POL = 49,
    TEX_SOLDIER_BOMBER = 50,
    TEX_HELMET_STEEL = 51,
    TEX_JEEP_BODY = 52,
    TEX_JEEP_GRILLE = 53,
    TEX_JEEP_TIRE = 54,
    TEX_JEEP_INTERIOR = 55,
    TEX_CHEST_FRONT = 56,
    TEX_CHEST_LID = 57,
    TEX_CHEST_LEGEND = 58,
    TEX_MEDKIT_CASE = 59,
    TEX_GUN_METAL = 60,
    TEX_GUN_WOOD = 61,
    TEX_GUN_GOLD = 62,
    TEX_AMMO_CRATE = 63,

    /* Sheet 5 (64..79): Kaunas Laisves Aleja Architecture, Trees, Interior, Tank Armor & Bonfire! */
    TEX_KAUNAS_MOD = 64,
    TEX_KAUNAS_ARTDECO = 65,
    TEX_SOBORAS_STONE = 66,
    TEX_THEATRE_OCHRE = 67,
    TEX_KAUNAS_BRICK = 68,
    TEX_LAISVES_SHOP = 69,
    TEX_LAISVES_PAVE = 70,
    TEX_WET_COBBLE = 71,
    TEX_LINDEN_BARK = 72,
    TEX_LINDEN_LEAF = 73,
    TEX_OAK_PARQUET = 74,
    TEX_INTERIOR_WALL = 75,
    TEX_COPPER_DOME = 76,
    TEX_TANK_ARMOR = 77,
    TEX_TANK_TREAD = 78,
    TEX_BONFIRE_LOGS = 79,

    TEX_COUNT = 80,

    /* Legacy semantic aliases mapped directly to dedicated Nano Banana 3 textures */
    TEX_BRICK_DAMAGED = TEX_SCORCH_RUBBLE,
    TEX_BARRICADE     = TEX_TRENCH_WOOD,
    TEX_RUBBLE        = TEX_SCORCH_RUBBLE,
    TEX_MARBLE_FLOOR  = TEX_TRAVERTINE,
    TEX_PLASTER_CEIL  = TEX_BUNKER_CONC,
    TEX_DIRT_CRATER   = TEX_SCORCH_RUBBLE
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
} GameMap;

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
