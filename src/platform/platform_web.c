/* Ultra-Compact WebAssembly Simulation + Audio Core for Project Frontline WebGL2.
   Runs the exact pure C11 Warsaw 1939 simulation, 128-NPC AI, ballistics,
   micro-destruction, 44s ADPCM rock soundtrack & 19 SFX in ~270 KB raw / ~185 KB gzipped! */

#include "platform.h"
#include "../core/game.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define WASM_EXPORT(name) __attribute__((export_name(name)))

static GameState *g_game = NULL;
static int16_t    g_audio_buf[2048 * 2];

static PlatformInput g_live_in;
static PlatformInput g_pending;
static float         g_accum = 0.0f;
static double        g_sim_time = 0.0;

/* Flat zero-copy snapshot buffers read directly by WebGL2 renderer each frame */
static float   g_state_f[48];
static int32_t g_state_i[32];
static float   g_npcs_f[MAX_NPCS * 10];
static int32_t g_npc_n = 0;
static float   g_props_f[MAX_PROPS * 4];
static int32_t g_prop_n = 0;
static float   g_expl_f[MAX_EXPLOSIONS * 6];
static int32_t g_expl_n = 0;
static float   g_gren_f[MAX_GRENADES * 6];
static int32_t g_gren_n = 0;
static float   g_trac_f[MAX_TRACERS * 7];
static int32_t g_trac_n = 0;
static float   g_part_f[MAX_PARTICLES * 9];
static int32_t g_part_n = 0;
static float   g_decal_f[MAX_DECALS * 5];
static int32_t g_decal_n = 0;
static char    g_text_buf[1024];

double platform_time_sec(void) { return g_sim_time; }
size_t platform_rss_bytes(void) { return sizeof(GameState); }
const char *platform_os_name(void) { return "WebAssembly + WebGL2"; }

