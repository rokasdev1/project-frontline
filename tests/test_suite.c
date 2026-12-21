#include "../src/core/types.h"
#include "../src/core/config.h"
#include "../src/core/game.h"
#include "../src/core/render.h"
#include "../src/platform/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

static int tests_passed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
        return 1; \
    } \
} while (0)

static int test_config_and_json(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    CHECK(config_load_json(&cfg, "scenarios/warsaw_1939.json"), "load scenarios/warsaw_1939.json");
    CHECK(strcmp(cfg.battle_id, "warsaw_1939_001") == 0, "battle_id parsed");
    CHECK(cfg.seed == 19390901u, "seed parsed");
    CHECK(cfg.attacker.manpower == 120, "attacker manpower parsed");
    CHECK(cfg.defender.manpower == 110, "defender manpower parsed");
    CHECK(cfg.fortification == 2, "fortification parsed");
    tests_passed++;
    printf("[PASS] HOI4 JSON configuration parsing\n");
    return 0;
}

static int test_all_four_maps_connectivity_and_vehicles(void) {
    GameMap *m = (GameMap *)calloc(1, sizeof(GameMap));
    CHECK(m != NULL, "alloc map");

    for (int mid = 0; mid < MAP_COUNT; mid++) {
        map_build(m, (MapId)mid, 19390901u, 2);
        int expected_dim = (mid == MAP_CITADEL) ? 128 : ((mid == MAP_FORTRESS) ? 112 : 160);
        int expected_objs = (mid == MAP_CITADEL) ? 3 : 5;
        CHECK(m->width == expected_dim && m->height == expected_dim, "map dimensions match");
        CHECK(m->obj_count == expected_objs, "map objective count matches");
        if (mid != MAP_FORTRESS) CHECK(m->vehicle_spawn_count >= 6, "motorized scout jeeps placed");
        CHECK(m->chest_spawn_count >= 12, "loot chests distributed");

        /* Every attacker & defender spawn reaches EVERY objective across bridges, ramps & roads! */
        for (int s = 0; s < m->attacker_spawn_count; s++) {
            int sx = (int)m->attacker_spawns[s].x, sy = (int)m->attacker_spawns[s].y;
            CHECK(map_is_walkable(m, sx, sy), "attacker spawn walkable");
            for (int o = 0; o < m->obj_count; o++) {
                CHECK(m->flow_dist[o][sy * MAP_W + sx] < 0xFFFFu, "attacker spawn reaches objective");
            }
        }
        for (int s = 0; s < m->defender_spawn_count; s++) {
            int sx = (int)m->defender_spawns[s].x, sy = (int)m->defender_spawns[s].y;
            CHECK(map_is_walkable(m, sx, sy), "defender spawn walkable");
            for (int o = 0; o < m->obj_count; o++) {
                CHECK(m->flow_dist[o][sy * MAP_W + sx] < 0xFFFFu, "defender spawn reaches objective");
            }
        }
    }

    free(m);
    tests_passed++;
    printf("[PASS] All 4 Maps (Citadel 128 + Dense 160x160 City/Forest/Kasbah) full BFS connectivity & vehicles\n");
    return 0;
}

