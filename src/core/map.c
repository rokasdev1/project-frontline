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
   MAP 1: IRON METROPOLIS (256x256 = ~900m x 900m FULL SPRAWLING EUROPEAN CITY!)
   6 Non-Repetitive Neighborhoods + Grand River Canal + 4 Bridges + 10 Jeeps!
   ============================================================================ */
static void build_map_metropolis(GameMap *m, uint32_t seed, int fortification) {
    m->id = MAP_METROPOLIS;
    m->width = 256;
    m->height = 256;
    m->obj_count = 5;

    Rng rng;
    rng_seed(&rng, seed ^ 0xAE780901u);
    int W = 256, H = 256;

    /* Base city districts & varied pavements */
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN; c->floor_h_q = 0; c->light = 236;
            if (y < 102) {
                c->district = (x < 128) ? 4 : 5;
                c->floor_tex = (x < 128) ? TEX_TRAVERTINE : TEX_SIDEWALK;
            } else if (y < 194) {
                c->district = (x < 128) ? 1 : 2;
                c->floor_tex = (x < 128) ? TEX_COBBLE : TEX_ASPHALT;
            } else {
                c->district = 0;
                c->floor_tex = TEX_SIDEWALK;
            }
        }
    }

    /* Perimeter monumental metropolis skyline blocks (3-tile thick border) */
    for (int x = 0; x < W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(92 + ((x * 7) & 47));
            uint8_t wt = (x < 85) ? TEX_BRICK_RED : ((x < 170) ? TEX_MARBLE_FACADE : TEX_PLASTER_OCHRE);
            set_cell(m, x, b, CELL_SOLID, TEX_MARBLE_FACADE, TEX_CATHEDRAL_WIN, TEX_TRAVERTINE, h, 0);
            set_cell(m, x, H - 1 - b, CELL_SOLID, wt, TEX_TENEMENT_WIN, TEX_ASPHALT, h, 0);
        }
    }
    for (int y = 0; y < H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(88 + ((y * 5) & 47));
            uint8_t wt = (y < 102) ? TEX_LIMESTONE : ((y < 194) ? TEX_BRICK_RED : TEX_ARTDECO_STATION);
            set_cell(m, b, y, CELL_SOLID, wt, TEX_TENEMENT_WIN, TEX_ASPHALT, h, 0);
            set_cell(m, W - 1 - b, y, CELL_SOLID, wt, TEX_TENEMENT_WIN, TEX_ASPHALT, h, 0);
        }
    }

    /* Wide Drivable Asphalt Avenue Grid (14-tile wide boulevards for smooth Jeep driving!) */
    fill_floor(m, 121, 14, 135, 248, TEX_ASPHALT, 0); /* Central Grand Avenue N-S */
    fill_floor(m, 42,  18, 54,  244, TEX_ASPHALT, 0); /* West Ring Avenue N-S */
    fill_floor(m, 202, 18, 214, 244, TEX_ASPHALT, 0); /* East Dock Avenue N-S */
    fill_floor(m, 10, 192, 246, 204, TEX_ASPHALT, 0); /* South Station Boulevard E-W */
    fill_floor(m, 10, 148, 246, 158, TEX_ASPHALT, 0); /* Mid-City Cross Avenue E-W */
    fill_floor(m, 10,  72, 246,  82, TEX_ASPHALT, 0); /* North Cathedral Avenue E-W */
    for (int y = 26; y <= 240; y++) {
        cell_mut(m, 128, y)->flags |= CELL_FLAG_RAIL_NS;
    }

    /* 1. SOUTH: GRAND CENTRAL ART-DECO RAILWAY TERMINUS & RAIL YARDS (y=206..244) */
    fill_floor(m, 12, 216, 114, 238, TEX_RAIL_GRAVEL, 0);
    for (int x = 14; x <= 112; x++) {
        cell_mut(m, x, 222)->flags |= CELL_FLAG_RAIL_EW;
        cell_mut(m, x, 232)->flags |= CELL_FLAG_RAIL_EW;
    }
    for (int x = 22; x <= 32; x++) place_cover(m, x, 222, TEX_VEHICLE_STEEL, 26);
    for (int x = 66; x <= 78; x++) place_cover(m, x, 232, TEX_TRAM_SIDE, 26);
    /* Monumental Enterable Art-Deco Station Concourse (x=144..200, y=210..236) */
    build_enterable_hall(m, 144, 210, 200, 236, TEX_ARTDECO_STATION, TEX_ARTDECO_STATION, TEX_TRAVERTINE, 112);
    for (int x = 164; x <= 180; x++) {
        punch_door(m, x, 210, TEX_ARTDECO_STATION, TEX_ARTDECO_STATION, TEX_TRAVERTINE, 112);
        punch_door(m, x, 236, TEX_ARTDECO_STATION, TEX_ARTDECO_STATION, TEX_TRAVERTINE, 112);
    }
    for (int y = 219; y <= 227; y++) {
        punch_door(m, 144, y, TEX_ARTDECO_STATION, TEX_ARTDECO_STATION, TEX_TRAVERTINE, 112);
        punch_door(m, 200, y, TEX_ARTDECO_STATION, TEX_ARTDECO_STATION, TEX_TRAVERTINE, 112);
    }
    add_prop(m, 128.5f, 206.5f, PROP_FLAG_POL, 1.0f);
    add_chest_spawn(m, 172.5f, 223.5f);
    add_chest_spawn(m, 88.5f,  226.5f);
    add_chest_spawn(m, 224.5f, 220.5f);
    add_chest_spawn(m, 28.5f,  212.5f);

    /* 2. CENTRAL-WEST: OLD MARKET QUARTER, TENEMENT BLOCKS & COURTYARDS (x=12..116, y=122..188) */
    /* Varied architectural city blocks with distinct heights, textures, enterable shops & alley cuts! */
    build_enterable_hall(m, 14, 162, 36, 186, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96);
    for (int x = 22; x <= 28; x++) { punch_door(m, x, 162, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96); punch_door(m, x, 186, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96); }
    punch_door(m, 36, 174, TEX_BRICK_RED, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96);

    fill_solid(m, 60, 164, 84, 184, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, 108, 0);
    build_enterable_hall(m, 92, 162, 114, 186, TEX_HALF_TIMBER, TEX_TENEMENT_WIN, TEX_CABIN_FLOOR, 84);
    punch_door(m, 103, 162, TEX_HALF_TIMBER, TEX_TENEMENT_WIN, TEX_CABIN_FLOOR, 84);
    punch_door(m, 103, 186, TEX_HALF_TIMBER, TEX_TENEMENT_WIN, TEX_CABIN_FLOOR, 84);
    punch_door(m, 92, 174, TEX_HALF_TIMBER, TEX_TENEMENT_WIN, TEX_CABIN_FLOOR, 84);

    /* Market Square Elevated Terrace & Derailed Tram Barricade (x=58..92, y=126..144) */
    fill_elevated(m, 64, 130, 82, 140, TEX_PLASTER_OCHRE, TEX_COBBLE, 24);
    build_ramp_x(m, 133, 137, 61, 1, TEX_PLASTER_OCHRE, TEX_COBBLE);
    build_ramp_x(m, 133, 137, 85, -1, TEX_PLASTER_OCHRE, TEX_COBBLE);
    for (int x = 96; x <= 106; x++) place_cover(m, x, 136, TEX_TRAM_SIDE, 26);
    fill_solid(m, 16, 124, 36, 142, TEX_PLASTER_OCHRE, TEX_SLATE_ROOF, 96, 0);
    add_prop(m, 64.5f, 156.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 72.5f, 146.5f, PROP_SMOKE_FIRE, 1.0f);
    add_prop(m, 88.5f, 152.5f, PROP_BARREL, 1.0f);
    add_chest_spawn(m, 73.5f, 135.5f);
    add_chest_spawn(m, 25.5f, 174.5f);
    add_chest_spawn(m, 103.5f, 174.5f);
    add_chest_spawn(m, 48.5f, 134.5f);

    /* 3. CENTRAL-EAST: INDUSTRIAL DOCKLANDS, HUGE FOUNDRY & SHIPPING YARD (x=140..244, y=122..188) */
    build_enterable_hall(m, 144, 162, 194, 186, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 102);
    for (int x = 162; x <= 176; x++) { punch_door(m, x, 162, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 102); punch_door(m, x, 186, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 102); }
    for (int y = 170; y <= 178; y++) { punch_door(m, 144, y, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 102); punch_door(m, 194, y, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 102); }
    fill_elevated(m, 148, 166, 158, 180, TEX_VEHICLE_STEEL, TEX_VEHICLE_STEEL, 16);
    fill_elevated(m, 148, 181, 158, 182, TEX_VEHICLE_STEEL, TEX_VEHICLE_STEEL, 8);

    /* Shipping Cargo Container Yard + Corrugated Warehouses */
    build_enterable_hall(m, 220, 126, 244, 144, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 84);
    for (int y = 132; y <= 138; y++) punch_door(m, 220, y, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 84);
    for (int x = 152; x <= 164; x++) fill_solid(m, x, 128, x, 132, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, 0);
    for (int x = 176; x <= 188; x++) fill_solid(m, x, 134, x, 138, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, 0);
    add_prop(m, 194.5f, 156.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 166.5f, 140.5f, PROP_BARREL, 1.05f);
    add_prop(m, 184.5f, 144.5f, PROP_BARREL, 1.05f);
    add_prop(m, 206.5f, 166.5f, PROP_SMOKE_FIRE, 1.0f);
    add_chest_spawn(m, 153.5f, 172.5f);
    add_chest_spawn(m, 232.5f, 135.5f);
    add_chest_spawn(m, 170.5f, 132.5f);
    add_chest_spawn(m, 228.5f, 176.5f);

    /* 4. GRAND CITY CANAL (y=102..116) + 4 WIDE DRIVABLE ELEVATED STONE BRIDGES! */
    fill_water(m, 4, 102, 251, 116, TEX_RIVER_WATER);
    build_bridge_ns(m, 42,  54,  102, 116, TEX_BRIDGE_STONE, TEX_ASPHALT);  /* West Ring Bridge */
    build_bridge_ns(m, 120, 136, 102, 116, TEX_BRIDGE_STONE, TEX_COBBLE);   /* Central Grand Bridge */
    build_bridge_ns(m, 202, 214, 102, 116, TEX_BRIDGE_STONE, TEX_ASPHALT);  /* East Dock Bridge */
    build_bridge_ns(m, 84,  90,  102, 116, TEX_BRIDGE_STONE, TEX_COBBLE);   /* Market Foot/Jeep Bridge */
    add_prop(m, 128.5f, 109.5f, PROP_FLAG_POL, 1.0f);
    add_chest_spawn(m, 128.5f, 106.5f);
    add_chest_spawn(m, 48.5f,  109.5f);
    add_chest_spawn(m, 208.5f, 109.5f);
    add_chest_spawn(m, 87.5f,  109.5f);

    /* 5. NORTH-WEST: GOTHIC CATHEDRAL & FINANCIAL PLAZA (x=14..116, y=14..94) */
    build_enterable_hall(m, 64, 24, 110, 62, TEX_CATHEDRAL_WIN, TEX_CATHEDRAL_WIN, TEX_TRAVERTINE, 136);
    for (int x = 80; x <= 94; x++) {
        punch_door(m, x, 62, TEX_CATHEDRAL_WIN, TEX_CATHEDRAL_WIN, TEX_TRAVERTINE, 136);
        punch_door(m, x, 24, TEX_CATHEDRAL_WIN, TEX_CATHEDRAL_WIN, TEX_TRAVERTINE, 136);
    }
    for (int y = 39; y <= 47; y++) {
        punch_door(m, 64, y, TEX_CATHEDRAL_WIN, TEX_CATHEDRAL_WIN, TEX_TRAVERTINE, 136);
        punch_door(m, 110, y, TEX_CATHEDRAL_WIN, TEX_CATHEDRAL_WIN, TEX_TRAVERTINE, 136);
    }
    /* Interior Gothic Nave Pillars */
    for (int y = 32; y <= 54; y += 7) {
        set_cell(m, 76, y, CELL_PILLAR, TEX_LIMESTONE, TEX_LIMESTONE, TEX_TRAVERTINE, 128, CELL_FLAG_INDOOR);
        set_cell(m, 98, y, CELL_PILLAR, TEX_LIMESTONE, TEX_LIMESTONE, TEX_TRAVERTINE, 128, CELL_FLAG_INDOOR);
    }
    /* Neoclassical Marble Bank Building */
    fill_solid(m, 14, 24, 36, 58, TEX_MARBLE_FACADE, TEX_MARBLE_FACADE, 112, 0);
    add_chest_spawn(m, 87.5f, 43.5f);
    add_chest_spawn(m, 24.5f, 66.5f);

    /* 6. NORTH-EAST: GOVERNMENT QUARTER & GRAND PALACE FORTRESS (x=144..244, y=14..94) */
    build_enterable_hall(m, 150, 22, 196, 54, TEX_MARBLE_FACADE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 116);
    for (int x = 166; x <= 180; x++) punch_door(m, x, 54, TEX_MARBLE_FACADE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 116);
    punch_door(m, 150, 38, TEX_MARBLE_FACADE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 116);
    punch_door(m, 196, 38, TEX_MARBLE_FACADE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 116);
    fill_elevated(m, 220, 30, 240, 60, TEX_LIMESTONE, TEX_TRAVERTINE, 24);
    build_ramp_x(m, 40, 50, 217, 1, TEX_LIMESTONE, TEX_TRAVERTINE);
    add_prop(m, 128.5f, 44.5f, PROP_FLAG_POL, 1.0f);
    add_chest_spawn(m, 173.5f, 38.5f);
    add_chest_spawn(m, 230.5f, 45.5f);
    add_chest_spawn(m, 128.5f, 30.5f);
    add_chest_spawn(m, 128.5f, 88.5f);

    /* Streetlamps, urban trees, rubble piles & fortifications along avenues */
    for (int y = 30; y <= 230; y += 22) {
        if (y >= 98 && y <= 122) continue;
        add_prop(m, 119.5f, (float)y, PROP_LAMP, 1.0f);
        add_prop(m, 137.5f, (float)y, PROP_LAMP, 1.0f);
    }
    for (int x = 24; x <= 232; x += 28) {
        add_prop(m, (float)x, 86.5f, PROP_TREE, 1.15f);
        add_prop(m, (float)x, 190.5f, PROP_LAMP, 1.0f);
    }
    if (fortification >= 2) {
        for (int x = 123; x <= 133; x += 2) {
            place_cover(m, x, 122, TEX_SANDBAG, 13);
            place_cover(m, x, 96,  TEX_SANDBAG, 13);
            place_cover(m, x, 186, TEX_BARRICADE, 14);
        }
    }

    /* 10 Drivable WWII Scout Jeeps distributed across avenues & motor pools! */
    add_vehicle_spawn(m, 125.5f, 236.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 131.5f, 236.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  48.5f, 232.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 208.5f, 232.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  84.5f, 198.5f,  0.0f);
    add_vehicle_spawn(m, 174.5f, 153.5f,  FL_PI);
    add_vehicle_spawn(m,  48.5f, 153.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 128.5f,  77.5f,  FL_HALF_PI);
    add_vehicle_spawn(m,  48.5f,  36.5f,  FL_HALF_PI);
    add_vehicle_spawn(m, 208.5f,  36.5f,  FL_HALF_PI);

    /* 5 Multi-Front Objectives for Epic Long Battles! */
    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "GRAND CENTRAL");
    m->objectives[0].x = 128.5f; m->objectives[0].y = 206.5f; m->objectives[0].radius = 16.0f;
    m->objectives[0].capture = -0.35f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "MARKET QUARTER");
    m->objectives[1].x = 64.5f;  m->objectives[1].y = 156.5f; m->objectives[1].radius = 16.0f;
    m->objectives[1].capture = -0.8f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "STEEL DOCKLANDS");
    m->objectives[2].x = 194.5f; m->objectives[2].y = 156.5f; m->objectives[2].radius = 16.0f;
    m->objectives[2].capture = -0.8f; m->objectives[2].owner = SIDE_DEFENDER;
    snprintf(m->objectives[3].name, sizeof(m->objectives[3].name), "CANAL BRIDGEHEAD");
    m->objectives[3].x = 128.5f; m->objectives[3].y = 109.5f; m->objectives[3].radius = 15.0f;
    m->objectives[3].capture = -1.0f; m->objectives[3].owner = SIDE_DEFENDER;
    snprintf(m->objectives[4].name, sizeof(m->objectives[4].name), "CATHEDRAL PLAZA");
    m->objectives[4].x = 128.5f; m->objectives[4].y = 44.5f;  m->objectives[4].radius = 17.0f;
    m->objectives[4].capture = -1.0f; m->objectives[4].owner = SIDE_DEFENDER;

    const Vec2 atk_s[6] = {{128.5f,244.5f},{48.5f,240.5f},{208.5f,240.5f},{96.5f,242.5f},{164.5f,242.5f},{128.5f,234.5f}};
    const Vec2 def_s[6] = {{128.5f,18.5f},{48.5f,22.5f},{208.5f,22.5f},{88.5f,18.5f},{172.5f,18.5f},{128.5f,28.5f}};
    m->attacker_spawn_count = 6; m->defender_spawn_count = 6;
    for (int i = 0; i < 6; i++) { m->attacker_spawns[i] = atk_s[i]; m->defender_spawns[i] = def_s[i]; }
}

