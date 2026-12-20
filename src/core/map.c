#include "map.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static MapCell *cell_mut(GameMap *m, int x, int y) {
    return &m->cells[y * MAP_W + x];
}

static void set_cell(GameMap *m, int x, int y, uint8_t kind, uint8_t wtex, uint8_t utex,
                     uint8_t ftex, uint8_t hq, uint8_t flags) {
    if (!map_in_bounds(x, y)) return;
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
            if (!map_in_bounds(x, y)) continue;
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN;
            c->floor_tex = ftex;
            c->height_q = 0;
            c->flags = (uint8_t)((c->flags & ~CELL_FLAG_INDOOR) | flags);
        }
    }
}

static void fill_solid(GameMap *m, int x0, int y0, int x1, int y1,
                       uint8_t wtex, uint8_t utex, uint8_t hq, uint8_t flags) {
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (!map_in_bounds(x, y)) continue;
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_SOLID;
            c->wall_tex = wtex;
            c->upper_tex = utex;
            c->height_q = hq;
            c->flags |= flags;
        }
    }
}

/* Build an enterable rectangular building with exterior walls, indoor floor/ceiling,
   and helper hooks to punch doorways and windows afterward */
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
    if (!map_in_bounds(x, y)) return;
    MapCell *c = cell_mut(m, x, y);
    if (c->kind != CELL_OPEN) return;
    c->kind = CELL_LOW_COVER;
    c->wall_tex = wtex;
    c->upper_tex = wtex;
    c->height_q = hq;
}

static void add_prop(GameMap *m, float x, float y, uint8_t kind, float scale) {
    if (m->prop_count >= MAX_PROPS) return;
    MapProp *p = &m->props[m->prop_count++];
    p->x = x;
    p->y = y;
    p->kind = kind;
    p->scale = scale;
}