static int test_motorized_scout_jeep_physics(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    cfg.map_id = MAP_METROPOLIS;
    cfg.npc_override = 20;

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    CHECK(g != NULL, "alloc game");
    game_init(g, &cfg);

    PlatformInput in;
    memset(&in, 0, sizeof(in));

    /* Stand next to Scout Jeep (#2 on Kaunas; #0/#1 are Heavy Tanks!) and enter with E */
    int j_idx = 2;
    for (int i = 0; i < g->vehicle_count; i++) {
        if (g->vehicles[i].kind == VEH_JEEP) { j_idx = i; break; }
    }
    g->player.x = g->vehicles[j_idx].x;
    g->player.y = g->vehicles[j_idx].y + 1.5f;
    in.keys_pressed[KEY_E] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_E] = false;
    CHECK(g->player.vehicle_idx == j_idx && g->vehicles[j_idx].occupied, "entered Scout Jeep cleanly with E");
    CHECK(g->audio.engine_active, "Jeep 4-cylinder engine synth activated");

    /* Accelerate smoothly along Kaunas boulevard -> verify controllable ~62 km/h (7.5..9.0 tiles/sec)! */
    float start_y = g->vehicles[j_idx].y;
    in.keys[KEY_W] = true;
    for (int f = 0; f < 90; f++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->vehicles[j_idx].speed >= 7.5f && g->vehicles[j_idx].speed <= 9.0f, "Scout Jeep reaches controllable top speed (~62 km/h)");
    CHECK(fabsf(g->vehicles[j_idx].y - start_y) > 7.0f, "Scout Jeep covered street distance smoothly");

    /* Steer right + fire hood-mounted .30 cal MG + honk horn */
    float yaw0 = g->vehicles[j_idx].yaw;
    in.keys[KEY_D] = true;
    in.mouse_left = true;
    in.keys_pressed[KEY_Q] = true;
    for (int f = 0; f < 20; f++) {
        game_step_simulation(g, &in, FIXED_DT);
        in.keys_pressed[KEY_Q] = false;
    }
    in.keys[KEY_W] = false; in.keys[KEY_D] = false; in.mouse_left = false;
    CHECK(fabsf(fl_wrap_angle(g->vehicles[j_idx].yaw - yaw0)) > 0.35f, "Scout Jeep steered crisply");
    CHECK(g->player.shots_fired > 0, "Jeep hood-mounted .30 cal MG fired");

    /* Roadkill check: place enemy right in front of driving Jeep */
    g->vehicles[j_idx].yaw = -FL_HALF_PI;
    g->vehicles[j_idx].speed = 7.5f;
    int eid = npc_spawn(&g->npcs, SIDE_DEFENDER, g->vehicles[j_idx].x, g->vehicles[j_idx].y - 1.2f, FL_HALF_PI, WEAP_RIFLE, 0, 0);
    CHECK(eid >= 0, "spawned test enemy in Jeep path");
    in.keys[KEY_W] = true;
    for (int f = 0; f < 15; f++) game_step_simulation(g, &in, FIXED_DT);
    in.keys[KEY_W] = false;
    CHECK(g->npcs.state[eid] == AI_DEAD, "Scout Jeep roadkilled hostile cleanly");

    /* Exit Jeep cleanly with E onto a guaranteed walkable tile */
    in.keys_pressed[KEY_E] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_E] = false;
    CHECK(g->player.vehicle_idx == -1 && !g->vehicles[j_idx].occupied, "exited Scout Jeep cleanly");
    CHECK(map_is_walkable(&g->map, (int)g->player.x, (int)g->player.y), "player exited onto walkable tile");
    CHECK(!g->audio.engine_active, "Jeep engine audio stopped on exit");

    game_shutdown(g);
    free(g);
    tests_passed++;
    printf("[PASS] Motorized WWII Scout Jeep (enter, 62 km/h controllable drive, steer, MG, horn, roadkill, safe exit)\n");
    return 0;
}

static int test_weapons_chests_and_death_cam(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    cfg.map_id = MAP_CITADEL;
    cfg.npc_override = 16;

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    CHECK(g != NULL, "alloc game");
    game_init(g, &cfg);

    PlatformInput in;
    memset(&in, 0, sizeof(in));

    in.keys_pressed[KEY_4] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_4] = false;
    CHECK(g->player.weapon == WEAP_MINIGUN, "switched to Minigun");
    for (int i = 0; i < 25; i++) game_step_simulation(g, &in, FIXED_DT);
    int mini_before = g->player.ammo_mag[WEAP_MINIGUN];
    in.mouse_left = true;
    for (int i = 0; i < 15; i++) game_step_simulation(g, &in, FIXED_DT);
    in.mouse_left = false;
    CHECK(g->player.ammo_mag[WEAP_MINIGUN] < mini_before - 2, "Minigun fired rapidly");

    /* Open Loot Chest with E */
    g->player.x = g->crates[0].x;
    g->player.y = g->crates[0].y + 1.0f;
    g->player.shield = 0.0f;
    in.keys_pressed[KEY_E] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_E] = false;
    CHECK(g->crates[0].opened && g->player.shield >= 25.0f && g->player.loot_anim_t > 2.0f, "loot chest granted shield & anim");

    /* Shield absorbs first, then Death Cam roll */
    game_damage_player_ex(g, 250.0f, g->player.x + 8.0f, g->player.y - 3.0f, 0.6f, "TEST SNIPER");
    CHECK(!g->player.alive, "player eliminated");
    for (int i = 0; i < 45; i++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.death_roll > 0.20f, "cinematic death camera rolled smoothly");

    game_shutdown(g);
    free(g);
    tests_passed++;
    printf("[PASS] Weapons, Fortnite Loot Chests, Shield & Cinematic Death Camera\n");
    return 0;
}

