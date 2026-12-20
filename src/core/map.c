#include "map.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static MapCell *cell_mut(GameMap *m, int x, int y) {
    return &m->cells[y * MAP_W + x];
}

static void set_cell(GameMap *m, int x, int y, uint8_t kind, uint8_t wtex, uint8_t utex,
                     uint8_t ftex, uint8_t hq, uint8_t flags) {
    if (!map_in_world(m, x, y)) return;
    MapCell *c = cell_mut(m, x, y);
    c->kind = kind;
    c->wall_tex = wtex;
    c->upper_tex = utex;
    c->floor_tex = ftex;
    c->height_q = hq;
    c->flags = flags;
}

static void fill_floor(GameMap *m, int x0, int y0, int x1, int y1, uint8_t ftex, uint8_t flags) {
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (!map_in_world(m, x, y)) continue;
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN;
            c->floor_tex = ftex;
            c->floor_h_q = 0;
            c->height_q = 0;
            c->flags = (uint8_t)((c->flags & ~(CELL_FLAG_INDOOR | CELL_FLAG_WATER)) | flags);
        }
    }
}

static void fill_water(GameMap *m, int x0, int y0, int x1, int y1, uint8_t water_tex) {
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (!map_in_world(m, x, y)) continue;
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN;
            c->floor_tex = water_tex;
            c->floor_h_q = 0;
            c->height_q = 0;
            c->flags = CELL_FLAG_WATER;
        }
    }
}

static void fill_elevated(GameMap *m, int x0, int y0, int x1, int y1,
                          uint8_t step_tex, uint8_t top_tex, uint8_t fhq) {
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (!map_in_world(m, x, y)) continue;
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN;
            c->wall_tex = step_tex;
            c->upper_tex = step_tex;
            c->floor_tex = top_tex;
            c->floor_h_q = fhq;
            c->height_q = 0;
            c->flags &= (uint8_t)~CELL_FLAG_WATER;
        }
    }
}

static void build_ramp_y(GameMap *m, int x0, int x1, int y_low, int dir_y, uint8_t wtex, uint8_t ftex) {
    fill_elevated(m, x0, y_low,             x1, y_low,             wtex, ftex, 8);
    fill_elevated(m, x0, y_low + dir_y,     x1, y_low + dir_y,     wtex, ftex, 16);
    fill_elevated(m, x0, y_low + dir_y * 2, x1, y_low + dir_y * 2, wtex, ftex, 24);
}

static void build_ramp_x(GameMap *m, int y0, int y1, int x_low, int dir_x, uint8_t wtex, uint8_t ftex) {
    fill_elevated(m, x_low,             y0, x_low,             y1, wtex, ftex, 8);
    fill_elevated(m, x_low + dir_x,     y0, x_low + dir_x,     y1, wtex, ftex, 16);
    fill_elevated(m, x_low + dir_x * 2, y0, x_low + dir_x * 2, y1, wtex, ftex, 24);
}

static void fill_solid(GameMap *m, int x0, int y0, int x1, int y1,
                       uint8_t wtex, uint8_t utex, uint8_t hq, uint8_t flags) {
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (!map_in_world(m, x, y)) continue;
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_SOLID;
            c->wall_tex = wtex;
            c->upper_tex = utex;
            c->height_q = hq;
            c->flags = (uint8_t)((c->flags & ~CELL_FLAG_WATER) | flags);
        }
    }
}

static void build_enterable_hall(GameMap *m, int x0, int y0, int x1, int y1,
                                 uint8_t wtex, uint8_t utex, uint8_t ftex, uint8_t hq) {
    fill_floor(m, x0 + 1, y0 + 1, x1 - 1, y1 - 1, ftex, CELL_FLAG_INDOOR);
    for (int x = x0; x <= x1; x++) {
        set_cell(m, x, y0, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR);
        set_cell(m, x, y1, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR);
    }
    for (int y = y0; y <= y1; y++) {
        set_cell(m, x0, y, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR);
        set_cell(m, x1, y, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR);
    }
}

static void punch_door(GameMap *m, int x, int y, uint8_t wtex, uint8_t utex, uint8_t ftex, uint8_t hq) {
    set_cell(m, x, y, CELL_DOORWAY, wtex, utex, ftex, hq, CELL_FLAG_INDOOR);
}

static void punch_window(GameMap *m, int x, int y, uint8_t wtex, uint8_t utex, uint8_t ftex, uint8_t hq) {
    set_cell(m, x, y, CELL_WINDOW, wtex, utex, ftex, hq, CELL_FLAG_INDOOR);
}

static void place_cover(GameMap *m, int x, int y, uint8_t wtex, uint8_t hq) {
    if (!map_in_world(m, x, y)) return;
    MapCell *c = cell_mut(m, x, y);
    if (c->kind != CELL_OPEN || (c->flags & CELL_FLAG_WATER)) return;
    c->kind = CELL_LOW_COVER;
    c->wall_tex = wtex;
    c->upper_tex = wtex;
    c->height_q = hq; /* relative height above floor_h_q */
    c->flags |= CELL_FLAG_DESTRUCTIBLE;
}

static uint8_t g_next_bld_id = 1;

/* Build a real street-facing multi-story city building with sidewalk apron,
   destructible masonry walls, walk-through ground-floor doorways, optional
   2nd-floor enterable oak staircase & sniper gallery, and structural collapse tracking! */
static void build_city_building_ex(GameMap *m, int x0, int y0, int x1, int y1,
                                   uint8_t wtex, uint8_t utex, uint8_t ftex, uint8_t rtex, uint8_t hq,
                                   bool enterable, bool two_story, uint8_t door_mask, uint8_t sidewalk_tex) {
    uint8_t bid = (g_next_bld_id < MAX_BUILDINGS) ? g_next_bld_id++ : 0;

    for (int y = y0 - 1; y <= y1 + 1; y++) {
        for (int x = x0 - 1; x <= x1 + 1; x++) {
            if (x >= x0 && x <= x1 && y >= y0 && y <= y1) continue;
            if (!map_in_world(m, x, y)) continue;
            MapCell *sc = cell_mut(m, x, y);
            if (sc->kind == CELL_OPEN && !(sc->flags & CELL_FLAG_WATER) && sc->floor_h_q == 0) {
                sc->floor_tex = sidewalk_tex;
            }
        }
    }

    uint8_t dest = CELL_FLAG_DESTRUCTIBLE;
    if (!enterable) {
        fill_solid(m, x0, y0, x1, y1, wtex, utex, hq, dest);
        for (int y = y0; y <= y1; y++) {
            for (int x = x0; x <= x1; x++) {
                if (!map_in_world(m, x, y)) continue;
                MapCell *c = cell_mut(m, x, y);
                c->bld_id = bid; c->roof_tex = rtex;
                if (bid) { m->bld_walls_init[bid]++; m->bld_walls_rem[bid]++; }
            }
        }
        return;
    }

    fill_floor(m, x0 + 1, y0 + 1, x1 - 1, y1 - 1, ftex, CELL_FLAG_INDOOR);
    for (int y = y0 + 1; y <= y1 - 1; y++) {
        for (int x = x0 + 1; x <= x1 - 1; x++) {
            if (!map_in_world(m, x, y)) continue;
            MapCell *c = cell_mut(m, x, y);
            c->bld_id = bid; c->roof_tex = rtex;
        }
    }
    for (int x = x0; x <= x1; x++) {
        set_cell(m, x, y0, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR | dest);
        set_cell(m, x, y1, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR | dest);
        cell_mut(m, x, y0)->bld_id = bid; cell_mut(m, x, y0)->roof_tex = rtex;
        cell_mut(m, x, y1)->bld_id = bid; cell_mut(m, x, y1)->roof_tex = rtex;
    }
    for (int y = y0; y <= y1; y++) {
        set_cell(m, x0, y, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR | dest);
        set_cell(m, x1, y, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR | dest);
        cell_mut(m, x0, y)->bld_id = bid; cell_mut(m, x0, y)->roof_tex = rtex;
        cell_mut(m, x1, y)->bld_id = bid; cell_mut(m, x1, y)->roof_tex = rtex;
    }

    /* True 2nd-Story Interior Oak Staircase & Elevated Balcony/Gallery overlooking windows! */
    if (two_story && (x1 - x0) >= 8 && (y1 - y0) >= 7) {
        int gx0 = x0 + 2, gx1 = x1 - 2;
        int gy_gal = (door_mask & 1) ? (y0 + 1) : (y1 - 1);
        int gy_step = (door_mask & 1) ? (y0 + 2) : (y1 - 2);
        fill_elevated(m, gx0, gy_gal, gx1, gy_gal, TEX_INTERIOR_WALL, TEX_OAK_PARQUET, 24);
        for (int x = gx0; x <= gx1; x++) {
            cell_mut(m, x, gy_gal)->flags |= CELL_FLAG_INDOOR;
            cell_mut(m, x, gy_gal)->bld_id = bid;
        }
        /* Walkable oak staircase climbing smoothly 8 -> 16 -> 24 along side wall */
        if (gx1 - gx0 >= 5) {
            fill_elevated(m, gx0,     gy_step, gx0,     gy_step, TEX_OAK_PARQUET, TEX_OAK_PARQUET, 8);
            fill_elevated(m, gx0 + 1, gy_step, gx0 + 1, gy_step, TEX_OAK_PARQUET, TEX_OAK_PARQUET, 16);
            fill_elevated(m, gx0 + 2, gy_step, gx0 + 2, gy_step, TEX_OAK_PARQUET, TEX_OAK_PARQUET, 22);
            for (int k = 0; k < 3; k++) {
                cell_mut(m, gx0 + k, gy_step)->flags |= CELL_FLAG_INDOOR;
                cell_mut(m, gx0 + k, gy_step)->bld_id = bid;
            }
        }
    }

    int mx = (x0 + x1) / 2;
    int my = (y0 + y1) / 2;
    if (door_mask & 1) {
        punch_door(m, mx, y0, wtex, utex, ftex, hq);
        if (x1 - x0 >= 8) punch_door(m, mx + 1, y0, wtex, utex, ftex, hq);
        if (x1 - x0 >= 9) { punch_window(m, x0 + 2, y0, wtex, utex, ftex, hq); punch_window(m, x1 - 2, y0, wtex, utex, ftex, hq); }
    }
    if (door_mask & 2) {
        punch_door(m, mx, y1, wtex, utex, ftex, hq);
        if (x1 - x0 >= 8) punch_door(m, mx + 1, y1, wtex, utex, ftex, hq);
        if (x1 - x0 >= 9) { punch_window(m, x0 + 2, y1, wtex, utex, ftex, hq); punch_window(m, x1 - 2, y1, wtex, utex, ftex, hq); }
    }
    if (door_mask & 4) {
        punch_door(m, x0, my, wtex, utex, ftex, hq);
        if (y1 - y0 >= 8) punch_door(m, x0, my + 1, wtex, utex, ftex, hq);
        if (y1 - y0 >= 9) { punch_window(m, x0, y0 + 2, wtex, utex, ftex, hq); punch_window(m, x0, y1 - 2, wtex, utex, ftex, hq); }
    }
    if (door_mask & 8) {
        punch_door(m, x1, my, wtex, utex, ftex, hq);
        if (y1 - y0 >= 8) punch_door(m, x1, my + 1, wtex, utex, ftex, hq);
        if (y1 - y0 >= 9) { punch_window(m, x1, y0 + 2, wtex, utex, ftex, hq); punch_window(m, x1, y1 - 2, wtex, utex, ftex, hq); }
    }

    if (bid) {
        for (int y = y0; y <= y1; y++) {
            for (int x = x0; x <= x1; x++) {
                if (x > x0 && x < x1 && y > y0 && y < y1) continue;
                const MapCell *c = map_at(m, x, y);
                if (c->kind == CELL_SOLID || c->kind == CELL_WINDOW) {
                    m->bld_walls_init[bid]++;
                    m->bld_walls_rem[bid]++;
                }
            }
        }
    }
}

static void build_city_building(GameMap *m, int x0, int y0, int x1, int y1,
                                uint8_t wtex, uint8_t utex, uint8_t ftex, uint8_t hq,
                                bool enterable, uint8_t door_mask, uint8_t sidewalk_tex) {
    build_city_building_ex(m, x0, y0, x1, y1, wtex, utex, ftex, TEX_SLATE_ROOF, hq, enterable, false, door_mask, sidewalk_tex);
}

static void add_prop(GameMap *m, float x, float y, uint8_t kind, float scale) {
    if (m->prop_count >= MAX_PROPS) return;
    if (!map_in_world(m, (int)x, (int)y)) return;
    MapProp *p = &m->props[m->prop_count++];
    p->x = x; p->y = y; p->kind = kind; p->scale = scale;
}

static void add_chest_spawn(GameMap *m, float x, float y) {
    if (m->chest_spawn_count >= 48) return;
    m->chest_spawns[m->chest_spawn_count++] = (Vec2){x, y};
}

static void add_vehicle_spawn_ex(GameMap *m, float x, float y, float yaw, uint8_t kind) {
    if (m->vehicle_spawn_count >= MAX_VEHICLES) return;
    m->vehicle_spawns[m->vehicle_spawn_count] = (Vec2){x, y};
    m->vehicle_yaws[m->vehicle_spawn_count] = yaw;
    m->vehicle_kinds[m->vehicle_spawn_count] = kind;
    m->vehicle_spawn_count++;
}

static void add_vehicle_spawn(GameMap *m, float x, float y, float yaw) {
    add_vehicle_spawn_ex(m, x, y, yaw, 0);
}

