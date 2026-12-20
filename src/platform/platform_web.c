/* Ultra-Compact Standalone Pure-C11 WebAssembly Bridge for Project Frontline V2.
   Runs the COMPLETE engine in WASM: 128x128 6-zone multi-elevation Operation Citadel,
   16 Nano Banana 3 textures (32.5 KB packed), sculpted 3D humanoid soldiers, Fortnite
   Loot Chests, 4 Game Modes (Conquest / Battle Royale / TDM / Wave Survival),
   cinematic death camera, 44.000s rock BGM & 23 SFX! */

#include "platform.h"
#include "../core/game.h"
#include "../core/render.h"
#include <stdlib.h>
#include <string.h>

#define WASM_EXPORT(name) __attribute__((export_name(name)))

static GameState *g_game = NULL;
static Renderer  *g_rend = NULL;
static uint32_t  *g_rgba = NULL;
static int16_t    g_audio_buf[2048 * 2];

static PlatformInput g_live_in;
static PlatformInput g_pending;
static float         g_accum = 0.0f;
static double        g_sim_time = 0.0;

double platform_time_sec(void) { return g_sim_time; }
size_t platform_rss_bytes(void) { return sizeof(GameState) + sizeof(Renderer); }
const char *platform_os_name(void) { return "WebAssembly (Pure C11)"; }

WASM_EXPORT("web_init")
int web_init(uint32_t seed, int res_preset) {
    if (!g_game) g_game = (GameState *)calloc(1, sizeof(GameState));
    if (!g_rend) g_rend = (Renderer  *)calloc(1, sizeof(Renderer));
    if (!g_rgba) g_rgba = (uint32_t  *)calloc(MAX_FB_W * MAX_FB_H, sizeof(uint32_t));
    if (!g_game || !g_rend || !g_rgba) return 0;

    memset(&g_live_in, 0, sizeof(g_live_in));
    memset(&g_pending, 0, sizeof(g_pending));
    g_accum = 0.0f;
    g_sim_time = 0.0;

    BattleConfig cfg;
    config_set_defaults(&cfg);
    if (seed != 0u) cfg.seed = seed;
    cfg.res_preset = fl_clampi(res_preset, 0, 2);
    game_init(g_game, &cfg);

    int w, h;
    config_res_dims(g_game->settings.res_preset, &w, &h);
    renderer_init(g_rend, w, h);
    return 1;
}

WASM_EXPORT("web_key")
void web_key(int key_code, int down) {
    if (key_code < 0 || key_code >= KEY_COUNT) return;
    bool d = (down != 0);
    if (d && !g_live_in.keys[key_code]) g_pending.keys_pressed[key_code] = true;
    g_live_in.keys[key_code] = d;
}

WASM_EXPORT("web_mouse_btn")
void web_mouse_btn(int btn, int down) {
    bool d = (down != 0);
    if (btn == 0) {
        if (d && !g_live_in.mouse_left) g_pending.mouse_left_pressed = true;
        g_live_in.mouse_left = d;
    } else if (btn == 2 || btn == 1) {
        if (d && !g_live_in.mouse_right) g_pending.mouse_right_pressed = true;
        g_live_in.mouse_right = d;
    }
}

WASM_EXPORT("web_mouse_move")
void web_mouse_move(float dx, float dy) {
    g_pending.mouse_dx += dx;
    g_pending.mouse_dy += dy;
}

WASM_EXPORT("web_mouse_pos")
void web_mouse_pos(int x, int y, int win_w, int win_h) {
    g_live_in.mouse_x = x;
    g_live_in.mouse_y = y;
    g_live_in.win_w   = win_w;
    g_live_in.win_h   = win_h;
}

WASM_EXPORT("web_focus_lost")
void web_focus_lost(void) {
    memset(g_live_in.keys, 0, sizeof(g_live_in.keys));
    g_live_in.mouse_left = false;
    g_live_in.mouse_right = false;
    g_pending.focus_lost = true;
}

