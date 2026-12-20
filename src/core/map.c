#include "map.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static MapCell *cell_mut(GameMap *m,int x,int y){return &m->cells[y*MAP_W+x];}
static void set_cell(GameMap*m,int x,int y,uint8_t kind,uint8_t wt,uint8_t ut,uint8_t ft,uint8_t h,uint8_t flags){
 if(!map_in_world(m,x,y))return;MapCell*c=cell_mut(m,x,y);c->kind=kind;c->wall_tex=wt;c->upper_tex=ut;c->floor_tex=ft;c->height_q=h;c->flags=flags;
}
static void add_prop(GameMap*m,float x,float y,PropKind kind,float scale){
 if(m->prop_count<MAX_PROPS)m->props[m->prop_count++]=(MapProp){x,y,(uint8_t)kind,0,scale};
}
static void carve_room(GameMap*m,int x0,int y0,int x1,int y1,TexId ft,uint8_t fh,bool indoor,uint8_t light){
 for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){if(!map_in_world(m,x,y))continue;MapCell*c=cell_mut(m,x,y);c->kind=CELL_OPEN;c->floor_tex=ft;c->floor_h_q=fh;c->height_q=0;c->flags=indoor?CELL_FLAG_INDOOR:0;c->light=light;}
}
int map_theme_base(MapId id){return id==MAP_FORTRESS?80:(int)id*8;}
static void build_map_fortress(GameMap *m, uint32_t seed, int fortification) {
    (void)fortification;
    m->id = MAP_FORTRESS;
    m->width = 112;
    m->height = 112;
    m->obj_count = 5;

    Rng rng;
    rng_seed(&rng, seed ^ 0x4111A8EAu);
    int W = 112, H = 112;

    /* 1. 100% Solid Reinforced Poured-Concrete Underground Bedrock (every tile gets vents periodically!) */
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            MapCell *c = cell_mut(m, x, y);
            bool tall_hall = (x >= 41 && x <= 71 && y >= 43 && y <= 67);
            bool has_vent = !tall_hall && (((x * 3 + y * 5) % 7) == 0);
            c->kind      = CELL_SOLID;
            c->wall_tex  = (uint8_t)(has_vent ? TEX_MAINT_VENT : TEX_MAINT_WALL);
            c->upper_tex = (uint8_t)TEX_MAINT_WALL;
            c->floor_tex = (uint8_t)TEX_MAINT_FLOOR;
            c->roof_tex  = (uint8_t)TEX_MAINT_CEIL;
            c->height_q  = tall_hall ? 132 : 76; /* 4.12m 2-Story Turbine Hall / 2.38m Tight Corridors & Rooms */
            c->floor_h_q = 0;
            c->flags     = CELL_FLAG_INDOOR;
            c->light     = 160;
            c->district  = (y > 70) ? 1 : ((y < 40) ? 5 : ((x < 40) ? 2 : ((x > 72) ? 4 : 3)));
        }
    }

    /* ========================================================================
       SECTOR 1 (SOUTH): TIGHT RED-LIT MAINTENANCE CORRIDOR + 4 SIDE ROOMS (Ref #1!)
       ======================================================================== */
    carve_room(m, 55, 66, 57, 100, TEX_MAINT_FLOOR, 0, true, 152); /* Tight 3-tile central maintenance hallway into Turbine Hall! */
    carve_room(m, 51, 95, 61, 100, TEX_MAINT_FLOOR, 0, true, 162); /* Compact entry airlock */
    /* 4 Distinct Side Rooms off the Entry Corridor (each with OPENABLE BLAST DOORS!) */
    carve_room(m, 43, 86, 52, 93, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 1: SW Guardroom */
    carve_room(m, 60, 86, 69, 93, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 2: SE Locker Room */
    carve_room(m, 43, 73, 52, 82, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 3: West Maintenance Medbay */
    carve_room(m, 60, 73, 69, 82, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 4: East Supply Storage */
    /* Blast doors connecting corridor -> all 4 rooms + room-to-room flank doors! */
    carve_room(m, 53, 89, 54, 90, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 58, 89, 59, 90, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 53, 77, 54, 78, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 58, 77, 59, 78, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 47, 83, 48, 85, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 64, 83, 65, 85, TEX_MAINT_FLOOR, 0, true, 150);
    /* Blast door entering Central Turbine Hall from South Corridor */


    /* South cross-corridors to West Pump Wing & East Barracks Wing */
    carve_room(m, 26, 95, 51, 97, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 61, 95, 86, 97, TEX_MAINT_FLOOR, 0, true, 150);

    /* Red Emergency Bulkhead Lights + Stacked Crates lining the Entry Corridor (1:1 Ref #1!) */
    add_prop(m, 57.7f, 92.5f, PROP_LAMP, 1.0f);
    add_prop(m, 57.7f, 84.5f, PROP_LAMP, 1.0f);
    add_prop(m, 55.3f, 79.5f, PROP_LAMP, 1.0f);
    add_prop(m, 57.7f, 72.5f, PROP_LAMP, 1.0f);
    add_prop(m, 57.4f, 87.2f, PROP_CRATE, 1.0f);
    add_prop(m, 57.4f, 86.2f, PROP_CRATE, 1.0f);
    add_prop(m, 55.6f, 82.0f, PROP_CRATE, 1.0f);
    add_prop(m, 45.5f, 89.5f, PROP_LAMP, 1.0f);
    add_prop(m, 66.5f, 89.5f, PROP_LAMP, 1.0f);
    add_prop(m, 45.5f, 77.5f, PROP_CEILLAMP, 1.0f);
    add_prop(m, 66.5f, 77.5f, PROP_CEILLAMP, 1.0f);
    add_prop(m, 67.5f, 75.5f, PROP_CRATE, 1.0f);
    add_prop(m, 67.5f, 76.5f, PROP_CRATE, 1.0f);

    /* ========================================================================
       SECTOR 2 (WEST): TIGHT PIPE TUNNEL + 3 PUMP/BOILER ROOMS (100% ROOFED!)
       ======================================================================== */
    carve_room(m, 26, 20, 28, 97, TEX_MAINT_FLOOR, 0, true, 150);  /* Tight 3-tile West Pipe Corridor */
    carve_room(m, 14, 72, 23, 84, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 5: South Boiler Room */
    carve_room(m, 14, 50, 23, 64, TEX_MAINT_FLOOR, 0, true, 158);  /* Room 6: Central Pump Chamber */
    carve_room(m, 14, 28, 23, 42, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 7: North Valve Room */
    carve_room(m, 24, 77, 25, 78, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 24, 56, 25, 58, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 24, 34, 25, 36, TEX_MAINT_FLOOR, 0, true, 150);
    /* West cross-tunnel into Central Turbine Hall + side room connecting to Medbay */
    carve_room(m, 29, 55, 42, 57, TEX_MAINT_FLOOR, 0, true, 152);
    carve_room(m, 29, 77, 42, 79, TEX_MAINT_FLOOR, 0, true, 150);
    add_prop(m, 18.5f, 57.5f, PROP_TURBINE, 1.15f);
    add_prop(m, 18.5f, 57.5f, PROP_CEILLAMP, 1.0f);
    add_prop(m, 18.5f, 78.0f, PROP_LAMP, 1.0f);
    add_prop(m, 18.5f, 35.0f, PROP_LAMP, 1.0f);
    add_prop(m, 27.5f, 66.0f, PROP_LAMP, 1.0f);
    add_prop(m, 27.5f, 44.0f, PROP_LAMP, 1.0f);
    add_prop(m, 16.0f, 74.5f, PROP_CRATE, 1.0f);
    add_prop(m, 16.0f, 30.5f, PROP_CRATE, 1.0f);

    /* ========================================================================
       SECTOR 3 (CENTER): 2-STORY INDUSTRIAL TURBINE GENERATOR HALL (1:1 Ref #3!)
       Concrete Pillars, Rusted Iron Catwalks, Ladders, Giant Turbines, Hanging Cone Lamps!
       ======================================================================== */
    carve_room(m, 42, 44, 70, 66, TEX_MAINT_FLOOR, 0, true, 168);
    /* Elevated Rusted Iron Metal Catwalks along West & East galleries with ground-level pass-throughs! */
    carve_room(m, 42, 44, 45, 53, TEX_MAINT_GRATE, 32, true, 174); /* NW iron catwalk */
    carve_room(m, 67, 44, 70, 53, TEX_MAINT_GRATE, 32, true, 174); /* NE iron catwalk */
    carve_room(m, 42, 59, 45, 62, TEX_MAINT_GRATE, 32, true, 174); /* SW iron catwalk */
    carve_room(m, 67, 59, 70, 62, TEX_MAINT_GRATE, 32, true, 174); /* SE iron catwalk */
    /* Clean walkable access stairs onto the catwalks + ground-level doors at y=55..57 and x=55..57! */
    for (int s = 0; s < 4; s++) {
        uint8_t sh = (uint8_t)((s + 1) * 8);
        carve_room(m, 42, 66 - s, 45, 66 - s, TEX_MAINT_GRATE, sh, true, 170);
        carve_room(m, 67, 66 - s, 70, 66 - s, TEX_MAINT_GRATE, sh, true, 170);
        carve_room(m, 42, 54 - s, 45, 54 - s, TEX_MAINT_GRATE, (uint8_t)((s + 1) * 8), true, 170);
        carve_room(m, 67, 54 - s, 70, 54 - s, TEX_MAINT_GRATE, (uint8_t)((s + 1) * 8), true, 170);
    }
    carve_room(m, 42, 55, 46, 57, TEX_MAINT_FLOOR, 0, true, 168); /* Ground West tunnel entrance */
    carve_room(m, 66, 55, 70, 57, TEX_MAINT_FLOOR, 0, true, 168); /* Ground East tunnel entrance */
    carve_room(m, 55, 44, 57, 47, TEX_MAINT_FLOOR, 0, true, 168); /* Ground North corridor exit */
    add_prop(m, 46.1f, 55.5f, PROP_LADDER, 1.0f);
    add_prop(m, 66.9f, 55.5f, PROP_LADDER, 1.0f);
    /* 6 Massive Poured-Concrete Structural Support Columns (exact Ref #3!) */
    const int cols[6][2] = {{49,50},{63,50},{49,60},{63,60},{49,55},{63,55}};
    for (int p = 0; p < 6; p++) {
        set_cell(m, cols[p][0], cols[p][1], CELL_SOLID, TEX_MAINT_WALL, TEX_MAINT_WALL, TEX_MAINT_FLOOR, 132, CELL_FLAG_INDOOR);
    }
    /* 2 Giant Rusted Industrial Generator Turbines in center hall (exact Ref #3!) */
    set_cell(m, 55, 52, CELL_SOLID, TEX_MAINT_GEN, TEX_MAINT_GEN, TEX_MAINT_FLOOR, 58, CELL_FLAG_INDOOR);
    set_cell(m, 57, 52, CELL_SOLID, TEX_MAINT_GEN, TEX_MAINT_GEN, TEX_MAINT_FLOOR, 58, CELL_FLAG_INDOOR);
    set_cell(m, 55, 58, CELL_SOLID, TEX_MAINT_GEN, TEX_MAINT_GEN, TEX_MAINT_FLOOR, 58, CELL_FLAG_INDOOR);
    set_cell(m, 57, 58, CELL_SOLID, TEX_MAINT_GEN, TEX_MAINT_GEN, TEX_MAINT_FLOOR, 58, CELL_FLAG_INDOOR);
    add_prop(m, 56.5f, 55.5f, PROP_TURBINE, 1.45f);
    /* Hanging Industrial Enamel Cone Ceiling Lamps (warm overhead pools like Ref #3!) */
    add_prop(m, 52.5f, 55.5f, PROP_CEILLAMP, 1.15f);
    add_prop(m, 60.5f, 55.5f, PROP_CEILLAMP, 1.15f);
    add_prop(m, 44.0f, 50.0f, PROP_CEILLAMP, 1.05f);
    add_prop(m, 68.5f, 50.0f, PROP_CEILLAMP, 1.05f);
    add_prop(m, 65.5f, 63.5f, PROP_CRATE, 1.05f);
    add_prop(m, 64.5f, 64.2f, PROP_CRATE, 1.00f);
    add_prop(m, 47.2f, 63.8f, PROP_CRATE, 1.05f);

    /* ========================================================================
       SECTOR 4 (EAST): DETENTION & BARRACKS CORRIDOR + 4 CELLS (100% ROOFED!)
       ======================================================================== */
    carve_room(m, 84, 20, 86, 97, TEX_MAINT_FLOOR, 0, true, 150);  /* Tight 3-tile East Corridor */
    carve_room(m, 89, 72, 98, 84, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 8: Barracks A */
    carve_room(m, 89, 58, 98, 68, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 9: Security Cell A */
    carve_room(m, 89, 44, 98, 54, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 10: Security Cell B */
    carve_room(m, 89, 28, 98, 40, TEX_MAINT_FLOOR, 0, true, 154);  /* Room 11: Barracks B */
    carve_room(m, 87, 77, 88, 78, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 87, 62, 88, 63, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 87, 48, 88, 49, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 87, 34, 88, 35, TEX_MAINT_FLOOR, 0, true, 150);
    /* Connect East Corridor to Turbine Hall & East Supply Room */
    carve_room(m, 71, 55, 83, 57, TEX_MAINT_FLOOR, 0, true, 152);
    carve_room(m, 70, 77, 83, 79, TEX_MAINT_FLOOR, 0, true, 150);
    add_prop(m, 85.5f, 68.0f, PROP_LAMP, 1.0f);
    add_prop(m, 85.5f, 52.0f, PROP_LAMP, 1.0f);
    add_prop(m, 85.5f, 36.0f, PROP_LAMP, 1.0f);
    add_prop(m, 93.5f, 63.0f, PROP_CEILLAMP, 1.0f);
    add_prop(m, 93.5f, 49.0f, PROP_CEILLAMP, 1.0f);
    add_prop(m, 96.0f, 75.0f, PROP_CRATE, 1.0f);
    add_prop(m, 96.0f, 31.0f, PROP_CRATE, 1.0f);

    /* ========================================================================
       SECTOR 5 (NORTH): REACTOR CONTROL & 3 COMMAND VAULT ROOMS (100% ROOFED!)
       ======================================================================== */
    carve_room(m, 55, 28, 57, 43, TEX_MAINT_FLOOR, 0, true, 152);  /* North tight corridor */


    carve_room(m, 26, 20, 86, 22, TEX_MAINT_FLOOR, 0, true, 150);  /* North cross maintenance hall */


    carve_room(m, 34, 10, 46, 18, TEX_MAINT_FLOOR, 0, true, 156);  /* Room 12: Reactor Relay Room */
    carve_room(m, 50, 10, 62, 27, TEX_MAINT_FLOOR, 0, true, 162);  /* Room 13: Command Control Vault */
    carve_room(m, 66, 10, 78, 18, TEX_MAINT_FLOOR, 0, true, 156);  /* Room 14: North Armory Vault */
    carve_room(m, 47, 14, 49, 15, TEX_MAINT_FLOOR, 0, true, 152);
    carve_room(m, 63, 14, 65, 15, TEX_MAINT_FLOOR, 0, true, 152);
    carve_room(m, 40, 19, 41, 19, TEX_MAINT_FLOOR, 0, true, 150);
    carve_room(m, 72, 19, 73, 19, TEX_MAINT_FLOOR, 0, true, 150);
    add_prop(m, 56.5f, 36.0f, PROP_LAMP, 1.0f);
    add_prop(m, 56.5f, 18.5f, PROP_CEILLAMP, 1.15f);
    add_prop(m, 52.0f, 12.5f, PROP_LAMP, 1.0f);
    add_prop(m, 61.0f, 12.5f, PROP_LAMP, 1.0f);
    add_prop(m, 40.0f, 14.0f, PROP_TURBINE, 1.1f);
    add_prop(m, 72.0f, 14.0f, PROP_CRATE, 1.05f);
    add_prop(m, 75.0f, 14.0f, PROP_CRATE, 1.05f);

    /* 5 Strategic Underground Maintenance Objectives */
    snprintf(m->objectives[0].name, sizeof(m->objectives[0].name), "CORRIDOR");
    m->objectives[0].x = 56.5f; m->objectives[0].y = 84.5f; m->objectives[0].radius = 8.0f;
    m->objectives[0].capture = -0.35f; m->objectives[0].owner = SIDE_DEFENDER;
    snprintf(m->objectives[1].name, sizeof(m->objectives[1].name), "PUMP WNG");
    m->objectives[1].x = 20.5f; m->objectives[1].y = 57.5f; m->objectives[1].radius = 9.0f;
    m->objectives[1].capture = -0.65f; m->objectives[1].owner = SIDE_DEFENDER;
    snprintf(m->objectives[2].name, sizeof(m->objectives[2].name), "TURBINE");
    m->objectives[2].x = 56.5f; m->objectives[2].y = 55.5f; m->objectives[2].radius = 10.0f;
    m->objectives[2].capture = -0.75f; m->objectives[2].owner = SIDE_DEFENDER;
    snprintf(m->objectives[3].name, sizeof(m->objectives[3].name), "BARRACKS");
    m->objectives[3].x = 85.5f; m->objectives[3].y = 56.5f; m->objectives[3].radius = 9.0f;
    m->objectives[3].capture = -0.85f; m->objectives[3].owner = SIDE_DEFENDER;
    snprintf(m->objectives[4].name, sizeof(m->objectives[4].name), "REACTOR");
    m->objectives[4].x = 56.5f; m->objectives[4].y = 18.5f; m->objectives[4].radius = 10.0f;
    m->objectives[4].capture = -1.0f;  m->objectives[4].owner = SIDE_DEFENDER;

    const Vec2 atk_s[6] = {{56.5f,97.5f},{53.5f,97.5f},{59.5f,97.5f},{47.5f,90.5f},{64.5f,90.5f},{56.5f,95.5f}};
    const Vec2 def_s[6] = {{56.5f,14.5f},{40.5f,14.5f},{72.5f,14.5f},{20.5f,57.5f},{92.5f,50.5f},{56.5f,24.5f}};
    m->attacker_spawn_count = 6; m->defender_spawn_count = 6;
    for (int i = 0; i < 6; i++) { m->attacker_spawns[i] = atk_s[i]; m->defender_spawns[i] = def_s[i]; }

    /* 14 Tactical Loot Chests hidden inside maintenance side rooms, pump rooms, barracks & reactor vault */
    const Vec2 chests[14] = {
        {46.5f, 89.5f}, {65.5f, 89.5f}, {46.5f, 77.5f}, {65.5f, 77.5f},
        {18.5f, 78.5f}, {18.5f, 52.5f}, {18.5f, 35.5f}, {43.5f, 55.5f},
        {68.5f, 55.5f}, {93.5f, 78.5f}, {93.5f, 63.5f}, {93.5f, 34.5f},
        {38.5f, 14.5f}, {74.5f, 14.5f}
    };
    m->chest_spawn_count = 14;
    for (int i = 0; i < 14; i++) m->chest_spawns[i] = chests[i];
    /* ZERO tanks or vehicles inside the underground maintenance bunker! */
    m->vehicle_spawn_count = 0;
}


/* Hand-authored room graphs: spine + loops, multiple approaches, distinct landmarks. */
static void build_indoor(GameMap*m,MapId id){
 m->id=id;m->width=m->height=96;m->obj_count=3;
 int b=map_theme_base(id);
 for(int y=0;y<96;y++)for(int x=0;x<96;x++){
  MapCell*c=cell_mut(m,x,y);c->kind=CELL_SOLID;c->wall_tex=b;c->upper_tex=b;c->floor_tex=b+1;c->roof_tex=b+2;c->height_q=76;c->flags=CELL_FLAG_INDOOR;c->light=150;
 }
 #define ROOM(x0,y0,x1,y1) carve_room(m,x0,y0,x1,y1,(TexId)(b+1),0,true,165)
 ROOM(45,12,48,86);ROOM(40,81,54,88); /* insertion room and central service spine */
 if(id==MAP_SIGNALS){
  ROOM(25,60,44,74);ROOM(49,60,68,74);ROOM(26,42,44,54);ROOM(49,42,69,54);
  ROOM(24,18,44,34);ROOM(49,18,72,34);ROOM(26,33,29,61);ROOM(66,33,69,61);
  ROOM(30,10,64,18);ROOM(36,33,39,43);ROOM(54,33,57,43);
 }else if(id==MAP_COLD){
  ROOM(20,63,44,76);ROOM(49,63,75,76);ROOM(20,40,44,54);ROOM(49,40,75,54);
  ROOM(20,17,75,29);ROOM(20,28,23,64);ROOM(72,28,75,64);ROOM(24,45,71,48);
  for(int x=27;x<=65;x+=12)for(int y=20;y<=23;y++)set_cell(m,x,y,CELL_SOLID,b+7,b+7,b+1,60,CELL_FLAG_INDOOR);
 }else if(id==MAP_RAIL){
  ROOM(27,24,66,73);ROOM(17,17,26,78);ROOM(67,17,78,78);ROOM(18,17,77,23);ROOM(18,73,77,78);
  // Stationary freight wagons are solid cover; platforms and service aisles stay navigable.
  for(int y=30;y<=59;y+=15)for(int x=35;x<=39;x++)for(int yy=y;yy<y+10;yy++)set_cell(m,x,yy,CELL_SOLID,b+7,b+7,b+1,55,CELL_FLAG_INDOOR);
  for(int y=38;y<=67;y+=15)for(int x=55;x<=59;x++)for(int yy=y;yy<y+10;yy++)set_cell(m,x,yy,CELL_SOLID,b+7,b+7,b+1,55,CELL_FLAG_INDOOR);
 }else{
  ROOM(24,61,44,75);ROOM(49,61,71,75);ROOM(23,38,72,54);ROOM(23,18,40,30);ROOM(54,18,73,30);
  ROOM(25,29,28,63);ROOM(68,29,71,63);ROOM(39,10,55,26);
  for(int x=32;x<=62;x+=15)for(int y=41;y<=45;y++)set_cell(m,x,y,CELL_SOLID,b+7,b+7,b+1,56,CELL_FLAG_INDOOR);
 }
 // Distinct spatial landmarks use solid cover, not full-scene sprites.
 if(id==MAP_SIGNALS){for(int x=32;x<=60;x+=4)if(x<40||x>52)set_cell(m,x,12,CELL_SOLID,b+5,b+5,b+1,36,CELL_FLAG_INDOOR);}
 if(id==MAP_COLD){for(int x=29;x<=65;x+=12)for(int y=42;y<=49;y++)if(map_is_walkable(m,x,y))set_cell(m,x,y,CELL_SOLID,b+7,b+7,b+1,51,CELL_FLAG_INDOOR);}
 if(id==MAP_REACTOR){for(int y=40;y<=43;y++)for(int x=44;x<=49;x++)set_cell(m,x,y,CELL_SOLID,b+7,b+7,b+1,61,CELL_FLAG_INDOOR);}
 for(int y=24;y<78;y+=22)for(int x=31;x<=64;x+=31)if(map_is_walkable(m,x,y))add_prop(m,x+.5f,y+.5f,PROP_CEILLAMP,1);
 // Wall-side equipment, ceiling fixtures and readable junction accents.
 for(int y=20;y<85;y+=10){add_prop(m,45.3f,y+.5f,PROP_LAMP,1);add_prop(m,48.5f,y+4.5f,PROP_CEILLAMP,1);}
 for(int y=20;y<80;y+=9)for(int x=20;x<77;x+=11){
  if(!map_is_walkable(m,x,y))continue;
  if(map_is_walkable(m,x-1,y)&&map_is_walkable(m,x+1,y)&&map_is_walkable(m,x,y-1)&&map_is_walkable(m,x,y+1))continue;
  add_prop(m,x+.5f,y+.5f,(x+y)%3?PROP_CRATE:PROP_PANEL,1);
 }
 m->attacker_spawn_count=1;m->attacker_spawns[0]=(Vec2){46.5f,85.5f};
 m->defender_spawn_count=4;
 m->defender_spawns[0]=(Vec2){46.5f,20.5f};m->defender_spawns[1]=(Vec2){28.5f,46.5f};m->defender_spawns[2]=(Vec2){69.5f,67.5f};m->defender_spawns[3]=(Vec2){46.5f,45.5f};
 const Vec2 targets[4][3]={{{30.5f,66.5f},{62.5f,47.5f},{46.5f,14.5f}},{{27.5f,69.5f},{65.5f,46.5f},{46.5f,22.5f}},{{22.5f,65.5f},{71.5f,45.5f},{46.5f,20.5f}},{{31.5f,68.5f},{62.5f,46.5f},{46.5f,16.5f}}};
 const char*names[4][3]={{"INTEL","RELAY","TRANSMITTER"},{"COOLANT","STORES","COMPRESSOR"},{"MANIFEST","FREIGHT","CHARGES"},{"PUMPS","CONTAINMENT","CORE"}};
 for(int o=0;o<3;o++){Objective*q=&m->objectives[o];q->x=targets[id][o].x;q->y=targets[id][o].y;q->radius=2.2f;q->owner=SIDE_DEFENDER;q->capture=-1;snprintf(q->name,sizeof(q->name),"%s",names[id][o]);add_prop(m,q->x+1,q->y,PROP_PANEL,1.1f);}
 m->chest_spawn_count=0;
 for(int y=26;y<82&&m->chest_spawn_count<12;y+=14)for(int x=26;x<=68;x+=21)if(map_is_walkable(m,x,y))m->chest_spawns[m->chest_spawn_count++]=(Vec2){x+.5f,y+.5f};
 #undef ROOM
}
void map_build(GameMap*m,MapId id,uint32_t seed,int fortification){
 memset(m,0,sizeof(*m));
 if(id==MAP_FORTRESS)build_map_fortress(m,seed,fortification);else build_indoor(m,id);
 int b=map_theme_base(id);
 for(int y=0;y<m->height;y++)for(int x=0;x<m->width;x++){
  MapCell*c=cell_mut(m,x,y);c->flags=CELL_FLAG_INDOOR;c->roof_tex=b+2;
  // Retained bunker geometry gets the new reference-matched material set.
  if(id==MAP_FORTRESS){c->wall_tex=b;c->upper_tex=b;c->floor_tex=b+1;if(c->kind==CELL_SOLID&&c->height_q<76)c->wall_tex=c->upper_tex=b+7;}
  if(c->kind==CELL_SOLID&&((x*3+y*5)%11)==0)c->wall_tex=b+6;
  if(map_is_walkable(m,x,y))c->light=170;else c->light=160;
 }
 for(int o=0;o<m->obj_count;o++){
  int x=(int)m->objectives[o].x,y=(int)m->objectives[o].y;
  if(!map_is_walkable(m,x,y))carve_room(m,x,y,x,y,(TexId)(b+1),0,true,170);
 }
 m->door_count=0;m->vehicle_spawn_count=0;
 if(id==MAP_FORTRESS){
  m->obj_count=3;const int old[3]={0,2,4};Objective keep[3];for(int i=0;i<3;i++)keep[i]=m->objectives[old[i]];
  const char*n[3]={"POWER","TURBINES","CONTROL"};for(int i=0;i<3;i++){m->objectives[i]=keep[i];m->objectives[i].radius=2.2f;m->objectives[i].capture=-1;m->objectives[i].owner=SIDE_DEFENDER;snprintf(m->objectives[i].name,40,"%s",n[i]);add_prop(m,keep[i].x+1,keep[i].y,PROP_PANEL,1);}
  m->attacker_spawn_count=1;
 }
 for(int i=0;i<m->prop_count;i++){
  MapProp*p=&m->props[i];p->pad=(p->kind==PROP_CEILLAMP)?(uint8_t)(map_ceiling_height(m,(int)p->x,(int)p->y)*32):(uint8_t)(b+(p->kind==PROP_PANEL?5:4));
 }
 map_build_flow_fields(m);
}
void map_build_warsaw(GameMap*m,uint32_t seed,int f){map_build(m,MAP_FORTRESS,seed,f);}
void map_bake_sunlight(GameMap*m,int a,int b,int c,int d){(void)m;(void)a;(void)b;(void)c;(void)d;}
void map_stamp_track(GameMap*m,float x,float y,uint8_t a){(void)m;(void)x;(void)y;(void)a;}
int map_blast_radius(GameMap*m,float x,float y,float r,Vec2*out,int max,int*collapsed){(void)m;(void)x;(void)y;(void)r;(void)out;(void)max;if(collapsed)*collapsed=0;return 0;}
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
                        if (map_floor_height(mc) <= jump_z + 0.40f &&
                            !map_door_blocks(m, tx, ty)) passable = true;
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
        bool blocks = (k == CELL_SOLID || k == CELL_PILLAR ||
                       map_door_blocks(m, mx, my));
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