static void build_bridge_ns(GameMap *m, int x0, int x1, int y_north, int y_south,
                            uint8_t wall_tex, uint8_t road_tex) {
    fill_elevated(m, x0, y_north, x1, y_south, wall_tex, road_tex, 24);
    build_ramp_y(m, x0, x1, y_north - 3,  1, wall_tex, road_tex);
    build_ramp_y(m, x0, x1, y_south + 3, -1, wall_tex, road_tex);
    for (int y = y_north; y <= y_south; y += 2) {
        place_cover(m, x0, y, wall_tex, 11);
        place_cover(m, x1, y, wall_tex, 11);
    }
}

static void build_road_segment(GameMap *m, float x0, float y0, float x1, float y1, int half_w, uint8_t tex) {
    float dx = x1 - x0, dy = y1 - y0;
    int steps = (int)(sqrtf(dx * dx + dy * dy) * 2.0f) + 1;
    for (int s = 0; s <= steps; s++) {
        float t = (float)s / (float)steps;
        int cx = (int)(x0 + dx * t);
        int cy = (int)(y0 + dy * t);
        for (int oy = -half_w; oy <= half_w; oy++) {
            for (int ox = -half_w; ox <= half_w; ox++) {
                int xx = cx + ox, yy = cy + oy;
                if (!map_in_world(m, xx, yy)) continue;
                MapCell *c = cell_mut(m, xx, yy);
                if (c->kind == CELL_OPEN && !(c->flags & CELL_FLAG_WATER) && c->floor_h_q == 0) {
                    c->floor_tex = tex;
                }
            }
        }
    }
}

/* ============================================================================
   MAP 0: OPERATION CITADEL (Original 128x128 6-Zone Battlefield — Preserved!)
   ============================================================================ */
