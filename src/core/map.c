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

/* Walkable elevated terrace / bridge / hill / catwalk (floor_h_q = elevation in 1/32 units!) */
static void fill_elevated(GameMap *m, int x0, int y0, int x1, int y1,
                          uint8_t step_tex, uint8_t top_tex, uint8_t fhq) {
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (!map_in_bounds(x, y)) continue;
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN;
            c->wall_tex = step_tex;
            c->upper_tex = step_tex;
            c->floor_tex = top_tex;
            c->floor_h_q = fhq;
            c->height_q = 0;
        }
    }
}

/* Smooth 3-step walkable ramp (0.25 -> 0.50 -> 0.75) along X or Y axis so players & NPCs climb seamlessly! */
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
    c->height_q = (uint8_t)(c->floor_h_q + hq);
}

static void add_prop(GameMap *m, float x, float y, uint8_t kind, float scale) {
    if (m->prop_count >= MAX_PROPS) return;
    MapProp *p = &m->props[m->prop_count++];
    p->x = x;
    p->y = y;
    p->kind = kind;
    p->scale = scale;
}

static void add_chest_spawn(GameMap *m, float x, float y) {
    if (m->chest_spawn_count >= 32) return;
    m->chest_spawns[m->chest_spawn_count++] = (Vec2){x, y};
}

/* ============================================================================
   OPERATION CITADEL — HUGE 128x128 6-ZONE MULTI-ELEVATION BATTLEFIELD
   Zones:
     0. South-West: Military Airfield, Corrugated Steel Hangar & Control Tower
     1. South-East: Pine Ridge, Trenches & Elevated Concrete Flak Bunker Hill
     2. Central-West: Red-Brick Industrial Steel Foundry, Catwalk & Rail Yard
     3. Central: Grand Elevated Stone Viaduct Overpass & Avenue Crossing
     4. Central-East: Old Town Clocktower Square, Tramcar & Elevated Balcony
     5. North: Grand Limestone Citadel Fortress, Ramparts & Command Courtyard
   ============================================================================ */