/* ============================================================================
   MAP 2: ARDENNES WOODS (256x256 = ~900m x 900m MASSIVE DEEP PINE FOREST!)
   Rolling Ridges + Sawmill + Forest Village + Siegfried Bunkers + River + 500 Trees!
   ============================================================================ */
static void build_map_ardennes(GameMap *m, uint32_t seed, int fortification) {
    m->id = MAP_ARDENNES;
    m->width = 256;
    m->height = 256;
    m->obj_count = 5;

    Rng rng;
    rng_seed(&rng, seed ^ 0xA8DE44E5u);
    int W = 256, H = 256;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN; c->floor_h_q = 0; c->light = 224;
            c->floor_tex = TEX_FOREST_FLOOR;
            c->district = (y < 90) ? 4 : ((x < 96) ? 1 : ((x > 160) ? 2 : 0));
        }
    }

    /* Natural jagged pine-ridge cliff perimeter (3-tile thick border) */
    for (int x = 0; x < W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(72 + ((x * 13) & 55));
            uint8_t wt = (x & 3) ? TEX_HEDGEROW : TEX_CLIFF_ROCK;
            set_cell(m, x, b, CELL_SOLID, TEX_CLIFF_ROCK, TEX_HEDGEROW, TEX_FOREST_FLOOR, h, 0);
            set_cell(m, x, H - 1 - b, CELL_SOLID, wt, TEX_HEDGEROW, TEX_FOREST_FLOOR, h, 0);
        }
    }
    for (int y = 0; y < H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(72 + ((y * 11) & 55));
            set_cell(m, b, y, CELL_SOLID, TEX_CLIFF_ROCK, TEX_HEDGEROW, TEX_FOREST_FLOOR, h, 0);
            set_cell(m, W - 1 - b, y, CELL_SOLID, TEX_CLIFF_ROCK, TEX_HEDGEROW, TEX_FOREST_FLOOR, h, 0);
        }
    }

    /* Winding Muddy Forest Convoy Road Network (wide & smooth for Scout Jeep off-road driving!) */
    build_road_segment(m, 128, 246, 128, 140, 6, TEX_MUD_ROAD);
    build_road_segment(m, 128, 140, 128,  20, 6, TEX_MUD_ROAD);
    build_road_segment(m, 128, 224,  56, 152, 5, TEX_MUD_ROAD);
    build_road_segment(m,  56, 152,  52,  46, 5, TEX_MUD_ROAD);
    build_road_segment(m, 128, 224, 200, 152, 5, TEX_MUD_ROAD);
    build_road_segment(m, 200, 152, 204,  46, 5, TEX_MUD_ROAD);
    build_road_segment(m,  56, 152, 200, 152, 5, TEX_MUD_ROAD);
    build_road_segment(m,  52,  46, 204,  46, 5, TEX_MUD_ROAD);

    /* 1. CENTER: CROSSROADS FOREST VILLAGE & MOSSY STONE CHAPEL (x=100..156, y=114..166) */
    fill_floor(m, 112, 126, 144, 154, TEX_COBBLE, 0);
    /* Enterable Mossy Stone Woodland Chapel (x=100..118, y=126..148) */
    build_enterable_hall(m, 100, 126, 118, 148, TEX_CHAPEL_STONE, TEX_CHAPEL_WIN, TEX_CABIN_FLOOR, 96);
    for (int y = 134; y <= 140; y++) punch_door(m, 118, y, TEX_CHAPEL_STONE, TEX_CHAPEL_WIN, TEX_CABIN_FLOOR, 96);
    punch_door(m, 109, 126, TEX_CHAPEL_STONE, TEX_CHAPEL_WIN, TEX_CABIN_FLOOR, 96);
    punch_door(m, 109, 148, TEX_CHAPEL_STONE, TEX_CHAPEL_WIN, TEX_CABIN_FLOOR, 96);
    /* Half-Timbered Woodland Tavern & Cottages */
    build_enterable_hall(m, 140, 122, 156, 138, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 76);
    punch_door(m, 140, 130, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 76);
    punch_door(m, 148, 138, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 76);
    build_enterable_hall(m, 140, 146, 156, 162, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 72);
    punch_door(m, 140, 154, TEX_HALF_TIMBER, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 72);
    add_prop(m, 128.5f, 140.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 134.5f, 144.5f, PROP_SMOKE_FIRE, 1.0f);
    add_chest_spawn(m, 109.5f, 137.5f);
    add_chest_spawn(m, 148.5f, 130.5f);
    add_chest_spawn(m, 148.5f, 154.5f);

    /* 2. WEST RIDGE: TIMBER LOGGING CAMP & SAWMILL HILL (x=22..84, y=126..182) */
    fill_elevated(m, 26, 130, 78, 174, TEX_CLIFF_ROCK, TEX_FOREST_FLOOR, 8);
    fill_elevated(m, 34, 136, 70, 168, TEX_CLIFF_ROCK, TEX_FOREST_FLOOR, 16);
    fill_elevated(m, 42, 142, 66, 162, TEX_LOG_WALL, TEX_CABIN_FLOOR, 24);
    build_enterable_hall(m, 44, 144, 62, 158, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 78);
    for (int x = 50; x <= 56; x++) {
        punch_door(m, x, 144, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 78);
        punch_door(m, x, 158, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 78);
    }
    for (int y = 144; y <= 158; y++) { cell_mut(m, 44, y)->floor_h_q = 24; cell_mut(m, 62, y)->floor_h_q = 24; }
    for (int x = 44; x <= 62; x++) { cell_mut(m, x, 144)->floor_h_q = 24; cell_mut(m, x, 158)->floor_h_q = 24; }
    for (int y = 145; y <= 157; y++) for (int x = 45; x <= 61; x++) cell_mut(m, x, y)->floor_h_q = 24;
    add_prop(m, 58.5f, 152.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 64.5f, 148.5f, PROP_BARREL, 1.0f);
    add_chest_spawn(m, 53.5f, 151.5f);
    add_chest_spawn(m, 28.5f, 168.5f);
    add_chest_spawn(m, 74.5f, 134.5f);

    /* 3. EAST RIDGE: SIEGFRIED CONCRETE BUNKER COMPLEX & TRENCHES (x=172..234, y=126..182) */
    fill_elevated(m, 176, 130, 228, 174, TEX_CLIFF_ROCK, TEX_FOREST_FLOOR, 8);
    fill_elevated(m, 184, 136, 220, 168, TEX_TRENCH_WOOD, TEX_MUD_ROAD, 16);
    fill_elevated(m, 190, 142, 214, 162, TEX_BUNKER_CONC, TEX_SIDEWALK, 24);
    for (int x = 192; x <= 212; x++) {
        if (x >= 199 && x <= 205) continue;
        set_cell(m, x, 142, (x & 1) ? CELL_WINDOW : CELL_SOLID, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 72, 0);
        cell_mut(m, x, 142)->floor_h_q = 24;
        set_cell(m, x, 162, (x & 1) ? CELL_WINDOW : CELL_SOLID, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 72, 0);
        cell_mut(m, x, 162)->floor_h_q = 24;
    }
    for (int x = 178; x <= 186; x += 2) place_cover(m, x, 152, TEX_TRENCH_WOOD, 13);
    add_prop(m, 198.5f, 152.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 206.5f, 154.5f, PROP_BARREL, 1.0f);
    add_chest_spawn(m, 202.5f, 152.5f);
    add_chest_spawn(m, 224.5f, 168.5f);
    add_chest_spawn(m, 180.5f, 136.5f);

    /* 4. MEANDERING WOODLAND RIVER (y=80..94) + 4 TIMBER/STONE BRIDGES! */
    for (int x = 4; x < W - 4; x++) {
        int yc = 87 + (int)(sinf((float)x * 0.045f) * 5.0f);
        fill_water(m, x, yc - 5, x, yc + 5, TEX_RIVER_WATER);
    }
    build_bridge_ns(m,  46,  58, 79, 97, TEX_LOG_WALL, TEX_CABIN_FLOOR);
    build_bridge_ns(m, 122, 134, 79, 97, TEX_BRIDGE_STONE, TEX_COBBLE);
    build_bridge_ns(m, 198, 210, 79, 97, TEX_LOG_WALL, TEX_CABIN_FLOOR);
    build_bridge_ns(m, 162, 168, 79, 97, TEX_BRIDGE_STONE, TEX_CABIN_FLOOR);
    add_prop(m, 128.5f, 88.5f, PROP_FLAG_POL, 1.0f);
    add_chest_spawn(m, 128.5f, 85.5f);
    add_chest_spawn(m, 52.5f,  88.5f);
    add_chest_spawn(m, 204.5f, 88.5f);

    /* 5. NORTH: CRASHED BOMBER CLEARING, GRANITE CLIFF OUTPOST & COMMAND BUNKER (y=18..72) */
    fill_floor(m, 96, 26, 160, 60, TEX_MUD_ROAD, 0);
    /* Burning Bomber Fuselage Wreckage & Supply Drops */
    for (int x = 120; x <= 136; x++) place_cover(m, x, 42, TEX_VEHICLE_STEEL, 24);
    add_prop(m, 124.5f, 40.5f, PROP_SMOKE_FIRE, 1.2f);
    add_prop(m, 132.5f, 44.5f, PROP_SMOKE_FIRE, 1.1f);
    add_prop(m, 128.5f, 36.5f, PROP_FLAG_POL, 1.0f);
    build_enterable_hall(m, 114, 14, 142, 26, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 80);
    for (int x = 124; x <= 132; x++) punch_door(m, x, 26, TEX_BUNKER_CONC, TEX_BUNKER_CONC, TEX_SIDEWALK, 80);
    add_chest_spawn(m, 128.5f, 20.5f);
    add_chest_spawn(m, 128.5f, 48.5f);
    add_chest_spawn(m, 52.5f,  36.5f);
    add_chest_spawn(m, 204.5f, 36.5f);
    add_chest_spawn(m, 128.5f, 212.5f);
    add_chest_spawn(m, 78.5f,  214.5f);
    add_chest_spawn(m, 178.5f, 214.5f);

    /* South Convoy Camp Wooden Cabins & Trenches */
    build_enterable_hall(m, 96, 214, 114, 228, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 68);
    punch_door(m, 114, 221, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 68);
    build_enterable_hall(m, 142, 214, 160, 228, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 68);
    punch_door(m, 142, 221, TEX_LOG_WALL, TEX_SLATE_ROOF, TEX_CABIN_FLOOR, 68);
    if (fortification >= 2) {
        for (int x = 118; x <= 138; x += 2) {
            place_cover(m, x, 114, TEX_TRENCH_WOOD, 13);
            place_cover(m, x, 64,  TEX_SANDBAG, 13);
        }
    }

    /* Dense Non-Repetitive Pine Forest Canopy (~620 3D Pine Trees across all woodland tiles & road verges!) */
    for (int k = 0; k < 660; k++) {
        float tx = rng_range(&rng, 8.0f, 248.0f);
        float ty = rng_range(&rng, 8.0f, 248.0f);
        const MapCell *mc = map_at(m, (int)tx, (int)ty);
        if (mc->kind != CELL_OPEN || (mc->flags & (CELL_FLAG_INDOOR | CELL_FLAG_WATER))) continue;
        if (mc->floor_tex != TEX_FOREST_FLOOR) continue; /* Keep roads, clearings & village crisp & drivable! */
        add_prop(m, tx, ty, PROP_TREE, rng_range(&rng, 1.0f, 1.65f));
    }
    /* Framing pine grove right outside Crossroads Village walls for lush woodland sightlines */
    const float v_pines[][2] = {
        {105.5f,124.5f},{107.5f,134.5f},{106.5f,146.5f},{108.5f,156.5f},
        {150.5f,124.5f},{149.5f,134.5f},{150.5f,146.5f},{148.5f,156.5f},
        {116.5f,160.5f},{122.5f,161.5f},{134.5f,161.5f},{140.5f,160.5f},
        {114.5f,118.5f},{120.5f,116.5f},{136.5f,116.5f},{142.5f,118.5f},
        {118.5f,172.5f},{138.5f,172.5f},{116.5f,182.5f},{140.5f,182.5f}
    };
    for (int i = 0; i < (int)(sizeof(v_pines)/sizeof(v_pines[0])); i++) {
        add_prop(m, v_pines[i][0], v_pines[i][1], PROP_TREE, rng_range(&rng, 1.25f, 1.75f));
    }
    /* Scattered granite rock cover outcrops in the woods */
    for (int k = 0; k < 36; k++) {
        int rx = rng_int(&rng, 12, 244);
        int ry = rng_int(&rng, 12, 244);
        const MapCell *mc = map_at(m, rx, ry);
        if (mc->kind == CELL_OPEN && mc->floor_tex == TEX_FOREST_FLOOR && !(mc->flags & CELL_FLAG_WATER)) {
            place_cover(m, rx, ry, TEX_CLIFF_ROCK, 18);
            place_cover(m, rx + 1, ry, TEX_CLIFF_ROCK, 15);
        }
    }

    /* 10 Off-Road WWII Scout Jeeps along convoy trails & camps! */
    add_vehicle_spawn(m, 125.5f, 236.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 131.5f, 236.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  92.5f, 190.5f, -2.35f);
    add_vehicle_spawn(m, 164.5f, 190.5f, -0.78f);
    add_vehicle_spawn(m,  56.5f, 152.5f,  0.0f);
    add_vehicle_spawn(m, 196.5f, 152.5f,  FL_PI);
    add_vehicle_spawn(m, 128.5f, 118.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  52.5f,  52.5f,  0.0f);
    add_vehicle_spawn(m, 204.5f,  52.5f,  FL_PI);
    add_vehicle_spawn(m, 128.5f,  32.5f,  FL_HALF_PI);

    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "CROSSROADS VILLAGE");
    m->objectives[0].x = 128.5f; m->objectives[0].y = 140.5f; m->objectives[0].radius = 16.0f;
    m->objectives[0].capture = -0.4f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "SAWMILL RIDGE");
    m->objectives[1].x = 58.5f;  m->objectives[1].y = 152.5f; m->objectives[1].radius = 16.0f;
    m->objectives[1].capture = -0.8f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "SIEGFRIED BUNKERS");
    m->objectives[2].x = 198.5f; m->objectives[2].y = 152.5f; m->objectives[2].radius = 16.0f;
    m->objectives[2].capture = -0.8f; m->objectives[2].owner = SIDE_DEFENDER;
    snprintf(m->objectives[3].name, sizeof(m->objectives[3].name), "RIVER BRIDGES");
    m->objectives[3].x = 128.5f; m->objectives[3].y = 88.5f;  m->objectives[3].radius = 15.0f;
    m->objectives[3].capture = -1.0f; m->objectives[3].owner = SIDE_DEFENDER;
    snprintf(m->objectives[4].name, sizeof(m->objectives[4].name), "BOMBER CLEARING");
    m->objectives[4].x = 128.5f; m->objectives[4].y = 40.5f;  m->objectives[4].radius = 17.0f;
    m->objectives[4].capture = -1.0f; m->objectives[4].owner = SIDE_DEFENDER;

    const Vec2 atk_s[6] = {{128.5f,244.5f},{72.5f,240.5f},{184.5f,240.5f},{108.5f,236.5f},{148.5f,236.5f},{128.5f,232.5f}};
    const Vec2 def_s[6] = {{128.5f,20.5f},{52.5f,26.5f},{204.5f,26.5f},{96.5f,22.5f},{160.5f,22.5f},{128.5f,32.5f}};
    m->attacker_spawn_count = 6; m->defender_spawn_count = 6;
    for (int i = 0; i < 6; i++) { m->attacker_spawns[i] = atk_s[i]; m->defender_spawns[i] = def_s[i]; }
}