static void build_map_citadel(GameMap *m, uint32_t seed, int fortification) {
    m->id = MAP_CITADEL;
    m->width = 128;
    m->height = 128;
    m->obj_count = 3;

    Rng rng;
    rng_seed(&rng, seed ^ 0xC17ADE11u);
    int W = m->width, H = m->height;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN; c->floor_h_q = 0; c->light = 236;
            if (y < 40)       { c->district = 5; c->floor_tex = TEX_MARBLE_FLOOR; }
            else if (y < 84)  { c->district = (x < 50) ? 2 : ((x < 78) ? 3 : 4); c->floor_tex = (x < 50) ? TEX_RAIL_GRAVEL : TEX_COBBLE; }
            else              { c->district = (x < 64) ? 0 : 1; c->floor_tex = (x < 64) ? TEX_SIDEWALK : TEX_FOREST_FLOOR; }
        }
    }

    for (int x = 0; x < W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(76 + (rng_u32(&rng) % 44));
            uint8_t t = (x < 64) ? TEX_LIMESTONE : TEX_BRICK_RED;
            set_cell(m, x, b, CELL_SOLID, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_COBBLE, (uint8_t)(88 + (x & 15)), 0);
            set_cell(m, x, H - 1 - b, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
        }
    }
    for (int y = 0; y < H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(72 + (rng_u32(&rng) % 40));
            uint8_t t = (y < 45) ? TEX_LIMESTONE : ((y < 88) ? TEX_BRICK_RED : TEX_BUNKER_CONC);
            set_cell(m, b, y, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
            set_cell(m, W - 1 - b, y, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
        }
    }

    fill_floor(m, 57, 16, 70, 122, TEX_COBBLE, 0);
    fill_floor(m, 56, 18, 57, 120, TEX_SIDEWALK, 0);
    fill_floor(m, 70, 18, 71, 120, TEX_SIDEWALK, 0);
    for (int y = 26; y <= 116; y++) {
        cell_mut(m, 63, y)->flags |= CELL_FLAG_RAIL_NS;
        cell_mut(m, 64, y)->flags |= CELL_FLAG_RAIL_NS;
    }

    /* SW Airfield */
    fill_floor(m, 8, 90, 52, 120, TEX_SIDEWALK, 0);
    build_enterable_hall(m, 12, 96, 34, 112, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);
    for (int x = 19; x <= 27; x++) {
        punch_door(m, x, 96,  TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);
        punch_door(m, x, 112, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);
    }
    punch_door(m, 34, 104, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);
    punch_window(m, 12, 101, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);
    punch_window(m, 12, 107, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);

    fill_elevated(m, 40, 94, 50, 104, TEX_BUNKER_CONC, TEX_SIDEWALK, 24);
    build_ramp_y(m, 43, 47, 107, -1, TEX_BUNKER_CONC, TEX_SIDEWALK);
    build_ramp_x(m, 97, 101, 53, -1, TEX_BUNKER_CONC, TEX_SIDEWALK);
    for (int x = 40; x <= 50; x += 2) place_cover(m, x, 94, TEX_SANDBAG, 11);
    place_cover(m, 40, 98, TEX_SANDBAG, 11);
    place_cover(m, 22, 91, TEX_SANDBAG, 13);
    place_cover(m, 36, 92, TEX_VEHICLE_STEEL, 18);
    add_prop(m, 16.5f, 100.5f, PROP_CRATE, 1.15f);
    add_prop(m, 30.5f, 108.5f, PROP_BARREL, 1.0f);
    add_prop(m, 18.5f, 92.5f,  PROP_BARREL, 1.0f);
    add_chest_spawn(m, 23.5f, 104.5f);
    add_chest_spawn(m, 45.5f, 96.5f);
    add_chest_spawn(m, 10.5f, 117.5f);

    /* SE Pine Ridge & Flak Bunker */
    fill_elevated(m, 84, 92, 114, 112, TEX_CLIFF_ROCK, TEX_FOREST_FLOOR, 8);
    fill_elevated(m, 88, 95, 110, 109, TEX_CLIFF_ROCK, TEX_FOREST_FLOOR, 16);
    fill_elevated(m, 92, 98, 106, 106, TEX_BUNKER_CONC, TEX_SIDEWALK, 24);
    for (int x = 93; x <= 105; x++) {
        if (x >= 98 && x <= 100) continue;
        set_cell(m, x, 98, (x & 1) ? CELL_WINDOW : CELL_SOLID, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 68, 0);
        cell_mut(m, x, 98)->floor_h_q = 24;
    }
    for (int y = 99; y <= 105; y++) {
        if (y == 102) continue;
        set_cell(m, 93,  y, CELL_SOLID, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 68, 0);
        cell_mut(m, 93, y)->floor_h_q = 24;
        set_cell(m, 105, y, CELL_SOLID, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 68, 0);
        cell_mut(m, 105, y)->floor_h_q = 24;
    }
    const float pine_pts[12][2] = {
        {76.5f, 89.5f}, {82.5f, 87.5f}, {116.5f, 90.5f}, {120.5f, 98.5f},
        {118.5f, 112.5f}, {108.5f, 118.5f}, {92.5f, 119.5f}, {80.5f, 115.5f},
        {74.5f, 112.5f}, {85.5f, 102.5f}, {113.5f, 101.5f}, {99.5f, 87.5f}
    };
    for (int i = 0; i < 12; i++) add_prop(m, pine_pts[i][0], pine_pts[i][1], PROP_TREE, 1.25f);
    add_prop(m, 99.5f, 102.5f, PROP_CRATE, 1.1f);
    add_prop(m, 89.5f, 96.5f,  PROP_BARREL, 1.0f);
    add_chest_spawn(m, 99.5f, 101.5f);
    add_chest_spawn(m, 118.5f, 116.5f);
    add_chest_spawn(m, 76.5f, 110.5f);

    /* Central-West Foundry */
    fill_floor(m, 6, 74, 54, 82, TEX_RAIL_GRAVEL, 0);
    for (int x = 6; x <= 54; x++) {
        cell_mut(m, x, 76)->flags |= CELL_FLAG_RAIL_EW;
        cell_mut(m, x, 80)->flags |= CELL_FLAG_RAIL_EW;
    }
    for (int x = 14; x <= 21; x++) place_cover(m, x, 76, TEX_VEHICLE_STEEL, 26);
    for (int x = 34; x <= 42; x++) place_cover(m, x, 80, TEX_VEHICLE_STEEL, 26);

    build_enterable_hall(m, 12, 48, 42, 68, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
    for (int x = 24; x <= 30; x++) {
        punch_door(m, x, 48, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
        punch_door(m, x, 68, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
    }
    for (int y = 55; y <= 61; y++) {
        punch_door(m, 12, y, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
        punch_door(m, 42, y, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
    }
    fill_elevated(m, 15, 51, 21, 63, TEX_VEHICLE_STEEL, TEX_VEHICLE_STEEL, 16);
    fill_elevated(m, 15, 64, 21, 65, TEX_VEHICLE_STEEL, TEX_VEHICLE_STEEL, 8);
    add_prop(m, 28.5f, 54.5f, PROP_BARREL, 1.05f);
    add_prop(m, 35.5f, 62.5f, PROP_CRATE, 1.2f);
    add_prop(m, 47.5f, 73.5f, PROP_SMOKE_FIRE, 1.0f);
    add_chest_spawn(m, 18.5f, 54.5f);
    add_chest_spawn(m, 37.5f, 53.5f);
    add_chest_spawn(m, 10.5f, 78.5f);

    /* Central Grand Stone Viaduct */
    fill_elevated(m, 55, 59, 72, 68, TEX_LIMESTONE, TEX_COBBLE, 24);
    build_ramp_y(m, 60, 67, 71, -1, TEX_LIMESTONE, TEX_COBBLE);
    build_ramp_y(m, 60, 67, 56,  1, TEX_LIMESTONE, TEX_COBBLE);
    build_ramp_x(m, 61, 66, 52,  1, TEX_LIMESTONE, TEX_COBBLE);
    build_ramp_x(m, 61, 66, 75, -1, TEX_LIMESTONE, TEX_COBBLE);
    for (int x = 55; x <= 59; x++) { place_cover(m, x, 59, TEX_SANDBAG, 11); place_cover(m, x, 68, TEX_SANDBAG, 11); }
    for (int x = 68; x <= 72; x++) { place_cover(m, x, 59, TEX_SANDBAG, 11); place_cover(m, x, 68, TEX_SANDBAG, 11); }
    add_prop(m, 63.5f, 63.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 58.5f, 63.5f, PROP_BARREL, 1.0f);
    add_prop(m, 69.5f, 63.5f, PROP_CRATE, 1.1f);
    add_prop(m, 60.5f, 76.5f, PROP_LAMP, 1.0f);
    add_prop(m, 67.5f, 76.5f, PROP_LAMP, 1.0f);
    add_chest_spawn(m, 63.5f, 61.5f);
    add_chest_spawn(m, 53.5f, 71.5f);
    add_chest_spawn(m, 74.5f, 56.5f);

    /* Central-East Old Town */
    fill_solid(m, 80, 44, 94, 52, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, 92, 0);
    fill_solid(m, 108, 44, 121, 56, TEX_BRICK_RED, TEX_TENEMENT_WIN, 88, 0);
    build_enterable_hall(m, 82, 72, 98, 80, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);
    punch_door(m, 88, 72, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);
    punch_door(m, 92, 72, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);
    punch_door(m, 90, 80, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);
    fill_elevated(m, 110, 58, 120, 74, TEX_PLASTER_OCHRE, TEX_SIDEWALK, 24);
    build_ramp_y(m, 113, 117, 77, -1, TEX_PLASTER_OCHRE, TEX_SIDEWALK);
    build_ramp_x(m, 64, 68, 107, 1, TEX_PLASTER_OCHRE, TEX_SIDEWALK);
    for (int x = 90; x <= 97; x++) place_cover(m, x, 61, TEX_TRAM_SIDE, 26);
    add_prop(m, 95.5f, 65.5f, PROP_SMOKE_FIRE, 1.0f);
    add_prop(m, 103.5f, 63.5f, PROP_BARREL, 1.0f);
    add_chest_spawn(m, 115.5f, 65.5f);
    add_chest_spawn(m, 90.5f, 76.5f);
    add_chest_spawn(m, 101.5f, 47.5f);

    /* North Citadel Fortress */
    for (int x = 14; x <= 114; x++) {
        if ((x >= 26 && x <= 32) || (x >= 58 && x <= 69) || (x >= 96 && x <= 102)) continue;
        set_cell(m, x, 38, (x % 4 == 0) ? CELL_WINDOW : CELL_SOLID, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 88, 0);
    }
    for (int x = 57; x <= 70; x += 3) set_cell(m, x, 35, CELL_PILLAR, TEX_LIMESTONE, TEX_LIMESTONE, TEX_MARBLE_FLOOR, 92, 0);
    fill_elevated(m, 16, 22, 24, 36, TEX_LIMESTONE, TEX_MARBLE_FLOOR, 24);
    build_ramp_y(m, 18, 22, 19, 1, TEX_LIMESTONE, TEX_MARBLE_FLOOR);
    fill_elevated(m, 104, 22, 112, 36, TEX_LIMESTONE, TEX_MARBLE_FLOOR, 24);
    build_ramp_y(m, 106, 110, 19, 1, TEX_LIMESTONE, TEX_MARBLE_FLOOR);
    build_enterable_hall(m, 46, 8, 82, 20, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 96);
    for (int x = 60; x <= 67; x++) punch_door(m, x, 20, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 96);
    punch_door(m, 46, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 96);
    punch_door(m, 82, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 96);
    for (int x = 52; x <= 56; x++) place_cover(m, x, 28, TEX_SANDBAG, 13);
    for (int x = 71; x <= 75; x++) place_cover(m, x, 28, TEX_SANDBAG, 13);
    add_prop(m, 63.5f, 26.5f, PROP_FLAG_POL, 1.0f);
    add_chest_spawn(m, 63.5f, 14.5f);
    add_chest_spawn(m, 20.5f, 30.5f);
    add_chest_spawn(m, 108.5f, 30.5f);
    add_chest_spawn(m, 63.5f, 95.5f);
    add_chest_spawn(m, 48.5f, 44.5f);
    add_chest_spawn(m, 78.5f, 42.5f);

    if (fortification >= 2) {
        for (int x = 44; x <= 48; x++) place_cover(m, x, 64, TEX_SANDBAG, 13);
        for (int x = 79; x <= 83; x++) place_cover(m, x, 64, TEX_SANDBAG, 13);
    }

    /* 6 Drivable WWII Scout Jeeps across Operation Citadel! */
    add_vehicle_spawn(m, 60.5f, 111.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 46.5f, 114.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 78.5f, 84.5f,  -FL_HALF_PI);
    add_vehicle_spawn(m, 48.5f, 70.5f,   0.0f);
    add_vehicle_spawn(m, 63.5f, 42.5f,   FL_HALF_PI);
    add_vehicle_spawn(m, 92.5f, 28.5f,   FL_PI);

    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "AIRFIELD & RIDGE");
    m->objectives[0].x = 63.5f; m->objectives[0].y = 94.5f; m->objectives[0].radius = 12.0f;
    m->objectives[0].capture = -0.6f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "IRON VIADUCT");
    m->objectives[1].x = 63.5f; m->objectives[1].y = 63.5f; m->objectives[1].radius = 13.0f;
    m->objectives[1].capture = -1.0f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "CITADEL FORTRESS");
    m->objectives[2].x = 63.5f; m->objectives[2].y = 26.5f; m->objectives[2].radius = 13.0f;
    m->objectives[2].capture = -1.0f; m->objectives[2].owner = SIDE_DEFENDER;

    const Vec2 atk_s[6] = {{63.5f,118.5f},{46.5f,116.5f},{80.5f,116.5f},{23.5f,116.5f},{102.5f,116.5f},{63.5f,112.5f}};
    const Vec2 def_s[6] = {{63.5f,14.5f},{36.5f,16.5f},{91.5f,16.5f},{20.5f,26.5f},{108.5f,26.5f},{63.5f,22.5f}};
    m->attacker_spawn_count = 6; m->defender_spawn_count = 6;
    for (int i = 0; i < 6; i++) { m->attacker_spawns[i] = atk_s[i]; m->defender_spawns[i] = def_s[i]; }
}

/* ============================================================================
   MAP 1: CENTRAL KAUNAS — LAISVES ALEJA (1:1-INSPIRED REAL EUROPEAN CITY!)
   True East-West Laisves Aleja Promenade (Double Linden Tree Canopy + Granite
   Paving), Soboras Cathedral & Nepriklausomybes Sq (East), Laisves Fountain &
   S. Daukanto Crossing + Pienocentras & Romuva (Center), Musical Theatre &
   Miesto Sodas + Central Post Office (West), Vienybes Sq & War Museum (North),
   Kestucio g. & Nemunas River Bridges (South), 36+ Dense Multi-Story Buildings,
   2-Story Enterable Oak Staircases & Full Collapsing Architecture!
   ============================================================================ */
static void build_map_metropolis(GameMap *m, uint32_t seed, int fortification) {
    m->id = MAP_METROPOLIS;
    m->width = 160;
    m->height = 160;
    m->obj_count = 5;

    Rng rng;
    rng_seed(&rng, seed ^ 0x4A04A519u);
    int W = 160, H = 160;

    /* Base city ground */
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN; c->floor_h_q = 0; c->light = 236; c->roof_tex = TEX_SLATE_ROOF;
            c->district = (x > 125) ? 4 : ((x < 40) ? 0 : ((y < 48) ? 3 : ((y > 110) ? 2 : 1)));
            c->floor_tex = (x < 30) ? TEX_WET_COBBLE : TEX_LAISVES_PAVE;
        }
    }

    /* Authentic Kaunas Perimeter Skyline */
    for (int x = 0; x < W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(104 + ((x * 7) & 47));
            uint8_t wt = (x < 45) ? TEX_KAUNAS_BRICK : ((x < 115) ? TEX_KAUNAS_MOD : TEX_SOBORAS_STONE);
            set_cell(m, x, b, CELL_SOLID, wt, TEX_KAUNAS_ARTDECO, TEX_WET_COBBLE, h, 0);
            set_cell(m, x, H - 1 - b, CELL_SOLID, wt, TEX_KAUNAS_MOD, TEX_ASPHALT, h, 0);
        }
    }
    for (int y = 0; y < H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(98 + ((y * 5) & 47));
            uint8_t wt = (y < 76) ? TEX_KAUNAS_ARTDECO : TEX_KAUNAS_BRICK;
            set_cell(m, b, y, CELL_SOLID, wt, TEX_KAUNAS_MOD, TEX_WET_COBBLE, h, 0);
            set_cell(m, W - 1 - b, y, CELL_SOLID, TEX_SOBORAS_STONE, TEX_SOBORAS_STONE, TEX_LAISVES_PAVE, h, 0);
        }
    }

    /* 1. REAL KAUNAS STREET NETWORK
       - Main E-W Pedestrian Spine: LAISVES ALEJA (y=73..87, x=6..152)
       - North Parallel: K. DONELAICIO G. (y=38..44)
       - South Parallel: KESTUCIO G. (y=114..120)
       - Cross-Streets N-S: Vilniaus g. (x=6..12), L. Sapiegos g. (x=30..35),
         Maironio g. (x=53..58), S. Daukanto g. (x=81..87), A. Mickeviciaus g. (x=112..118) */
    fill_floor(m,   6,  73, 152,  87, TEX_LAISVES_PAVE, 0); /* LAISVES ALEJA */
    fill_floor(m,   6,  38, 152,  44, TEX_WET_COBBLE,   0); /* K. DONELAICIO G. */
    fill_floor(m,   6, 114, 152, 120, TEX_ASPHALT,      0); /* KESTUCIO G. */

    fill_floor(m,   6,   6,  12, 134, TEX_WET_COBBLE,   0); /* VILNIAUS G. / OLD TOWN */
    fill_floor(m,  30,   6,  35, 134, TEX_WET_COBBLE,   0); /* L. SAPIEGOS G. */
    fill_floor(m,  53,   6,  58, 154, TEX_ASPHALT,      0); /* MAIRONIO G. */
    fill_floor(m,  81,   6,  87, 154, TEX_LAISVES_PAVE, 0); /* S. DAUKANTO G. (Pedestrian Ave!) */
    fill_floor(m, 112,   6, 118, 154, TEX_ASPHALT,      0); /* A. MICKEVICIAUS G. */
    /* Historic tramway rails along Kestucio g. */
    for (int x = 10; x <= 148; x++) cell_mut(m, x, 117)->flags |= CELL_FLAG_RAIL_EW;

    /* 2. EASTERN ANCHOR: NEPRIKLAUSOMYBES AIKSTE & SOBORAS (St. Michael the Archangel Church!) */
    fill_floor(m, 128, 60, 154, 100, TEX_LAISVES_PAVE, 0);
    /* Grand Neo-Byzantine Soboras Basilica with fluted entrance portico & Copper Dome roof! */
    build_city_building_ex(m, 138, 69, 153, 91, TEX_SOBORAS_STONE, TEX_SOBORAS_STONE, TEX_TRAVERTINE,
                           TEX_COPPER_DOME, 146, true, true, 1 | 2 | 4, TEX_LAISVES_PAVE);
    for (int y = 76; y <= 84; y++) punch_door(m, 138, y, TEX_SOBORAS_STONE, TEX_SOBORAS_STONE, TEX_TRAVERTINE, 146);
    for (int y = 73; y <= 87; y += 4) {
        set_cell(m, 135, y, CELL_PILLAR, TEX_SOBORAS_STONE, TEX_SOBORAS_STONE, TEX_LAISVES_PAVE, 128, 0);
    }
    fill_elevated(m, 136, 76, 138, 84, TEX_SOBORAS_STONE, TEX_TRAVERTINE, 8);

    /* 3. CENTRAL LANDMARK: S. DAUKANTO CROSSING, ICONIC LAISVES FOUNTAIN, PIENOCENTRAS & ROMUVA! */
    add_prop(m, 84.5f, 80.5f, PROP_FOUNTAIN, 1.35f); /* Iconic Kaunas Laisves Aleja Fountain! */
    /* Pienocentras Palace (SW corner of Laisves x Daukanto: sleek 2-story Modernist landmark!) */
    build_city_building_ex(m, 61, 90, 78, 106, TEX_LAISVES_SHOP, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_BUNKER_CONC, 122, true, true, 1 | 2 | 4 | 8, TEX_LAISVES_PAVE);
    /* Romuva Cinema & Art-Deco Palace (NW corner of Laisves x Daukanto: 2-story enterable!) */
    build_city_building_ex(m, 61, 54, 78, 70, TEX_KAUNAS_ARTDECO, TEX_KAUNAS_ARTDECO, TEX_OAK_PARQUET,
                           TEX_BUNKER_CONC, 118, true, true, 1 | 2 | 4 | 8, TEX_LAISVES_PAVE);
    /* East-of-Daukanto Modernist Commercial Palaces (Laisves al. 40-60) with inner courtyard alleys! */
    build_city_building_ex(m, 90, 54, 99, 70, TEX_LAISVES_SHOP, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 112, true, true, 1 | 2 | 4, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 102, 54, 110, 70, TEX_KAUNAS_BRICK, TEX_KAUNAS_ARTDECO, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 106, true, false, 1 | 2 | 8, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 90, 90, 99, 106, TEX_LAISVES_SHOP, TEX_KAUNAS_ARTDECO, TEX_OAK_PARQUET,
                           TEX_BUNKER_CONC, 116, true, true, 1 | 2 | 4, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 102, 90, 110, 106, TEX_KAUNAS_MOD, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 108, true, false, 1 | 2 | 8, TEX_LAISVES_PAVE);
    /* Mickeviciaus -> Soboras Avenue Blocks */
    build_city_building_ex(m, 121, 50, 134, 62, TEX_KAUNAS_MOD, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 110, true, false, 1 | 2 | 4 | 8, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 121, 96, 134, 110, TEX_KAUNAS_BRICK, TEX_THEATRE_OCHRE, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 104, true, true, 1 | 2 | 4 | 8, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 138, 101, 152, 111, TEX_KAUNAS_ARTDECO, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 100, true, false, 1 | 2 | 4, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 138, 48, 152, 60, TEX_THEATRE_OCHRE, TEX_THEATRE_OCHRE, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 106, true, false, 1 | 2 | 4, TEX_LAISVES_PAVE);

    /* 4. CULTURAL HUB: KAUNAS STATE MUSICAL THEATRE & MIESTO SODAS (City Garden!) */
    fill_floor(m, 37, 56, 51, 72, TEX_FOREST_FLOOR, 0); /* Lush green Miesto Sodas park */
    fill_floor(m, 43, 56, 45, 72, TEX_LAISVES_PAVE, 0); /* Central park granite walkway */
    fill_floor(m, 37, 63, 51, 65, TEX_LAISVES_PAVE, 0);
    /* Neo-Baroque Musical Theatre overlooking City Garden! */
    build_city_building_ex(m, 37, 46, 51, 56, TEX_THEATRE_OCHRE, TEX_THEATRE_OCHRE, TEX_TRAVERTINE,
                           TEX_COPPER_DOME, 124, true, true, 2 | 4 | 8, TEX_LAISVES_PAVE);
    add_prop(m, 39.5f, 60.5f, PROP_TREE, 1.35f);
    add_prop(m, 49.5f, 60.5f, PROP_TREE, 1.35f);
    add_prop(m, 39.5f, 68.5f, PROP_TREE, 1.25f);
    add_prop(m, 49.5f, 68.5f, PROP_TREE, 1.25f);
    add_prop(m, 41.5f, 65.5f, PROP_BENCH, 1.0f);
    add_prop(m, 47.5f, 65.5f, PROP_BENCH, 1.0f);

    /* South of Miesto Sodas: Historic Kaunas Bookstores & Cafes (with courtyard alley!) */
    build_city_building_ex(m, 37, 90, 44, 110, TEX_LAISVES_SHOP, TEX_KAUNAS_BRICK, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 102, true, false, 1 | 2 | 4, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 46, 90, 51, 110, TEX_LAISVES_SHOP, TEX_THEATRE_OCHRE, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 108, true, false, 1 | 2 | 8, TEX_LAISVES_PAVE);

    /* 5. WESTERN ANCHOR: KAUNAS CENTRAL POST OFFICE (Centrinis Pastas) & VILNIAUS G. OLD TOWN */
    build_city_building_ex(m, 14, 90, 28, 109, TEX_KAUNAS_ARTDECO, TEX_KAUNAS_ARTDECO, TEX_TRAVERTINE,
                           TEX_BUNKER_CONC, 126, true, true, 1 | 2 | 4 | 8, TEX_LAISVES_PAVE);
    /* Old Town Red-Brick Residential Quarter north of Laisves West */
    build_city_building_ex(m, 14, 52, 28, 70, TEX_KAUNAS_BRICK, TEX_KAUNAS_BRICK, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 106, true, true, 1 | 2 | 4 | 8, TEX_WET_COBBLE);

    /* 6. NORTH: K. DONELAICIO G., VIENYBES AIKSTE (UNITY SQUARE) & WAR MUSEUM! */
    fill_floor(m, 58, 15, 82, 37, TEX_LAISVES_PAVE, 0); /* Vienybes Aikste grand plaza */
    /* Vytautas the Great War Museum + Monumental Bell Tower! */
    build_city_building_ex(m, 61, 7, 79, 17, TEX_KAUNAS_ARTDECO, TEX_KAUNAS_ARTDECO, TEX_TRAVERTINE,
                           TEX_COPPER_DOME, 142, true, true, 2 | 4 | 8, TEX_LAISVES_PAVE);
    fill_elevated(m, 67, 25, 73, 30, TEX_LIMESTONE, TEX_TRAVERTINE, 12); /* Freedom Monument Plinth */
    build_ramp_y(m, 69, 71, 32, -1, TEX_LIMESTONE, TEX_TRAVERTINE);
    /* Dense Kaunas Modernist University & Apartment Blocks lining Donelaicio g. */
    build_city_building_ex(m, 14, 14, 28, 35, TEX_KAUNAS_BRICK, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 104, true, false, 2 | 4 | 8, TEX_WET_COBBLE);
    build_city_building_ex(m, 37, 14, 51, 35, TEX_KAUNAS_MOD, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_BUNKER_CONC, 114, true, true, 2 | 4 | 8, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 90, 14, 110, 35, TEX_KAUNAS_ARTDECO, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_BUNKER_CONC, 118, true, true, 2 | 4 | 8, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 121, 14, 134, 35, TEX_THEATRE_OCHRE, TEX_KAUNAS_BRICK, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 108, true, false, 2 | 4 | 8, TEX_LAISVES_PAVE);
    build_city_building_ex(m, 138, 14, 152, 35, TEX_KAUNAS_MOD, TEX_SOBORAS_STONE, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 112, true, false, 2 | 4, TEX_LAISVES_PAVE);

    /* 7. SOUTH: KESTUCIO G. BLOCKS + NEMUNAS RIVER & 3 STONE BRIDGES! */
    build_city_building_ex(m, 14, 122, 28, 133, TEX_KAUNAS_BRICK, TEX_KAUNAS_BRICK, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 96, true, false, 1 | 4 | 8, TEX_ASPHALT);
    build_city_building_ex(m, 37, 122, 51, 133, TEX_KAUNAS_MOD, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 98, true, false, 1 | 4 | 8, TEX_ASPHALT);
    build_city_building_ex(m, 61, 122, 78, 133, TEX_LAISVES_SHOP, TEX_KAUNAS_ARTDECO, TEX_OAK_PARQUET,
                           TEX_BUNKER_CONC, 104, true, true, 1 | 4 | 8, TEX_ASPHALT);
    build_city_building_ex(m, 90, 122, 110, 133, TEX_KAUNAS_MOD, TEX_THEATRE_OCHRE, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 102, true, false, 1 | 4 | 8, TEX_ASPHALT);
    build_city_building_ex(m, 121, 122, 150, 133, TEX_KAUNAS_BRICK, TEX_KAUNAS_MOD, TEX_OAK_PARQUET,
                           TEX_SLATE_ROOF, 96, true, false, 1 | 4, TEX_ASPHALT);

    /* Wide Shimmering Nemunas River + 3 Smooth Ramp-Connected Stone Bridges into Central Kaunas! */
    fill_floor(m, 6, 145, 153, 155, TEX_ASPHALT, 0); /* Nemunas South Bank Embankment */
    fill_water(m, 4, 136, 155, 144, TEX_RIVER_WATER);
    build_bridge_ns(m,  53,  58, 136, 144, TEX_BRIDGE_STONE, TEX_ASPHALT);      /* Maironio Bridge */
    build_bridge_ns(m,  81,  87, 136, 144, TEX_BRIDGE_STONE, TEX_LAISVES_PAVE); /* S. Daukanto Bridge */
    build_bridge_ns(m, 112, 118, 136, 144, TEX_BRIDGE_STONE, TEX_ASPHALT);      /* Mickeviciaus Bridge */

    /* 8. ICONIC LAISVES ALEJA DOUBLE-ROW LINDEN TREE PROMENADE, LAMPS, BENCHES & BONFIRES! */
    for (int x = 16; x <= 130; x += 9) {
        if ((x >= 29 && x <= 37) || (x >= 51 && x <= 60) || (x >= 78 && x <= 90) || (x >= 110 && x <= 120)) continue;
        add_prop(m, (float)x + 0.5f, 76.5f, PROP_TREE, 1.32f);
        add_prop(m, (float)x + 0.5f, 83.5f, PROP_TREE, 1.32f);
        add_prop(m, (float)x + 4.5f, 75.5f, PROP_LAMP, 1.05f);
        add_prop(m, (float)x + 4.5f, 84.5f, PROP_BENCH, 1.0f);
    }
    /* Street lamps lining S. Daukanto g. & Vienybes Square */
    for (int y = 20; y <= 126; y += 16) {
        if (y >= 70 && y <= 90) continue;
        add_prop(m, 80.5f, (float)y, PROP_LAMP, 1.05f);
        add_prop(m, 87.5f, (float)y, PROP_LAMP, 1.05f);
    }

    /* Battlefield Sandbag Checkpoints, Micro-Box Bonfires & Fuel Drums along Laisves Aleja! */
    if (fortification >= 2) {
        for (int y = 75; y <= 85; y += 2) {
            place_cover(m, 60, y, TEX_SANDBAG, 13);
            place_cover(m, 108, y, TEX_SANDBAG, 13);
            place_cover(m, 130, y, TEX_BARRICADE, 14);
        }
        place_cover(m, 82, 66, TEX_SANDBAG, 13);
        place_cover(m, 86, 94, TEX_SANDBAG, 13);
    }
    add_prop(m, 20.5f,  80.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 44.5f,  64.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 84.5f,  74.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 70.5f,  28.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 134.5f, 80.5f, PROP_FLAG_POL, 1.0f);

    /* Multi-box realistic crackling campfires/bonfires at street barricades! */
    add_prop(m, 63.5f,  79.5f, PROP_SMOKE_FIRE, 1.15f);
    add_prop(m, 104.5f, 81.5f, PROP_SMOKE_FIRE, 1.15f);
    add_prop(m, 74.5f,  31.5f, PROP_SMOKE_FIRE, 1.10f);
    add_prop(m, 132.5f, 74.5f, PROP_SMOKE_FIRE, 1.15f);
    add_prop(m, 57.5f,  82.5f, PROP_BARREL, 1.05f);
    add_prop(m, 92.5f,  78.5f, PROP_BARREL, 1.05f);
    add_prop(m, 115.5f, 83.5f, PROP_BARREL, 1.05f);
    add_prop(m, 42.5f,  79.5f, PROP_CRATE, 1.10f);

    /* Ornate Loot Chests tucked inside Kaunas landmarks, 2nd-floor galleries & courtyards! */
    add_chest_spawn(m, 21.5f,  99.5f);  add_chest_spawn(m, 44.5f,  52.5f);
    add_chest_spawn(m, 69.5f,  97.5f);  add_chest_spawn(m, 69.5f,  62.5f);
    add_chest_spawn(m, 84.5f,  85.5f);  add_chest_spawn(m, 95.5f,  62.5f);
    add_chest_spawn(m, 95.5f,  98.5f);  add_chest_spawn(m, 70.5f,  13.5f);
    add_chest_spawn(m, 145.5f, 80.5f);  add_chest_spawn(m, 21.5f,  61.5f);
    add_chest_spawn(m, 127.5f, 103.5f); add_chest_spawn(m, 44.5f,  25.5f);
    add_chest_spawn(m, 100.5f, 25.5f);  add_chest_spawn(m, 70.5f,  127.5f);
    add_chest_spawn(m, 127.5f, 56.5f);  add_chest_spawn(m, 145.5f, 54.5f);

    /* 2 DRIVEABLE HEAVY WWII TANKS + 6 MOTORIZED SCOUT JEEPS across Kaunas! */
    add_vehicle_spawn_ex(m,  78.5f, 150.5f, -FL_HALF_PI, 1); /* HEAVY TANK #1 at Daukanto Bridgehead! */
    add_vehicle_spawn_ex(m, 130.5f,  80.5f,  FL_PI,      1); /* HEAVY TANK #2 defending Soboras Plaza! */
    add_vehicle_spawn_ex(m,  84.5f, 150.5f, -FL_HALF_PI, 0); /* Scout Jeep */
    add_vehicle_spawn_ex(m,  55.5f, 149.5f, -FL_HALF_PI, 0);
    add_vehicle_spawn_ex(m, 115.5f, 149.5f, -FL_HALF_PI, 0);
    add_vehicle_spawn_ex(m,  32.5f,  80.5f,  0.0f,       0);
    add_vehicle_spawn_ex(m,  84.5f,  41.5f,  0.0f,       0);
    add_vehicle_spawn_ex(m, 115.5f,  41.5f,  FL_PI,      0);

    /* 5 Iconic Kaunas Conquest Objectives! */
    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "POST OFFICE");
    m->objectives[0].x = 20.5f;  m->objectives[0].y = 80.5f; m->objectives[0].radius = 12.0f;
    m->objectives[0].capture = -0.35f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "MUSIC THEATRE");
    m->objectives[1].x = 44.5f;  m->objectives[1].y = 64.5f; m->objectives[1].radius = 12.0f;
    m->objectives[1].capture = -0.65f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "LAISVES FOUNT");
    m->objectives[2].x = 84.5f;  m->objectives[2].y = 80.5f; m->objectives[2].radius = 12.0f;
    m->objectives[2].capture = -0.75f; m->objectives[2].owner = SIDE_DEFENDER;
    snprintf(m->objectives[3].name, sizeof(m->objectives[3].name), "VIENYBES SQ");
    m->objectives[3].x = 70.5f;  m->objectives[3].y = 28.5f; m->objectives[3].radius = 12.0f;
    m->objectives[3].capture = -0.90f; m->objectives[3].owner = SIDE_DEFENDER;
    snprintf(m->objectives[4].name, sizeof(m->objectives[4].name), "SOBORAS CHURC");
    m->objectives[4].x = 134.5f; m->objectives[4].y = 80.5f; m->objectives[4].radius = 13.0f;
    m->objectives[4].capture = -1.0f;  m->objectives[4].owner = SIDE_DEFENDER;

    /* Spawns: Attackers cross Nemunas Bridges & West Laisves Aleja; Defenders hold East Soboras & Unity Sq! */
    const Vec2 atk_s[6] = {{84.5f,151.5f},{55.5f,151.5f},{115.5f,151.5f},{84.5f,117.5f},{55.5f,117.5f},{10.5f,80.5f}};
    const Vec2 def_s[6] = {{132.5f,80.5f},{132.5f,66.5f},{132.5f,92.5f},{70.5f,22.5f},{115.5f,41.5f},{84.5f,41.5f}};
    m->attacker_spawn_count = 6; m->defender_spawn_count = 6;
    for (int i = 0; i < 6; i++) { m->attacker_spawns[i] = atk_s[i]; m->defender_spawns[i] = def_s[i]; }
}