void map_build_warsaw(GameMap *m, uint32_t seed, int fortification) {
    memset(m, 0, sizeof(*m));
    Rng rng;
    rng_seed(&rng, seed ^ 0xC17ADE11u);

    /* 1. Base ground + 6 named districts */
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            MapCell *c = cell_mut(m, x, y);
            c->kind = CELL_OPEN;
            c->floor_h_q = 0;
            c->light = 236;
            if (y < 40) {
                c->district = 5; c->floor_tex = TEX_MARBLE_FLOOR; /* Citadel North */
            } else if (y < 84) {
                if (x < 50)      { c->district = 2; c->floor_tex = TEX_RAIL_GRAVEL; } /* Foundry & Rail */
                else if (x < 78) { c->district = 3; c->floor_tex = TEX_COBBLE; }      /* Grand Viaduct */
                else             { c->district = 4; c->floor_tex = TEX_COBBLE; }      /* Old Town Square */
            } else {
                if (x < 64)      { c->district = 0; c->floor_tex = TEX_SIDEWALK; }    /* Military Airfield */
                else             { c->district = 1; c->floor_tex = TEX_RAIL_GRAVEL; } /* Pine Bunker Hill */
            }
        }
    }

    /* 2. Perimeter fortress walls & ruined city blocks (3-tile thick border) */
    for (int x = 0; x < MAP_W; x++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(76 + (rng_u32(&rng) % 44));
            uint8_t t = (x < 64) ? TEX_LIMESTONE : TEX_BRICK_RED;
            set_cell(m, x, b, CELL_SOLID, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_COBBLE, (uint8_t)(88 + (x & 15)), 0);
            set_cell(m, x, MAP_H - 1 - b, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
        }
    }
    for (int y = 0; y < MAP_H; y++) {
        for (int b = 0; b < 3; b++) {
            uint8_t h = (uint8_t)(72 + (rng_u32(&rng) % 40));
            uint8_t t = (y < 45) ? TEX_LIMESTONE : ((y < 88) ? TEX_BRICK_RED : TEX_PLASTER_CREAM);
            set_cell(m, b, y, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
            set_cell(m, MAP_W - 1 - b, y, CELL_SOLID, t, TEX_TENEMENT_WIN, TEX_COBBLE, h, 0);
        }
    }

    /* Main North-South Cobblestone Boulevard (x = 58..69) + Sidewalks */
    fill_floor(m, 57, 16, 70, 122, TEX_COBBLE, 0);
    fill_floor(m, 56, 18, 57, 120, TEX_SIDEWALK, 0);
    fill_floor(m, 70, 18, 71, 120, TEX_SIDEWALK, 0);
    for (int y = 26; y <= 116; y++) {
        cell_mut(m, 63, y)->flags |= CELL_FLAG_RAIL_NS;
        cell_mut(m, 64, y)->flags |= CELL_FLAG_RAIL_NS;
    }

    /* =========================================================================
       ZONE 0 (SOUTH-WEST): MILITARY AIRFIELD, STEEL HANGAR & CONTROL TOWER
       ========================================================================= */
    fill_floor(m, 8, 90, 52, 120, TEX_SIDEWALK, 0);
    /* Massive enterable Corrugated Steel Aircraft Hangar (x=12..34, y=96..112) */
    build_enterable_hall(m, 12, 96, 34, 112, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);
    for (int x = 19; x <= 27; x++) {
        punch_door(m, x, 96,  TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76); /* Wide hangar bay N */
        punch_door(m, x, 112, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76); /* Wide hangar bay S */
    }
    punch_door(m, 34, 104, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);
    punch_window(m, 12, 101, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);
    punch_window(m, 12, 107, TEX_SHOPFRONT, TEX_SHOPFRONT, TEX_SIDEWALK, 76);

    /* Walkable Elevated Concrete Airfield Control Watchtower Deck (x=40..50, y=94..104) */
    fill_elevated(m, 40, 94, 50, 104, TEX_PLASTER_CREAM, TEX_SIDEWALK, 24);
    build_ramp_y(m, 43, 47, 107, -1, TEX_PLASTER_CREAM, TEX_SIDEWALK);
    build_ramp_x(m, 97, 101, 53, -1, TEX_PLASTER_CREAM, TEX_SIDEWALK);
    /* Sandbag battlements atop the watchtower! */
    for (int x = 40; x <= 50; x += 2) place_cover(m, x, 94, TEX_SANDBAG, 11);
    place_cover(m, 40, 98, TEX_SANDBAG, 11);

    /* Fuel depot barrels & runway crates */
    place_cover(m, 22, 91, TEX_SANDBAG, 13);
    place_cover(m, 23, 91, TEX_SANDBAG, 13);
    place_cover(m, 36, 92, TEX_VEHICLE_STEEL, 18);
    place_cover(m, 37, 92, TEX_VEHICLE_STEEL, 18);
    add_prop(m, 16.5f, 100.5f, PROP_CRATE, 1.15f);
    add_prop(m, 30.5f, 108.5f, PROP_BARREL, 1.0f);
    add_prop(m, 18.5f, 92.5f,  PROP_BARREL, 1.0f);
    add_prop(m, 45.5f, 99.5f,  PROP_CRATE, 1.0f);
    add_chest_spawn(m, 23.5f, 104.5f); /* Center of Hangar */
    add_chest_spawn(m, 45.5f, 96.5f);  /* Top of Control Watchtower! */
    add_chest_spawn(m, 10.5f, 117.5f); /* SW Airfield Corner */

    /* =========================================================================
       ZONE 1 (SOUTH-EAST): PINE RIDGE & ELEVATED CONCRETE FLAK BUNKER HILL
       ========================================================================= */
    /* Multi-tier walkable Pine Hill (x=80..118, y=88..116) */
    fill_elevated(m, 84, 92, 114, 112, TEX_RUBBLE, TEX_RAIL_GRAVEL, 8);
    fill_elevated(m, 88, 95, 110, 109, TEX_RUBBLE, TEX_RAIL_GRAVEL, 16);
    fill_elevated(m, 92, 98, 106, 106, TEX_PLASTER_CREAM, TEX_SIDEWALK, 24);
    /* Poured Concrete Flak Bunker Walls atop the ridge with wide north/west firing slits! */
    for (int x = 93; x <= 105; x++) {
        if (x == 98 || x == 99 || x == 100) continue;
        set_cell(m, x, 98, (x & 1) ? CELL_WINDOW : CELL_SOLID, TEX_PLASTER_CREAM, TEX_PLASTER_CREAM, TEX_SIDEWALK, 68, 0);
        cell_mut(m, x, 98)->floor_h_q = 24;
    }
    for (int y = 99; y <= 105; y++) {
        if (y == 102) continue;
        set_cell(m, 93,  y, CELL_SOLID, TEX_PLASTER_CREAM, TEX_PLASTER_CREAM, TEX_SIDEWALK, 68, 0);
        cell_mut(m, 93, y)->floor_h_q = 24;
        set_cell(m, 105, y, CELL_SOLID, TEX_PLASTER_CREAM, TEX_PLASTER_CREAM, TEX_SIDEWALK, 68, 0);
        cell_mut(m, 105, y)->floor_h_q = 24;
    }
    place_cover(m, 77, 94, TEX_SANDBAG, 13);
    place_cover(m, 78, 94, TEX_SANDBAG, 13);
    place_cover(m, 75, 106, TEX_BARRICADE, 15);
    /* Pine forest cluster across SE ridge */
    const float pine_pts[12][2] = {
        {76.5f, 89.5f}, {82.5f, 87.5f}, {116.5f, 90.5f}, {120.5f, 98.5f},
        {118.5f, 112.5f}, {108.5f, 118.5f}, {92.5f, 119.5f}, {80.5f, 115.5f},
        {74.5f, 112.5f}, {85.5f, 102.5f}, {113.5f, 101.5f}, {99.5f, 87.5f}
    };
    for (int i = 0; i < 12; i++) add_prop(m, pine_pts[i][0], pine_pts[i][1], PROP_TREE, 1.25f);
    add_prop(m, 99.5f, 102.5f, PROP_CRATE, 1.1f);
    add_prop(m, 89.5f, 96.5f,  PROP_BARREL, 1.0f);
    add_chest_spawn(m, 99.5f, 101.5f); /* Inside Elevated Flak Bunker! */
    add_chest_spawn(m, 118.5f, 116.5f);/* SE Pine Forest Stash */
    add_chest_spawn(m, 76.5f, 110.5f); /* Ridge Trail Trench */

    /* =========================================================================
       ZONE 2 (CENTRAL-WEST): INDUSTRIAL STEEL FOUNDRY, CATWALK & RAIL YARD
       ========================================================================= */
    /* E-W Twin Railway Tracks */
    fill_floor(m, 6, 74, 54, 82, TEX_RAIL_GRAVEL, 0);
    for (int x = 6; x <= 54; x++) {
        cell_mut(m, x, 76)->flags |= CELL_FLAG_RAIL_EW;
        cell_mut(m, x, 80)->flags |= CELL_FLAG_RAIL_EW;
    }
    /* Riveted Dark Armored Rail Boxcars on tracks */
    for (int x = 14; x <= 21; x++) place_cover(m, x, 76, TEX_VEHICLE_STEEL, 26);
    for (int x = 34; x <= 42; x++) place_cover(m, x, 80, TEX_VEHICLE_STEEL, 26);

    /* Huge Enterable Red-Brick Industrial Steel Foundry (x=12..42, y=48..68) */
    build_enterable_hall(m, 12, 48, 42, 68, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
    for (int x = 24; x <= 30; x++) {
        punch_door(m, x, 48, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
        punch_door(m, x, 68, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
    }
    for (int y = 55; y <= 61; y++) {
        punch_door(m, 12, y, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
        punch_door(m, 42, y, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
    }
    punch_window(m, 18, 48, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
    punch_window(m, 36, 48, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
    punch_window(m, 18, 68, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);
    punch_window(m, 36, 68, TEX_RAIL_DEPOT, TEX_BRICK_RED, TEX_SIDEWALK, 88);

    /* Walkable Elevated Steel Foundry Catwalk inside hall (x=15..22, y=51..65) */
    fill_elevated(m, 15, 51, 21, 63, TEX_VEHICLE_STEEL, TEX_VEHICLE_STEEL, 16);
    fill_elevated(m, 15, 64, 21, 65, TEX_VEHICLE_STEEL, TEX_VEHICLE_STEEL, 8); /* Ramp up from South! */
    place_cover(m, 21, 56, TEX_SANDBAG, 10);
    place_cover(m, 30, 58, TEX_BARRICADE, 14);
    add_prop(m, 28.5f, 54.5f, PROP_BARREL, 1.05f);
    add_prop(m, 35.5f, 62.5f, PROP_CRATE, 1.2f);
    add_prop(m, 26.5f, 77.5f, PROP_BARREL, 1.0f);
    add_prop(m, 47.5f, 73.5f, PROP_SMOKE_FIRE, 1.0f);
    add_chest_spawn(m, 18.5f, 54.5f); /* Foundry Elevated Catwalk! */
    add_chest_spawn(m, 37.5f, 53.5f); /* Foundry NE Furnace Bay */
    add_chest_spawn(m, 10.5f, 78.5f); /* West Rail Yard Siding */

    /* =========================================================================
       ZONE 3 (CENTRAL): GRAND ELEVATED STONE VIADUCT OVERPASS & PLAZA
       ========================================================================= */
    /* Elevated Stone Viaduct Deck spanning the central crossroad (x=54..73, y=58..69) */
    fill_elevated(m, 55, 59, 72, 68, TEX_LIMESTONE, TEX_COBBLE, 24);
    /* 4 Wide Smooth Walkable Ramps (North, South, West, East) onto the Viaduct! */
    build_ramp_y(m, 60, 67, 71, -1, TEX_LIMESTONE, TEX_COBBLE); /* South ramp */
    build_ramp_y(m, 60, 67, 56,  1, TEX_LIMESTONE, TEX_COBBLE); /* North ramp */
    build_ramp_x(m, 61, 66, 52,  1, TEX_LIMESTONE, TEX_COBBLE); /* West ramp from Foundry */
    build_ramp_x(m, 61, 66, 75, -1, TEX_LIMESTONE, TEX_COBBLE); /* East ramp from Old Town */

    /* Stone parapet low walls along Viaduct corners + central fortification */
    for (int x = 55; x <= 59; x++) {
        place_cover(m, x, 59, TEX_SANDBAG, 11);
        place_cover(m, x, 68, TEX_SANDBAG, 11);
    }
    for (int x = 68; x <= 72; x++) {
        place_cover(m, x, 59, TEX_SANDBAG, 11);
        place_cover(m, x, 68, TEX_SANDBAG, 11);
    }
    add_prop(m, 63.5f, 63.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 58.5f, 63.5f, PROP_BARREL, 1.0f);
    add_prop(m, 69.5f, 63.5f, PROP_CRATE, 1.1f);
    add_prop(m, 60.5f, 76.5f, PROP_LAMP, 1.0f);
    add_prop(m, 67.5f, 76.5f, PROP_LAMP, 1.0f);
    add_prop(m, 60.5f, 51.5f, PROP_LAMP, 1.0f);
    add_prop(m, 67.5f, 51.5f, PROP_LAMP, 1.0f);
    add_chest_spawn(m, 63.5f, 61.5f); /* Dead Center of Viaduct Bridge! */
    add_chest_spawn(m, 53.5f, 71.5f); /* SW Bridge Approach */
    add_chest_spawn(m, 74.5f, 56.5f); /* NE Bridge Approach */

    /* =========================================================================
       ZONE 4 (CENTRAL-EAST): OLD TOWN CLOCKTOWER SQUARE & BALCONY ARCADE
       ========================================================================= */
    /* Ornate Sunlit Ochre Tenement Blocks framing Market Square */
    fill_solid(m, 80, 44, 94, 52, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, 92, 0);
    fill_solid(m, 108, 44, 121, 56, TEX_BRICK_RED, TEX_TENEMENT_WIN, 88, 0);
    /* Enterable Old Town Cafe / Arcade on South side of Square (x=82..98, y=72..80) */
    build_enterable_hall(m, 82, 72, 98, 80, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);
    punch_door(m, 88, 72, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);
    punch_door(m, 92, 72, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);
    punch_door(m, 90, 80, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);
    punch_window(m, 85, 72, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);
    punch_window(m, 95, 72, TEX_PLASTER_OCHRE, TEX_TENEMENT_WIN, TEX_WOOD_FLOOR, 72);

    /* Walkable Elevated Stone Balcony Overlook on East side of Old Town Square (x=110..120, y=58..74) */
    fill_elevated(m, 110, 58, 120, 74, TEX_PLASTER_OCHRE, TEX_SIDEWALK, 24);
    build_ramp_y(m, 113, 117, 77, -1, TEX_PLASTER_OCHRE, TEX_SIDEWALK);
    build_ramp_x(m, 64, 68, 107, 1, TEX_PLASTER_OCHRE, TEX_SIDEWALK);
    for (int y = 59; y <= 73; y += 3) place_cover(m, 110, y, TEX_SANDBAG, 11);

    /* Derailed Cream-and-Crimson Warsaw Tramcar angled across Old Town Square! */
    for (int x = 90; x <= 97; x++) place_cover(m, x, 61, TEX_TRAM_SIDE, 26);
    place_cover(m, 99, 57, TEX_SANDBAG, 13);
    place_cover(m, 100, 57, TEX_SANDBAG, 13);
    place_cover(m, 84, 64, TEX_BARRICADE, 14);
    add_prop(m, 95.5f, 65.5f, PROP_SMOKE_FIRE, 1.0f);
    add_prop(m, 103.5f, 63.5f, PROP_BARREL, 1.0f);
    add_prop(m, 88.5f, 56.5f, PROP_LAMP, 1.0f);
    add_prop(m, 103.5f, 56.5f, PROP_LAMP, 1.0f);
    add_prop(m, 99.5f, 50.5f, PROP_TREE, 1.15f);
    add_chest_spawn(m, 115.5f, 65.5f); /* Old Town Elevated Balcony! */
    add_chest_spawn(m, 90.5f, 76.5f);  /* Inside Old Town Cafe */
    add_chest_spawn(m, 101.5f, 47.5f); /* Clocktower Courtyard */

    /* =========================================================================
       ZONE 5 (NORTH): GRAND LIMESTONE CITADEL FORTRESS, RAMPARTS & COURTYARD
       ========================================================================= */
    /* Fortress Outer Curtain Wall with 3 Grand Archways (West, Center Colonnade, East) */
    for (int x = 14; x <= 114; x++) {
        if ((x >= 26 && x <= 32) || (x >= 58 && x <= 69) || (x >= 96 && x <= 102)) continue;
        set_cell(m, x, 38, (x % 4 == 0) ? CELL_WINDOW : CELL_SOLID, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_MARBLE_FLOOR, 88, 0);
    }
    /* Grand Classical Limestone Colonnade Pillars framing Main Citadel Entry */
    for (int x = 57; x <= 70; x += 3) {
        set_cell(m, x, 35, CELL_PILLAR, TEX_LIMESTONE, TEX_LIMESTONE, TEX_MARBLE_FLOOR, 92, 0);
    }
    /* Walkable Elevated Fortress Rampart Walkways along West & East Citadel Wings! */
    fill_elevated(m, 16, 22, 24, 36, TEX_LIMESTONE, TEX_MARBLE_FLOOR, 24);
    build_ramp_y(m, 18, 22, 19, 1, TEX_LIMESTONE, TEX_MARBLE_FLOOR);
    fill_elevated(m, 104, 22, 112, 36, TEX_LIMESTONE, TEX_MARBLE_FLOOR, 24);
    build_ramp_y(m, 106, 110, 19, 1, TEX_LIMESTONE, TEX_MARBLE_FLOOR);
    for (int y = 24; y <= 34; y += 3) {
        place_cover(m, 24,  y, TEX_SANDBAG, 11);
        place_cover(m, 104, y, TEX_SANDBAG, 11);
    }

    /* Enterable Grand Citadel Command Hall (x=46..82, y=8..20) with Herringbone Parquet! */
    build_enterable_hall(m, 46, 8, 82, 20, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 96);
    for (int x = 60; x <= 67; x++) punch_door(m, x, 20, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 96);
    punch_door(m, 46, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 96);
    punch_door(m, 82, 14, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 96);
    for (int x = 50; x <= 78; x += 6) {
        if (x >= 59 && x <= 68) continue;
        punch_window(m, x, 20, TEX_LIMESTONE, TEX_LIMESTONE_WIN, TEX_WOOD_FLOOR, 96);
    }

    /* Citadel Courtyard sandbag bunkers, flags, lamps & fuel drums */
    for (int x = 52; x <= 56; x++) place_cover(m, x, 28, TEX_SANDBAG, 13);
    for (int x = 71; x <= 75; x++) place_cover(m, x, 28, TEX_SANDBAG, 13);
    for (int x = 60; x <= 67; x += 2) place_cover(m, x, 24, TEX_SANDBAG, 13);
    add_prop(m, 63.5f, 26.5f, PROP_FLAG_POL, 1.0f);
    add_prop(m, 51.5f, 25.5f, PROP_BARREL, 1.0f);
    add_prop(m, 76.5f, 25.5f, PROP_BARREL, 1.0f);
    add_prop(m, 38.5f, 28.5f, PROP_TREE, 1.2f);
    add_prop(m, 89.5f, 28.5f, PROP_TREE, 1.2f);
    add_prop(m, 55.5f, 32.5f, PROP_LAMP, 1.0f);
    add_prop(m, 72.5f, 32.5f, PROP_LAMP, 1.0f);
    add_chest_spawn(m, 63.5f, 14.5f);  /* Inside Grand Citadel Command Hall! */
    add_chest_spawn(m, 20.5f, 30.5f);  /* West Citadel Rampart! */
    add_chest_spawn(m, 108.5f, 30.5f); /* East Citadel Rampart! */
    add_chest_spawn(m, 35.5f, 14.5f);  /* NW Citadel Courtyard */
    add_chest_spawn(m, 92.5f, 14.5f);  /* NE Citadel Courtyard */

    /* Extra Tactical Cover & Scattered Loot Chests for Battle Royale / TDM */
    add_chest_spawn(m, 63.5f, 95.5f);  /* South Avenue Staging */
    add_chest_spawn(m, 48.5f, 44.5f);  /* Foundry-Citadel Pass */
    add_chest_spawn(m, 78.5f, 42.5f);  /* Old Town-Citadel Pass */
    add_chest_spawn(m, 6.5f,  44.5f);  /* Far West Flank */
    add_chest_spawn(m, 121.5f, 44.5f); /* Far East Flank */
    add_chest_spawn(m, 31.5f, 86.5f);  /* Airfield-Rail Bridge */
    add_chest_spawn(m, 63.5f, 118.5f); /* South HQ Bunker */

    /* Extra fortification cover if fortification level >= 2 */
    if (fortification >= 2) {
        for (int x = 44; x <= 48; x++) place_cover(m, x, 64, TEX_SANDBAG, 13);
        for (int x = 79; x <= 83; x++) place_cover(m, x, 64, TEX_SANDBAG, 13);
        place_cover(m, 29, 42, TEX_BARRICADE, 14);
        place_cover(m, 99, 42, TEX_BARRICADE, 14);
    }

    /* Scattered atmospheric rubble piles & lamps */
    const float deco_lamps[6][2] = {
        {55.5f, 92.5f}, {72.5f, 92.5f}, {55.5f, 108.5f}, {72.5f, 108.5f}, {44.5f, 70.5f}, {82.5f, 52.5f}
    };
    for (int i = 0; i < 6; i++) add_prop(m, deco_lamps[i][0], deco_lamps[i][1], PROP_LAMP, 1.0f);

    /* =========================================================================
       3 MAJOR OBJECTIVES (CONQUEST), SPAWN POINTS, AMBIENT OCCLUSION & FLOWS
       ========================================================================= */
    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "AIRFIELD & RIDGE");
    m->objectives[0].x = 63.5f; m->objectives[0].y = 94.5f; m->objectives[0].radius = 12.0f;
    m->objectives[0].capture = -0.6f; m->objectives[0].owner = SIDE_DEFENDER;

    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "IRON VIADUCT");
    m->objectives[1].x = 63.5f; m->objectives[1].y = 63.5f; m->objectives[1].radius = 13.0f;
    m->objectives[1].capture = -1.0f; m->objectives[1].owner = SIDE_DEFENDER;

    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "CITADEL FORTRESS");
    m->objectives[2].x = 63.5f; m->objectives[2].y = 26.5f; m->objectives[2].radius = 13.0f;
    m->objectives[2].capture = -1.0f; m->objectives[2].owner = SIDE_DEFENDER;

    /* Attacker & Defender reinforcement spawns spread across South & North lanes */
    const Vec2 atk_s[6] = {
        {63.5f, 118.5f}, {46.5f, 116.5f}, {80.5f, 116.5f},
        {23.5f, 116.5f}, {102.5f, 116.5f}, {63.5f, 112.5f}
    };
    const Vec2 def_s[6] = {
        {63.5f, 14.5f}, {36.5f, 16.5f}, {91.5f, 16.5f},
        {20.5f, 26.5f}, {108.5f, 26.5f}, {63.5f, 22.5f}
    };
    m->attacker_spawn_count = 6;
    m->defender_spawn_count = 6;
    for (int i = 0; i < 6; i++) {
        m->attacker_spawns[i] = atk_s[i];
        m->defender_spawns[i] = def_s[i];
    }

    /* Bake ambient occlusion & collect AI cover positions */
    m->cover_tile_count = 0;
    for (int y = 3; y < MAP_H - 3; y++) {
        for (int x = 3; x < MAP_W - 3; x++) {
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
            int lit = (c->flags & CELL_FLAG_INDOOR) ? 168 : (242 - solid_nb * 10);
            if (c->floor_h_q > 0) lit += 12; /* Elevated sunlit balconies/bridges pop crisply! */
            c->light = (uint8_t)fl_clampi(lit, 112, 255);
            if (c->kind == CELL_OPEN && near_cover) {
                c->flags |= CELL_FLAG_COVER_SPOT;
                if (m->cover_tile_count < 3072) {
                    m->cover_tiles[m->cover_tile_count++] = (uint16_t)(y * MAP_W + x);
                }
            }
        }
    }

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

    uint16_t queue[MAP_CELLS];
    int head = 0, tail = 0;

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
        int cur_fh = (int)m->cells[cur].floor_h_q;
        uint16_t nd = (uint16_t)(dist[cur] + 1);
        for (int d = 0; d < 4; d++) {
            int xx = cx + nx[d];
            int yy = cy + ny[d];
            if (!map_is_walkable(m, xx, yy)) continue;
            int ni = yy * MAP_W + xx;
            int nb_fh = (int)m->cells[ni].floor_h_q;
            if (abs(nb_fh - cur_fh) > 10) continue; /* steep sheer ledge: take the ramp! */
            if (dist[ni] > nd) {
                dist[ni] = nd;
                queue[tail++] = (uint16_t)ni;
            }
        }
    }

    for (int y = 1; y < MAP_H - 1; y++) {
        for (int x = 1; x < MAP_W - 1; x++) {
            int ci = y * MAP_W + x;
            uint16_t best = dist[ci];
            if (best == 0xFFFFu) continue;
            int cur_fh = (int)m->cells[ci].floor_h_q;
            int bx = 0, by = 0;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    if (dx != 0 && dy != 0) {
                        if (!map_is_walkable(m, x + dx, y) || !map_is_walkable(m, x, y + dy))
                            continue;
                    }
                    int ni = (y + dy) * MAP_W + (x + dx);
                    if (abs((int)m->cells[ni].floor_h_q - cur_fh) > 10) continue;
                    uint16_t dval = dist[ni];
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
            bool passable = false;
            if (map_in_bounds(tx, ty)) {
                const MapCell *mc = &m->cells[ty * MAP_W + tx];
                if (mc->kind == CELL_OPEN || mc->kind == CELL_DOORWAY) {
                    /* Walkable if floor step is within climbable ramp height (<= 0.34 above feet)! */
                    if (map_floor_height(mc) <= jump_z + 0.34f) passable = true;
                } else if (mc->kind == CELL_LOW_COVER && jump_z >= map_cell_height(mc) - 0.16f) {
                    passable = true; /* Vault cleanly onto/over sandbag or barricade! */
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
    for (int iter = 0; iter < 160; iter++) {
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
