#include "core/types.h"
#include "core/config.h"
#include "core/game.h"
#include "core/render.h"
#include "core/bench.h"
#include "platform/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void audio_bridge_cb(int16_t *out_stereo, int num_frames, void *userdata) {
    GameState *g = (GameState *)userdata;
    audio_mix(&g->audio, out_stereo, num_frames);
}

int main(int argc, char **argv) {
    double t_start = platform_time_sec();

    BattleConfig cfg;
    config_set_defaults(&cfg);
    if (!config_parse_cli(&cfg, argc, argv)) {
        return 0;
    }

    if (cfg.screenshot_path[0]) {
        return run_screenshot_tour(&cfg);
    }

    if (cfg.benchmark_mode) {
        double startup_ms = (platform_time_sec() - t_start) * 1000.0;
        return run_benchmark(&cfg, startup_ms);
    }

    GameState *g = (GameState *)calloc(1, sizeof(GameState));
    Renderer  *r = (Renderer *)calloc(1, sizeof(Renderer));
    if (!g || !r) {
        fprintf(stderr, "Out of memory\n");
        free(g); free(r);
        return 1;
    }

    game_init(g, &cfg);
    int fb_w, fb_h;
    config_res_dims(g->settings.res_preset, &fb_w, &fb_h);
    renderer_init(r, fb_w, fb_h);

    Platform *plat = platform_create("PROJECT FRONTLINE — Warsaw 1939", 1120, 630, audio_bridge_cb, g);
    if (!plat) {
        fprintf(stderr, "Failed to create platform window\n");
        game_shutdown(g);
        free(g); free(r);
        return 1;
    }

    double prev_time = platform_time_sec();
    double accum = 0.0;
    int last_res = g->settings.res_preset;
    PlatformInput in;
    PlatformInput pending;
    memset(&in, 0, sizeof(in));
    memset(&pending, 0, sizeof(pending));

    while (!in.quit_requested && !g->want_quit) {
        double now = platform_time_sec();
        double frame_dt = now - prev_time;
        prev_time = now;
        if (frame_dt > 0.1) frame_dt = 0.1;
        if (frame_dt > 0.0001) {
            float inst_fps = (float)(1.0 / frame_dt);
            g->fps_smooth = (g->fps_smooth < 1.0f) ? inst_fps : fl_lerpf(g->fps_smooth, inst_fps, 0.08f);
        }

        platform_poll_events(plat, &in);
        platform_set_mouse_capture(plat, g->screen == SCREEN_PLAYING);

        /* Latch edge triggers and accumulate mouse deltas so NO click, key press,
           or mouse motion is ever lost between 60 Hz fixed-timestep simulation ticks! */
        memcpy(pending.keys, in.keys, sizeof(in.keys));
        for (int k = 0; k < KEY_COUNT; k++) {
            pending.keys_pressed[k] |= in.keys_pressed[k];
        }
        pending.mouse_left = in.mouse_left;
        pending.mouse_right = in.mouse_right;
        pending.mouse_left_pressed |= in.mouse_left_pressed;
        pending.mouse_right_pressed |= in.mouse_right_pressed;
        pending.mouse_x = in.mouse_x;
        pending.mouse_y = in.mouse_y;
        pending.win_w = in.win_w;
        pending.win_h = in.win_h;
        pending.quit_requested |= in.quit_requested;
        pending.focus_lost |= in.focus_lost;

        /* Apply raw mouse look EVERY render frame for ultra-smooth zero-latency aiming */
        if (g->screen == SCREEN_PLAYING && g->player.alive) {
            float sens = 0.0028f * g->settings.mouse_sensitivity * (g->player.aiming ? 0.58f : 1.0f);
            g->player.yaw = fl_wrap_angle(g->player.yaw + in.mouse_dx * sens);
            float dy_sign = g->settings.invert_y ? 1.0f : -1.0f;
            g->player.pitch = fl_clampf(g->player.pitch + in.mouse_dy * sens * 0.85f * dy_sign, -0.52f, 0.52f);
        }
        pending.mouse_dx = 0.0f;
        pending.mouse_dy = 0.0f;

        if (g->want_fullscreen) {
            g->want_fullscreen = false;
            platform_toggle_fullscreen(plat);
        }

        /* Fixed-timestep simulation update for rock-solid deterministic physics */
        double sim_t0 = platform_time_sec();
        if (g->screen == SCREEN_PLAYING) {
            accum += frame_dt;
            int steps = 0;
            while (accum >= FIXED_DT && steps < 4) {
                game_update(g, &pending, FIXED_DT);
                /* Clear latched one-shot triggers ONLY once consumed by a simulation step */
                memset(pending.keys_pressed, 0, sizeof(pending.keys_pressed));
                pending.mouse_left_pressed = false;
                pending.mouse_right_pressed = false;
                pending.focus_lost = false;
                accum -= FIXED_DT;
                steps++;
            }
        } else {
            accum = 0.0;
            g->battle_time += (float)frame_dt; /* gentle menu backdrop pan */
            game_update(g, &pending, (float)frame_dt);
            memset(pending.keys_pressed, 0, sizeof(pending.keys_pressed));
            pending.mouse_left_pressed = false;
            pending.mouse_right_pressed = false;
            pending.focus_lost = false;
        }
        g->last_sim_ms = (platform_time_sec() - sim_t0) * 1000.0;

        /* Apply dynamic resolution change from settings */
        if (g->settings.res_preset != last_res) {
            last_res = g->settings.res_preset;
            config_res_dims(last_res, &fb_w, &fb_h);
            renderer_resize(r, fb_w, fb_h);
        }

        double rnd_t0 = platform_time_sec();
        renderer_draw_frame(r, g);
        g->last_render_ms = (platform_time_sec() - rnd_t0) * 1000.0;

        platform_present(plat, r->fb, r->width, r->height);
    }

    platform_destroy(plat);
    game_shutdown(g);
    free(g);
    free(r);
    return 0;
}