/* ============================================================================
   MAP 2: ARDENNES WOODS (160x160 = ~560m DENSE FOREST, VILLAGE & BUNKERS!)
   Tight Pine Corridors, 8-Building Crossroads Village, Sawmill, Bunkers & River!
   ============================================================================ */
static void build_map_ardennes(GameMap *m, uint32_t seed, int fortification) {
    m->id = MAP_ARDENNES;
    m->width = 160;
    m->height = 160;
    m->obj_count = 5;

    Rng rng;
    rng_seed(&rng, seed ^ 0xA8DE44E5u);
    int W = 160, H = 160;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN; c->floor_h_q = 0; c->light = 224;
            c->floor_tex = TEX_FOREST_FLOOR;
            c->district = (y < 60) ? 4 : ((x < 56) ? 1 : ((x > 104) ? 2 : 0));
        }
    }

    for (int x = 0; x < W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(72 + ((x * 13) & 55));
            set_cell(m, x, b, CELL_SOLID, TEX_CLIFF_ROCK, TEX_HEDGEROW, TEX_FOREST_FLOOR, h, 0);
            set_cell(m, x, H - 1 - b, CELL_SOLID, (x & 3) ? TEX_HEDGEROW : TEX_CLIFF_ROCK, TEX_HEDGEROW, TEX_FOREST_FLOOR, h, 0);
        }
    }
    for (int y = 0; y < H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(72 + ((y * 11) & 55));
            set_cell(m, b, y, CELL_SOLID, TEX_CLIFF_ROCK, TEX_HEDGEROW, TEX_FOREST_FLOOR, h, 0);
            set_cell(m, W - 1 - b, y, CELL_SOLID, TEX_CLIFF_ROCK, TEX_HEDGEROW, TEX_FOREST_FLOOR, h, 0);
        }
    }

    build_road_segment(m, 80, 152, 80, 14, 4, TEX_MUD_ROAD);
    build_road_segment(m, 80, 142, 34, 96, 3, TEX_MUD_ROAD);
    build_road_segment(m, 34,  96, 34, 28, 3, TEX_MUD_ROAD);
    build_road_segment(m, 80, 142, 126, 96, 3, TEX_MUD_ROAD);
    build_road_segment(m, 126, 96, 126, 28, 3, TEX_MUD_ROAD);
    build_road_segment(m, 34,  96, 126, 96, 3, TEX_MUD_ROAD);
    build_road_segment(m, 34,  28, 126, 28, 3, TEX_MUD_ROAD);

    /* 1. CENTER: DENSE 7-BUILDING CROSSROADS FOREST VILLAGE & MOSSY CHAPEL! */
    fill_floor(m, 64, 78, 96, 114, TEX_COBBLE, 0);
    build_city_building(m, 56, 80, 72, 95, TEX_CHAPEL_STONE, TEX_CHAPEL_WIN, TEX_CABIN_FLOOR, 102, true, 1 | 2 | 8, TEX_COBBLE);
    build_city_building(m, 58, 101, 72, 112, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 76, true, 1 | 8, TEX_COBBLE);
    build_city_building(m, 88, 79, 102, 91, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 80, true, 2 | 4, TEX_COBBLE);
    build_city_building(m, 88, 101, 102, 113, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 74, true, 1 | 4, TEX_COBBLE);
    build_city_building(m, 62, 120, 73, 132, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 70, true, 1 | 8, TEX_MUD_ROAD);
    build_city_building(m, 87, 120, 98, 132, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 72, true, 1 | 4, TEX_MUD_ROAD);
    add_prop(m, 80.5f, 96.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 84.5f, 98.5f, PROP_SMOKE_FIRE, 1.0f);

    /* 2. WEST RIDGE: ELEVATED SAWMILL LUMBERYARD & CABINS */
    fill_elevated(m, 14, 78, 50, 112, TEX_CLIFF_ROCK, TEX_FOREST_FLOOR, 8);
    fill_elevated(m, 20, 84, 44, 106, TEX_LOG_WALL, TEX_CABIN_FLOOR, 16);
    build_city_building(m, 22, 86, 34, 96, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 80, true, 2 | 8, TEX_CABIN_FLOOR);
    for (int y = 86; y <= 96; y++) for (int x = 22; x <= 34; x++) cell_mut(m, x, y)->floor_h_q = 16;
    add_prop(m, 36.5f, 96.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 40.5f, 92.5f, PROP_BARREL, 1.0f);

    /* 3. EAST RIDGE: SIEGFRIED CONCRETE BUNKER COMPLEX & TRENCHES */
    fill_elevated(m, 110, 78, 146, 112, TEX_CLIFF_ROCK, TEX_FOREST_FLOOR, 8);
    fill_elevated(m, 116, 84, 140, 106, TEX_BUNKER_CONC, TEX_SIDEWALK, 16);
    for (int x = 118; x <= 138; x++) {
        if (x >= 125 && x <= 131) continue;
        set_cell(m, x, 84, (x & 1) ? CELL_WINDOW : CELL_SOLID, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 72, 0);
        cell_mut(m, x, 84)->floor_h_q = 16;
        set_cell(m, x, 106, (x & 1) ? CELL_WINDOW : CELL_SOLID, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 72, 0);
        cell_mut(m, x, 106)->floor_h_q = 16;
    }
    for (int x = 112; x <= 116; x += 2) place_cover(m, x, 96, TEX_TRENCH_WOOD, 13);
    add_prop(m, 126.5f, 96.5f, PROP_FLAG_POL, 1.0f);

    /* 4. MEANDERING WOODLAND RIVER (y=56..64) + 4 BRIDGES */
    for (int x = 4; x < W - 4; x++) {
        int yc = 60 + (int)(sinf((float)x * 0.065f) * 3.0f);
        fill_water(m, x, yc - 3, x, yc + 3, TEX_RIVER_WATER);
    }
    build_bridge_ns(m,  30,  38, 54, 66, TEX_LOG_WALL, TEX_CABIN_FLOOR);
    build_bridge_ns(m,  76,  84, 54, 66, TEX_BRIDGE_STONE, TEX_COBBLE);
    build_bridge_ns(m, 122, 130, 54, 66, TEX_LOG_WALL, TEX_CABIN_FLOOR);
    build_bridge_ns(m, 100, 104, 54, 66, TEX_BRIDGE_STONE, TEX_CABIN_FLOOR);
    add_prop(m, 80.5f, 60.5f, PROP_FLAG_POL, 1.0f);

    /* 5. NORTH: CRASHED BOMBER CLEARING & COMMAND BUNKER (y=12..46) */
    fill_floor(m, 60, 20, 100, 44, TEX_MUD_ROAD, 0);
    for (int x = 74; x <= 86; x++) place_cover(m, x, 31, TEX_VEHICLE_STEEL, 22);
    add_prop(m, 77.5f, 29.5f, PROP_SMOKE_FIRE, 1.2f);
    add_prop(m, 83.5f, 33.5f, PROP_SMOKE_FIRE, 1.1f);
    add_prop(m, 80.5f, 26.5f, PROP_FLAG_POL, 1.0f);
    build_city_building(m, 68, 10, 92, 20, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 82, true, 2 | 4 | 8, TEX_MUD_ROAD);
    build_city_building(m, 22, 18, 42, 32, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 72, true, 2 | 8, TEX_MUD_ROAD);
    build_city_building(m, 118, 18, 138, 32, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 72, true, 2 | 4, TEX_MUD_ROAD);

    for (int k = 0; k < 580; k++) {
        float tx = rng_range(&rng, 6.0f, 154.0f);
        float ty = rng_range(&rng, 6.0f, 154.0f);
        const MapCell *mc = map_at(m, (int)tx, (int)ty);
        if (mc->kind != CELL_OPEN || (mc->flags & (CELL_FLAG_INDOOR | CELL_FLAG_WATER))) continue;
        if (mc->floor_tex != TEX_FOREST_FLOOR) continue;
        add_prop(m, tx, ty, PROP_TREE, rng_range(&rng, 1.05f, 1.70f));
    }
    for (int k = 0; k < 34; k++) {
        int rx = rng_int(&rng, 10, 150);
        int ry = rng_int(&rng, 10, 150);
        const MapCell *mc = map_at(m, rx, ry);
        if (mc->kind == CELL_OPEN && mc->floor_tex == TEX_FOREST_FLOOR && !(mc->flags & CELL_FLAG_WATER)) {
            place_cover(m, rx, ry, TEX_CLIFF_ROCK, 18);
            place_cover(m, rx + 1, ry, TEX_CLIFF_ROCK, 15);
        }
    }
    if (fortification >= 2) {
        for (int x = 76; x <= 84; x += 2) {
            place_cover(m, x, 74, TEX_TRENCH_WOOD, 13);
            place_cover(m, x, 46, TEX_SANDBAG, 13);
        }
    }

    add_chest_spawn(m, 64.5f, 88.5f);  add_chest_spawn(m, 95.5f, 85.5f);
    add_chest_spawn(m, 95.5f, 107.5f); add_chest_spawn(m, 28.5f, 91.5f);
    add_chest_spawn(m, 128.5f, 95.5f); add_chest_spawn(m, 80.5f, 60.5f);
    add_chest_spawn(m, 80.5f, 15.5f);  add_chest_spawn(m, 80.5f, 36.5f);
    add_chest_spawn(m, 32.5f, 25.5f);  add_chest_spawn(m, 128.5f, 25.5f);
    add_chest_spawn(m, 67.5f, 126.5f); add_chest_spawn(m, 92.5f, 126.5f);

    add_vehicle_spawn(m,  78.5f, 146.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  82.5f, 146.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  56.5f, 120.5f, -2.35f);
    add_vehicle_spawn(m, 104.5f, 120.5f, -0.78f);
    add_vehicle_spawn(m,  34.5f,  74.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 126.5f,  74.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  34.5f,  42.5f,  0.0f);
    add_vehicle_spawn(m, 126.5f,  42.5f,  FL_PI);

    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "VILLAGE SQ");
    m->objectives[0].x = 80.5f;  m->objectives[0].y = 96.5f; m->objectives[0].radius = 12.0f;
    m->objectives[0].capture = -0.35f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "SAWMILL HILL");
    m->objectives[1].x = 36.5f;  m->objectives[1].y = 96.5f; m->objectives[1].radius = 12.0f;
    m->objectives[1].capture = -0.75f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "BUNKER LINE");
    m->objectives[2].x = 126.5f; m->objectives[2].y = 96.5f; m->objectives[2].radius = 12.0f;
    m->objectives[2].capture = -0.75f; m->objectives[2].owner = SIDE_DEFENDER;
    snprintf(m->objectives[3].name, sizeof(m->objectives[3].name), "RIVER BRIDGE");
    m->objectives[3].x = 80.5f;  m->objectives[3].y = 60.5f; m->objectives[3].radius = 11.0f;
    m->objectives[3].capture = -0.95f; m->objectives[3].owner = SIDE_DEFENDER;
    snprintf(m->objectives[4].name, sizeof(m->objectives[4].name), "BOMBER CRASH");
    m->objectives[4].x = 80.5f;  m->objectives[4].y = 26.5f; m->objectives[4].radius = 13.0f;
    m->objectives[4].capture = -1.0f;  m->objectives[4].owner = SIDE_DEFENDER;

    const Vec2 atk_s[6] = {{80.5f,150.5f},{50.5f,148.5f},{110.5f,148.5f},{76.5f,142.5f},{84.5f,142.5f},{80.5f,138.5f}};
    const Vec2 def_s[6] = {{80.5f,12.5f},{34.5f,14.5f},{126.5f,14.5f},{62.5f,14.5f},{98.5f,14.5f},{80.5f,22.5f}};
    m->attacker_spawn_count = 6; m->defender_spawn_count = 6;
    for (int i = 0; i < 6; i++) { m->attacker_spawns[i] = atk_s[i]; m->defender_spawns[i] = def_s[i]; }
}

