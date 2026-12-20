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

/* Build a real street-facing multi-story city building with sidewalk apron,
   destructible masonry walls, walk-through ground-floor doorways & shooting windows! */
static void build_city_building(GameMap *m, int x0, int y0, int x1, int y1,
                                uint8_t wtex, uint8_t utex, uint8_t ftex, uint8_t hq,
                                bool enterable, uint8_t door_mask, uint8_t sidewalk_tex) {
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
        return;
    }

    fill_floor(m, x0 + 1, y0 + 1, x1 - 1, y1 - 1, ftex, CELL_FLAG_INDOOR);
    for (int x = x0; x <= x1; x++) {
        set_cell(m, x, y0, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR | dest);
        set_cell(m, x, y1, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR | dest);
    }
    for (int y = y0; y <= y1; y++) {
        set_cell(m, x0, y, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR | dest);
        set_cell(m, x1, y, CELL_SOLID, wtex, utex, ftex, hq, CELL_FLAG_INDOOR | dest);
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

static void add_vehicle_spawn(GameMap *m, float x, float y, float yaw) {
    if (m->vehicle_spawn_count >= MAX_VEHICLES) return;
    m->vehicle_spawns[m->vehicle_spawn_count] = (Vec2){x, y};
    m->vehicle_yaws[m->vehicle_spawn_count] = yaw;
    m->vehicle_spawn_count++;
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
   MAP 1: IRON METROPOLIS (160x160 = ~560m x 560m REAL DENSE EUROPEAN CITY!)
   True Street Grid, 32+ Multi-Story Buildings, Back Alleys, Courtyards,
   Enterable Shops, Grand Central Station, Gothic Cathedral, Canal & Bridges!
   ============================================================================ */
static void build_map_metropolis(GameMap *m, uint32_t seed, int fortification) {
    m->id = MAP_METROPOLIS;
    m->width = 160;
    m->height = 160;
    m->obj_count = 5;

    Rng rng;
    rng_seed(&rng, seed ^ 0xAE780901u);
    int W = 160, H = 160;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN; c->floor_h_q = 0; c->light = 236;
            if (y < 75) {
                c->district = (x < 80) ? 4 : 5;
                c->floor_tex = (x < 80) ? TEX_COBBLE : TEX_SIDEWALK;
            } else if (y < 130) {
                c->district = (x < 80) ? 1 : 2;
                c->floor_tex = (x < 80) ? TEX_COBBLE : TEX_ASPHALT;
            } else {
                c->district = 0;
                c->floor_tex = TEX_SIDEWALK;
            }
        }
    }

    for (int x = 0; x < W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(98 + ((x * 7) & 47));
            uint8_t wt = (x < 54) ? TEX_BRICK_RED : ((x < 108) ? TEX_MARBLE_FACADE : TEX_PLASTER_OCHRE);
            set_cell(m, x, b, CELL_SOLID, TEX_MARBLE_FACADE, TEX_CATHEDRAL_WIN, TEX_TRAVERTINE, h, 0);
            set_cell(m, x, H - 1 - b, CELL_SOLID, wt, TEX_TENEMENT_WIN, TEX_ASPHALT, h, 0);
        }
    }
    for (int y = 0; y < H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(92 + ((y * 5) & 47));
            uint8_t wt = (y < 76) ? TEX_LIMESTONE : ((y < 126) ? TEX_BRICK_RED : TEX_ARTDECO_STATION);
            set_cell(m, b, y, CELL_SOLID, wt, TEX_TENEMENT_WIN, TEX_ASPHALT, h, 0);
            set_cell(m, W - 1 - b, y, CELL_SOLID, wt, TEX_TENEMENT_WIN, TEX_ASPHALT, h, 0);
        }
    }

    /* REAL EUROPEAN STREET GRID (Asphalt Boulevards & Cross-Streets!) */
    fill_floor(m, 24,  7, 29, 152, TEX_ASPHALT, 0);
    fill_floor(m, 51,  7, 56, 152, TEX_ASPHALT, 0);
    fill_floor(m, 76,  7, 84, 152, TEX_ASPHALT, 0);
    fill_floor(m, 104, 7, 109, 152, TEX_ASPHALT, 0);
    fill_floor(m, 131, 7, 136, 152, TEX_ASPHALT, 0);

    fill_floor(m, 7,  23, 152,  28, TEX_ASPHALT, 0);
    fill_floor(m, 7,  49, 152,  54, TEX_ASPHALT, 0);
    fill_floor(m, 7, 103, 152, 108, TEX_ASPHALT, 0);
    fill_floor(m, 7, 130, 152, 136, TEX_ASPHALT, 0);
    for (int y = 14; y <= 150; y++) cell_mut(m, 80, y)->flags |= CELL_FLAG_RAIL_NS;

    /* ROW 1: SOUTH STATION QUARTER (y=138..154) */
    fill_floor(m, 6, 139, 49, 153, TEX_RAIL_GRAVEL, 0);
    for (int x = 8; x <= 48; x++) {
        cell_mut(m, x, 143)->flags |= CELL_FLAG_RAIL_EW;
        cell_mut(m, x, 149)->flags |= CELL_FLAG_RAIL_EW;
    }
    for (int x = 12; x <= 20; x++) place_cover(m, x, 143, TEX_VEHICLE_STEEL, 26);
    for (int x = 34; x <= 44; x++) place_cover(m, x, 149, TEX_TRAM_SIDE, 26);
    build_city_building(m, 59, 139, 73, 151, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96, true, 1 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 87, 139, 128, 152, TEX_ARTDECO_STATION, TEX_ARTDECO_STATION, TEX_TRAVERTINE, 118, true, 1 | 4 | 8, TEX_SIDEWALK);
    for (int x = 102; x <= 112; x++) punch_door(m, x, 139, TEX_ARTDECO_STATION, TEX_ARTDECO_STATION, TEX_TRAVERTINE, 118);
    build_city_building(m, 139, 139, 153, 151, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88, true, 1 | 4, TEX_SIDEWALK);

    /* ROW 2: LOWER CITY TENEMENTS, SHOPS, ALLEYS & FOUNDRY (y=110..128) */
    build_city_building(m, 6, 110, 21, 118, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 108, true, 2 | 8, TEX_SIDEWALK);
    build_city_building(m, 6, 121, 21, 128, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 94, true, 1 | 2 | 8, TEX_SIDEWALK);
    build_city_building(m, 32, 110, 39, 128, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96, true, 1 | 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 42, 110, 49, 128, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 86, true, 1 | 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 59, 110, 73, 118, TEX_PLASTER_CREAM, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 114, true, 1 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 59, 121, 73, 128, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 102, true, 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 87, 110, 101, 118, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_TRAVERTINE, 120, true, 1 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 87, 121, 101, 128, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 98, true, 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 112, 110, 128, 128, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 106, true, 1 | 2 | 4 | 8, TEX_SIDEWALK);
    fill_elevated(m, 115, 114, 120, 123, TEX_VEHICLE_STEEL, TEX_VEHICLE_STEEL, 14);
    build_city_building(m, 139, 110, 153, 118, TEX_BRICK_RED, TEX_RAIL_DEPOT, TEX_SIDEWALK, 92, true, 1 | 4, TEX_SIDEWALK);
    build_city_building(m, 139, 121, 153, 128, TEX_CARGO_HULL, TEX_CARGO_HULL, TEX_SIDEWALK, 64, false, 0, TEX_SIDEWALK);

    /* ROW 3: MID-CITY MARKET SQUARE, SHOPS & INDUSTRIAL DOCKS (y=85..101) */
    build_city_building(m, 6, 86, 21, 101, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 104, true, 2 | 8, TEX_SIDEWALK);
    fill_floor(m, 30, 84, 50, 102, TEX_COBBLE, 0);
    fill_elevated(m, 36, 90, 44, 96, TEX_LIMESTONE, TEX_COBBLE, 16);
    build_ramp_x(m, 92, 94, 34, 1, TEX_LIMESTONE, TEX_COBBLE);
    build_ramp_x(m, 92, 94, 46, -1, TEX_LIMESTONE, TEX_COBBLE);
    place_cover(m, 33, 87, TEX_SANDBAG, 13);
    place_cover(m, 47, 99, TEX_SANDBAG, 13);
    build_city_building(m, 59, 86, 65, 101, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 98, true, 1 | 2 | 4, TEX_SIDEWALK);
    build_city_building(m, 68, 86, 73, 101, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 112, true, 1 | 2 | 8, TEX_SIDEWALK);
    build_city_building(m, 87, 86, 93, 101, TEX_PLASTER_CREAM, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 110, true, 1 | 2 | 4, TEX_SIDEWALK);
    build_city_building(m, 96, 86, 101, 101, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96, true, 1 | 2 | 8, TEX_SIDEWALK);
    fill_floor(m, 110, 84, 130, 102, TEX_HARBOR_PIER, 0);
    fill_solid(m, 113, 87, 118, 89, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, CELL_FLAG_DESTRUCTIBLE);
    fill_solid(m, 122, 96, 128, 98, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, CELL_FLAG_DESTRUCTIBLE);
    place_cover(m, 114, 96, TEX_SANDBAG, 13);
    place_cover(m, 124, 88, TEX_BARRICADE, 14);
    build_city_building(m, 139, 86, 153, 101, TEX_SHOPFRONT, TEX_RAIL_DEPOT, TEX_SIDEWALK, 90, true, 2 | 4, TEX_SIDEWALK);

    /* GRAND CITY CANAL (y=74..82) + 5 STONE BRIDGES */
    fill_water(m, 4, 74, 155, 82, TEX_RIVER_WATER);
    build_bridge_ns(m,  24,  29, 74, 82, TEX_BRIDGE_STONE, TEX_ASPHALT);
    build_bridge_ns(m,  51,  56, 74, 82, TEX_BRIDGE_STONE, TEX_COBBLE);
    build_bridge_ns(m,  76,  84, 74, 82, TEX_BRIDGE_STONE, TEX_COBBLE);
    build_bridge_ns(m, 104, 109, 74, 82, TEX_BRIDGE_STONE, TEX_COBBLE);
    build_bridge_ns(m, 131, 136, 74, 82, TEX_BRIDGE_STONE, TEX_ASPHALT);

    /* ROW 4: NORTH CANAL QUARTER — OLD TOWN & FINANCIAL DISTRICT (y=56..70) */
    build_city_building(m,  6, 56, 21, 69, TEX_BRICK_RED, TEX_SLATE_ROOF, TEX_WOOD_FLOOR, 106, true, 1 | 8, TEX_SIDEWALK);
    build_city_building(m, 32, 56, 49, 69, TEX_MARBLE_FACADE, TEX_LIMESTONE_WIN, TEX_TRAVERTINE, 118, true, 1 | 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 59, 56, 73, 69, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 110, true, 1 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 87, 56, 101, 69, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 114, true, 1 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 112, 56, 128, 69, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 102, true, 1 | 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 139, 56, 153, 69, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 92, true, 1 | 4, TEX_SIDEWALK);

    /* ROW 5: GOTHIC CATHEDRAL & GOVERNMENT PALACE QUARTER (y=30..47) */
    build_city_building(m, 6, 30, 21, 47, TEX_MARBLE_FACADE, TEX_MARBLE_FACADE, TEX_TRAVERTINE, 122, true, 2 | 8, TEX_SIDEWALK);
    build_city_building(m, 32, 30, 73, 47, TEX_CATHEDRAL_WIN, TEX_CATHEDRAL_WIN, TEX_TRAVERTINE, 140, true, 1 | 2 | 4 | 8, TEX_SIDEWALK);
    for (int x = 44; x <= 62; x += 6) {
        set_cell(m, x, 35, CELL_PILLAR, TEX_LIMESTONE, TEX_LIMESTONE, TEX_TRAVERTINE, 132, CELL_FLAG_INDOOR);
        set_cell(m, x, 42, CELL_PILLAR, TEX_LIMESTONE, TEX_LIMESTONE, TEX_TRAVERTINE, 132, CELL_FLAG_INDOOR);
    }
    build_city_building(m, 87, 30, 128, 47, TEX_MARBLE_FACADE, TEX_LIMESTONE_WIN, TEX_TRAVERTINE, 126, true, 1 | 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 139, 30, 153, 47, TEX_PLASTER_CREAM, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 108, true, 1 | 2 | 4, TEX_SIDEWALK);

    /* ROW 6: NORTHERN CITADEL BOULEVARD BLOCKS (y=7..21) */
    build_city_building(m,  6, 7, 21, 21, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 112, true, 2 | 8, TEX_SIDEWALK);
    build_city_building(m, 32, 7, 49, 21, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 104, true, 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 59, 7, 73, 21, TEX_MARBLE_FACADE, TEX_LIMESTONE_WIN, TEX_TRAVERTINE, 118, true, 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 87, 7, 101, 21, TEX_MARBLE_FACADE, TEX_LIMESTONE_WIN, TEX_TRAVERTINE, 118, true, 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 112, 7, 128, 21, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 106, true, 2 | 4 | 8, TEX_SIDEWALK);
    build_city_building(m, 139, 7, 153, 21, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 112, true, 2 | 4, TEX_SIDEWALK);

    for (int y = 16; y <= 144; y += 16) {
        if (y >= 70 && y <= 86) continue;
        add_prop(m, 75.5f, (float)y, PROP_LAMP, 1.0f);
        add_prop(m, 85.5f, (float)y, PROP_LAMP, 1.0f);
    }
    if (fortification >= 2) {
        for (int x = 77; x <= 83; x += 2) {
            place_cover(m, x, 92,  TEX_SANDBAG, 13);
            place_cover(m, x, 66,  TEX_SANDBAG, 13);
            place_cover(m, x, 122, TEX_BARRICADE, 14);
        }
        place_cover(m, 53, 94,  TEX_SANDBAG, 13);
        place_cover(m, 106, 94, TEX_SANDBAG, 13);
    }
    add_prop(m, 80.5f, 133.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 40.5f,  93.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 120.5f, 93.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 80.5f,  78.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 80.5f,  25.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 74.5f, 104.5f, PROP_BARREL, 1.05f);
    add_prop(m, 86.5f,  55.5f, PROP_BARREL, 1.05f);
    add_prop(m, 44.5f,  98.5f, PROP_SMOKE_FIRE, 1.0f);
    add_prop(m, 116.5f, 92.5f, PROP_BARREL, 1.05f);
    add_prop(m, 84.5f,  38.5f, PROP_SMOKE_FIRE, 1.0f);

    add_chest_spawn(m, 106.5f, 145.5f); add_chest_spawn(m, 66.5f, 145.5f);
    add_chest_spawn(m, 35.5f, 119.5f);  add_chest_spawn(m, 45.5f, 119.5f);
    add_chest_spawn(m, 66.5f, 114.5f);  add_chest_spawn(m, 94.5f, 114.5f);
    add_chest_spawn(m, 122.5f, 119.5f); add_chest_spawn(m, 40.5f, 93.5f);
    add_chest_spawn(m, 120.5f, 93.5f);  add_chest_spawn(m, 80.5f, 78.5f);
    add_chest_spawn(m, 52.5f, 38.5f);   add_chest_spawn(m, 108.5f, 38.5f);
    add_chest_spawn(m, 40.5f, 62.5f);   add_chest_spawn(m, 120.5f, 62.5f);
    add_chest_spawn(m, 13.5f, 114.5f);  add_chest_spawn(m, 146.5f, 93.5f);
    add_chest_spawn(m, 80.5f, 14.5f);   add_chest_spawn(m, 13.5f, 38.5f);

    add_vehicle_spawn(m,  78.5f, 147.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  82.5f, 147.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  26.5f, 133.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 133.5f, 133.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  53.5f, 105.5f,  0.0f);
    add_vehicle_spawn(m, 106.5f, 105.5f,  FL_PI);
    add_vehicle_spawn(m,  26.5f,  51.5f,  0.0f);
    add_vehicle_spawn(m, 133.5f,  25.5f,  FL_PI);

    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "GRAND CENTRAL");
    m->objectives[0].x = 80.5f;  m->objectives[0].y = 133.5f; m->objectives[0].radius = 12.0f;
    m->objectives[0].capture = -0.35f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "MARKET SQUARE");
    m->objectives[1].x = 40.5f;  m->objectives[1].y = 93.5f;  m->objectives[1].radius = 12.0f;
    m->objectives[1].capture = -0.75f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "STEEL DOCKS");
    m->objectives[2].x = 120.5f; m->objectives[2].y = 93.5f;  m->objectives[2].radius = 12.0f;
    m->objectives[2].capture = -0.75f; m->objectives[2].owner = SIDE_DEFENDER;
    snprintf(m->objectives[3].name, sizeof(m->objectives[3].name), "CANAL BRIDGE");
    m->objectives[3].x = 80.5f;  m->objectives[3].y = 78.5f;  m->objectives[3].radius = 11.0f;
    m->objectives[3].capture = -0.95f; m->objectives[3].owner = SIDE_DEFENDER;
    snprintf(m->objectives[4].name, sizeof(m->objectives[4].name), "CATHEDRAL SQ");
    m->objectives[4].x = 80.5f;  m->objectives[4].y = 25.5f;  m->objectives[4].radius = 13.0f;
    m->objectives[4].capture = -1.0f;  m->objectives[4].owner = SIDE_DEFENDER;

    const Vec2 atk_s[6] = {{80.5f,150.5f},{26.5f,150.5f},{53.5f,150.5f},{133.5f,150.5f},{77.5f,144.5f},{83.5f,144.5f}};
    const Vec2 def_s[6] = {{80.5f,10.5f},{26.5f,12.5f},{53.5f,12.5f},{106.5f,12.5f},{133.5f,12.5f},{80.5f,18.5f}};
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
   UNIFIED MAP BUILDER, AO BAKING, ELEVATION-AWARE BFS FLOWS & COLLISION
   ============================================================================ */
