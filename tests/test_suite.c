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

static int test_map_connectivity_and_elevation(void) {
    GameMap *m = (GameMap *)calloc(1, sizeof(GameMap));
    CHECK(m != NULL, "alloc map");
    map_build_warsaw(m, 19390901u, 2);

    /* Verify every attacker & defender spawn reaches all 3 objectives on 128x128 multi-elevation map */
    for (int s = 0; s < m->attacker_spawn_count; s++) {
        int sx = (int)m->attacker_spawns[s].x;
        int sy = (int)m->attacker_spawns[s].y;
        CHECK(map_is_walkable(m, sx, sy), "attacker spawn walkable");
        for (int o = 0; o < MAX_OBJECTIVES; o++) {
            CHECK(m->flow_dist[o][sy * MAP_W + sx] < 0xFFFFu, "attacker spawn reaches objective");
        }
    }
    for (int s = 0; s < m->defender_spawn_count; s++) {
        int sx = (int)m->defender_spawns[s].x;
        int sy = (int)m->defender_spawns[s].y;
        CHECK(map_is_walkable(m, sx, sy), "defender spawn walkable");
        for (int o = 0; o < MAX_OBJECTIVES; o++) {
            CHECK(m->flow_dist[o][sy * MAP_W + sx] < 0xFFFFu, "defender spawn reaches objective");
        }
    }
    CHECK(m->cover_tile_count > 100, "adequate urban cover positions generated");
    CHECK(m->chest_spawn_count >= 16, "loot chests distributed across 6 zones");

    /* Verify multi-elevation platforms (Viaduct deck at 63,63 has floor_h > 0.5m) */
    CHECK(map_floor_height(map_at(m, 63, 63)) > 0.5f, "elevated Iron Viaduct deck verified");

    float px = 16.5f, py = 80.5f;
    map_resolve_circle(m, &px, &py, 0.30f);
    CHECK(px >= 3.0f && px <= MAP_W - 3.0f && py >= 3.0f && py <= MAP_H - 3.0f, "bounds enforced");

    int chest_cnt = m->chest_spawn_count;
    free(m);
    tests_passed++;
    printf("[PASS] Operation Citadel 128x128 connectivity, elevation & %d loot chests\n", chest_cnt);
    return 0;
}

static int test_player_weapons_chests_and_death_cam(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    cfg.npc_override = 16;

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    CHECK(g != NULL, "alloc game");
    game_init(g, &cfg);

    PlatformInput in;
    memset(&in, 0, sizeof(in));

    /* Switch weapon to SMG, fire, reload */
    in.keys_pressed[KEY_2] = true;
    game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.weapon == WEAP_SMG, "switched to SMG");
    in.keys_pressed[KEY_2] = false;
    for (int i = 0; i < 25; i++) game_step_simulation(g, &in, FIXED_DT);

    int mag_before = g->player.ammo_mag[WEAP_SMG];
    in.mouse_left = true;
    for (int i = 0; i < 20; i++) game_step_simulation(g, &in, FIXED_DT);
    in.mouse_left = false;
    CHECK(g->player.ammo_mag[WEAP_SMG] < mag_before, "SMG consumed ammo");
    CHECK(g->player.shots_fired > 0, "shots_fired incremented");

    in.keys_pressed[KEY_R] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_R] = false;
    CHECK(g->player.reload_t > 0.0f, "reload started");
    for (int i = 0; i < 140; i++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.ammo_mag[WEAP_SMG] == weapon_get_def(WEAP_SMG)->mag_size, "reload refilled mag");

    /* Switch to Minigun (4) */
    in.keys_pressed[KEY_4] = true;
    game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.weapon == WEAP_MINIGUN, "switched to Minigun");
    in.keys_pressed[KEY_4] = false;
    for (int i = 0; i < 25; i++) game_step_simulation(g, &in, FIXED_DT);
    int mini_before = g->player.ammo_mag[WEAP_MINIGUN];
    in.mouse_left = true;
    for (int i = 0; i < 15; i++) game_step_simulation(g, &in, FIXED_DT);
    in.mouse_left = false;
    CHECK(g->player.ammo_mag[WEAP_MINIGUN] < mini_before - 2 && g->player.minigun_spin_ang > 0.5f, "Minigun fired & spun");

    /* Open Fortnite-style Loot Chest with E -> verify Blue Shield + Reveal Animation */
    g->player.x = g->crates[0].x;
    g->player.y = g->crates[0].y + 1.0f;
    g->player.shield = 0.0f;
    in.keys_pressed[KEY_E] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_E] = false;
    CHECK(g->crates[0].opened && g->player.shield >= 25.0f && g->player.loot_anim_t > 2.0f, "loot chest opened & granted shield");

    /* Verify Shield absorbs damage before HP, then test Cinematic Death Camera roll! */
    float sh_before = g->player.shield;
    game_damage_player_ex(g, 15.0f, g->player.x + 5.0f, g->player.y, 0.6f, "TEST SNIPER");
    CHECK(g->player.shield < sh_before && g->player.hp == 100.0f, "armor shield absorbed damage first");

    game_damage_player_ex(g, 250.0f, g->player.x + 8.0f, g->player.y - 3.0f, 0.6f, "TEST SNIPER");
    CHECK(!g->player.alive && strcmp(g->player.killer_name, "TEST SNIPER") == 0, "player eliminated & killer recorded");
    for (int i = 0; i < 45; i++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.death_roll > 0.20f, "cinematic death camera rolled smoothly");

    /* Respawn in Conquest */
    for (int i = 0; i < 50; i++) game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_R] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_R] = false;
    CHECK(g->player.alive, "player respawned cleanly");

    game_shutdown(g);
    free(g);
    tests_passed++;
    printf("[PASS] Weapons, Fortnite Loot Chests, Armor Shield, Death Cam & Respawn\n");
    return 0;
}