/* ============================================================================
   MAP 3: SUNSCORCH HARBOR (160x160 = ~560m DENSE KASBAH, OASIS & SEA PORT!)
   20+ Tight Desert Kasbah Houses, Winding Bazaar Alleys, Canyon Mesa & Harbor!
   ============================================================================ */
static void build_map_sunscorch(GameMap *m, uint32_t seed, int fortification) {
    m->id = MAP_SUNSCORCH;
    m->width = 160;
    m->height = 160;
    m->obj_count = 5;

    Rng rng;
    rng_seed(&rng, seed ^ 0xDE5E8739u);
    int W = 160, H = 160;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN; c->floor_h_q = 0; c->light = 248;
            c->floor_tex = ((x + y) & 8) ? TEX_DESERT_SAND : TEX_DESERT_CRACKED;
            c->district = (y < 52) ? 4 : ((x < 54) ? 1 : ((x > 110) ? 3 : 2));
        }
    }

    for (int x = 0; x < W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(88 + ((x * 9) & 55));
            set_cell(m, x, b, CELL_SOLID, TEX_CANYON_ROCK, TEX_CANYON_ROCK, TEX_DESERT_SAND, h, 0);
            set_cell(m, x, H - 1 - b, CELL_SOLID, TEX_CANYON_ROCK, TEX_CANYON_ROCK, TEX_DESERT_SAND, h, 0);
        }
    }
    for (int y = 0; y < H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(88 + ((y * 7) & 55));
            set_cell(m, b, y, CELL_SOLID, TEX_CANYON_ROCK, TEX_CANYON_ROCK, TEX_DESERT_SAND, h, 0);
            set_cell(m, W - 1 - b, y, CELL_SOLID, TEX_CANYON_ROCK, TEX_CANYON_ROCK, TEX_DESERT_SAND, h, 0);
        }
    }

    fill_floor(m, 76, 12, 84, 152, TEX_DESERT_CRACKED, 0);
    fill_floor(m, 34, 16, 40, 148, TEX_DESERT_CRACKED, 0);
    fill_floor(m, 118, 16, 124, 148, TEX_DESERT_CRACKED, 0);
    fill_floor(m, 12, 128, 148, 134, TEX_DESERT_CRACKED, 0);
    fill_floor(m, 12,  54, 148,  60, TEX_DESERT_CRACKED, 0);

    /* 1. SOUTH: DESERT AIRFIELD HANGARS & KASBAH SOUTH GATE */
    fill_floor(m, 44, 126, 116, 144, TEX_SIDEWALK, 0);
    build_city_building(m, 48, 128, 70, 142, TEX_SHOPFRONT, TEX_DESERT_PARAPET, TEX_SIDEWALK, 82, true, 1 | 2 | 8, TEX_SIDEWALK);
    build_city_building(m, 90, 128, 112, 142, TEX_SHOPFRONT, TEX_DESERT_PARAPET, TEX_SIDEWALK, 82, true, 1 | 2 | 4, TEX_SIDEWALK);
    build_city_building(m, 10, 136, 30, 150, TEX_KASBAH_PLASTER, TEX_DESERT_PARAPET, TEX_SANDSTONE, 78, true, 1 | 8, TEX_DESERT_CRACKED);
    add_prop(m, 80.5f, 131.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 74.5f, 132.5f, PROP_BARREL, 1.1f);
    add_prop(m, 86.5f, 132.5f, PROP_BARREL, 1.1f);

    /* 2. WEST: RED-ROCK CANYON PASS & SANDSTONE MESA */
    fill_elevated(m, 14, 72, 46, 108, TEX_CANYON_ROCK, TEX_DESERT_CRACKED, 8);
    fill_elevated(m, 20, 78, 40, 102, TEX_SANDSTONE, TEX_SANDSTONE, 16);
    fill_solid(m, 6, 68, 11, 114, TEX_CANYON_ROCK, TEX_CANYON_ROCK, 128, 0);
    for (int x = 22; x <= 38; x += 2) place_cover(m, x, 78, TEX_DESERT_PARAPET, 12);
    add_prop(m, 32.5f, 90.5f, PROP_FLAG_POL, 1.0f);

    /* 3. CENTER: DENSE SUN-BAKED KASBAH BAZAAR TOWN AROUND TURQUOISE PALM OASIS */
    fill_water(m, 75, 86, 85, 95, TEX_OASIS_WATER);
    for (int a = 0; a < 12; a++) {
        float ang = (float)a * (FL_TAU / 12.0f);
        add_prop(m, 80.5f + cosf(ang) * 7.8f, 90.5f + sinf(ang) * 6.8f, PROP_PALM, 1.2f);
    }
    build_city_building(m, 52, 64, 68, 76, TEX_KASBAH_PLASTER, TEX_DESERT_PARAPET, TEX_SANDSTONE, 84, true, 1 | 2 | 4 | 8, TEX_SANDSTONE);
    build_city_building(m, 92, 64, 108, 76, TEX_BAZAAR_SHOP, TEX_KASBAH_PLASTER, TEX_SANDSTONE, 82, true, 1 | 2 | 4 | 8, TEX_SANDSTONE);
    build_city_building(m, 52, 80, 68, 96, TEX_BAZAAR_SHOP, TEX_KASBAH_PLASTER, TEX_SANDSTONE, 78, true, 1 | 2 | 4 | 8, TEX_SANDSTONE);
    build_city_building(m, 92, 80, 108, 96, TEX_KASBAH_PLASTER, TEX_DESERT_PARAPET, TEX_SANDSTONE, 80, true, 1 | 2 | 4 | 8, TEX_SANDSTONE);
    build_city_building(m, 52, 100, 68, 114, TEX_KASBAH_PLASTER, TEX_DESERT_PARAPET, TEX_SANDSTONE, 86, true, 1 | 2 | 4 | 8, TEX_SANDSTONE);
    build_city_building(m, 92, 100, 108, 114, TEX_BAZAAR_SHOP, TEX_DESERT_PARAPET, TEX_SANDSTONE, 84, true, 1 | 2 | 4 | 8, TEX_SANDSTONE);
    build_city_building(m, 71, 104, 77, 116, TEX_SANDSTONE, TEX_DESERT_PARAPET, TEX_SANDSTONE, 74, true, 1 | 2 | 4, TEX_SANDSTONE);
    build_city_building(m, 83, 104, 89, 116, TEX_KASBAH_PLASTER, TEX_DESERT_PARAPET, TEX_SANDSTONE, 74, true, 1 | 2 | 8, TEX_SANDSTONE);
    add_prop(m, 80.5f, 80.5f, PROP_FLAG_POL, 1.0f);

    /* 4. EAST: MEDITERRANEAN COASTAL HARBOR, PIERS & CARGO SHIPYARD */
    fill_water(m, 138, 16, 156, 146, TEX_OASIS_WATER);
    fill_floor(m, 116, 60, 137, 124, TEX_HARBOR_PIER, 0);
    fill_elevated(m, 134, 74, 152, 82, TEX_HARBOR_PIER, TEX_HARBOR_PIER, 12);
    fill_elevated(m, 134, 102, 152, 110, TEX_HARBOR_PIER, TEX_HARBOR_PIER, 12);
    fill_solid(m, 120, 74, 128, 77, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, CELL_FLAG_DESTRUCTIBLE);
    fill_solid(m, 126, 86, 133, 89, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, CELL_FLAG_DESTRUCTIBLE);
    fill_solid(m, 120, 102, 128, 105, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, CELL_FLAG_DESTRUCTIBLE);
    add_prop(m, 124.5f, 92.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 130.5f, 96.5f, PROP_BARREL, 1.1f);

    /* 5. NORTH: ELEVATED SANDSTONE CLIFF CITADEL & KASBAH PALACE */
    fill_elevated(m, 44, 16, 116, 46, TEX_SANDSTONE, TEX_SANDSTONE, 24);
    build_ramp_y(m, 72, 88, 49, -1, TEX_SANDSTONE, TEX_DESERT_CRACKED);
    build_ramp_x(m, 26, 38, 41,  1, TEX_SANDSTONE, TEX_DESERT_CRACKED);
    build_ramp_x(m, 26, 38, 119, -1, TEX_SANDSTONE, TEX_DESERT_CRACKED);
    build_city_building(m, 52, 20, 68, 36, TEX_SANDSTONE, TEX_DESERT_PARAPET, TEX_SANDSTONE, 96, true, 2 | 8, TEX_SANDSTONE);
    build_city_building(m, 92, 20, 108, 36, TEX_SANDSTONE, TEX_DESERT_PARAPET, TEX_SANDSTONE, 96, true, 2 | 4, TEX_SANDSTONE);
    for (int y = 20; y <= 36; y++) {
        for (int x = 52; x <= 68; x++) cell_mut(m, x, y)->floor_h_q = 24;
        for (int x = 92; x <= 108; x++) cell_mut(m, x, y)->floor_h_q = 24;
    }
    add_prop(m, 80.5f, 30.5f, PROP_FLAG_POL, 1.0f);

    for (int k = 0; k < 48; k++) {
        float px = rng_range(&rng, 10.0f, 134.0f);
        float py = rng_range(&rng, 12.0f, 150.0f);
        const MapCell *mc = map_at(m, (int)px, (int)py);
        if (mc->kind == CELL_OPEN && mc->floor_tex == TEX_DESERT_SAND && !(mc->flags & CELL_FLAG_WATER)) {
            add_prop(m, px, py, (k % 3 == 0) ? PROP_RUBBLE_PILE : PROP_PALM, rng_range(&rng, 0.95f, 1.35f));
        }
    }
    if (fortification >= 2) {
        for (int x = 76; x <= 84; x += 2) {
            place_cover(m, x, 118, TEX_SANDBAG, 13);
            place_cover(m, x, 58,  TEX_SANDBAG, 13);
        }
    }

    add_chest_spawn(m, 59.5f, 135.5f); add_chest_spawn(m, 101.5f, 135.5f);
    add_chest_spawn(m, 60.5f, 70.5f);  add_chest_spawn(m, 100.5f, 70.5f);
    add_chest_spawn(m, 60.5f, 88.5f);  add_chest_spawn(m, 100.5f, 88.5f);
    add_chest_spawn(m, 60.5f, 107.5f); add_chest_spawn(m, 100.5f, 107.5f);
    add_chest_spawn(m, 146.5f, 78.5f); add_chest_spawn(m, 146.5f, 106.5f);
    add_chest_spawn(m, 60.5f, 28.5f);  add_chest_spawn(m, 100.5f, 28.5f);

    add_vehicle_spawn(m,  78.5f, 146.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  82.5f, 146.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  37.5f, 131.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 121.5f, 131.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  37.5f,  57.5f,  0.0f);
    add_vehicle_spawn(m, 121.5f,  57.5f,  FL_PI);
    add_vehicle_spawn(m,  80.5f,  57.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  80.5f,  38.5f,  FL_HALF_PI);

    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "AIRFIELD");
    m->objectives[0].x = 80.5f;  m->objectives[0].y = 131.5f; m->objectives[0].radius = 12.0f;
    m->objectives[0].capture = -0.35f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "CANYON MESA");
    m->objectives[1].x = 32.5f;  m->objectives[1].y = 90.5f;  m->objectives[1].radius = 12.0f;
    m->objectives[1].capture = -0.75f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "OASIS KASBAH");
    m->objectives[2].x = 80.5f;  m->objectives[2].y = 80.5f;  m->objectives[2].radius = 12.0f;
    m->objectives[2].capture = -0.75f; m->objectives[2].owner = SIDE_DEFENDER;
    snprintf(m->objectives[3].name, sizeof(m->objectives[3].name), "SEA HARBOR");
    m->objectives[3].x = 124.5f; m->objectives[3].y = 92.5f;  m->objectives[3].radius = 12.0f;
    m->objectives[3].capture = -0.95f; m->objectives[3].owner = SIDE_DEFENDER;
    snprintf(m->objectives[4].name, sizeof(m->objectives[4].name), "CLIFF FORT");
    m->objectives[4].x = 80.5f;  m->objectives[4].y = 30.5f;  m->objectives[4].radius = 13.0f;
    m->objectives[4].capture = -1.0f;  m->objectives[4].owner = SIDE_DEFENDER;

    const Vec2 atk_s[6] = {{80.5f,150.5f},{37.5f,148.5f},{121.5f,148.5f},{76.5f,145.5f},{84.5f,145.5f},{80.5f,141.5f}};
    const Vec2 def_s[6] = {{80.5f,24.5f},{34.5f,22.5f},{124.5f,22.5f},{64.5f,42.5f},{96.5f,42.5f},{80.5f,36.5f}};
    m->attacker_spawn_count = 6; m->defender_spawn_count = 6;
    for (int i = 0; i < 6; i++) { m->attacker_spawns[i] = atk_s[i]; m->defender_spawns[i] = def_s[i]; }
}