/* ============================================================================
   MAP 3: SUNSCORCH HARBOR (256x256 = ~900m x 900m DESERT CANYON, OASIS & PORT!)
   Sahara Dunes + Red Canyon Mesa + Palm Oasis Kasbah + Mediterranean Harbor + Citadel!
   ============================================================================ */
static void build_map_sunscorch(GameMap *m, uint32_t seed, int fortification) {
    m->id = MAP_SUNSCORCH;
    m->width = 256;
    m->height = 256;
    m->obj_count = 5;

    Rng rng;
    rng_seed(&rng, seed ^ 0xDE5E8739u);
    int W = 256, H = 256;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN; c->floor_h_q = 0; c->light = 248;
            c->floor_tex = ((x + y) & 16) ? TEX_DESERT_SAND : TEX_DESERT_CRACKED;
            c->district = (y < 90) ? 4 : ((x < 96) ? 1 : ((x > 168) ? 3 : 2));
        }
    }

    /* Dramatic Stratified Red-Ochre Canyon Cliffs around Perimeter */
    for (int x = 0; x < W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(84 + ((x * 9) & 55));
            set_cell(m, x, b, CELL_SOLID, TEX_CANYON_ROCK, TEX_CANYON_ROCK, TEX_DESERT_SAND, h, 0);
            set_cell(m, x, H - 1 - b, CELL_SOLID, TEX_CANYON_ROCK, TEX_CANYON_ROCK, TEX_DESERT_SAND, h, 0);
        }
    }
    for (int y = 0; y < H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(84 + ((y * 7) & 55));
            set_cell(m, b, y, CELL_SOLID, TEX_CANYON_ROCK, TEX_CANYON_ROCK, TEX_DESERT_SAND, h, 0);
            set_cell(m, W - 1 - b, y, CELL_SOLID, TEX_CANYON_ROCK, TEX_CANYON_ROCK, TEX_DESERT_SAND, h, 0);
        }
    }

    /* Desert Supply Highway Network (wide sun-cracked hardpan tracks for high-speed desert Jeep runs!) */
    build_road_segment(m, 128, 246, 128, 30, 6, TEX_DESERT_CRACKED);
    build_road_segment(m, 128, 206,  54, 148, 5, TEX_DESERT_CRACKED);
    build_road_segment(m,  54, 148,  64,  50, 5, TEX_DESERT_CRACKED);
    build_road_segment(m, 128, 206, 196, 144, 5, TEX_DESERT_CRACKED);
    build_road_segment(m, 196, 144, 196,  50, 5, TEX_DESERT_CRACKED);
    build_road_segment(m,  54, 148, 196, 144, 5, TEX_DESERT_CRACKED);
    build_road_segment(m,  64,  50, 196,  50, 5, TEX_DESERT_CRACKED);

    /* 1. SOUTH: DESERT AIRFIELD & FUEL REFINERY (y=198..244) */
    fill_floor(m, 76, 198, 180, 224, TEX_SIDEWALK, 0);
    build_enterable_hall(m, 80, 200, 108, 218, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 80);
    for (int x = 88; x <= 100; x++) {
        punch_door(m, x, 200, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 80);
        punch_door(m, x, 218, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 80);
    }
    build_enterable_hall(m, 148, 200, 176, 218, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 80);
    for (int x = 156; x <= 168; x++) {
        punch_door(m, x, 200, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 80);
        punch_door(m, x, 218, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 80);
    }
    add_prop(m, 128.5f, 206.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 114.5f, 204.5f, PROP_BARREL, 1.1f);
    add_prop(m, 142.5f, 204.5f, PROP_BARREL, 1.1f);
    add_chest_spawn(m, 94.5f,  209.5f);
    add_chest_spawn(m, 162.5f, 209.5f);
    add_chest_spawn(m, 128.5f, 232.5f);

    /* 2. WEST: RED-ROCK CANYON PASS & ELEVATED SANDSTONE MESA (x=18..88, y=114..180) */
    fill_elevated(m, 26, 124, 78, 170, TEX_CANYON_ROCK, TEX_DESERT_CRACKED, 8);
    fill_elevated(m, 34, 130, 70, 164, TEX_CANYON_ROCK, TEX_DESERT_CRACKED, 16);
    fill_elevated(m, 42, 136, 66, 158, TEX_SANDSTONE, TEX_SANDSTONE, 24);
    for (int x = 44; x <= 64; x += 2) place_cover(m, x, 136, TEX_DESERT_PARAPET, 12);
    for (int y = 138; y <= 156; y += 2) place_cover(m, 66, y, TEX_DESERT_PARAPET, 12);
    /* Dramatic canyon walls flanking west pass */
    fill_solid(m, 14, 114, 22, 178, TEX_CANYON_ROCK, TEX_CANYON_ROCK, 124, 0);
    add_prop(m, 58.5f, 148.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 50.5f, 146.5f, PROP_CRATE, 1.15f);
    add_chest_spawn(m, 54.5f, 147.5f);
    add_chest_spawn(m, 30.5f, 166.5f);
    add_chest_spawn(m, 76.5f, 128.5f);

    /* 3. CENTER: PALM OASIS & SUN-BAKED KASBAH BAZAAR TOWN (x=94..164, y=108..172) */
    /* Shimmering Turquoise Oasis Lagoon right in the center! */
    fill_water(m, 121, 134, 135, 146, TEX_OASIS_WATER);
    /* Ring of Palm Trees around the turquoise oasis! */
    for (int a = 0; a < 14; a++) {
        float ang = (float)a * (FL_TAU / 14.0f);
        add_prop(m, 128.5f + cosf(ang) * 10.5f, 140.5f + sinf(ang) * 9.0f, PROP_PALM, 1.25f);
    }
    /* Enterable Terracotta Kasbah Houses & Striped Bazaar Storefronts surrounding Oasis */
    build_enterable_hall(m, 96, 114, 114, 134, TEX_KASBAH_PLASTER, TEX_DESERT_PARAPET, TEX_SANDSTONE, 78);
    punch_door(m, 114, 124, TEX_ARAB_DOOR, TEX_DESERT_PARAPET, TEX_SANDSTONE, 78);
    punch_door(m, 105, 134, TEX_ARAB_DOOR, TEX_DESERT_PARAPET, TEX_SANDSTONE, 78);
    build_enterable_hall(m, 142, 114, 160, 134, TEX_BAZAAR_SHOP, TEX_KASBAH_PLASTER, TEX_SANDSTONE, 78);
    punch_door(m, 142, 124, TEX_ARAB_DOOR, TEX_KASBAH_PLASTER, TEX_SANDSTONE, 78);
    punch_door(m, 151, 134, TEX_ARAB_DOOR, TEX_KASBAH_PLASTER, TEX_SANDSTONE, 78);
    build_enterable_hall(m, 96, 148, 114, 166, TEX_BAZAAR_SHOP, TEX_KASBAH_PLASTER, TEX_SANDSTONE, 74);
    punch_door(m, 114, 157, TEX_ARAB_DOOR, TEX_KASBAH_PLASTER, TEX_SANDSTONE, 74);
    build_enterable_hall(m, 142, 148, 160, 166, TEX_KASBAH_PLASTER, TEX_DESERT_PARAPET, TEX_SANDSTONE, 74);
    punch_door(m, 142, 157, TEX_ARAB_DOOR, TEX_DESERT_PARAPET, TEX_SANDSTONE, 74);
    add_prop(m, 128.5f, 128.5f, PROP_FLAG_POL, 1.0f);
    add_chest_spawn(m, 105.5f, 124.5f);
    add_chest_spawn(m, 151.5f, 124.5f);
    add_chest_spawn(m, 105.5f, 157.5f);
    add_chest_spawn(m, 151.5f, 157.5f);

    /* 4. EAST: MEDITERRANEAN COASTAL HARBOR, PIERS & CARGO SHIPYARD (x=172..252, y=88..190) */
    fill_water(m, 224, 24, 252, 232, TEX_OASIS_WATER); /* Sparkling East Mediterranean Sea! */
    fill_floor(m, 178, 92, 223, 190, TEX_HARBOR_PIER, 0);
    /* Two Concrete Shipping Piers jutting out into the turquoise sea! */
    fill_elevated(m, 218, 116, 246, 126, TEX_HARBOR_PIER, TEX_HARBOR_PIER, 12);
    fill_elevated(m, 218, 158, 246, 168, TEX_HARBOR_PIER, TEX_HARBOR_PIER, 12);
    /* Stacked Blue-Grey Riveted Steel Cargo Containers & Harbor Warehouse */
    for (int x = 186; x <= 198; x++) fill_solid(m, x, 124, x, 128, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, 0);
    for (int x = 202; x <= 214; x++) fill_solid(m, x, 134, x, 138, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, 0);
    for (int x = 186; x <= 198; x++) fill_solid(m, x, 162, x, 166, TEX_CARGO_HULL, TEX_CARGO_HULL, 46, 0);
    add_prop(m, 196.5f, 144.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 206.5f, 148.5f, PROP_BARREL, 1.1f);
    add_prop(m, 236.5f, 121.5f, PROP_CRATE, 1.2f);
    add_chest_spawn(m, 240.5f, 121.5f);
    add_chest_spawn(m, 240.5f, 163.5f);
    add_chest_spawn(m, 192.5f, 144.5f);

    /* 5. NORTH: ELEVATED SANDSTONE CLIFF CITADEL & DESERT FORTRESS (x=66..190, y=14..78) */
    fill_elevated(m, 76, 24, 180, 68, TEX_SANDSTONE, TEX_SANDSTONE, 24);
    build_ramp_y(m, 118, 138, 71, -1, TEX_SANDSTONE, TEX_DESERT_CRACKED); /* Wide central siege ramp */
    build_ramp_x(m, 40,  56,  73,  1, TEX_SANDSTONE, TEX_DESERT_CRACKED); /* West flank ramp */
    build_ramp_x(m, 40,  56, 183, -1, TEX_SANDSTONE, TEX_DESERT_CRACKED); /* East flank ramp */
    for (int x = 78; x <= 178; x++) {
        if (x >= 116 && x <= 140) continue;
        set_cell(m, x, 68, (x % 4 == 0) ? CELL_WINDOW : CELL_SOLID, TEX_DESERT_PARAPET, TEX_DESERT_PARAPET, TEX_SANDSTONE, 86, 0);
        cell_mut(m, x, 68)->floor_h_q = 24;
    }
    build_enterable_hall(m, 108, 16, 148, 34, TEX_SANDSTONE, TEX_DESERT_PARAPET, TEX_TRAVERTINE, 104);
    for (int x = 122; x <= 134; x++) punch_door(m, x, 34, TEX_ARAB_DOOR, TEX_DESERT_PARAPET, TEX_TRAVERTINE, 104);
    for (int y = 16; y <= 34; y++) for (int x = 108; x <= 148; x++) cell_mut(m, x, y)->floor_h_q = 24;
    add_prop(m, 128.5f, 44.5f, PROP_FLAG_POL, 1.0f);
    add_chest_spawn(m, 128.5f, 24.5f);
    add_chest_spawn(m, 88.5f,  46.5f);
    add_chest_spawn(m, 168.5f, 46.5f);
    add_chest_spawn(m, 128.5f, 92.5f);

    /* Scattered desert palms, rocky outcrops & burning vehicle wrecks */
    for (int k = 0; k < 65; k++) {
        float px = rng_range(&rng, 14.0f, 214.0f);
        float py = rng_range(&rng, 18.0f, 240.0f);
        const MapCell *mc = map_at(m, (int)px, (int)py);
        if (mc->kind == CELL_OPEN && mc->floor_tex == TEX_DESERT_SAND && !(mc->flags & CELL_FLAG_WATER)) {
            add_prop(m, px, py, (k % 3 == 0) ? PROP_RUBBLE_PILE : PROP_PALM, rng_range(&rng, 0.9f, 1.35f));
        }
    }
    if (fortification >= 2) {
        for (int x = 118; x <= 138; x += 2) {
            place_cover(m, x, 178, TEX_SANDBAG, 13);
            place_cover(m, x, 86,  TEX_SANDBAG, 13);
        }
    }

    /* 10 Desert Patrol Scout Jeeps! */
    add_vehicle_spawn(m, 125.5f, 236.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 131.5f, 236.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  70.5f, 214.5f, -FL_HALF_PI);
    add_vehicle_spawn(m, 184.5f, 214.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  86.5f, 148.5f,  0.0f);
    add_vehicle_spawn(m, 172.5f, 148.5f,  FL_PI);
    add_vehicle_spawn(m, 128.5f,  96.5f, -FL_HALF_PI);
    add_vehicle_spawn(m,  64.5f,  52.5f,  0.0f);
    add_vehicle_spawn(m, 196.5f,  52.5f,  FL_PI);
    add_vehicle_spawn(m, 128.5f,  52.5f,  FL_HALF_PI);

    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "DESERT AIRFIELD");
    m->objectives[0].x = 128.5f; m->objectives[0].y = 206.5f; m->objectives[0].radius = 16.0f;
    m->objectives[0].capture = -0.35f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "CANYON MESA");
    m->objectives[1].x = 58.5f;  m->objectives[1].y = 148.5f; m->objectives[1].radius = 16.0f;
    m->objectives[1].capture = -0.8f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "OASIS KASBAH");
    m->objectives[2].x = 128.5f; m->objectives[2].y = 128.5f; m->objectives[2].radius = 16.0f;
    m->objectives[2].capture = -0.8f; m->objectives[2].owner = SIDE_DEFENDER;
    snprintf(m->objectives[3].name, sizeof(m->objectives[3].name), "SHIPPING HARBOR");
    m->objectives[3].x = 196.5f; m->objectives[3].y = 144.5f; m->objectives[3].radius = 16.0f;
    m->objectives[3].capture = -1.0f; m->objectives[3].owner = SIDE_DEFENDER;
    snprintf(m->objectives[4].name, sizeof(m->objectives[4].name), "CLIFF FORTRESS");
    m->objectives[4].x = 128.5f; m->objectives[4].y = 44.5f;  m->objectives[4].radius = 17.0f;
    m->objectives[4].capture = -1.0f; m->objectives[4].owner = SIDE_DEFENDER;

    const Vec2 atk_s[6] = {{128.5f,244.5f},{72.5f,240.5f},{184.5f,240.5f},{108.5f,236.5f},{148.5f,236.5f},{128.5f,232.5f}};
    const Vec2 def_s[6] = {{128.5f,40.5f},{64.5f,32.5f},{192.5f,32.5f},{96.5f,46.5f},{160.5f,46.5f},{128.5f,54.5f}};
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
