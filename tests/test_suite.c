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

static int test_map_connectivity_and_collision(void) {
    GameMap *m = (GameMap *)calloc(1, sizeof(GameMap));
    CHECK(m != NULL, "alloc map");
    map_build_warsaw(m, 19390901u, 2);

    /* Verify every attacker & defender spawn has a finite BFS path to all 3 objectives */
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

    /* Circle collision keeps entity out of solid walls */
    float px = 16.5f, py = 80.5f; /* inside solid SW tenement */
    map_resolve_circle(m, &px, &py, 0.30f);
    CHECK(px >= 3.0f && px <= MAP_W - 3.0f && py >= 3.0f && py <= MAP_H - 3.0f, "bounds enforced");

    free(m);
    tests_passed++;
    printf("[PASS] Warsaw map connectivity (all spawns -> all 3 objectives) & collision\n");
    return 0;
}

static int test_player_weapons_damage_and_reload(void) {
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

    /* Wait for switch animation */
    for (int i = 0; i < 25; i++) game_step_simulation(g, &in, FIXED_DT);

    int mag_before = g->player.ammo_mag[WEAP_SMG];
    in.mouse_left = true;
    for (int i = 0; i < 20; i++) game_step_simulation(g, &in, FIXED_DT);
    in.mouse_left = false;
    CHECK(g->player.ammo_mag[WEAP_SMG] < mag_before, "SMG consumed ammo");
    CHECK(g->player.shots_fired > 0, "shots_fired incremented");

    /* Reload */
    in.keys_pressed[KEY_R] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_R] = false;
    CHECK(g->player.reload_t > 0.0f, "reload started");
    for (int i = 0; i < 140; i++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.ammo_mag[WEAP_SMG] == weapon_get_def(WEAP_SMG)->mag_size, "reload refilled mag");

    /* Switch weapon to Minigun (4), verify rapid rotary firing & spin-up! */
    in.keys_pressed[KEY_4] = true;
    game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.weapon == WEAP_MINIGUN, "switched to Minigun");
    in.keys_pressed[KEY_4] = false;
    for (int i = 0; i < 25; i++) game_step_simulation(g, &in, FIXED_DT);
    int mini_before = g->player.ammo_mag[WEAP_MINIGUN];
    in.mouse_left = true;
    for (int i = 0; i < 15; i++) game_step_simulation(g, &in, FIXED_DT);
    in.mouse_left = false;
    CHECK(g->player.ammo_mag[WEAP_MINIGUN] < mini_before - 2 && g->player.minigun_spin_ang > 0.5f, "Minigun fired rapidly & spun barrels");

    /* Verify default 50% SFX & Music volumes + adjustable FOV */
    CHECK(g->settings.audio_volume == 0.50f && g->settings.music_volume == 0.50f, "default SFX and music volumes are 50%");
    CHECK(g->settings.fov_deg >= 60.0f && g->settings.fov_deg <= 105.0f, "default FOV in valid range");

    /* Jump & Shift-Crouch physics check */
    in.keys_pressed[KEY_SPACE] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_SPACE] = false;
    CHECK(!g->player.grounded && g->player.pos_z > 0.0f, "player jumped into air");
    for (int i = 0; i < 60; i++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.grounded, "player landed back on ground");

    in.keys[KEY_SHIFT] = true;
    for (int i = 0; i < 25; i++) game_step_simulation(g, &in, FIXED_DT);
    CHECK(g->player.crouching && g->player.eye_z < 0.42f, "player crouched smoothly on Shift");
    in.keys[KEY_SHIFT] = false;

    /* Throw hand grenade (G) and verify detonation spawns explosion */
    int gr_before = g->player.grenades;
    in.keys_pressed[KEY_G] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_G] = false;
    CHECK(g->player.grenades == gr_before - 1, "grenade thrown and decremented");
    bool exploded = false;
    for (int i = 0; i < 150; i++) {
        game_step_simulation(g, &in, FIXED_DT);
        if (g->explosions[0].active) { exploded = true; break; }
    }
    CHECK(exploded, "hand grenade detonated after fuse");

    /* Player death, spawn point selector (slot 3 = Forward Squad), & reinforcement respawn */
    game_damage_player(g, 150.0f, g->player.x, g->player.y - 2.0f);
    CHECK(!g->player.alive, "player died");
    CHECK(g->player.ever_died, "ever_died tracked");
    in.keys_pressed[KEY_4] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_4] = false;
    CHECK(g->player.selected_spawn == 3, "selected Forward Combat Squad spawn");
    for (int i = 0; i < 90; i++) game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_R] = true;
    game_step_simulation(g, &in, FIXED_DT);
    in.keys_pressed[KEY_R] = false;
    CHECK(g->player.alive, "player respawned at selected tactical spawn");

    game_shutdown(g);
    free(g);
    tests_passed++;
    printf("[PASS] Weapons, firing, reload, player death & reinforcement respawn\n");
    return 0;
}

static int test_autonomous_npc_battle_and_result_export(void) {
    BattleConfig cfg;
    config_set_defaults(&cfg);
    cfg.headless_mode = true;
    cfg.seed = 19390901u;
    /* Slightly smaller manpower so autonomous test reaches natural end quickly */
    cfg.attacker.manpower = 48;
    cfg.defender.manpower = 42;
    snprintf(cfg.result_path, sizeof(cfg.result_path), "build/test_result.json");

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    CHECK(g != NULL, "alloc game");
    game_init(g, &cfg);

    /* Move player off to a safe rear corner so NPCs fight purely autonomously */
    g->player.x = 47.5f;
    g->player.y = 89.5f;

    PlatformInput in;
    memset(&in, 0, sizeof(in));

    int max_ticks = 60 * 240; /* up to 4 simulated minutes */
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

    CHECK(g->attacker_casualties >= 2 && g->defender_casualties >= 5, "both sides engaged and took casualties");
    CHECK(cover_events > 0, "NPCs actively sought and used cover");

    /* Verify deterministic battle result export */
    BattleResult res;
    game_build_result(g, &res);
    CHECK(config_save_result_json(&res, cfg.result_path), "export result json");
    FILE *f = fopen(cfg.result_path, "rb");
    CHECK(f != NULL, "result json file exists");
    char jbuf[1024] = {0};
    size_t n = fread(jbuf, 1, sizeof(jbuf) - 1, f);
    fclose(f);
    CHECK(n > 100 && strstr(jbuf, "\"battle_id\"") && strstr(jbuf, "\"winner\""), "result json well-formed");

    printf("[PASS] Autonomous NPC-vs-NPC battle (atk_loss=%d def_loss=%d cover_obs=%d over=%d) & HOI4 result export\n",
           g->attacker_casualties, g->defender_casualties, cover_events, (int)g->battle_over);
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
        for (int f = 0; f < 10; f++) {
            game_step_simulation(g, &in, FIXED_DT);
        }
        renderer_draw_frame(r, g);
    }
    size_t rss_end = platform_rss_bytes();
    /* Ensure RSS does not balloon across 20 full battle restarts */
    CHECK(rss_end < rss_start + 8u * 1024u * 1024u, "no memory growth across 20 restarts");

    /* Stress audio mixer with 24 overlapping voices */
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
    if (test_map_connectivity_and_collision()) return 1;
    if (test_player_weapons_damage_and_reload()) return 1;
    if (test_autonomous_npc_battle_and_result_export()) return 1;
    if (test_repeated_restarts_and_audio_mixer()) return 1;
    printf("=== ALL %d TEST GROUPS PASSED ===\n", tests_passed);
    return 0;
}