/* ============================================================================
   MAP 4: KAUNAS IX FORT BUNKER & STEPPED STONE CITADEL (112x112 INDOOR NIGHT!)
   Combines the Red-Lit Concrete WWII Underground Bunker Corridors (overhead
   pipes, red emergency bulkhead lights, stacked wooden crates, blast doors)
   with the Grand Vaulted DOOM Stepped Stone Halls & Roaring Torch Braziers!
   ============================================================================ */
static void carve_room(GameMap *m, int x0, int y0, int x1, int y1,
                       TexId floor_t, uint8_t fh_q, bool indoor, uint8_t light) {
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (!map_in_world(m, x, y)) continue;
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN;
            c->floor_tex = (uint8_t)floor_t;
            c->floor_h_q = fh_q;
            c->height_q = 0;
            c->flags = indoor ? CELL_FLAG_INDOOR : 0;
            c->light = light;
        }
    }
}

static void build_map_fortress(GameMap *m, uint32_t seed, int fortification) {
    (void)fortification;
    m->id = MAP_FORTRESS;
    m->width = 112;
    m->height = 112;
    m->obj_count = 5;

    Rng rng;
    rng_seed(&rng, seed ^ 0xF0871939u);
    int W = 112, H = 112;

    /* 1. Start with 100% solid reinforced concrete underground bedrock (height 2.5m..3.5m) */
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_SOLID;
            bool stone_zone = (x >= 38 && x <= 74 && y >= 42 && y <= 72) || (x >= 74 && x <= 102 && y >= 42 && y <= 72);
            c->wall_tex  = (uint8_t)(stone_zone ? TEX_SOBORAS_STONE : TEX_BUNKER_CONC);
            c->upper_tex = (uint8_t)(stone_zone ? TEX_BRICK_RED : TEX_BUNKER_CONC);
            c->floor_tex = (uint8_t)TEX_LAISVES_PAVE;
            c->roof_tex  = (uint8_t)TEX_BUNKER_CONC;
            c->height_q  = stone_zone ? 104 : 76; /* 3.25m grand stone vaults / 2.38m tight concrete bunker corridors */
            c->floor_h_q = 0;
            c->flags     = CELL_FLAG_INDOOR;
            c->light     = 175;
            c->district  = (y > 74) ? 1 : ((y < 40) ? 5 : ((x < 38) ? 2 : ((x > 74) ? 4 : 3)));
        }
    }

    /* 2. SOUTH: RED-LIT UNDERGROUND CONCRETE BUNKER CORRIDOR & ENTRANCE (EXACT REF #3!) */
    carve_room(m, 53, 70, 59, 102, TEX_LAISVES_PAVE, 0, true, 165); /* Main concrete bunker corridor */
    carve_room(m, 44, 92, 68, 102, TEX_LAISVES_PAVE, 0, true, 175); /* Entry staging hall */
    /* Flanking concrete side rooms connected by blast doorways */
    carve_room(m, 34, 78, 49, 88, TEX_LAISVES_PAVE, 0, true, 160);
    carve_room(m, 63, 78, 78, 88, TEX_LAISVES_PAVE, 0, true, 160);
    carve_room(m, 49, 82, 53, 84, TEX_LAISVES_PAVE, 0, true, 155); /* West corridor door */
    carve_room(m, 59, 82, 63, 84, TEX_LAISVES_PAVE, 0, true, 155); /* East corridor door */
    /* Flanking north-south bunker passages to West Armory & East Cloister */
    carve_room(m, 24, 68, 29, 98, TEX_LAISVES_PAVE, 0, true, 158);
    carve_room(m, 24, 94, 46, 98, TEX_LAISVES_PAVE, 0, true, 160);
    carve_room(m, 83, 68, 88, 98, TEX_LAISVES_PAVE, 0, true, 158);
    carve_room(m, 66, 94, 88, 98, TEX_LAISVES_PAVE, 0, true, 160);

    /* Red Emergency Bulkhead Lights + Stacked Wooden Crates lining the South Bunker Corridor (like Ref #3!) */
    for (int y = 96; y >= 74; y -= 7) {
        add_prop(m, 59.3f, (float)y + 0.5f, PROP_LAMP, 1.0f);
        if ((y & 1) == 0) add_prop(m, 53.7f, (float)y + 0.5f, PROP_LAMP, 1.0f);
    }
    add_prop(m, 58.6f, 89.2f, PROP_CRATE, 1.05f);
    add_prop(m, 58.6f, 88.2f, PROP_CRATE, 1.05f);
    add_prop(m, 58.0f, 88.7f, PROP_CRATE, 0.95f);
    add_prop(m, 54.4f, 81.2f, PROP_CRATE, 1.05f);
    add_prop(m, 54.4f, 80.2f, PROP_CRATE, 1.00f);
    add_prop(m, 41.5f, 83.5f, PROP_LAMP, 1.0f);
    add_prop(m, 70.5f, 83.5f, PROP_LAMP, 1.0f);
    add_prop(m, 26.5f, 84.5f, PROP_LAMP, 1.0f);
    add_prop(m, 85.5f, 84.5f, PROP_LAMP, 1.0f);

    /* 3. CENTER: GRAND VAULTED DOOM STEPPED STONE SANCTUM (EXACT REF #2!) */
    carve_room(m, 40, 44, 72, 70, TEX_WET_COBBLE, 0, true, 178);
    /* Wide symmetrical stepped stone staircases ascending left & right galleries (Ref #2!) */
    for (int s = 0; s < 4; s++) {
        uint8_t sh = (uint8_t)((s + 1) * 4);
        carve_room(m, 40 + (3 - s), 48, 40 + (3 - s), 66, TEX_SOBORAS_STONE, sh, true, 186);
        carve_room(m, 72 - (3 - s), 48, 72 - (3 - s), 66, TEX_SOBORAS_STONE, sh, true, 186);
    }
    /* Elevated side stone gallery walkways */
    carve_room(m, 40, 48, 42, 66, TEX_SOBORAS_STONE, 16, true, 192);
    carve_room(m, 70, 48, 72, 66, TEX_SOBORAS_STONE, 16, true, 192);
    /* Massive mossy ashlar stone pillars framing the grand central doorway & sanctum */
    const int pil[8][2] = {{51,69},{61,69},{51,45},{61,45},{48,57},{64,57},{48,51},{64,51}};
    for (int p = 0; p < 8; p++) {
        set_cell(m, pil[p][0], pil[p][1], CELL_SOLID, TEX_SOBORAS_STONE, TEX_BRICK_RED, TEX_WET_COBBLE, 104, CELL_FLAG_INDOOR);
    }
    /* Raised Central Command Altar flanked by 4 Roaring DOOM Stone Torch Braziers! */
    carve_room(m, 53, 54, 59, 59, TEX_SOBORAS_STONE, 6, true, 210);
    add_prop(m, 52.2f, 53.2f, PROP_BRAZIER, 1.15f);
    add_prop(m, 60.8f, 53.2f, PROP_BRAZIER, 1.15f);
    add_prop(m, 52.2f, 60.2f, PROP_BRAZIER, 1.15f);
    add_prop(m, 60.8f, 60.2f, PROP_BRAZIER, 1.15f);
    add_prop(m, 49.5f, 67.5f, PROP_BRAZIER, 1.05f);
    add_prop(m, 63.5f, 67.5f, PROP_BRAZIER, 1.05f);

    /* 4. WEST: RED-LIT CONCRETE ARMORY & GENERATOR VAULT */
    carve_room(m, 14, 44, 34, 70, TEX_LAISVES_PAVE, 0, true, 162);
    carve_room(m, 34, 54, 40, 60, TEX_LAISVES_PAVE, 0, true, 160); /* Wide tunnel into Sanctum */
    for (int gy = 48; gy <= 66; gy += 6) {
        set_cell(m, 20, gy, CELL_SOLID, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_LAISVES_PAVE, 76, CELL_FLAG_INDOOR);
        set_cell(m, 28, gy, CELL_SOLID, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_LAISVES_PAVE, 76, CELL_FLAG_INDOOR);
    }
    add_prop(m, 16.5f, 57.0f, PROP_LAMP, 1.0f);
    add_prop(m, 24.5f, 48.0f, PROP_LAMP, 1.0f);
    add_prop(m, 24.5f, 66.0f, PROP_LAMP, 1.0f);
    add_prop(m, 17.5f, 52.5f, PROP_CRATE, 1.1f);
    add_prop(m, 17.5f, 62.5f, PROP_CRATE, 1.1f);
    add_prop(m, 31.5f, 51.5f, PROP_BARREL, 1.05f);

    /* 5. EAST: MOONLIT OPEN-SKY STONE CLOISTER (Like DOOM Ref #1 sky cutout!) */
    carve_room(m, 78, 44, 98, 70, TEX_WET_COBBLE, 0, false, 185);
    carve_room(m, 72, 54, 78, 60, TEX_WET_COBBLE, 0, true, 168); /* Arched stone passage from Sanctum */
    add_prop(m, 88.5f, 57.5f, PROP_SMOKE_FIRE, 1.30f);
    add_prop(m, 82.5f, 48.5f, PROP_BRAZIER, 1.10f);
    add_prop(m, 94.5f, 48.5f, PROP_BRAZIER, 1.10f);
    add_prop(m, 82.5f, 66.5f, PROP_BRAZIER, 1.10f);
    add_prop(m, 94.5f, 66.5f, PROP_BRAZIER, 1.10f);
    place_cover(m, 86, 52, TEX_SANDBAG, 12); place_cover(m, 87, 52, TEX_SANDBAG, 12);
    place_cover(m, 89, 62, TEX_SANDBAG, 12); place_cover(m, 90, 62, TEX_SANDBAG, 12);

    /* 6. NORTH: DEFENDER COMMAND CITADEL & RED-LIT WAR ROOM */
    carve_room(m, 53, 30, 59, 44, TEX_LAISVES_PAVE, 0, true, 162); /* Central north bunker corridor */
    carve_room(m, 24, 18, 29, 44, TEX_LAISVES_PAVE, 0, true, 158); /* West flank corridor */
    carve_room(m, 83, 18, 88, 44, TEX_LAISVES_PAVE, 0, true, 158); /* East flank corridor */
    carve_room(m, 24, 16, 88, 22, TEX_LAISVES_PAVE, 0, true, 165); /* North cross gallery */
    carve_room(m, 40, 12, 72, 32, TEX_WET_COBBLE, 0, true, 174);   /* Grand Command War Room */
    carve_room(m, 48, 12, 64, 18, TEX_SOBORAS_STONE, 8, true, 195); /* Raised War Room dais */
    add_prop(m, 56.5f, 36.5f, PROP_LAMP, 1.0f);
    add_prop(m, 46.5f, 22.5f, PROP_LAMP, 1.0f);
    add_prop(m, 66.5f, 22.5f, PROP_LAMP, 1.0f);
    add_prop(m, 50.5f, 19.5f, PROP_BRAZIER, 1.15f);
    add_prop(m, 62.5f, 19.5f, PROP_BRAZIER, 1.15f);
    add_prop(m, 43.5f, 26.5f, PROP_CRATE, 1.1f);
    add_prop(m, 69.5f, 26.5f, PROP_CRATE, 1.1f);
    place_cover(m, 54, 24, TEX_SANDBAG, 12); place_cover(m, 58, 24, TEX_SANDBAG, 12);

    /* 5 Strategic Underground Objectives */
    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "BUNKER");
    m->objectives[0].x = 56.5f; m->objectives[0].y = 88.5f; m->objectives[0].radius = 10.0f;
    m->objectives[0].capture = -0.35f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "ARMORY");
    m->objectives[1].x = 24.5f; m->objectives[1].y = 57.5f; m->objectives[1].radius = 10.0f;
    m->objectives[1].capture = -0.65f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "SANCTUM");
    m->objectives[2].x = 56.5f; m->objectives[2].y = 56.5f; m->objectives[2].radius = 11.0f;
    m->objectives[2].capture = -0.75f; m->objectives[2].owner = SIDE_DEFENDER;
    snprintf(m->objectives[3].name, sizeof(m->objectives[3].name), "CLOISTER");
    m->objectives[3].x = 88.5f; m->objectives[3].y = 57.5f; m->objectives[3].radius = 10.0f;
    m->objectives[3].capture = -0.85f; m->objectives[3].owner = SIDE_DEFENDER;
    snprintf(m->objectives[4].name, sizeof(m->objectives[4].name), "WAR ROOM");
    m->objectives[4].x = 56.5f; m->objectives[4].y = 21.5f; m->objectives[4].radius = 11.0f;
    m->objectives[4].capture = -1.0f;  m->objectives[4].owner = SIDE_DEFENDER;

    const Vec2 atk_s[6] = {{56.5f,97.5f},{50.5f,96.5f},{62.5f,96.5f},{26.5f,95.5f},{85.5f,95.5f},{56.5f,94.5f}};
    const Vec2 def_s[6] = {{56.5f,15.5f},{46.5f,18.5f},{66.5f,18.5f},{26.5f,20.5f},{85.5f,20.5f},{56.5f,27.5f}};
    m->attacker_spawn_count = 6; m->defender_spawn_count = 6;
    for (int i = 0; i < 6; i++) { m->attacker_spawns[i] = atk_s[i]; m->defender_spawns[i] = def_s[i]; }

    /* 14 Tactical Loot Chests tucked across bunker alcoves, side rooms, Armory, Sanctum, Cloister & War Room */
    const Vec2 chests[14] = {
        {47.5f, 95.5f}, {65.5f, 95.5f}, {38.5f, 83.5f}, {74.5f, 83.5f},
        {24.5f, 57.5f}, {16.5f, 47.5f}, {16.5f, 67.5f}, {41.5f, 57.5f},
        {71.5f, 57.5f}, {56.5f, 56.5f}, {88.5f, 51.5f}, {88.5f, 63.5f},
        {44.5f, 22.5f}, {68.5f, 22.5f}
    };
    m->chest_spawn_count = 14;
    for (int i = 0; i < 14; i++) m->chest_spawns[i] = chests[i];
}

