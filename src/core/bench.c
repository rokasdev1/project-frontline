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

    /* 1. Main Menu (6-Row Battlefield Menu over Dense Iron Metropolis Street Canyon!) */
    g->screen = SCREEN_MAIN_MENU;
    g->battle_time = 1.2f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/01_main_menu_bf.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 2. IRON METROPOLIS DENSE CITY STREET + PANZERFAUST 60 + SPOTTED ENEMIES + PARACHUTE DROP! */
    g->screen = SCREEN_PLAYING;
    g->settings.show_fps = true; g->fps_smooth = 420.0f;
    for (int f = 0; f < 160; f++) game_step_simulation(g, &in, FIXED_DT);
    g->player.x = 80.5f; g->player.y = 114.5f; g->player.yaw = -FL_HALF_PI + 0.14f; g->player.pitch = 0.04f;
    g->player.pos_z = map_floor_height(map_at(&g->map, 80, 114)); g->player.eye_z = g->player.pos_z + 0.60f;
    g->player.weapon = WEAP_ROCKET;
    g->player.squad_points = 650;
    game_spot_enemies(g, 52.0f, -1.0f);
    g->drops[0].active = true; g->drops[0].x = 80.5f; g->drops[0].y = 95.5f; g->drops[0].z = 4.2f; g->drops[0].target_z = 0.0f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/02_dense_city_panzerfaust.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 3. BATTLEFIELD TACTICAL OVERHEAD DEPLOY MAP & 4-CLASS LOADOUT SELECTOR! */
    g->screen = SCREEN_DEPLOY;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/03_tactical_deploy_map.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 4. RECON 3.5X OPTICAL SNIPER SCOPE down Iron Metropolis Street! */
    g->screen = SCREEN_PLAYING;
    g->player.pclass = CLASS_RECON; g->player.weapon = WEAP_RIFLE; g->player.aiming = true;
    g->player.x = 80.5f; g->player.y = 104.5f; g->player.yaw = -FL_HALF_PI; g->player.pitch = 0.02f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/04_recon_sniper_scope.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 5. ARDENNES WOODS (160x160 Dense Forest & Crossroads Village + Medkit!) */
    g->cfg.map_id = MAP_ARDENNES;
    game_start_battle(g);
    g->screen = SCREEN_PLAYING;
    g->player.pclass = CLASS_MEDIC;
    for (int f = 0; f < 160; f++) game_step_simulation(g, &in, FIXED_DT);
    g->player.x = 80.5f; g->player.y = 114.5f; g->player.yaw = -FL_HALF_PI - 0.12f; g->player.pitch = 0.04f;
    g->player.pos_z = map_floor_height(map_at(&g->map, 80, 114)); g->player.eye_z = g->player.pos_z + 0.60f;
    g->player.weapon = WEAP_SMG; g->player.weapon_rarity[WEAP_SMG] = RARITY_RARE; g->player.shield = 75.0f;
    game_deploy_gadget(g);
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/05_ardennes_village_medkit.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 6. SUNSCORCH HARBOR (160x160 Dense Kasbah Bazaar, Turquoise Oasis & Palms!) */
    g->cfg.map_id = MAP_SUNSCORCH;
    game_start_battle(g);
    g->screen = SCREEN_PLAYING;
    for (int f = 0; f < 160; f++) game_step_simulation(g, &in, FIXED_DT);
    g->player.x = 80.5f; g->player.y = 101.5f; g->player.yaw = -FL_HALF_PI + 0.08f; g->player.pitch = 0.04f;
    g->player.pos_z = map_floor_height(map_at(&g->map, 80, 101)); g->player.eye_z = g->player.pos_z + 0.60f;
    g->player.weapon = WEAP_RIFLE; g->player.weapon_rarity[WEAP_RIFLE] = RARITY_LEGENDARY; g->player.shield = 100.0f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/06_sunscorch_kasbah_oasis.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    printf("Saved 6 Battlefield V4 showcase screenshots to %s\n", cfg->screenshot_path);
    game_shutdown(g);
    free(g); free(r);
    return 0;
}