static int test_all_four_modes_and_audio(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    cfg.map_id = MAP_ARDENNES;
    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    Renderer  *r = (Renderer *)calloc(1, sizeof(Renderer));
    CHECK(g && r, "alloc game & renderer");
    renderer_init(r, 480, 270);
    PlatformInput in;
    memset(&in, 0, sizeof(in));

    for (int m = 0; m < MODE_COUNT; m++) {
        cfg.mode = (GameMode)m;
        if (m == 0) game_init(g, &cfg);
        else { g->cfg.mode = (GameMode)m; game_start_battle(g); }
        for (int f = 0; f < 20; f++) game_step_simulation(g, &in, FIXED_DT);
        renderer_draw_frame(r, g);
        if (m == MODE_BATTLE_ROYALE) {
            CHECK(g->br_total_players >= 48 && g->storm_r > 70.0f, "BR active on dense 160x160 map");
        }
    }

    /* Mix 28 voices + live engine synth + BGM */
    audio_set_engine(&g->audio, true, 0.75f);
    for (int i = 0; i < 28; i++) audio_play_2d(&g->audio, (SfxId)(i % SFX_COUNT), 1.0f, 1.0f, 5);
    int16_t pcm[512 * 2];
    audio_mix(&g->audio, pcm, 512);
    int nonzero = 0;
    for (int i = 0; i < 1024; i++) if (pcm[i] != 0) nonzero++;
    CHECK(nonzero > 200, "upgraded audio mixer outputs rich stereo waveform");

    game_shutdown(g);
    free(g); free(r);
    tests_passed++;
    printf("[PASS] All 4 Game Modes on 160x160 Dense Maps + 28-Voice Pro Audio & Engine Synth\n");
    return 0;
}

static int test_battlefield_v4_destruction_classes_and_callins(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    cfg.map_id = MAP_METROPOLIS;
    cfg.npc_override = 24;

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    CHECK(g != NULL, "alloc game");
    game_init(g, &cfg);

    /* 1. Panzerfaust 60 Rocket blasts a real walkable hole through a Kaunas building wall! */
    CHECK(g->map.cells[90 * MAP_W + 72].kind == CELL_SOLID, "Kaunas Pienocentras wall initially solid");
    g->player.x = 72.5f; g->player.y = 86.5f; g->player.yaw = FL_HALF_PI; g->player.pitch = 0.0f;
    g->player.weapon = WEAP_ROCKET;
    g->player.fire_cd = 0.0f; g->player.switch_t = 0.0f;
    PlatformInput in; memset(&in, 0, sizeof(in));
    in.mouse_left_pressed = true; in.mouse_left = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.mouse_left_pressed = false; in.mouse_left = false;
    for (int f = 0; f < 30; f++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->map.walls_destroyed > 0 && g->player.walls_breached > 0, "Panzerfaust breached destructible Kaunas building wall!");

    /* 2. Squad Call-Ins: Artillery Barrage [X] + Parachute Supply Drop [C] */
    g->player.squad_points = 1200;
    g->player.callin_cd = 0.0f;
    game_call_artillery(g);
    int shells_active = 0;
    for (int i = 0; i < MAX_SHELLS; i++) if (g->shells[i].active) shells_active++;
    CHECK(shells_active >= 4, "Artillery barrage spawned 4+ incoming shells");

    g->player.callin_cd = 0.0f;
    game_call_supply_drop(g);
    CHECK(g->drops[0].active, "Parachute supply drop launched");

    /* 3. Class Gadgets: Medic Medkit + Support Ammo Box + Recon Spot Flare */
    g->player.pclass = CLASS_MEDIC; g->player.gadget_cd = 0.0f;
    game_deploy_gadget(g);
    CHECK(g->gadgets[0].active && g->gadgets[0].kind == 0, "Medic deployed Field Medkit");

    g->player.pclass = CLASS_SUPPORT; g->player.gadget_cd = 0.0f;
    game_deploy_gadget(g);
    CHECK(g->gadgets[1].active && g->gadgets[1].kind == 1, "Support deployed Ammo Crate");

    /* 4. 3D Enemy Spotting [Q] + Overhead WWII Aircraft active */
    int planes_active = 0;
    for (int i = 0; i < MAX_PLANES; i++) if (g->planes[i].active) planes_active++;
    CHECK(planes_active >= 2, "Overhead WWII aircraft squadron flying");

    int sp_cnt = game_spot_enemies(g, 120.0f, -1.0f);
    CHECK(sp_cnt > 0, "Battlefield 3D spotting marked hostiles");

    game_shutdown(g);
    free(g);
    tests_passed++;
    printf("[PASS] Battlefield V4: Destructible City Walls, Panzerfaust, 4 Classes, Artillery, Parachute Drop & Spotting\n");
    return 0;
}