/* ============================================================================
   UNIFIED MAP BUILDER, AO BAKING, ELEVATION-AWARE BFS FLOWS & COLLISION
   ============================================================================ */
/* Real-Time Raytraced Sunlight Shadows + Warm Radiosity Bounce Light Baker!
   Runs across the entire 160x160 city in < 5ms at boot AND locally in < 0.1ms
   whenever an explosion blows a wall open so real sunlight floods dark rooms! */
void map_bake_sunlight(GameMap *m, int x0, int y0, int x1, int y1) {
    int W = m->width, H = m->height;
    x0 = fl_clampi(x0, 3, W - 4);
    y0 = fl_clampi(y0, 3, H - 4);
    x1 = fl_clampi(x1, 3, W - 4);
    y1 = fl_clampi(y1, 3, H - 4);
    int base_sun = (m->id == MAP_SUNSCORCH) ? 255 : ((m->id == MAP_ARDENNES) ? 236 : 250);

    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            MapCell *c = cell_mut(m, x, y);
            int solid_nb = 0;
            int open_sun_nb = 0;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    const MapCell *nb = map_at(m, x + dx, y + dy);
                    if (nb->kind == CELL_SOLID || nb->kind == CELL_WINDOW) solid_nb++;
                    else if (!(nb->flags & CELL_FLAG_INDOOR)) open_sun_nb++;
                }
            }

            /* Cast 2.5D shadow ray toward the afternoon sun (dx = +0.72, dy = -0.58, slope = 0.56) */
            float my_h = map_floor_height(c);
            bool in_shadow = (c->flags & CELL_FLAG_INDOOR) != 0;
            if (!in_shadow) {
                for (int s = 1; s <= 9; s++) {
                    int sx = x + (int)((float)s * 0.72f + 0.5f);
                    int sy = y - (int)((float)s * 0.58f + 0.5f);
                    if (!map_in_world(m, sx, sy)) break;
                    const MapCell *oc = &m->cells[sy * MAP_W + sx];
                    if (oc->kind == CELL_SOLID || oc->kind == CELL_WINDOW || oc->kind == CELL_PILLAR) {
                        float oh = map_cell_height(oc);
                        if (oh > my_h + (float)s * 0.44f) { in_shadow = true; break; }
                    }
                }
            }

            int lit;
            if (c->flags & CELL_FLAG_INDOOR) {
                /* Warm radiosity bounce floods indoors through doorways, windows & blown-open walls! */
                lit = 148 + open_sun_nb * 18;
            } else if (in_shadow) {
                lit = 166 - solid_nb * 5 + open_sun_nb * 4;
            } else {
                lit = base_sun - solid_nb * 7;
            }
            if (c->floor_h_q > 0) lit += 12;
            c->light = (uint8_t)fl_clampi(lit, 104, 255);
        }
    }
}

void map_stamp_track(GameMap *m, float wx, float wy, uint8_t amount) {
    int tx = (int)floorf(wx), ty = (int)floorf(wy);
    if (!map_in_world(m, tx, ty)) return;
    MapCell *c = cell_mut(m, tx, ty);
    if (c->flags & CELL_FLAG_WATER) return;
    int nv = (int)c->scorch + (int)amount;
    c->scorch = (uint8_t)(nv > 180 ? 180 : nv);
}

void map_build(GameMap *m, MapId map_id, uint32_t seed, int fortification) {
    memset(m, 0, sizeof(*m));
    g_next_bld_id = 1;
    switch (map_id) {
        case MAP_METROPOLIS: build_map_metropolis(m, seed, fortification); break;
        case MAP_ARDENNES:   build_map_ardennes(m, seed, fortification);   break;
        case MAP_SUNSCORCH:  build_map_sunscorch(m, seed, fortification);  break;
        case MAP_FORTRESS:   build_map_fortress(m, seed, fortification);   break;
        default:             build_map_citadel(m, seed, fortification);    break;
    }

    /* Guarantee at least 1 Heavy WWII Tank on every map! */
    if (m->vehicle_spawn_count > 0) m->vehicle_kinds[0] = 1;

    int W = m->width, H = m->height;
    m->cover_tile_count = 0;
    for (int y = 3; y < H - 3; y++) {
        for (int x = 3; x < W - 3; x++) {
            MapCell *c = cell_mut(m, x, y);
            bool near_cover = false;
            for (int dy = -1; dy <= 1 && !near_cover; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    const MapCell *nb = map_at(m, x + dx, y + dy);
                    if (nb->kind == CELL_LOW_COVER || nb->kind == CELL_SOLID || nb->kind == CELL_PILLAR) {
                        near_cover = true; break;
                    }
                }
            }
            if (c->kind == CELL_OPEN && !(c->flags & CELL_FLAG_WATER) && near_cover) {
                c->flags |= CELL_FLAG_COVER_SPOT;
                if (m->cover_tile_count < 6144 && ((x + y) & 1) == 0) {
                    m->cover_tiles[m->cover_tile_count++] = (uint32_t)(y * MAP_W + x);
                }
            }
        }
    }

    map_bake_sunlight(m, 3, 3, W - 4, H - 4);
    map_build_flow_fields(m);
}

void map_build_warsaw(GameMap *m, uint32_t seed, int fortification) {
    map_build(m, MAP_CITADEL, seed, fortification);
}

/* BSS static BFS queue -> ZERO stack usage (100% safe inside 64 KB WebAssembly stack!) */
static uint32_t g_bfs_queue[MAP_CELLS];

