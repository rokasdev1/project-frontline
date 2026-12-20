#include "bench.h"
#include "../platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da < db) ? -1 : (da > db ? 1 : 0);
}

int run_benchmark(const BattleConfig *cfg, double startup_ms) {
    double t_init0 = platform_time_sec();
    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    Renderer  *r = (Renderer *)calloc(1, sizeof(Renderer));
    if (!g || !r) { free(g); free(r); return 1; }

    game_init(g, cfg);
    int fb_w, fb_h;
    config_res_dims(cfg->res_preset, &fb_w, &fb_h);
    renderer_init(r, fb_w, fb_h);
    double asset_init_ms = (platform_time_sec() - t_init0) * 1000.0;

    int total_frames = (int)(cfg->benchmark_duration * 60.0f);
    if (total_frames < 60) total_frames = 60;
    if (total_frames > 18000) total_frames = 18000;

    double *frame_ms = (double *)malloc((size_t)total_frames * sizeof(double));
    double *sim_ms   = (double *)malloc((size_t)total_frames * sizeof(double));
    double *rnd_ms   = (double *)malloc((size_t)total_frames * sizeof(double));
    double *aud_ms   = (double *)malloc((size_t)total_frames * sizeof(double));
    int16_t audio_tmp[368 * 2];

    g->player.x = (float)g->map.width * 0.5f;
    g->player.y = (float)g->map.height * 0.5f + 22.0f;
    g->player.yaw = -FL_HALF_PI;

    PlatformInput in;
    memset(&in, 0, sizeof(in));

    double sum_frame = 0.0, sum_sim = 0.0, sum_rnd = 0.0, sum_aud = 0.0;
    size_t peak_rss = platform_rss_bytes();

    for (int f = 0; f < total_frames; f++) {
        in.keys[KEY_W] = ((f / 90) % 4 == 0);
        in.mouse_dx = sinf((float)f * 0.025f) * 3.0f;
        in.mouse_left_pressed = ((f % 45) == 0);

        double t0 = platform_time_sec();
        game_step_simulation(g, &in, FIXED_DT);
        double t1 = platform_time_sec();
        renderer_draw_frame(r, g);
        double t2 = platform_time_sec();
        audio_mix(&g->audio, audio_tmp, 368);
        double t3 = platform_time_sec();

        double ms_s = (t1 - t0) * 1000.0;
        double ms_r = (t2 - t1) * 1000.0;
        double ms_a = (t3 - t2) * 1000.0;
        double ms_t = (t3 - t0) * 1000.0;

        sim_ms[f] = ms_s; rnd_ms[f] = ms_r; aud_ms[f] = ms_a; frame_ms[f] = ms_t;
        sum_sim += ms_s; sum_rnd += ms_r; sum_aud += ms_a; sum_frame += ms_t;

        if ((f & 63) == 0) {
            size_t rss = platform_rss_bytes();
            if (rss > peak_rss) peak_rss = rss;
        }
    }

    qsort(frame_ms, (size_t)total_frames, sizeof(double), cmp_double);
    double avg_ms  = sum_frame / (double)total_frames;
    double avg_fps = (avg_ms > 0.0001) ? (1000.0 / avg_ms) : 0.0;
    double med_ms  = frame_ms[total_frames / 2];
    double p95_ms  = frame_ms[(int)(total_frames * 0.95)];
    double p99_ms  = frame_ms[(int)(total_frames * 0.99)];
    double max_ms  = frame_ms[total_frames - 1];

    printf("=== PROJECT FRONTLINE BENCHMARK (%s, %dx%d) ===\n",
           config_map_name(g->map.id), g->map.width, g->map.height);
    printf("Platform       : %s\n", platform_os_name());
    printf("Resolution     : %dx%d\n", fb_w, fb_h);
    printf("Seed           : %u\n", cfg->seed);
    printf("Target NPCs    : %d (alive end: %d, casualties: %d)\n",
           g->target_active_per_side * 2,
           g->attacker_alive + g->defender_alive,
           g->attacker_casualties + g->defender_casualties);
    printf("Frames         : %d (%.1fs simulated)\n", total_frames, cfg->benchmark_duration);
    printf("Startup+Assets : %.2f ms (init: %.2f ms)\n", startup_ms + asset_init_ms, asset_init_ms);
    printf("Avg FPS        : %.1f FPS\n", avg_fps);
    printf("Frame Time     : avg %.3f ms | med %.3f ms | p95 %.3f ms | p99 %.3f ms | max %.3f ms\n",
           avg_ms, med_ms, p95_ms, p99_ms, max_ms);
    printf("Breakdown      : sim %.3f ms | render %.3f ms | audio %.3f ms\n",
           sum_sim / total_frames, sum_rnd / total_frames, sum_aud / total_frames);
    printf("Memory (RSS)   : current %.2f MB | peak %.2f MB\n",
           (double)platform_rss_bytes() / (1024.0 * 1024.0),
           (double)peak_rss / (1024.0 * 1024.0));
    printf("Struct Sizes   : GameState %.2f KB | Renderer %.2f KB | AudioArena %.2f KB\n",
           (double)sizeof(GameState) / 1024.0,
           (double)sizeof(Renderer) / 1024.0,
           (double)g->audio.arena_bytes / 1024.0);

    free(frame_ms); free(sim_ms); free(rnd_ms); free(aud_ms);
    game_shutdown(g);
    free(g); free(r);
    return 0;
}

