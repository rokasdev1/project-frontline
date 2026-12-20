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

    double *frame_ms  = (double *)malloc((size_t)total_frames * sizeof(double));
    double *sim_ms    = (double *)malloc((size_t)total_frames * sizeof(double));
    double *rnd_ms    = (double *)malloc((size_t)total_frames * sizeof(double));
    double *aud_ms    = (double *)malloc((size_t)total_frames * sizeof(double));
    int16_t audio_tmp[368 * 2]; /* ~1 frame of stereo audio at 22050Hz/60fps */

    /* Place player in middle of Central Warsaw action looking along avenue */
    g->player.x = 47.5f;
    g->player.y = 66.5f;
    g->player.yaw = -FL_HALF_PI;

    PlatformInput in;
    memset(&in, 0, sizeof(in));

    double sum_frame = 0.0, sum_sim = 0.0, sum_rnd = 0.0, sum_aud = 0.0;
    size_t peak_rss = platform_rss_bytes();

    for (int f = 0; f < total_frames; f++) {
        /* Deterministic gentle camera sweep & occasional walk/fire to exercise all paths */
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

        sim_ms[f] = ms_s;
        rnd_ms[f] = ms_r;
        aud_ms[f] = ms_a;
        frame_ms[f] = ms_t;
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

    printf("=== PROJECT FRONTLINE BENCHMARK ===\n");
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

    game_init(g, cfg);
    int fb_w, fb_h;
    config_res_dims(cfg->res_preset, &fb_w, &fb_h);
    renderer_init(r, fb_w, fb_h);

    char out[512];
    PlatformInput in;
    memset(&in, 0, sizeof(in));

    /* 1. Main Menu */
    g->screen = SCREEN_MAIN_MENU;
    g->battle_time = 1.2f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/01_main_menu.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* Simulate 8 seconds of live battle so squads engage in Warsaw streets! */
    g->screen = SCREEN_PLAYING;
    g->settings.show_fps = true;
    g->fps_smooth = 240.0f;
    for (int f = 0; f < 480; f++) {
        game_step_simulation(g, &in, FIXED_DT);
    }

    /* 2. South Boulevard Advance & Railway Depot Approach (Rifle) */
    g->player.x = 47.5f; g->player.y = 75.5f; g->player.yaw = -FL_HALF_PI; g->player.pitch = 0.04f;
    g->player.weapon = WEAP_RIFLE; g->player.flash_t = 0.0f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/02_transport_approach.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 3. Active Firefight + Live 3D Explosion & Spinning 6-Barrel Minigun! */
    g->player.x = 46.5f; g->player.y = 70.5f; g->player.yaw = -FL_HALF_PI + 0.08f; g->player.pitch = 0.03f;
    g->player.weapon = WEAP_MINIGUN; g->player.flash_t = 0.04f; g->player.minigun_spin_ang = 0.45f;
    game_trigger_explosion(g, 49.5f, 64.5f, 0.35f, 4.8f, 120.0f, true);
    g->explosions[0].age = 0.14f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/03_railway_firefight.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 4. Central Market Square & Derailed Warsaw Tramcar (Higher-Poly MP 38 SMG) */
    g->player.x = 41.5f; g->player.y = 46.5f; g->player.yaw = -FL_HALF_PI + 0.36f; g->player.pitch = 0.08f;
    g->player.weapon = WEAP_SMG; g->player.flash_t = 0.0f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/04_market_square_tram.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 5. Administrative Plaza & Grand Classical Colonnade Palace (Higher-Poly P08 Luger Pistol) */
    g->player.x = 42.5f; g->player.y = 24.5f; g->player.yaw = -FL_HALF_PI + 0.22f; g->player.pitch = 0.08f;
    g->player.weapon = WEAP_PISTOL; g->player.flash_t = 0.0f;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/05_admin_palace.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);

    /* 6. Tab Tactical Scoreboard & Kill Confirmation Overlay */
    g->player.kills = 7;
    g->player.headshots = 3;
    g->player.shots_fired = 19;
    g->player.shots_hit = 14;
    g->show_scoreboard = true;
    renderer_draw_frame(r, g);
    snprintf(out, sizeof(out), "%s/06_tab_scoreboard.ppm", cfg->screenshot_path);
    renderer_save_ppm(r, out);
    g->show_scoreboard = false;

    printf("Saved 6 Warsaw showcase screenshots to %s\n", cfg->screenshot_path);
    game_shutdown(g);
    free(g); free(r);
    return 0;
}