static void pack_snapshot(void) {
    const GameState *g = g_game;
    const Player *pl = &g->player;

    float cam_x = pl->x, cam_y = pl->y;
    float cam_z = pl->eye_z + sinf(pl->bob_phase) * 0.015f * pl->bob_amp;
    float cam_yaw = pl->yaw;
    float cam_pitch = pl->pitch + pl->recoil_pitch;
    if (pl->cam_shake > 0.001f && g->screen == SCREEN_PLAYING) {
        cam_yaw   += sinf(g->battle_time * 74.0f) * pl->cam_shake;
        cam_pitch += cosf(g->battle_time * 61.0f) * pl->cam_shake * 0.75f;
    }
    if (g->screen == SCREEN_MAIN_MENU) {
        /* Sweeping cinematic vista over Warsaw Central Market & Boulevard */
        cam_x = 47.5f + sinf(g->battle_time * 0.18f) * 3.5f;
        cam_y = 73.5f + cosf(g->battle_time * 0.15f) * 2.5f;
        cam_z = 1.45f;
        cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.22f) * 0.26f;
        cam_pitch = -0.06f;
    }

    const WeaponDef *wd = weapon_get_def(pl->weapon);
    float spd = sqrtf(pl->vx * pl->vx + pl->vy * pl->vy);

    int sp_mask = 0;
    for (int s = 0; s < 4; s++) {
        float sx, sy, syaw;
        if (game_spawn_point_available(g, s, &sx, &sy, &syaw)) sp_mask |= (1 << s);
    }

    g_state_f[0]  = cam_x;
    g_state_f[1]  = cam_y;
    g_state_f[2]  = cam_z;
    g_state_f[3]  = cam_yaw;
    g_state_f[4]  = cam_pitch;
    g_state_f[5]  = g->settings.fov_deg;
    g_state_f[6]  = pl->hp;
    g_state_f[7]  = pl->max_hp;
    g_state_f[8]  = pl->stamina;
    g_state_f[9]  = spd;
    g_state_f[10] = pl->bob_phase;
    g_state_f[11] = pl->bob_amp;
    g_state_f[12] = pl->recoil_pitch;
    g_state_f[13] = pl->cam_shake;
    g_state_f[14] = pl->flash_t;
    g_state_f[15] = (pl->reload_t > 0.0f && wd->reload_time > 0.01f) ? (1.0f - pl->reload_t / wd->reload_time) : 0.0f;
    g_state_f[16] = (pl->switch_t > 0.0f) ? (pl->switch_t / 0.28f) : 0.0f;
    g_state_f[17] = pl->melee_t;
    g_state_f[18] = pl->bolt_sfx_t;
    g_state_f[19] = pl->minigun_spin_ang;
    g_state_f[20] = pl->hurt_flash;
    g_state_f[21] = pl->hurt_dir;
    g_state_f[22] = pl->suppression;
    g_state_f[23] = pl->hit_marker_t;
    g_state_f[24] = pl->kill_marker_t;
    g_state_f[25] = g->battle_time;
    g_state_f[26] = g->attacker_org;
    g_state_f[27] = g->defender_org;
    g_state_f[28] = pl->aiming ? 1.0f : 0.0f;
    g_state_f[29] = pl->stance_z;
    for (int o = 0; o < 3; o++) {
        g_state_f[30 + o * 3 + 0] = g->map.objectives[o].x;
        g_state_f[30 + o * 3 + 1] = g->map.objectives[o].y;
        g_state_f[30 + o * 3 + 2] = g->map.objectives[o].capture;
    }
    g_state_f[39] = (float)sp_mask;
    g_state_f[40] = pl->x;
    g_state_f[41] = pl->y;
    g_state_f[42] = g->settings.audio_volume;
    g_state_f[43] = g->settings.music_volume;
    g_state_f[44] = g->settings.mouse_sensitivity;
    g_state_f[45] = g->settings.invert_y ? 1.0f : 0.0f;
    g_state_f[46] = g->settings.show_fps ? 1.0f : 0.0f;
    g_state_f[47] = pl->vel_z;

    g_state_i[0]  = (int32_t)g->screen;
    g_state_i[1]  = pl->alive ? 1 : 0;
    g_state_i[2]  = (int32_t)pl->weapon;
    g_state_i[3]  = pl->ammo_mag[pl->weapon];
    g_state_i[4]  = pl->ammo_res[pl->weapon];
    g_state_i[5]  = pl->grenades;
    g_state_i[6]  = pl->crouching ? 1 : 0;
    g_state_i[7]  = pl->sprinting ? 1 : 0;
    g_state_i[8]  = pl->aiming ? 1 : 0;
    g_state_i[9]  = pl->grounded ? 1 : 0;
    g_state_i[10] = (pl->reload_t > 0.0f) ? 1 : 0;
    g_state_i[11] = pl->grenade_warn ? 1 : 0;
    g_state_i[12] = pl->kills;
    g_state_i[13] = pl->headshots;
    g_state_i[14] = pl->deaths;
    g_state_i[15] = pl->shots_fired;
    g_state_i[16] = pl->shots_hit;
    g_state_i[17] = pl->score;
    g_state_i[18] = g->attacker_alive;
    g_state_i[19] = g->attacker_manpower_rem;
    g_state_i[20] = g->attacker_casualties;
    g_state_i[21] = g->defender_alive;
    g_state_i[22] = g->defender_manpower_rem;
    g_state_i[23] = g->defender_casualties;
    g_state_i[24] = (int32_t)g->map.objectives[0].owner;
    g_state_i[25] = (int32_t)g->map.objectives[1].owner;
    g_state_i[26] = (int32_t)g->map.objectives[2].owner;
    g_state_i[27] = (int32_t)g->cfg.player_side;
    g_state_i[28] = pl->selected_spawn;
    g_state_i[29] = (int32_t)g->map_rev;
    g_state_i[30] = (int32_t)g->winner;
    g_state_i[31] = g->show_scoreboard ? 1 : 0;

    /* Pack NPCs */
    const NpcPool *np = &g->npcs;
    int nn = 0;
    for (int i = 0; i < np->count; i++) {
        if (!np->active[i]) continue;
        float *o = &g_npcs_f[nn * 10];
        int pose = 0;
        if (np->state[i] == AI_DEAD) pose = 5;
        else if (np->flash_t[i] > 0.0f) pose = 3;
        else if (np->crouching[i]) pose = 4;
        else if (np->vx[i] * np->vx[i] + np->vy[i] * np->vy[i] > 0.12f) pose = 1;
        o[0] = np->x[i];
        o[1] = np->y[i];
        o[2] = np->yaw[i];
        o[3] = (float)np->side[i];
        o[4] = (float)pose;
        o[5] = np->anim_t[i];
        o[6] = np->flash_t[i];
        o[7] = np->hurt_t[i];
        o[8] = (float)np->weapon[i];
        o[9] = (float)np->crouching[i];
        nn++;
    }
    g_npc_n = nn;

    /* Pack Props */
    int pn = 0;
    for (int i = 0; i < g->map.prop_count; i++) {
        const MapProp *pr = &g->map.props[i];
        float *o = &g_props_f[pn * 4];
        o[0] = pr->x; o[1] = pr->y; o[2] = (float)pr->kind; o[3] = pr->scale;
        pn++;
    }
    g_prop_n = pn;

    /* Pack Explosions */
    int en = 0;
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        if (!g->explosions[i].active) continue;
        float *o = &g_expl_f[en * 6];
        o[0] = g->explosions[i].x; o[1] = g->explosions[i].y; o[2] = g->explosions[i].z;
        o[3] = g->explosions[i].age; o[4] = g->explosions[i].max_age; o[5] = g->explosions[i].radius;
        en++;
    }
    g_expl_n = en;

    /* Pack Grenades */
    int gn = 0;
    for (int i = 0; i < MAX_GRENADES; i++) {
        if (!g->grenades[i].active) continue;
        float *o = &g_gren_f[gn * 6];
        o[0] = g->grenades[i].x; o[1] = g->grenades[i].y; o[2] = g->grenades[i].z;
        o[3] = g->grenades[i].spin; o[4] = (float)g->grenades[i].side; o[5] = g->grenades[i].fuse;
        gn++;
    }
    g_gren_n = gn;

    /* Pack Tracers */
    int tn = 0;
    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!g->tracers[i].active) continue;
        float *o = &g_trac_f[tn * 7];
        o[0] = g->tracers[i].x0; o[1] = g->tracers[i].y0; o[2] = g->tracers[i].z0;
        o[3] = g->tracers[i].x1; o[4] = g->tracers[i].y1; o[5] = g->tracers[i].z1;
        o[6] = g->tracers[i].life;
        tn++;
    }
    g_trac_n = tn;

    /* Pack Particles */
    int ptn = 0;
    for (int i = 0; i < MAX_PARTICLES; i++) {
        const Particle *pt = &g->particles[i];
        if (!pt->active) continue;
        float *o = &g_part_f[ptn * 9];
        o[0] = pt->x; o[1] = pt->y; o[2] = pt->z;
        o[3] = pt->life; o[4] = pt->max_life; o[5] = (float)pt->kind;
        o[6] = (float)((pt->color >> 16) & 0xFFu) * (1.0f / 255.0f);
        o[7] = (float)((pt->color >> 8)  & 0xFFu) * (1.0f / 255.0f);
        o[8] = (float)(pt->color & 0xFFu) * (1.0f / 255.0f);
        ptn++;
    }
    g_part_n = ptn;

    /* Pack Persistent Wall Bullet-Hole Decals */
    int dn = 0;
    for (int i = 0; i < MAX_DECALS; i++) {
        if (!g->decals[i].active) continue;
        float *o = &g_decal_f[dn * 5];
        o[0] = g->decals[i].x; o[1] = g->decals[i].y; o[2] = g->decals[i].z;
        o[3] = g->decals[i].nx; o[4] = g->decals[i].ny;
        dn++;
    }
    g_decal_n = dn;

    /* Pack clean UI strings separated by '\n' */
    snprintf(g_text_buf, sizeof(g_text_buf), "%s\n%s\n%s\n%s\n%s\n%s\n%s\n%s",
             weapon_name_for_side(pl->weapon, g->cfg.player_side),
             (pl->kill_popup_t > 0.0f) ? pl->kill_popup : "",
             (pl->score_popup_t > 0.0f) ? pl->score_popup : "",
             (g->banner_timer > 0.0f) ? g->banner_text : "",
             (g->feed[0].timer > 0.0f) ? g->feed[0].text : "",
             (g->feed[1].timer > 0.0f) ? g->feed[1].text : "",
             (g->feed[2].timer > 0.0f) ? g->feed[2].text : "",
             (g->feed[3].timer > 0.0f) ? g->feed[3].text : "");
}