void map_build_warsaw(GameMap *m, uint32_t seed, int fortification) {
    memset(m, 0, sizeof(*m));
    Rng rng;
    rng_seed(&rng, seed ^ 0x57415253u);

    /* 1. Base cobblestone city ground + districts */
    for (int y = 0; y < MAP_H; y++) {
        uint8_t dist = 0;
        if (y < 26) dist = 3;      /* Administrative District */
        else if (y < 54) dist = 2; /* Central Urban District */
        else if (y < 76) dist = 1; /* Transport & Railway District */
        else dist = 0;             /* South Staging Approach */
        for (int x = 0; x < MAP_W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN;
            c->floor_tex = TEX_COBBLE;
            c->light = 235;
            c->district = dist;
        }
    }

    /* 2. City perimeter boundary (tall ruined Warsaw blocks) */
    for (int x = 0; x < MAP_W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(72 + (rng_u32(&rng) % 36));
            uint8_t t = (rng_u32(&rng) & 1) ? TEX_BRICK_RED : TEX_PLASTER_OCHRE;
            set_cell(m, x, b, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
            set_cell(m, x, MAP_H - 1 - b, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
        }
    }
    for (int y = 0; y < MAP_H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(68 + (rng_u32(&rng) % 40));
            uint8_t t = (rng_u32(&rng) & 1) ? TEX_BRICK_DAMAGED : TEX_PLASTER_CREAM;
            set_cell(m, b, y, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
            set_cell(m, MAP_W - 1 - b, y, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
        }
    }

    /* 3. Sidewalks along main North-South Marszalkowska-style Avenue (x=42..53) */
    fill_floor(m, 41, 15, 43, 91, TEX_SIDEWALK, 0);
    fill_floor(m, 52, 15, 54, 91, TEX_SIDEWALK, 0);
    /* Tram tracks down central boulevard (N-S) and across Central Square (E-W) */
    for (int y = 24; y <= 84; y++) {
        cell_mut(m, 47, y)->flags |= CELL_FLAG_RAIL_NS;
        cell_mut(m, 48, y)->flags |= CELL_FLAG_RAIL_NS;
    }
    for (int x = 10; x <= 85; x++) {
        cell_mut(m, x, 40)->flags |= CELL_FLAG_RAIL_EW;
        cell_mut(m, x, 41)->flags |= CELL_FLAG_RAIL_EW;
    }

    /* =========================================================================
       DISTRICT 0: SOUTH APPROACH & ATTACKER STAGING (y = 75..92)
       ========================================================================= */
    /* West flanking tenement block with pass-through archway */
    fill_solid(m, 14, 77, 28, 86, TEX_SHOPFRONT, TEX_TENEMENT_WIN, 88, 0);
    fill_solid(m, 30, 78, 39, 86, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, 76, 0);
    /* Enterable forward cafe/command post on SW avenue corner */
    build_enterable_hall(m, 32, 76, 39, 82, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 64);
    punch_door(m, 35, 82, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 64);
    punch_door(m, 39, 79, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 64);
    punch_window(m, 34, 76, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 64);
    punch_window(m, 37, 76, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 64);

    /* East flanking brick tenements */
    fill_solid(m, 56, 77, 68, 86, TEX_BRICK_RED, TEX_TENEMENT_WIN, 84, 0);
    fill_solid(m, 71, 78, 82, 86, TEX_BRICK_DAMAGED, TEX_TENEMENT_WIN, 68, CELL_FLAG_DAMAGED);

    /* Attacker staging sandbags & burnt supply truck */
    for (int x = 43; x <= 46; x++) place_cover(m, x, 80, TEX_SANDBAG, 13);
    for (int x = 50; x <= 52; x++) place_cover(m, x, 81, TEX_SANDBAG, 13);
    place_cover(m, 49, 77, TEX_VEHICLE_STEEL, 20);
    place_cover(m, 50, 77, TEX_VEHICLE_STEEL, 20);
    place_cover(m, 11, 79, TEX_RUBBLE, 12);
    place_cover(m, 84, 79, TEX_SANDBAG, 13);

    /* =========================================================================
       DISTRICT 1: TRANSPORT & RAILWAY DISTRICT — OBJECTIVE 1 (y = 54..74)
       ========================================================================= */
    /* Gravel railway bed running East-West */
    fill_floor(m, 6, 64, 89, 71, TEX_RAIL_GRAVEL, 0);
    for (int x = 6; x <= 89; x++) {
        cell_mut(m, x, 66)->flags |= CELL_FLAG_RAIL_EW;
        cell_mut(m, x, 69)->flags |= CELL_FLAG_RAIL_EW;
    }

    /* Main Red-Brick Railway Freight Depot (enterable, central Obj 1 hub) + taller station tower wings */
    build_enterable_hall(m, 37, 56, 58, 63, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    fill_solid(m, 36, 56, 37, 58, TEX_BRICK_RED, TEX_TENEMENT_WIN, 102, 0);
    fill_solid(m, 58, 56, 59, 58, TEX_BRICK_RED, TEX_TENEMENT_WIN, 102, 0);
    /* Wide doors on all 4 sides */
    punch_door(m, 47, 63, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    punch_door(m, 48, 63, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    punch_door(m, 47, 56, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    punch_door(m, 48, 56, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    punch_door(m, 37, 59, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    punch_door(m, 37, 60, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    punch_door(m, 58, 59, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    punch_door(m, 58, 60, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    /* Depot shooting windows facing the rail yard */
    for (int wx = 40; wx <= 44; wx += 2) punch_window(m, wx, 63, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    for (int wx = 51; wx <= 55; wx += 2) punch_window(m, wx, 63, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    for (int wx = 40; wx <= 44; wx += 2) punch_window(m, wx, 56, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    for (int wx = 51; wx <= 55; wx += 2) punch_window(m, wx, 56, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_WOOD_FLOOR, 64);
    /* Interior freight crates */
    place_cover(m, 43, 59, TEX_BARRICADE, 15);
    place_cover(m, 52, 60, TEX_BARRICADE, 15);

    /* West Freight Warehouse (enterable) */
    build_enterable_hall(m, 14, 57, 29, 64, TEX_BRICK_DAMAGED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 52);
    punch_door(m, 21, 64, TEX_BRICK_DAMAGED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 52);
    punch_door(m, 22, 64, TEX_BRICK_DAMAGED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 52);
    punch_door(m, 21, 57, TEX_BRICK_DAMAGED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 52);
    punch_door(m, 29, 60, TEX_BRICK_DAMAGED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 52);
    punch_window(m, 17, 64, TEX_BRICK_DAMAGED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 52);
    punch_window(m, 25, 64, TEX_BRICK_DAMAGED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 52);

    /* East Freight Cars & Loading Yard */
    for (int x = 64; x <= 71; x++) place_cover(m, x, 66, TEX_VEHICLE_STEEL, 22);
    for (int x = 75; x <= 82; x++) place_cover(m, x, 69, TEX_VEHICLE_STEEL, 22);
    /* Signal box building */
    build_enterable_hall(m, 68, 56, 77, 62, TEX_BRICK_RED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 60);
    punch_door(m, 72, 62, TEX_BRICK_RED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 60);
    punch_door(m, 72, 56, TEX_BRICK_RED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 60);
    punch_window(m, 70, 62, TEX_BRICK_RED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 60);
    punch_window(m, 74, 62, TEX_BRICK_RED, TEX_BRICK_RED, TEX_WOOD_FLOOR, 60);

    /* Rail yard sandbags & barricades */
    for (int x = 42; x <= 45; x++) place_cover(m, x, 71, TEX_SANDBAG, 13);
    for (int x = 50; x <= 54; x++) place_cover(m, x, 71, TEX_SANDBAG, 13);
    for (int x = 31; x <= 35; x++) place_cover(m, x, 67, TEX_BARRICADE, 16);
    place_cover(m, 18, 69, TEX_SANDBAG, 13);
    place_cover(m, 19, 69, TEX_SANDBAG, 13);
    place_cover(m, 24, 68, TEX_RUBBLE, 12);
    place_cover(m, 61, 63, TEX_SANDBAG, 13);
    place_cover(m, 62, 63, TEX_SANDBAG, 13);

    /* =========================================================================
       DISTRICT 2: CENTRAL URBAN DISTRICT (ŚRÓDMIEŚCIE) — OBJECTIVE 2 (y = 28..52)
       ========================================================================= */
    /* Central Market Square pavement */
    fill_floor(m, 34, 33, 61, 48, TEX_SIDEWALK, 0);
    fill_floor(m, 36, 35, 59, 46, TEX_COBBLE, 0);

    /* West Warsaw Tenement Block (Kamienica) with authentic interior courtyard (Podwórko) */
    fill_solid(m, 11, 31, 30, 50, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, 96, 0);
    /* Carve open sunlit courtyard inside */
    fill_floor(m, 15, 35, 26, 46, TEX_COBBLE, 0);
    /* Arched carriage gates (Bramy) leading into courtyard from N, S, E, W */
    for (int x = 20; x <= 21; x++) {
        for (int y = 31; y <= 34; y++) set_cell(m, x, y, CELL_DOORWAY, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_COBBLE, 96, CELL_FLAG_INDOOR);
        for (int y = 47; y <= 50; y++) set_cell(m, x, y, CELL_DOORWAY, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_COBBLE, 96, CELL_FLAG_INDOOR);
    }
    for (int y = 40; y <= 41; y++) {
        for (int x = 11; x <= 14; x++) set_cell(m, x, y, CELL_DOORWAY, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_COBBLE, 96, CELL_FLAG_INDOOR);
        for (int x = 27; x <= 30; x++) set_cell(m, x, y, CELL_DOORWAY, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_COBBLE, 96, CELL_FLAG_INDOOR);
    }
    /* Enterable corner shop overlooking the Central Market Square */
    build_enterable_hall(m, 25, 34, 30, 39, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96);
    punch_door(m, 25, 36, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96);
    punch_door(m, 28, 39, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96);
    punch_window(m, 30, 35, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96);
    punch_window(m, 30, 37, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 96);
    /* Courtyard cover */
    place_cover(m, 18, 39, TEX_BARRICADE, 14);
    place_cover(m, 23, 43, TEX_RUBBLE, 12);

    /* East Warsaw Tenement Block (Battle-damaged with courtyard & enterable ground floor) */
    fill_solid(m, 65, 31, 84, 50, TEX_PLASTER_CREAM, TEX_TENEMENT_WIN, 92, 0);
    fill_floor(m, 69, 35, 80, 46, TEX_COBBLE, 0);
    /* Arched courtyard passages */
    for (int x = 74; x <= 75; x++) {
        for (int y = 31; y <= 34; y++) set_cell(m, x, y, CELL_DOORWAY, TEX_PLASTER_CREAM, TEX_TENEMENT_WIN, TEX_COBBLE, 92, CELL_FLAG_INDOOR);
        for (int y = 47; y <= 50; y++) set_cell(m, x, y, CELL_DOORWAY, TEX_PLASTER_CREAM, TEX_TENEMENT_WIN, TEX_COBBLE, 92, CELL_FLAG_INDOOR);
    }
    for (int y = 40; y <= 41; y++) {
        for (int x = 65; x <= 68; x++) set_cell(m, x, y, CELL_DOORWAY, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_COBBLE, 92, CELL_FLAG_INDOOR);
        for (int x = 81; x <= 84; x++) set_cell(m, x, y, CELL_DOORWAY, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_COBBLE, 92, CELL_FLAG_INDOOR);
    }
    /* Bombed-out SW corner of East Block (collapsed rubble you can fight through!) */
    fill_floor(m, 65, 44, 70, 50, TEX_DIRT_CRATER, 0);
    place_cover(m, 66, 48, TEX_RUBBLE, 15);
    place_cover(m, 67, 47, TEX_RUBBLE, 13);
    place_cover(m, 69, 49, TEX_RUBBLE, 14);
    /* Enterable East shop overlooking Market Square */
    build_enterable_hall(m, 65, 34, 70, 39, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 88);
    punch_door(m, 70, 36, TEX_PLASTER_CREAM, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 88);
    punch_window(m, 65, 35, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 88);
    punch_window(m, 65, 37, TEX_SHOPFRONT, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 88);

    /* Central Market Square features:
       - Derailed Warsaw Tramcar barricade across the center
       - Stone monument plinth
       - Sandbag fighting positions */
    for (int x = 44; x <= 51; x++) place_cover(m, x, 40, TEX_TRAM_SIDE, 22);
    /* Monument plinth in north square */
    fill_solid(m, 47, 35, 48, 36, TEX_LIMESTONE, TEX_LIMESTONE, 48, 0);
    /* Market stalls / barricades & sandbags */
    for (int x = 37; x <= 40; x++) place_cover(m, x, 44, TEX_SANDBAG, 13);
    for (int x = 55; x <= 58; x++) place_cover(m, x, 44, TEX_SANDBAG, 13);
    for (int y = 36; y <= 38; y++) place_cover(m, 39, y, TEX_BARRICADE, 15);
    for (int y = 36; y <= 38; y++) place_cover(m, 56, y, TEX_BARRICADE, 15);
    place_cover(m, 45, 47, TEX_SANDBAG, 13);
    place_cover(m, 46, 47, TEX_SANDBAG, 13);
    place_cover(m, 50, 47, TEX_SANDBAG, 13);
    place_cover(m, 51, 47, TEX_SANDBAG, 13);
    /* Street barricades in side streets */
    place_cover(m, 7, 42, TEX_BARRICADE, 15);
    place_cover(m, 8, 42, TEX_BARRICADE, 15);
    place_cover(m, 87, 42, TEX_BARRICADE, 15);
    place_cover(m, 88, 42, TEX_BARRICADE, 15);

    /* =========================================================================
       DISTRICT 3: ADMINISTRATIVE & GOVERNMENT DISTRICT — OBJECTIVE 3 (y = 5..26)
       ========================================================================= */
    /* Grand limestone plaza */
    fill_floor(m, 22, 15, 73, 27, TEX_SIDEWALK, 0);
    fill_floor(m, 26, 17, 69, 25, TEX_MARBLE_FLOOR, 0);

    /* Grand Administrative Palace (4-story classical limestone, enterable command hall!) */
    build_enterable_hall(m, 31, 6, 64, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 120);
    /* Front grand colonnade entrance & side doors */
    for (int x = 45; x <= 50; x++) {
        punch_door(m, x, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 120);
    }
    punch_door(m, 36, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 120);
    punch_door(m, 59, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 120);
    punch_door(m, 31, 10, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 120);
    punch_door(m, 64, 10, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 120);
    /* Tall palace windows overlooking the fortified plaza */
    for (int x = 33; x <= 43; x += 2) punch_window(m, x, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 120);
    for (int x = 52; x <= 62; x += 2) punch_window(m, x, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 120);
    /* Classical portico pillars in front of the palace */
    for (int x = 34; x <= 62; x += 4) {
        if (x == 46 || x == 50) continue;
        set_cell(m, x, 16, CELL_PILLAR, TEX_LIMESTONE, TEX_LIMESTONE, TEX_MARBLE_FLOOR, 96, 0);
    }
    /* Interior foyer pillars & sandbagged command table */
    set_cell(m, 40, 10, CELL_PILLAR, TEX_LIMESTONE, TEX_LIMESTONE, TEX_MARBLE_FLOOR, 32, CELL_FLAG_INDOOR);
    set_cell(m, 55, 10, CELL_PILLAR, TEX_LIMESTONE, TEX_LIMESTONE, TEX_MARBLE_FLOOR, 32, CELL_FLAG_INDOOR);
    place_cover(m, 46, 9, TEX_SANDBAG, 13);
    place_cover(m, 47, 9, TEX_SANDBAG, 13);
    place_cover(m, 48, 9, TEX_SANDBAG, 13);
    place_cover(m, 49, 9, TEX_SANDBAG, 13);

    /* Flanking Ministry Wings (West & East) with flanking garden passages */
    fill_solid(m, 12, 12, 23, 25, TEX_LIMESTONE, TEX_LIMESTONE_WIN, 96, 0);
    fill_solid(m, 72, 12, 83, 25, TEX_LIMESTONE, TEX_LIMESTONE_WIN, 96, 0);
    /* Passages through Ministry Wings */
    for (int x = 12; x <= 23; x++) {
        set_cell(m, x, 18, CELL_DOORWAY, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_SIDEWALK, 96, CELL_FLAG_INDOOR);
        set_cell(m, x, 19, CELL_DOORWAY, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_SIDEWALK, 96, CELL_FLAG_INDOOR);
    }
    for (int x = 72; x <= 83; x++) {
        set_cell(m, x, 18, CELL_DOORWAY, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_SIDEWALK, 96, CELL_FLAG_INDOOR);
        set_cell(m, x, 19, CELL_DOORWAY, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_SIDEWALK, 96, CELL_FLAG_INDOOR);
    }

    /* Fortified Plaza Redoubts (scaled by fortification level 0..5) */
    for (int x = 38; x <= 44; x++) place_cover(m, x, 22, TEX_SANDBAG, 14);
    for (int x = 51; x <= 57; x++) place_cover(m, x, 22, TEX_SANDBAG, 14);
    for (int x = 28; x <= 32; x++) place_cover(m, x, 24, TEX_BARRICADE, 16);
    for (int x = 63; x <= 67; x++) place_cover(m, x, 24, TEX_BARRICADE, 16);
    place_cover(m, 47, 25, TEX_VEHICLE_STEEL, 19);
    place_cover(m, 48, 25, TEX_VEHICLE_STEEL, 19);

    if (fortification >= 2) {
        for (int x = 44; x <= 51; x += 2) place_cover(m, x, 19, TEX_SANDBAG, 14);
        place_cover(m, 34, 20, TEX_SANDBAG, 14);
        place_cover(m, 35, 20, TEX_SANDBAG, 14);
        place_cover(m, 60, 20, TEX_SANDBAG, 14);
        place_cover(m, 61, 20, TEX_SANDBAG, 14);
    }
    if (fortification >= 3) {
        for (int x = 41; x <= 44; x++) place_cover(m, x, 53, TEX_SANDBAG, 13);
        for (int x = 51; x <= 54; x++) place_cover(m, x, 53, TEX_SANDBAG, 13);
    }

    /* Artillery shell craters & war-torn street texture patches */
    for (int i = 0; i < 18; i++) {
        int cx = rng_int(&rng, 10, 85);
        int cy = rng_int(&rng, 18, 82);
        if (map_is_walkable(m, cx, cy) && !(cell_mut(m, cx, cy)->flags & CELL_FLAG_INDOOR)) {
            cell_mut(m, cx, cy)->floor_tex = TEX_DIRT_CRATER;
            if (rng_f01(&rng) < 0.45f) {
                add_prop(m, cx + 0.5f, cy + 0.5f, PROP_RUBBLE_PILE, 0.85f);
            }
        }
    }

    /* 4. Precompute ambient occlusion & indoor lighting + cover spot flags */
    m->cover_tile_count = 0;
    for (int y = 1; y < MAP_H - 1; y++) {
        for (int x = 1; x < MAP_W - 1; x++) {
            MapCell *c = cell_mut(m, x, y);
            int adj_solid = 0;
            int adj_cover = 0;
            const int dx4[4] = {1, -1, 0, 0};
            const int dy4[4] = {0, 0, 1, -1};
            for (int d = 0; d < 4; d++) {
                const MapCell *nb = map_at(m, x + dx4[d], y + dy4[d]);
                if (nb->kind == CELL_SOLID || nb->kind == CELL_WINDOW) adj_solid++;
                if (nb->kind == CELL_LOW_COVER || nb->kind == CELL_PILLAR || nb->kind == CELL_WINDOW) adj_cover++;
            }
            int lit = (c->flags & CELL_FLAG_INDOOR) ? 162 : 242;
            lit -= adj_solid * 16;
            c->light = (uint8_t)fl_clampi(lit, 105, 250);

            if (c->kind == CELL_OPEN && (adj_cover > 0 || (adj_solid == 1 && (x + y) % 2 == 0))) {
                c->flags |= CELL_FLAG_COVER_SPOT;
                if (m->cover_tile_count < 2048) {
                    m->cover_tiles[m->cover_tile_count++] = (uint16_t)(y * MAP_W + x);
                }
            }
        }
    }

    /* 5. Atmospheric Warsaw urban props (streetlamps, trees, burning debris, banners) */
    for (int y = 22; y <= 84; y += 8) {
        if (map_is_walkable(m, 42, y)) add_prop(m, 42.3f, y + 0.5f, PROP_LAMP, 1.0f);
        if (map_is_walkable(m, 53, y)) add_prop(m, 53.7f, y + 0.5f, PROP_LAMP, 1.0f);
    }
    /* Park/avenue trees in Administrative flank gardens & courtyards */
    const int tree_pts[][2] = {
        {8, 15}, {9, 22}, {86, 15}, {87, 22},
        {26, 20}, {69, 20}, {17, 37}, {24, 44},
        {71, 37}, {78, 44}, {36, 36}, {59, 36},
        {36, 46}, {59, 46}, {10, 72}, {85, 72}
    };
    for (size_t i = 0; i < sizeof(tree_pts) / sizeof(tree_pts[0]); i++) {
        if (map_is_walkable(m, tree_pts[i][0], tree_pts[i][1])) {
            add_prop(m, tree_pts[i][0] + 0.5f, tree_pts[i][1] + 0.5f, PROP_TREE, 1.15f);
        }
    }
    /* Burning wrecks / artillery smoke plumes */
    add_prop(m, 49.5f, 76.5f, PROP_SMOKE_FIRE, 1.0f);
    add_prop(m, 66.5f, 47.5f, PROP_SMOKE_FIRE, 1.1f);
    add_prop(m, 34.5f, 65.5f, PROP_SMOKE_FIRE, 0.95f);
    add_prop(m, 47.5f, 24.5f, PROP_SMOKE_FIRE, 1.0f);
    /* Crates near railway depot & staging */
    add_prop(m, 40.5f, 60.5f, PROP_CRATE, 0.7f);
    add_prop(m, 54.5f, 59.5f, PROP_CRATE, 0.7f);
    add_prop(m, 23.5f, 61.5f, PROP_CRATE, 0.75f);
    add_prop(m, 44.5f, 82.5f, PROP_CRATE, 0.7f);
    add_prop(m, 43.5f, 44.5f, PROP_CRATE, 0.7f);
    add_prop(m, 52.5f, 21.5f, PROP_CRATE, 0.7f);

    /* Shootable Explosive Fuel & Munition Drums (chain-reaction tactical targets!) */
    const float barrels[][2] = {
        {45.5f, 69.5f}, {51.5f, 68.5f}, {44.5f, 58.5f}, {53.5f, 58.5f},
        {24.5f, 62.5f}, {70.5f, 60.5f}, {42.5f, 42.5f}, {53.5f, 42.5f},
        {48.5f, 37.5f}, {21.5f, 40.5f}, {74.5f, 40.5f}, {41.5f, 21.5f},
        {54.5f, 21.5f}, {47.5f, 17.5f}, {44.5f, 11.5f}, {51.5f, 11.5f}
    };
    for (size_t i = 0; i < sizeof(barrels) / sizeof(barrels[0]); i++) {
        if (map_is_walkable(m, (int)barrels[i][0], (int)barrels[i][1])) {
            add_prop(m, barrels[i][0], barrels[i][1], PROP_BARREL, 1.0f);
        }
    }

    /* 6. Three Major Warsaw Objectives */
    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "TRANSPORT DISTRICT");
    m->objectives[0].x = 47.5f;
    m->objectives[0].y = 61.5f;
    m->objectives[0].radius = 11.5f;
    m->objectives[0].capture = -0.85f;
    m->objectives[0].owner = SIDE_DEFENDER;

    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "CENTRAL MARKET SQUARE");
    m->objectives[1].x = 47.5f;
    m->objectives[1].y = 40.5f;
    m->objectives[1].radius = 12.5f;
    m->objectives[1].capture = -1.0f;
    m->objectives[1].owner = SIDE_DEFENDER;

    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "ADMINISTRATIVE PALACE");
    m->objectives[2].x = 47.5f;
    m->objectives[2].y = 14.5f;
    m->objectives[2].radius = 13.0f;
    m->objectives[2].capture = -1.0f;
    m->objectives[2].owner = SIDE_DEFENDER;

    /* Objective flags */
    add_prop(m, 47.5f, 60.5f, PROP_FLAG_POL, 1.1f);
    add_prop(m, 47.5f, 38.5f, PROP_FLAG_POL, 1.1f);
    add_prop(m, 47.5f, 13.5f, PROP_FLAG_POL, 1.2f);

    /* 7. Spawn points for both forces across multiple routes */
    m->attacker_spawns[0] = (Vec2){47.5f, 88.5f};
    m->attacker_spawns[1] = (Vec2){44.5f, 86.5f};
    m->attacker_spawns[2] = (Vec2){51.5f, 86.5f};
    m->attacker_spawns[3] = (Vec2){10.5f, 86.5f};
    m->attacker_spawns[4] = (Vec2){85.5f, 86.5f};
    m->attacker_spawns[5] = (Vec2){29.0f, 88.5f};
    m->attacker_spawn_count = 6;

    m->defender_spawns[0] = (Vec2){47.5f, 10.5f};
    m->defender_spawns[1] = (Vec2){37.5f, 10.5f};
    m->defender_spawns[2] = (Vec2){57.5f, 10.5f};
    m->defender_spawns[3] = (Vec2){9.5f,  17.5f};
    m->defender_spawns[4] = (Vec2){86.5f, 17.5f};
    m->defender_spawns[5] = (Vec2){47.5f, 20.5f};
    m->defender_spawn_count = 6;

    map_build_flow_fields(m);
}

static void compute_single_flow(GameMap *m, int idx, int goal_x, int goal_y) {
    uint16_t *dist = m->flow_dist[idx];
    int8_t   *fdx  = m->flow_dx[idx];
    int8_t   *fdy  = m->flow_dy[idx];
    for (int i = 0; i < MAP_CELLS; i++) {
        dist[i] = 0xFFFFu;
        fdx[i] = 0;
        fdy[i] = 0;
    }

    /* Static ring queue: zero heap allocation */
    uint16_t queue[MAP_CELLS];
    int head = 0, tail = 0;

    /* Seed a small 3x3 walkable area around goal so all approaches converge cleanly */
    for (int oy = -1; oy <= 1; oy++) {
        for (int ox = -1; ox <= 1; ox++) {
            int sx = goal_x + ox, sy = goal_y + oy;
            if (map_is_walkable(m, sx, sy)) {
                int gi = sy * MAP_W + sx;
                if (dist[gi] == 0xFFFFu) {
                    dist[gi] = 0;
                    queue[tail++] = (uint16_t)gi;
                }
            }
        }
    }

    const int nx[4] = {1, -1, 0, 0};
    const int ny[4] = {0, 0, 1, -1};
    while (head < tail) {
        int cur = queue[head++];
        int cx = cur % MAP_W;
        int cy = cur / MAP_W;
        uint16_t nd = (uint16_t)(dist[cur] + 1);
        for (int d = 0; d < 4; d++) {
            int xx = cx + nx[d];
            int yy = cy + ny[d];
            if (!map_is_walkable(m, xx, yy)) continue;
            int ni = yy * MAP_W + xx;
            if (dist[ni] > nd) {
                dist[ni] = nd;
                queue[tail++] = (uint16_t)ni;
            }
        }
    }

    /* Compute 8-direction downhill gradient for smooth diagonal movement */
    for (int y = 1; y < MAP_H - 1; y++) {
        for (int x = 1; x < MAP_W - 1; x++) {
            int ci = y * MAP_W + x;
            uint16_t best = dist[ci];
            if (best == 0xFFFFu) continue;
            int bx = 0, by = 0;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    /* Avoid diagonal corner cutting across solid walls */
                    if (dx != 0 && dy != 0) {
                        if (!map_is_walkable(m, x + dx, y) || !map_is_walkable(m, x, y + dy))
                            continue;
                    }
                    uint16_t dval = dist[(y + dy) * MAP_W + (x + dx)];
                    if (dval < best) {
                        best = dval;
                        bx = dx;
                        by = dy;
                    }
                }
            }
            fdx[ci] = (int8_t)bx;
            fdy[ci] = (int8_t)by;
        }
    }
}

void map_build_flow_fields(GameMap *m) {
    for (int i = 0; i < MAX_OBJECTIVES; i++) {
        compute_single_flow(m, i, (int)m->objectives[i].x, (int)m->objectives[i].y);
    }
    compute_single_flow(m, 3, (int)m->attacker_spawns[0].x, (int)m->attacker_spawns[0].y);
    compute_single_flow(m, 4, (int)m->defender_spawns[0].x, (int)m->defender_spawns[0].y);
}

bool map_resolve_circle_z(const GameMap *m, float *x, float *y, float r, float jump_z) {
    bool hit = false;
    float px = fl_clampf(*x, 3.0f + r, (float)(MAP_W - 3) - r);
    float py = fl_clampf(*y, 3.0f + r, (float)(MAP_H - 3) - r);

    int minx = (int)floorf(px - r);
    int maxx = (int)floorf(px + r);
    int miny = (int)floorf(py - r);
    int maxy = (int)floorf(py + r);

    for (int ty = miny; ty <= maxy; ty++) {
        for (int tx = minx; tx <= maxx; tx++) {
            if (map_is_walkable(m, tx, ty)) continue;
            if (jump_z > 0.0f && map_in_bounds(tx, ty)) {
                const MapCell *mc = &m->cells[ty * MAP_W + tx];
                if (mc->kind == CELL_LOW_COVER && jump_z >= map_cell_height(mc) - 0.16f) {
                    continue; /* vaulted cleanly over sandbag/barricade! */
                }
            }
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
    for (int iter = 0; iter < 128; iter++) {
        if (sdx < sdy) { dist = sdx; sdx += ddx; mx += stepx; }
        else           { dist = sdy; sdy += ddy; my += stepy; }
        if (dist >= max_d) break;
        if (!map_in_bounds(mx, my)) {
            if (hit_dist) *hit_dist = dist;
            if (hit_x) *hit_x = x0 + rdx * dist;
            if (hit_y) *hit_y = y0 + rdy * dist;
            if (hit_kind) *hit_kind = CELL_SOLID;
            return true;
        }
        uint8_t k = m->cells[my * MAP_W + mx].kind;
        bool blocks = (k == CELL_SOLID || k == CELL_PILLAR);
        if (!bullet_mode && k == CELL_LOW_COVER) blocks = false; /* can see over sandbags */
        if (bullet_mode && k == CELL_LOW_COVER && m->cells[my * MAP_W + mx].height_q >= 20) blocks = true;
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
    int tx = fl_clampi((int)floorf(x), 0, MAP_W - 1);
    int ty = fl_clampi((int)floorf(y), 0, MAP_H - 1);
    int ci = ty * MAP_W + tx;
    float fx = (float)m->flow_dx[target_idx][ci];
    float fy = (float)m->flow_dy[target_idx][ci];
    float len = sqrtf(fx * fx + fy * fy);
    if (len > 0.01f) {
        *out_dx = fx / len;
        *out_dy = fy / len;
    } else {
        *out_dx = 0.0f;
        *out_dy = 0.0f;
    }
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
        int ci = m->cover_tiles[i];
        float cx = (float)(ci % MAP_W) + 0.5f;
        float cy = (float)(ci / MAP_W) + 0.5f;
        float dx = cx - x;
        float dy = cy - y;
        float d2 = dx * dx + dy * dy;
        if (d2 > max_d2 || d2 < 0.25f) continue;

        /* Prefer cover where an obstacle lies on the threat-facing side */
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