void map_build(GameMap *m, MapId map_id, uint32_t seed, int fortification) {
    memset(m, 0, sizeof(*m));
    switch (map_id) {
        case MAP_METROPOLIS: build_map_metropolis(m, seed, fortification); break;
        case MAP_ARDENNES:   build_map_ardennes(m, seed, fortification);   break;
        case MAP_SUNSCORCH:  build_map_sunscorch(m, seed, fortification);  break;
        default:             build_map_citadel(m, seed, fortification);    break;
    }

    int W = m->width, H = m->height;
    m->cover_tile_count = 0;
    for (int y = 3; y < H - 3; y++) {
        for (int x = 3; x < W - 3; x++) {
            MapCell *c = cell_mut(m, x, y);
            int solid_nb = 0;
            bool near_cover = false;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    const MapCell *nb = map_at(m, x + dx, y + dy);
                    if (nb->kind == CELL_SOLID || nb->kind == CELL_WINDOW) solid_nb++;
                    if (nb->kind == CELL_LOW_COVER || nb->kind == CELL_SOLID || nb->kind == CELL_PILLAR) near_cover = true;
                }
            }
            int base_lit = (m->id == MAP_SUNSCORCH) ? 250 : ((m->id == MAP_ARDENNES) ? 228 : 242);
            int lit = (c->flags & CELL_FLAG_INDOOR) ? 172 : (base_lit - solid_nb * 10);
            if (c->floor_h_q > 0) lit += 10;
            c->light = (uint8_t)fl_clampi(lit, 112, 255);
            if (c->kind == CELL_OPEN && !(c->flags & CELL_FLAG_WATER) && near_cover) {
                c->flags |= CELL_FLAG_COVER_SPOT;
                if (m->cover_tile_count < 6144 && ((x + y) & 1) == 0) {
                    m->cover_tiles[m->cover_tile_count++] = (uint32_t)(y * MAP_W + x);
                }
            }
        }
    }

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