WASM_EXPORT("web_init")
int web_init(uint32_t seed) {
    if (!g_game) g_game = (GameState *)calloc(1, sizeof(GameState));
    if (!g_game) return 0;
    memset(&g_live_in, 0, sizeof(g_live_in));
    memset(&g_pending, 0, sizeof(g_pending));
    g_accum = 0.0f;
    g_sim_time = 0.0;

    BattleConfig cfg;
    config_set_defaults(&cfg);
    if (seed != 0u) cfg.seed = seed;
    game_init(g_game, &cfg);
    pack_snapshot();
    return 1;
}

WASM_EXPORT("web_start_battle")
void web_start_battle(int player_side) {
    if (!g_game) return;
    g_game->cfg.player_side = (player_side == 1) ? SIDE_DEFENDER : SIDE_ATTACKER;
    game_start_battle(g_game);
    g_game->screen = SCREEN_PLAYING;
    memset(&g_live_in, 0, sizeof(g_live_in));
    memset(&g_pending, 0, sizeof(g_pending));
    pack_snapshot();
}

WASM_EXPORT("web_set_screen")
void web_set_screen(int scr) {
    if (!g_game) return;
    g_game->screen = (ScreenMode)fl_clampi(scr, 0, 5);
    pack_snapshot();
}

WASM_EXPORT("web_set_settings")
void web_set_settings(float sens, int invert_y, float sfx_vol, float music_vol, float fov_deg, int show_fps) {
    if (!g_game) return;
    g_game->settings.mouse_sensitivity = fl_clampf(sens, 0.2f, 3.0f);
    g_game->settings.invert_y = (invert_y != 0);
    g_game->settings.audio_volume = fl_clampf(sfx_vol, 0.0f, 1.0f);
    g_game->settings.music_volume = fl_clampf(music_vol, 0.0f, 1.0f);
    g_game->settings.fov_deg = fl_clampf(fov_deg, 60.0f, 110.0f);
    g_game->settings.show_fps = (show_fps != 0);
    audio_set_volume(&g_game->audio, g_game->settings.audio_volume);
    audio_set_music_volume(&g_game->audio, g_game->settings.music_volume);
}