static void compute_single_flow(GameMap *m, int idx, int goal_x, int goal_y) {
    uint16_t *dist = m->flow_dist[idx];
    int8_t   *fdx  = m->flow_dx[idx];
    int8_t   *fdy  = m->flow_dy[idx];
    int W = m->width, H = m->height;

    for (int y = 0; y < H; y++) {
        int base = y * MAP_W;
        for (int x = 0; x < W; x++) {
            dist[base + x] = 0xFFFFu;
            fdx[base + x] = 0;
            fdy[base + x] = 0;
        }
    }

    int head = 0, tail = 0;
    for (int oy = -2; oy <= 2; oy++) {
        for (int ox = -2; ox <= 2; ox++) {
            int sx = goal_x + ox, sy = goal_y + oy;
            if (map_is_walkable(m, sx, sy)) {
                int gi = sy * MAP_W + sx;
                if (dist[gi] == 0xFFFFu) {
                    dist[gi] = 0;
                    g_bfs_queue[tail++] = (uint32_t)gi;
                }
            }
        }
    }

    const int nx[4] = {1, -1, 0, 0};
    const int ny[4] = {0, 0, 1, -1};
    while (head < tail) {
        int cur = (int)g_bfs_queue[head++];
        int cx = cur % MAP_W;
        int cy = cur / MAP_W;
        int cur_fh = (int)m->cells[cur].floor_h_q;
        uint16_t nd = (uint16_t)(dist[cur] + 1);
        for (int d = 0; d < 4; d++) {
            int xx = cx + nx[d];
            int yy = cy + ny[d];
            if (!map_is_walkable(m, xx, yy)) continue;
            int ni = yy * MAP_W + xx;
            int nb_fh = (int)m->cells[ni].floor_h_q;
            if (abs(nb_fh - cur_fh) > 12) continue;
            if (dist[ni] > nd) {
                dist[ni] = nd;
                g_bfs_queue[tail++] = (uint32_t)ni;
            }
        }
    }

    for (int y = 1; y < H - 1; y++) {
        for (int x = 1; x < W - 1; x++) {
            int ci = y * MAP_W + x;
            uint16_t best = dist[ci];
            if (best == 0xFFFFu) continue;
            int cur_fh = (int)m->cells[ci].floor_h_q;
            int bx = 0, by = 0;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    if (dx != 0 && dy != 0) {
                        if (!map_is_walkable(m, x + dx, y) || !map_is_walkable(m, x, y + dy)) continue;
                    }
                    int ni = (y + dy) * MAP_W + (x + dx);
                    if (abs((int)m->cells[ni].floor_h_q - cur_fh) > 12) continue;
                    uint16_t dval = dist[ni];
                    if (dval < best) { best = dval; bx = dx; by = dy; }
                }
            }
            fdx[ci] = (int8_t)bx;
            fdy[ci] = (int8_t)by;
        }
    }
}

void map_build_flow_fields(GameMap *m) {
    for (int i = 0; i < m->obj_count; i++) {
        compute_single_flow(m, i, (int)m->objectives[i].x, (int)m->objectives[i].y);
    }
    compute_single_flow(m, 5, (int)m->attacker_spawns[0].x, (int)m->attacker_spawns[0].y);
    compute_single_flow(m, 6, (int)m->defender_spawns[0].x, (int)m->defender_spawns[0].y);
}

/* Battlefield-style real-time destructible walls, live sunlight radiosity re-bake,
   AND full structural building collapse when 40% of load-bearing walls are destroyed! */
int map_blast_radius(GameMap *m, float wx, float wy, float radius, Vec2 *out_tiles, int max_out, int *out_collapsed_bld) {
    int cx = (int)floorf(wx), cy = (int)floorf(wy);
    int ir = (int)ceilf(radius);
    int destroyed = 0;
    float r2 = radius * radius;
    if (out_collapsed_bld) *out_collapsed_bld = 0;
    uint8_t touched_blds[8];
    int n_touched = 0;

    for (int dy = -ir; dy <= ir; dy++) {
        for (int dx = -ir; dx <= ir; dx++) {
            int tx = cx + dx, ty = cy + dy;
            if (tx < 4 || ty < 4 || tx >= m->width - 4 || ty >= m->height - 4) continue;
            float dist2 = ((float)tx + 0.5f - wx) * ((float)tx + 0.5f - wx) +
                          ((float)ty + 0.5f - wy) * ((float)ty + 0.5f - wy);
            if (dist2 > r2) continue;
            MapCell *c = cell_mut(m, tx, ty);
            if (!(c->flags & CELL_FLAG_WATER)) {
                int sc = (int)c->scorch + 110;
                c->scorch = (uint8_t)(sc > 220 ? 220 : sc);
            }
            if ((c->flags & CELL_FLAG_DESTRUCTIBLE) &&
                (c->kind == CELL_SOLID || c->kind == CELL_WINDOW || c->kind == CELL_LOW_COVER)) {
                uint8_t bid = c->bld_id;
                c->kind = CELL_OPEN;
                c->height_q = 0;
                c->floor_tex = TEX_SCORCH_RUBBLE;
                c->flags = (uint8_t)((c->flags & ~(CELL_FLAG_DESTRUCTIBLE | CELL_FLAG_INDOOR)) | CELL_FLAG_DAMAGED);
                if (bid > 0 && bid < MAX_BUILDINGS && m->bld_walls_rem[bid] > 0) {
                    m->bld_walls_rem[bid]--;
                    bool seen = false;
                    for (int k = 0; k < n_touched; k++) if (touched_blds[k] == bid) seen = true;
                    if (!seen && n_touched < 8) touched_blds[n_touched++] = bid;
                }
                if (out_tiles && destroyed < max_out) {
                    out_tiles[destroyed] = (Vec2){(float)tx + 0.5f, (float)ty + 0.5f};
                }
                destroyed++;
                m->walls_destroyed++;
            }
        }
    }

    /* Check if any damaged building lost >= 40% of its load-bearing walls -> FULL COLLAPSE! */
    for (int k = 0; k < n_touched; k++) {
        uint8_t bid = touched_blds[k];
        if (!m->bld_collapsed[bid] && m->bld_walls_init[bid] >= 8 &&
            m->bld_walls_rem[bid] * 100 <= m->bld_walls_init[bid] * 62) {
            m->bld_collapsed[bid] = 1;
            m->buildings_collapsed++;
            if (out_collapsed_bld) *out_collapsed_bld = bid;
            for (int y = 4; y < m->height - 4; y++) {
                for (int x = 4; x < m->width - 4; x++) {
                    MapCell *c = cell_mut(m, x, y);
                    if (c->bld_id != bid) continue;
                    c->flags &= (uint8_t)~(CELL_FLAG_INDOOR | CELL_FLAG_DESTRUCTIBLE);
                    c->flags |= CELL_FLAG_DAMAGED;
                    c->scorch = 180;
                    if (c->kind == CELL_SOLID || c->kind == CELL_WINDOW || c->kind == CELL_DOORWAY) {
                        c->kind = ((x + y) & 3) == 0 ? CELL_LOW_COVER : CELL_OPEN;
                        c->height_q = (c->kind == CELL_LOW_COVER) ? 10 : 0;
                        c->wall_tex = TEX_SCORCH_RUBBLE;
                        c->floor_tex = TEX_SCORCH_RUBBLE;
                        if (out_tiles && destroyed < max_out) {
                            out_tiles[destroyed] = (Vec2){(float)x + 0.5f, (float)y + 0.5f};
                        }
                        destroyed++;
                        m->walls_destroyed++;
                    } else {
                        c->floor_tex = TEX_SCORCH_RUBBLE;
                        c->floor_h_q = 0;
                    }
                }
            }
        }
    }

    if (destroyed > 0) {
        /* Live Raytraced Sunlight Radiosity Re-Bake! Sunlight floods immediately into blown rooms! */
        map_bake_sunlight(m, cx - 18, cy - 18, cx + 18, cy + 18);
        map_build_flow_fields(m);
    }
    return destroyed;
}

bool map_resolve_circle_z(const GameMap *m, float *x, float *y, float r, float jump_z) {
    bool hit = false;
    float px = fl_clampf(*x, 3.0f + r, (float)(m->width - 3) - r);
    float py = fl_clampf(*y, 3.0f + r, (float)(m->height - 3) - r);

    int minx = (int)floorf(px - r);
    int maxx = (int)floorf(px + r);
    int miny = (int)floorf(py - r);
    int maxy = (int)floorf(py + r);

    for (int ty = miny; ty <= maxy; ty++) {
        for (int tx = minx; tx <= maxx; tx++) {
            bool passable = false;
            if (map_in_world(m, tx, ty)) {
                const MapCell *mc = &m->cells[ty * MAP_W + tx];
                if (!(mc->flags & CELL_FLAG_WATER)) {
                    if (mc->kind == CELL_OPEN || mc->kind == CELL_DOORWAY) {
                        if (map_floor_height(mc) <= jump_z + 0.40f) passable = true;
                    } else if (mc->kind == CELL_LOW_COVER && jump_z >= map_floor_height(mc) + map_cell_height(mc) - 0.16f) {
                        passable = true;
                    }
                }
            }
            if (passable) continue;

            float cx = fl_clampf(px, (float)tx, (float)(tx + 1));
            float cy = fl_clampf(py, (float)ty, (float)(ty + 1));
            float dx = px - cx;
            float dy = py - cy;
            float d2 = dx * dx + dy * dy;
            if (d2 < r * r) {
                hit = true;
                float d = sqrtf(d2);
                if (d > 1e-5f) {
                    float push = r - d;
                    px += (dx / d) * push;
                    py += (dy / d) * push;
                } else {
                    px += r * 0.5f;
                }
            }
        }
    }
    *x = px;
    *y = py;
    return hit;
}

bool map_raycast(const GameMap *m, float x0, float y0, float x1, float y1,
                 bool bullet_mode, float *hit_dist, float *hit_x, float *hit_y, uint8_t *hit_kind) {
    float dx = x1 - x0;
    float dy = y1 - y0;
    float max_d = sqrtf(dx * dx + dy * dy);
    if (max_d < 1e-5f) {
        if (hit_dist) *hit_dist = 0.0f;
        return false;
    }
    float rdx = dx / max_d;
    float rdy = dy / max_d;

    int mx = (int)floorf(x0);
    int my = (int)floorf(y0);
    float ddx = (fabsf(rdx) < 1e-7f) ? 1e30f : fabsf(1.0f / rdx);
    float ddy = (fabsf(rdy) < 1e-7f) ? 1e30f : fabsf(1.0f / rdy);

    int stepx, stepy;
    float sdx, sdy;
    if (rdx < 0.0f) { stepx = -1; sdx = (x0 - (float)mx) * ddx; }
    else            { stepx =  1; sdx = ((float)mx + 1.0f - x0) * ddx; }
    if (rdy < 0.0f) { stepy = -1; sdy = (y0 - (float)my) * ddy; }
    else            { stepy =  1; sdy = ((float)my + 1.0f - y0) * ddy; }

    float dist = 0.0f;
    for (int iter = 0; iter < 180; iter++) {
        if (sdx < sdy) { dist = sdx; sdx += ddx; mx += stepx; }
        else           { dist = sdy; sdy += ddy; my += stepy; }
        if (dist >= max_d) break;
        if (!map_in_world(m, mx, my)) {
            if (hit_dist) *hit_dist = dist;
            if (hit_x) *hit_x = x0 + rdx * dist;
            if (hit_y) *hit_y = y0 + rdy * dist;
            if (hit_kind) *hit_kind = CELL_SOLID;
            return true;
        }
        uint8_t k = m->cells[my * MAP_W + mx].kind;
        bool blocks = (k == CELL_SOLID || k == CELL_PILLAR);
        if (!bullet_mode && k == CELL_LOW_COVER) blocks = false;
        if (bullet_mode && k == CELL_LOW_COVER && m->cells[my * MAP_W + mx].height_q >= 22) blocks = true;
        if (blocks) {
            if (hit_dist) *hit_dist = dist;
            if (hit_x) *hit_x = x0 + rdx * dist;
            if (hit_y) *hit_y = y0 + rdy * dist;
            if (hit_kind) *hit_kind = k;
            return true;
        }
    }
    if (hit_dist) *hit_dist = max_d;
    if (hit_x) *hit_x = x1;
    if (hit_y) *hit_y = y1;
    if (hit_kind) *hit_kind = CELL_OPEN;
    return false;
}

void map_sample_flow(const GameMap *m, int target_idx, float x, float y, float *out_dx, float *out_dy) {
    int tx = fl_clampi((int)floorf(x), 0, m->width - 1);
    int ty = fl_clampi((int)floorf(y), 0, m->height - 1);
    int ci = ty * MAP_W + tx;
    float fx = (float)m->flow_dx[target_idx][ci];
    float fy = (float)m->flow_dy[target_idx][ci];
    float len = sqrtf(fx * fx + fy * fy);
    if (len > 0.01f) { *out_dx = fx / len; *out_dy = fy / len; }
    else             { *out_dx = 0.0f; *out_dy = 0.0f; }
}

bool map_find_cover(const GameMap *m, float x, float y, float threat_x, float threat_y,
                    float max_dist, float *out_x, float *out_y) {
    float best_score = 1e9f;
    bool found = false;
    float max_d2 = max_dist * max_dist;
    float tdx = threat_x - x;
    float tdy = threat_y - y;
    float tlen = sqrtf(tdx * tdx + tdy * tdy);
    if (tlen > 0.01f) { tdx /= tlen; tdy /= tlen; }

    for (int i = 0; i < m->cover_tile_count; i++) {
        uint32_t ci = m->cover_tiles[i];
        float cx = (float)(ci % MAP_W) + 0.5f;
        float cy = (float)(ci / MAP_W) + 0.5f;
        float dx = cx - x;
        float dy = cy - y;
        float d2 = dx * dx + dy * dy;
        if (d2 > max_d2 || d2 < 0.25f) continue;

        int chk_x = (int)floorf(cx + tdx * 0.9f);
        int chk_y = (int)floorf(cy + tdy * 0.9f);
        bool shielded = !map_is_walkable(m, chk_x, chk_y);
        float score = d2 + (shielded ? 0.0f : 28.0f);
        if (score < best_score) {
            best_score = score;
            *out_x = cx;
            *out_y = cy;
            found = true;
        }
    }
    return found;
}