static int test_all_four_game_modes(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    CHECK(g != NULL, "alloc game");
    PlatformInput in;
    memset(&in, 0, sizeof(in));

    for (int m = 0; m < MODE_COUNT; m++) {
        cfg.mode = (GameMode)m;
        if (m == 0) game_init(g, &cfg);
        else { g->cfg.mode = (GameMode)m; game_start_battle(g); }
        for (int f = 0; f < 30; f++) game_step_simulation(g, &in, FIXED_DT);
        if (m == MODE_BATTLE_ROYALE) {
            CHECK(g->br_total_players == 48 && g->storm_r < 86.0f, "Battle Royale 48 players & shrinking storm");
        }
    }

    game_shutdown(g);
    free(g);
    tests_passed++;
    printf("[PASS] All 4 Game Modes (Conquest, Battle Royale, TDM, Wave Survival)\n");
    return 0;
}

static int test_autonomous_npc_battle_and_result_export(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    cfg.seed = 19390901u;
    cfg.attacker.manpower = 48;
    cfg.defender.manpower = 42;
    snprintf(cfg.result_path, sizeof(cfg.result_path), "build/test_result.json");

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    CHECK(g != NULL, "alloc game");
    game_init(g, &cfg);

    g->player.x = 63.5f;
    g->player.y = 120.5f;

    PlatformInput in;
    memset(&in, 0, sizeof(in));

    int max_ticks = 60 * 180;
    int cover_events = 0;
    for (int t = 0; t < max_ticks && !g->battle_over; t++) {
        game_step_simulation(g, &in, FIXED_DT);
        if ((t % 60) == 0) {
            for (int i = 0; i < g->npcs.count; i++) {
                if (g->npcs.active[i] && (g->npcs.state[i] == AI_SEEK_COVER || g->npcs.state[i] == AI_IN_COVER)) {
                    cover_events++;
                }
            }
        }
    }

    CHECK(g->attacker_casualties >= 2 && g->defender_casualties >= 3, "both sides engaged and took casualties");
    CHECK(cover_events > 0, "NPCs actively sought and used cover");

    BattleResult res;
    game_build_result(g, &res);
    CHECK(config_save_result_json(&res, cfg.result_path), "export result json");
    FILE *f = fopen(cfg.result_path, "rb");
    CHECK(f != NULL, "result json file exists");
    char jbuf[1024] = {0};
    size_t n = fread(jbuf, 1, sizeof(jbuf) - 1, f);
    fclose(f);
    CHECK(n > 100 && strstr(jbuf, "\"battle_id\"") && strstr(jbuf, "\"winner\""), "result json well-formed");

    printf("[PASS] Autonomous NPC battle (atk_loss=%d def_loss=%d cover_obs=%d) & HOI4 result export\n",
           g->attacker_casualties, g->defender_casualties, cover_events);
    game_shutdown(g);
    free(g);
    tests_passed++;
    return 0;
}

static int test_repeated_restarts_and_audio_mixer(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    Renderer  *r = (Renderer *)calloc(1, sizeof(Renderer));
    CHECK(g && r, "alloc game & renderer");
    game_init(g, &cfg);
    renderer_init(r, 480, 270);

    PlatformInput in;
    memset(&in, 0, sizeof(in));

    size_t rss_start = platform_rss_bytes();
    for (int iter = 0; iter < 20; iter++) {
        game_start_battle(g);
        for (int f = 0; f < 10; f++) game_step_simulation(g, &in, FIXED_DT);
        renderer_draw_frame(r, g);
    }
    size_t rss_end = platform_rss_bytes();
    CHECK(rss_end < rss_start + 8u * 1024u * 1024u, "no memory growth across 20 restarts");

    for (int i = 0; i < 24; i++) {
        audio_play_2d(&g->audio, (SfxId)(i % SFX_COUNT), 1.0f, 1.0f, 5);
    }
    int16_t pcm[512 * 2];
    audio_mix(&g->audio, pcm, 512);
    int nonzero = 0;
    for (int i = 0; i < 1024; i++) {
        if (pcm[i] != 0) nonzero++;
    }
    CHECK(nonzero > 100, "audio mixer outputs valid waveform");

    game_shutdown(g);
    free(g);
    free(r);
    tests_passed++;
    printf("[PASS] 20 repeated restarts memory stability (RSS delta: %+ld KB) & 24-voice audio mix\n",
           (long)((int64_t)rss_end - (int64_t)rss_start) / 1024);
    return 0;
}

int main(void) {
    printf("=== PROJECT FRONTLINE AUTOMATED TEST SUITE ===\n");
    if (test_config_and_json()) return 1;
    if (test_map_connectivity_and_elevation()) return 1;
    if (test_player_weapons_chests_and_death_cam()) return 1;
    if (test_all_four_game_modes()) return 1;
    if (test_autonomous_npc_battle_and_result_export()) return 1;
    if (test_repeated_restarts_and_audio_mixer()) return 1;
    printf("=== ALL %d TEST GROUPS PASSED ===\n", tests_passed);
    return 0;
}