/* Battlefield-style real-time destructible walls & barricades!
   Blasts passable holes through CELL_FLAG_DESTRUCTIBLE brick/timber/cover cells
   and automatically updates AI BFS flow fields so squads flank through the breach! */
int map_blast_radius(GameMap *m, float wx, float wy, float radius, Vec2 *out_tiles, int max_out) {
    int cx = (int)floorf(wx), cy = (int)floorf(wy);
    int ir = (int)ceilf(radius);
    int destroyed = 0;
    float r2 = radius * radius;
    for (int dy = -ir; dy <= ir; dy++) {
        for (int dx = -ir; dx <= ir; dx++) {
            int tx = cx + dx, ty = cy + dy;
            if (tx < 4 || ty < 4 || tx >= m->width - 4 || ty >= m->height - 4) continue;
            float dist2 = ((float)tx + 0.5f - wx) * ((float)tx + 0.5f - wx) +
                          ((float)ty + 0.5f - wy) * ((float)ty + 0.5f - wy);
            if (dist2 > r2) continue;
            MapCell *c = cell_mut(m, tx, ty);
            if ((c->flags & CELL_FLAG_DESTRUCTIBLE) &&
                (c->kind == CELL_SOLID || c->kind == CELL_WINDOW || c->kind == CELL_LOW_COVER)) {
                c->kind = CELL_OPEN;
                c->height_q = 0;
                c->floor_tex = TEX_SCORCH_RUBBLE;
                c->flags = (uint8_t)((c->flags & ~CELL_FLAG_DESTRUCTIBLE) | CELL_FLAG_DAMAGED);
                c->light = 215;
                if (out_tiles && destroyed < max_out) {
                    out_tiles[destroyed] = (Vec2){(float)tx + 0.5f, (float)ty + 0.5f};
                }
                destroyed++;
                m->walls_destroyed++;
            }
        }
    }
    if (destroyed > 0) {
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