WASM_EXPORT("web_step_and_render")
int web_step_and_render(float dt) {
    if (!g_game || !g_rend) return 0;
    if (dt < 0.001f) dt = 0.001f;
    if (dt > 0.10f)  dt = 0.10f;
    g_sim_time += (double)dt;

    /* Zero-latency raw mouse look applied immediately per render frame (both on foot & inside Jeep!) */
    if (g_game->screen == SCREEN_PLAYING && g_game->player.alive &&
        (g_pending.mouse_dx != 0.0f || g_pending.mouse_dy != 0.0f)) {
        float sens = 0.0024f * g_game->settings.mouse_sensitivity * (g_game->player.aiming ? 0.58f : 1.0f);
        if (g_game->player.vehicle_idx >= 0) {
            g_game->player.veh_look_yaw = fl_clampf(g_game->player.veh_look_yaw + g_pending.mouse_dx * sens, -1.15f, 1.15f);
        } else {
            g_game->player.yaw = fl_wrap_angle(g_game->player.yaw + g_pending.mouse_dx * sens);
        }
        float dy_sign = g_game->settings.invert_y ? 1.0f : -1.0f;
        g_game->player.pitch = fl_clampf(g_game->player.pitch + g_pending.mouse_dy * sens * 0.85f * dy_sign, -0.52f, 0.52f);
    }
    g_pending.mouse_dx = 0.0f;
    g_pending.mouse_dy = 0.0f;

    g_accum += dt;
    int steps = 0;
    while (g_accum >= FIXED_DT && steps < 4) {
        PlatformInput step_in = g_live_in;
        memcpy(step_in.keys_pressed, g_pending.keys_pressed, sizeof(step_in.keys_pressed));
        step_in.mouse_left_pressed  = g_pending.mouse_left_pressed;
        step_in.mouse_right_pressed = g_pending.mouse_right_pressed;
        step_in.focus_lost          = g_pending.focus_lost;
        step_in.mouse_dx = 0.0f;
        step_in.mouse_dy = 0.0f;

        memset(g_pending.keys_pressed, 0, sizeof(g_pending.keys_pressed));
        g_pending.mouse_left_pressed  = false;
        g_pending.mouse_right_pressed = false;
        g_pending.focus_lost          = false;

        if (g_game->screen == SCREEN_MAIN_MENU) {
            g_game->battle_time += FIXED_DT;
        }
        game_update(g_game, &step_in, FIXED_DT);
        g_accum -= FIXED_DT;
        steps++;
    }

    int want_w, want_h;
    config_res_dims(g_game->settings.res_preset, &want_w, &want_h);
    if (want_w != g_rend->width || want_h != g_rend->height) {
        renderer_resize(g_rend, want_w, want_h);
    }

    float inst_fps = 1.0f / dt;
    g_game->fps_smooth = (g_game->fps_smooth < 1.0f) ? inst_fps : fl_lerpf(g_game->fps_smooth, inst_fps, 0.1f);

    renderer_draw_frame(g_rend, g_game);

    /* Fast ARGB -> Canvas RGBA8888 swizzle */
    int n = g_rend->width * g_rend->height;
    const uint32_t *src = g_rend->fb;
    uint32_t *dst = g_rgba;
    for (int i = 0; i < n; i++) {
        uint32_t c = src[i];
        uint32_t r = (c >> 16) & 0xFFu;
        uint32_t g = (c >> 8)  & 0xFFu;
        uint32_t b = c & 0xFFu;
        dst[i] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }

    int flags = 0;
    if (g_game->screen == SCREEN_PLAYING) flags |= 1;
    if (g_game->want_fullscreen) {
        flags |= 2;
        g_game->want_fullscreen = false;
    }
    return flags;
}

WASM_EXPORT("web_audio_mix")
int16_t *web_audio_mix(int num_frames) {
    if (num_frames < 1) num_frames = 1;
    if (num_frames > 2048) num_frames = 2048;
    if (!g_game) {
        memset(g_audio_buf, 0, (size_t)num_frames * 2 * sizeof(int16_t));
        return g_audio_buf;
    }
    audio_mix(&g_game->audio, g_audio_buf, num_frames);
    return g_audio_buf;
}

WASM_EXPORT("web_get_fb_ptr")  uint32_t *web_get_fb_ptr(void)  { return g_rgba; }
WASM_EXPORT("web_get_fb_w")    int       web_get_fb_w(void)    { return g_rend ? g_rend->width : 0; }
WASM_EXPORT("web_get_fb_h")    int       web_get_fb_h(void)    { return g_rend ? g_rend->height : 0; }
WASM_EXPORT("web_get_screen")  int       web_get_screen(void)  { return g_game ? (int)g_game->screen : 0; }