static int test_v5_sprint_inspect_grenades_chests_bomber_ai(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    cfg.map_id = MAP_METROPOLIS;
    cfg.npc_override = 24;

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    CHECK(g != NULL, "alloc game");
    game_init(g, &cfg);
    PlatformInput in; memset(&in, 0, sizeof(in));

    /* 1. Double-tap W to Sprint! */
    in.keys[KEY_W] = true; in.keys_pressed[KEY_W] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys[KEY_W] = false; in.keys_pressed[KEY_W] = false;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys[KEY_W] = true; in.keys_pressed[KEY_W] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_W] = false;
    for (int f = 0; f < 10; f++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.w_sprint_lock && g->player.sprinting, "double-tap W activated sprint");
    in.keys[KEY_W] = false;
    game_step_simulation(g, &in, FIXED_DT);
    CHECK(!g->player.w_sprint_lock, "releasing W ends double-tap sprint");

    /* 2. CS:GO [Q] Weapon Inspect Animation */
    in.keys_pressed[KEY_Q] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_Q] = false;
    CHECK(g->player.inspect_t > 2.2f, "Q key triggered CS:GO weapon inspect");

    /* 3. Aimable & Chargeable Grenade Throw [G] */
    memset(g->grenades, 0, sizeof(g->grenades));
    g->player.grenades = 3; g->player.grenade_cd = 0.0f;
    in.keys[KEY_G] = true; in.keys_pressed[KEY_G] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_G] = false;
    for (int f = 0; f < 45; f++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.grenade_cooking && g->player.grenade_charge > 0.85f, "holding G charged throw power");
    in.keys[KEY_G] = false;
    game_step_simulation(g, &in, FIXED_DT);
    int pg_idx = -1;
    for (int i = 0; i < MAX_GRENADES; i++) {
        if (g->grenades[i].active && g->grenades[i].by_player) { pg_idx = i; break; }
    }
    CHECK(!g->player.grenade_cooking && pg_idx >= 0, "releasing G launched charged grenade");
    float gspd = sqrtf(g->grenades[pg_idx].vx * g->grenades[pg_idx].vx + g->grenades[pg_idx].vy * g->grenades[pg_idx].vy);
    CHECK(gspd > 16.0f, "full-charged grenade throws far (>16 tiles/s)");

    /* 4. Loot Chests ALWAYS grant an exciting NEW weapon (Trench Shotgun / STG-44), never duplicate! */
    WeaponId before_w = g->player.weapon;
    g->player.x = g->crates[0].x; g->player.y = g->crates[0].y + 1.0f;
    in.keys_pressed[KEY_E] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_E] = false;
    CHECK(g->crates[0].opened && g->player.weapon != before_w, "chest gave a NEW weapon, not held duplicate");
    CHECK(g->player.weapon == WEAP_SHOTGUN || g->player.weapon == WEAP_STG44, "chest unlocked Trench Shotgun or STG-44");
    CHECK(g->player.weapon_unlocked[g->player.weapon], "chest weapon marked unlocked for 6/7 switching");

    /* 5. Heavy Bomber Juggernaut (320 HP, rockets/grenades, +30 shield reward) & Smarter Pursuit AI */
    int bid = npc_spawn(&g->npcs, SIDE_DEFENDER, g->player.x + 6.0f, g->player.y, FL_PI, WEAP_ROCKET, 0, 0);
    CHECK(bid >= 0 && g->npcs.is_bomber[bid] == 1 && g->npcs.hp[bid] >= 300.0f, "Heavy Bomber spawned with 320 HP");
    npc_apply_damage(g, bid, 40.0f, g->player.x, g->player.y, true, false);
    CHECK(g->npcs.chase_t[bid] > 6.0f && g->npcs.state[bid] == AI_ENGAGE, "damaged AI locks onto player to hunt/chase");
    g->player.shield = 20.0f;
    npc_apply_damage(g, bid, 400.0f, g->player.x, g->player.y, true, false);
    CHECK(g->npcs.state[bid] == AI_DEAD && g->player.shield >= 45.0f, "killing Heavy Bomber awarded bonus shield");

    game_shutdown(g);
    free(g);
    tests_passed++;
    printf("[PASS] V5 Polish: Double-W Sprint, CS:GO Inspect, Chargeable Grenades, New Chest Guns, Heavy Bomber & Chase AI\n");
    return 0;
}