int run_screenshot_tour(const BattleConfig *cfg) {
    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    Renderer  *r = (Renderer *)calloc(1, sizeof(Renderer));
    if (!g || !r) { free(g); free(r); return 1; }

    BattleConfig c = *cfg;
    c.map_id = MAP_METROPOLIS;
    game_init(g, &c);
    int fb_w, fb_h;
    config_res_dims(cfg->res_preset, &fb_w, &fb_h);
    renderer_init(r, fb_w, fb_h);

    char out[512];
    PlatformInput in;
    memset(&in, 0, sizeof(in));

    /* 1. SOLID TEXTURED PISTOL (ZERO SEE-THROUGH!) + CS:GO [I] WEAPON INSPECT! */
    g->screen = SCREEN_PLAYING;
    g->settings.show_fps = true; g->fps_smooth = 420.0f;
    for (int f = 0; f < 40; f++) game_step_simulation(g, &in, FIXED_DT);
    g->player.x = 80.5f; g->player.y = 116.5f; g->player.yaw = -FL_HALF_PI + 0.08f; g->player.pitch = 0.02f;
    g->player.pos_z = map_floor_height(map_at(&g->map, 80, 116)); g->player.eye_z = g->player.pos_z + 0.60f;
    g->player.weapon = WEAP_PISTOL;
    g->player.inspect_t = 1.65f; /* Mid-CS:GO side-profile weapon inspect! */
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/01_pistol_solid_inspect.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);
    g->player.inspect_t = 0.0f;

    /* 2. NANO BANANA 3 TEXTURED SOLDIERS + HEAVY BOMBER JUGGERNAUT CLOSE-UP! */
    g->player.x = 80.5f; g->player.y = 114.5f; g->player.yaw = -FL_HALF_PI; g->player.pitch = 0.01f;
    g->player.weapon = WEAP_SMG;
    g->player.weapon_rarity[WEAP_SMG] = RARITY_RARE;
    /* Place a Heavy Bomber Juggernaut + 2 regular soldiers cleanly in front of camera on Grand Ave */
    int b_id = npc_spawn(&g->npcs, SIDE_DEFENDER, 80.6f, 108.6f, FL_HALF_PI, WEAP_ROCKET, 0, 0);
    if (b_id >= 0) { g->npcs.z[b_id] = 0.0f; g->npcs.hp[b_id] = 240.0f; g->npcs.state[b_id] = AI_ENGAGE; }
    int s1 = npc_spawn(&g->npcs, SIDE_DEFENDER, 78.4f, 109.4f, FL_HALF_PI - 0.25f, WEAP_RIFLE, 0, 0);
    if (s1 >= 0) { g->npcs.z[s1] = 0.0f; g->npcs.state[s1] = AI_ENGAGE; }
    int s2 = npc_spawn(&g->npcs, SIDE_ATTACKER, 82.6f, 110.2f, -FL_HALF_PI - 0.3f, WEAP_SMG, 0, 0);
    if (s2 >= 0) { g->npcs.z[s2] = 0.0f; g->npcs.state[s2] = AI_ENGAGE; }
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/02_textured_soldiers_bomber.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 3. NANO BANANA 3 TEXTURED SCOUT JEEP (WHITE STAR + 7-SLOT GRILLE) + ORNATE LOOT CHEST! */
    g->vehicles[0].active = true; g->vehicles[0].occupied = false;
    g->vehicles[0].x = 79.4f; g->vehicles[0].y = 109.5f; g->vehicles[0].z = 0.0f; g->vehicles[0].yaw = 0.72f;
    g->crates[0].active = true; g->crates[0].opened = false; g->crates[0].rarity = RARITY_LEGENDARY;
    g->crates[0].x = 82.0f; g->crates[0].y = 110.8f; g->crates[0].z = 0.0f;
    g->player.x = 80.5f; g->player.y = 115.2f; g->player.yaw = -FL_HALF_PI; g->player.pitch = -0.05f;
    g->player.weapon = WEAP_PISTOL; /* Solid non-inspect pistol right in front! */
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/03_textured_jeep_and_chest.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 4. NEW CHEST-EXCLUSIVE M1897 TRENCH SHOTGUN + AIMABLE GRENADE THROW POWER GAUGE! */
    g->player.weapon_unlocked[WEAP_SHOTGUN] = true;
    g->player.weapon = WEAP_SHOTGUN;
    g->player.weapon_rarity[WEAP_SHOTGUN] = RARITY_EPIC;
    g->player.grenade_cooking = true;
    g->player.grenade_charge = 0.74f;
    g->player.x = 80.5f; g->player.y = 106.5f; g->player.yaw = -FL_HALF_PI + 0.10f; g->player.pitch = 0.04f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/04_trench_shotgun_grenade_bar.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);
    g->player.grenade_cooking = false;

    /* 5. NEW CHEST-EXCLUSIVE LEGENDARY STG-44 ASSAULT RIFLE IN ARDENNES VILLAGE + TEXTURED MEDKIT! */
    g->cfg.map_id = MAP_ARDENNES;
    game_start_battle(g);
    g->screen = SCREEN_PLAYING;
    g->player.pclass = CLASS_MEDIC;
    for (int f = 0; f < 80; f++) game_step_simulation(g, &in, FIXED_DT);
    g->player.x = 80.5f; g->player.y = 114.5f; g->player.yaw = -FL_HALF_PI - 0.12f; g->player.pitch = 0.03f;
    g->player.pos_z = map_floor_height(map_at(&g->map, 80, 114)); g->player.eye_z = g->player.pos_z + 0.60f;
    g->player.weapon_unlocked[WEAP_STG44] = true;
    g->player.weapon = WEAP_STG44; g->player.weapon_rarity[WEAP_STG44] = RARITY_LEGENDARY;
    g->player.shield = 100.0f; g->player.speed_boost_t = 9.0f;
    game_deploy_gadget(g);
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/05_stg44_ardennes_medkit.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 6. DRIVING TEXTURED SCOUT JEEP COCKPIT AT CONTROLLABLE 58 KM/H IN SUNSCORCH KASBAH! */
    g->cfg.map_id = MAP_SUNSCORCH;
    game_start_battle(g);
    g->screen = SCREEN_PLAYING;
    g->vehicles[0].active = true; g->vehicles[0].occupied = true;
    g->vehicles[0].x = 80.5f; g->vehicles[0].y = 102.5f; g->vehicles[0].z = 0.0f;
    g->vehicles[0].yaw = -FL_HALF_PI; g->vehicles[0].speed = 8.3f;
    g->player.vehicle_idx = 0;
    g->player.x = 80.5f; g->player.y = 102.5f; g->player.pos_z = 0.0f; g->player.eye_z = 0.80f;
    g->player.yaw = -FL_HALF_PI; g->player.pitch = 0.02f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/06_jeep_cockpit_sunscorch.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    printf("Saved 6 V5 Entity-Textured & Gameplay Overhaul showcase screenshots to %s\n", cfg->screenshot_path);
    game_shutdown(g);
    free(g); free(r);
    return 0;
}