WASM_EXPORT("web_select_spawn")
void web_select_spawn(int slot) {
    if (!g_game) return;
    g_game->player.selected_spawn = fl_clampi(slot, 0, 3);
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

WASM_EXPORT("web_focus_lost")
void web_focus_lost(void) {
    memset(g_live_in.keys, 0, sizeof(g_live_in.keys));
    g_live_in.mouse_left = false;
    g_live_in.mouse_right = false;
    g_pending.focus_lost = true;
}

WASM_EXPORT("web_step")
int web_step(float dt) {
    if (!g_game) return 0;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.10f) dt = 0.10f;
    g_sim_time += (double)dt;

    /* Immediate per-frame raw mouse look (supports true 3D pitch up to +-68 deg!) */
    if (g_game->screen == SCREEN_PLAYING && g_game->player.alive &&
        (g_pending.mouse_dx != 0.0f || g_pending.mouse_dy != 0.0f)) {
        float sens = 0.0022f * g_game->settings.mouse_sensitivity * (g_game->player.aiming ? 0.58f : 1.0f);
        g_game->player.yaw = fl_wrap_angle(g_game->player.yaw + g_pending.mouse_dx * sens);
        float dy_sign = g_game->settings.invert_y ? 1.0f : -1.0f;
        g_game->player.pitch = fl_clampf(g_game->player.pitch + g_pending.mouse_dy * sens * 0.90f * dy_sign, -1.12f, 1.12f);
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
            /* Keep live Warsaw battle background animating smoothly behind the main menu! */
            g_game->battle_time += FIXED_DT;
            if ((g_game->tick_count & 1u) == 0u) {
                npc_update_all(g_game, FIXED_DT * 2.0f);
            }
            g_game->tick_count++;
        } else {
            game_update(g_game, &step_in, FIXED_DT);
        }
        g_accum -= FIXED_DT;
        steps++;
    }

    pack_snapshot();
    return (g_game->screen == SCREEN_PLAYING) ? 1 : 0;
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

WASM_EXPORT("web_get_state_f32")       float   *web_get_state_f32(void)       { return g_state_f; }
WASM_EXPORT("web_get_state_i32")       int32_t *web_get_state_i32(void)       { return g_state_i; }
WASM_EXPORT("web_get_map_cells")       uint8_t *web_get_map_cells(void)       { return g_game ? (uint8_t *)g_game->map.cells : NULL; }
WASM_EXPORT("web_get_npcs_f32")        float   *web_get_npcs_f32(void)        { return g_npcs_f; }
WASM_EXPORT("web_get_npc_count")       int32_t  web_get_npc_count(void)       { return g_npc_n; }
WASM_EXPORT("web_get_props_f32")       float   *web_get_props_f32(void)       { return g_props_f; }
WASM_EXPORT("web_get_prop_count")      int32_t  web_get_prop_count(void)      { return g_prop_n; }
WASM_EXPORT("web_get_explosions_f32")  float   *web_get_explosions_f32(void)  { return g_expl_f; }
WASM_EXPORT("web_get_explosion_count") int32_t  web_get_explosion_count(void) { return g_expl_n; }
WASM_EXPORT("web_get_grenades_f32")    float   *web_get_grenades_f32(void)    { return g_gren_f; }
WASM_EXPORT("web_get_grenade_count")   int32_t  web_get_grenade_count(void)   { return g_gren_n; }
WASM_EXPORT("web_get_tracers_f32")     float   *web_get_tracers_f32(void)     { return g_trac_f; }
WASM_EXPORT("web_get_tracer_count")    int32_t  web_get_tracer_count(void)    { return g_trac_n; }
WASM_EXPORT("web_get_particles_f32")   float   *web_get_particles_f32(void)   { return g_part_f; }
WASM_EXPORT("web_get_particle_count")  int32_t  web_get_particle_count(void)  { return g_part_n; }
WASM_EXPORT("web_get_decals_f32")      float   *web_get_decals_f32(void)      { return g_decal_f; }
WASM_EXPORT("web_get_decal_count")     int32_t  web_get_decal_count(void)     { return g_decal_n; }
WASM_EXPORT("web_get_text_buf")        char    *web_get_text_buf(void)        { return g_text_buf; }