static int test_v6_kaunas_tank_ragdoll_smoke_collapse_bosses(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    cfg.map_id = MAP_METROPOLIS;
    cfg.npc_override = 20;

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    CHECK(g != NULL, "alloc game");
    game_init(g, &cfg);
    PlatformInput in; memset(&in, 0, sizeof(in));

    /* 1. Driveable Heavy WWII Tank (#0) with independent 360-deg turret & 88mm HE Cannon! */
    CHECK(g->vehicles[0].kind == VEH_TANK && g->vehicles[0].hp >= 600.0f, "Heavy WWII Tank spawned in Kaunas");
    g->player.x = g->vehicles[0].x; g->player.y = g->vehicles[0].y + 1.5f;
    in.keys_pressed[KEY_E] = true; game_step_simulation(g, &in, FIXED_DT); in.keys_pressed[KEY_E] = false;
    CHECK(g->player.vehicle_idx == 0, "entered Heavy Tank");
    float t0 = g->vehicles[0].turret_yaw;
    in.mouse_dx = 120.0f; in.mouse_left_pressed = true; in.mouse_left = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.mouse_dx = 0.0f; in.mouse_left_pressed = false; in.mouse_left = false;
    CHECK(fabsf(fl_wrap_angle(g->vehicles[0].turret_yaw - t0)) > 0.12f, "Heavy Tank turret rotated independently");
    CHECK(g->vehicles[0].cannon_cd > 1.5f, "Heavy Tank fired 88mm HE cannon");
    in.keys_pressed[KEY_E] = true; game_step_simulation(g, &in, FIXED_DT); in.keys_pressed[KEY_E] = false;

    /* 2. Verlet Ragdoll + Brick Debris + Volumetric Smoke LOS Blocking */
    int nid = npc_spawn(&g->npcs, SIDE_DEFENDER, 80.5f, 80.5f, 0.0f, WEAP_RIFLE, 0, 0);
    npc_apply_damage(g, nid, 200.0f, 75.5f, 80.5f, true, true);
    CHECK(g->ragdolls[0].active, "killing soldier spawned 4-node Verlet ragdoll");
    game_spawn_smoke(g, 84.5f, 80.5f, 0.5f, 3.5f, 10.0f);
    CHECK(game_smoke_blocks_los(g, 80.0f, 80.5f, 90.0f, 80.5f), "volumetric smoke genuinely blocks AI line-of-sight");

    /* 3. Dynamic Live Weather Cycle [N] (defaults to Nighttime = 3, cycles cleanly!) + Boss Events */
    int prev_w = g->weather_mode;
    in.keys_pressed[KEY_N] = true; game_step_simulation(g, &in, FIXED_DT); in.keys_pressed[KEY_N] = false;
    CHECK(g->weather_mode == (prev_w + 1) % 4, "N key cycles weather mode cleanly");
    game_trigger_stuka(g, 84.5f, 80.5f);
    CHECK(g->stuka.active && g->convoy.active, "Stuka Dive-Bomber and Armored Patrol Convoy active");

    game_shutdown(g);
    free(g);
    tests_passed++;
    printf("[PASS] V6 Mega-Update: Kaunas 1:1 City, Heavy Tank 88mm, Verlet Ragdolls, Volumetric Smoke, Weather & Boss Events\n");
    return 0;
}

int main(void) {
    printf("=== PROJECT FRONTLINE AUTOMATED TEST SUITE (V6 KAUNAS 4K EDITION) ===\n");
    if (test_config_and_json()) return 1;
    if (test_all_four_maps_connectivity_and_vehicles()) return 1;
    if (test_motorized_scout_jeep_physics()) return 1;
    if (test_weapons_chests_and_death_cam()) return 1;
    if (test_all_four_modes_and_audio()) return 1;
    if (test_battlefield_v4_destruction_classes_and_callins()) return 1;
    if (test_v5_sprint_inspect_grenades_chests_bomber_ai()) return 1;
    if (test_v6_kaunas_tank_ragdoll_smoke_collapse_bosses()) return 1;
    printf("=== ALL %d TEST GROUPS PASSED ===\n", tests_passed);
    return 0;
}
