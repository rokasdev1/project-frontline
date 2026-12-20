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

#define MAX_GPU_BOXES 4096

static GameState *g_game = NULL;
static Renderer  *g_rend = NULL;
static uint32_t  *g_rgba = NULL;
static int16_t    g_audio_buf[2048 * 2];
static int        g_gl_mode = 0;

/* Zero-copy WebGL2 GPU Bridge Buffers (all static BSS -> zero heap churn!) */
static uint32_t   g_tex_tmp[TEX_SIZE * TEX_SIZE];
static uint8_t    g_map_pack[MAP_W * MAP_H * 10];
static float      g_gpu_hdr[112]; /* Camera, weather, sky/fog, 16 dynamic lights */
static float      g_gpu_boxes[MAX_GPU_BOXES * 12]; /* x,y,z, sx,sy,sz, yaw,pitch, tex, light, glow, pad */
static int        g_gpu_box_count = 0;
static float      g_net_local[8];

static inline void emit_gpu_box(float x, float y, float z, float sx, float sy, float sz,
                                float yaw, float pitch, float tex_id, float light, float glow, float tint_mode) {
    if (g_gpu_box_count >= MAX_GPU_BOXES) return;
    float *o = &g_gpu_boxes[g_gpu_box_count++ * 12];
    o[0] = x; o[1] = y; o[2] = z;
    o[3] = sx; o[4] = sy; o[5] = sz;
    o[6] = yaw; o[7] = pitch;
    o[8] = tex_id; o[9] = light; o[10] = glow; o[11] = tint_mode;
}

static void build_gpu_frame_data(const GameState *g) {
    g_gpu_box_count = 0;

    float cam_x = g->player.x;
    float cam_y = g->player.y;
    float cam_z = g->player.eye_z + sinf(g->player.bob_phase) * 0.015f * g->player.bob_amp;
    float cam_yaw = g->player.alive ? g->player.yaw : g->player.death_cam_yaw;
    float cam_pitch = g->player.alive ? (g->player.pitch + g->player.recoil_pitch) : g->player.death_cam_pitch;
    if (g->player.cam_shake > 0.001f && g->screen == SCREEN_PLAYING && g->player.alive) {
        cam_yaw   += sinf(g->battle_time * 74.0f) * g->player.cam_shake;
        cam_pitch += cosf(g->battle_time * 61.0f) * g->player.cam_shake * 0.75f;
    }
    if (g->screen == SCREEN_MAIN_MENU) {
        if (g->map.id == MAP_METROPOLIS) {
            cam_x = 64.5f; cam_y = 80.5f; cam_z = 1.38f;
            cam_yaw = 0.0f + sinf(g->battle_time * 0.22f) * 0.16f;
        } else if (g->map.id == MAP_ARDENNES) {
            cam_x = 80.5f; cam_y = 112.0f; cam_z = 1.25f;
            cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.25f) * 0.22f;
        } else if (g->map.id == MAP_SUNSCORCH) {
            cam_x = 80.5f; cam_y = 102.0f; cam_z = 1.38f;
            cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.25f) * 0.22f;
        } else {
            cam_x = 63.5f; cam_y = 82.0f; cam_z = 1.18f;
            cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.25f) * 0.22f;
        }
        cam_pitch = 0.03f;
    }

    bool recon_scope = (g->screen == SCREEN_PLAYING && g->player.alive && g->player.vehicle_idx < 0 &&
                        g->player.pclass == CLASS_RECON && g->player.weapon == WEAP_RIFLE && g->player.aiming);
    float fov_deg = fl_clampf(g->settings.fov_deg, 60.0f, 105.0f);
    if (recon_scope) fov_deg *= 0.34f;
    else if (g->player.aiming && g->player.alive) fov_deg *= 0.74f;
    else if (g->player.sprinting && g->player.alive) fov_deg *= (g->player.speed_boost_t > 0.0f ? 1.10f : 1.07f);

    float roll = (!g->player.alive && g->screen == SCREEN_PLAYING) ? g->player.death_roll
                 : ((g->player.alive && g->screen == SCREEN_PLAYING) ? g->player.slide_roll : 0.0f);

    /* Header floats [0..15]: camera, fov, time, weather, lightning, map_id, light_count */
    g_gpu_hdr[0]  = cam_x;
    g_gpu_hdr[1]  = cam_y;
    g_gpu_hdr[2]  = cam_z;
    g_gpu_hdr[3]  = cam_yaw;
    g_gpu_hdr[4]  = cam_pitch;
    g_gpu_hdr[5]  = fov_deg;
    g_gpu_hdr[6]  = roll;
    g_gpu_hdr[7]  = g->battle_time;
    g_gpu_hdr[8]  = g->rain_intensity;
    g_gpu_hdr[9]  = g->night_factor;
    g_gpu_hdr[10] = g->lightning_t;
    g_gpu_hdr[11] = (float)g->map.id;
    g_gpu_hdr[12] = (float)g->dyn_light_count;
    g_gpu_hdr[13] = (g->cfg.mode == MODE_BATTLE_ROYALE) ? g->storm_cx : -999.0f;
    g_gpu_hdr[14] = (g->cfg.mode == MODE_BATTLE_ROYALE) ? g->storm_cy : -999.0f;
    g_gpu_hdr[15] = g->storm_r;

    /* Dynamic lights [16..111]: 16 lights x 6 floats (x,y,z, radius, intensity, packed_rgb) */
    for (int i = 0; i < MAX_DYN_LIGHTS; i++) {
        float *l = &g_gpu_hdr[16 + i * 6];
        if (i < g->dyn_light_count) {
            const DynamicLight *dl = &g->dyn_lights[i];
            l[0] = dl->x; l[1] = dl->y; l[2] = dl->z;
            l[3] = dl->radius; l[4] = dl->intensity;
            l[5] = (float)(dl->color & 0x00FFFFFFu);
        } else {
            l[0] = l[1] = l[2] = l[3] = l[4] = l[5] = 0.0f;
        }
    }

    float max_d2 = 62.0f * 62.0f;

    /* 1. Environmental Multi-Box Textured Props (Bonfires, Linden Trees, Kaunas Fountain, Benches, Lamps, Flags!) */
    for (int i = 0; i < g->map.prop_count; i++) {
        const MapProp *pr = &g->map.props[i];
        float dx = pr->x - cam_x, dy = pr->y - cam_y;
        float d2 = dx * dx + dy * dy;
        if (d2 > max_d2) continue;
        const MapCell *mc = map_at(&g->map, (int)pr->x, (int)pr->y);
        float wz = map_floor_height(mc);
        float lt = (float)mc->light * (1.0f / 255.0f);
        float s = pr->scale;
        switch (pr->kind) {
            case PROP_TREE: {
                emit_gpu_box(pr->x, pr->y, wz + 0.50f * s, 0.24f * s, 0.24f * s, 1.00f * s, 0.2f, 0.0f, (float)TEX_LINDEN_BARK, lt, 0.0f, 0.0f);
                static const float LO[9][4] = {
                    {0.0f, 0.0f, 1.24f, 0.74f}, {0.30f, 0.18f, 1.12f, 0.54f}, {-0.30f, 0.18f, 1.14f, 0.54f},
                    {0.18f, -0.30f, 1.10f, 0.52f}, {-0.24f, -0.24f, 1.15f, 0.52f}, {0.16f, 0.14f, 1.50f, 0.50f},
                    {-0.18f, -0.14f, 1.52f, 0.48f}, {0.0f, 0.0f, 1.72f, 0.40f}, {-0.08f, 0.24f, 1.40f, 0.44f}
                };
                int nl = (d2 < 32.0f * 32.0f) ? 9 : 4;
                for (int k = 0; k < nl; k++) {
                    float sz = LO[k][3] * s;
                    emit_gpu_box(pr->x + LO[k][0] * s, pr->y + LO[k][1] * s, wz + LO[k][2] * s,
                                 sz, sz, sz * 0.78f, pr->x + (float)k * 0.6f, 0.0f, (float)TEX_LINDEN_LEAF, lt, 0.0f, 0.0f);
                }
                break;
            }
            case PROP_SMOKE_FIRE: {
                for (int lg = 0; lg < 5; lg++) {
                    float a = (float)lg * (FL_TAU / 5.0f) + 0.3f;
                    emit_gpu_box(pr->x + cosf(a) * 0.07f * s, pr->y + sinf(a) * 0.07f * s, wz + 0.09f * s,
                                 0.54f * s, 0.11f * s, 0.11f * s, a, 0.28f, (float)TEX_BONFIRE_LOGS, 1.0f, 0.35f, 0.0f);
                }
                for (int f = 0; f < 18; f++) {
                    float ph = fmodf(g->battle_time * (2.6f + (float)(f & 3) * 0.7f) + (float)f * 0.37f, 1.0f);
                    float a = (float)f * 2.399f + g->battle_time * 1.6f;
                    float rad = (1.0f - ph * 0.65f) * 0.22f * s;
                    float sz = (0.14f * (1.0f - ph * 0.68f)) * s;
                    emit_gpu_box(pr->x + cosf(a) * rad, pr->y + sinf(a) * rad, wz + (0.12f + ph * 0.65f) * s,
                                 sz, sz, sz * 1.4f, a, ph * 0.7f, (float)TEX_BONFIRE_LOGS, 1.0f, 2.2f - ph * 1.2f,
                                 (ph < 0.35f) ? 3.0f : 2.0f);
                }
                break;
            }
            case PROP_FOUNTAIN: {
                emit_gpu_box(pr->x, pr->y, wz + 0.18f * s, 2.30f * s, 2.30f * s, 0.36f * s, 0.0f, 0.0f, (float)TEX_LAISVES_PAVE, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x, pr->y, wz + 0.18f * s, 2.24f * s, 2.24f * s, 0.36f * s, 0.785f, 0.0f, (float)TEX_SOBORAS_STONE, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x, pr->y, wz + 0.37f * s, 1.95f * s, 1.95f * s, 0.06f * s, 0.0f, 0.0f, (float)TEX_OASIS_WATER, 1.0f, 0.25f, 0.0f);
                emit_gpu_box(pr->x, pr->y, wz + 0.56f * s, 0.68f * s, 0.68f * s, 0.48f * s, 0.0f, 0.0f, (float)TEX_SOBORAS_STONE, lt, 0.0f, 0.0f);
                for (int j = 0; j < 14; j++) {
                    float ph = fmodf(g->battle_time * 2.2f + (float)j / 14.0f, 1.0f);
                    float a = (float)j * (FL_TAU / 14.0f);
                    float r = (0.14f + ph * 0.72f) * s;
                    float h = (0.66f + sinf(ph * FL_PI) * 0.72f) * s;
                    emit_gpu_box(pr->x + cosf(a) * r, pr->y + sinf(a) * r, wz + h,
                                 0.11f * s, 0.11f * s, 0.17f * s, a, 0.0f, (float)TEX_OASIS_WATER, 1.0f, 0.8f, 4.0f);
                }
                break;
            }
            case PROP_LAMP:
                emit_gpu_box(pr->x, pr->y, wz + 0.16f, 0.20f, 0.20f, 0.32f, 0.0f, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x, pr->y, wz + 0.92f, 0.09f, 0.09f, 1.24f, 0.0f, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x, pr->y, wz + 1.62f, 0.20f, 0.20f, 0.22f, 0.0f, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 1.4f + g->night_factor * 1.2f, 3.0f);
                emit_gpu_box(pr->x, pr->y, wz + 1.76f, 0.28f, 0.28f, 0.07f, 0.0f, 0.0f, (float)TEX_COPPER_DOME, lt, 0.0f, 0.0f);
                break;
            case PROP_BENCH:
                emit_gpu_box(pr->x, pr->y, wz + 0.20f * s, 0.88f * s, 0.32f * s, 0.07f * s, 0.0f, 0.0f, (float)TEX_GUN_WOOD, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x, pr->y - 0.14f * s, wz + 0.34f * s, 0.88f * s, 0.06f * s, 0.22f * s, 0.0f, 0.0f, (float)TEX_GUN_WOOD, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x - 0.34f * s, pr->y, wz + 0.10f * s, 0.07f * s, 0.32f * s, 0.20f * s, 0.0f, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x + 0.34f * s, pr->y, wz + 0.10f * s, 0.07f * s, 0.32f * s, 0.20f * s, 0.0f, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
                break;
            case PROP_CRATE:
                emit_gpu_box(pr->x, pr->y, wz + 0.22f * s, 0.48f * s, 0.48f * s, 0.44f * s, 0.25f, 0.0f, (float)TEX_AMMO_CRATE, lt, 0.0f, 0.0f);
                break;
            case PROP_BARREL:
                emit_gpu_box(pr->x, pr->y, wz + 0.25f * s, 0.38f * s, 0.38f * s, 0.50f * s, 0.3f, 0.0f, (float)TEX_CARGO_HULL, lt, 0.0f, 1.0f);
                emit_gpu_box(pr->x, pr->y, wz + 0.25f * s, 0.41f * s, 0.41f * s, 0.09f * s, 0.3f, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 0.1f, 0.0f);
                break;
            case PROP_PALM:
                emit_gpu_box(pr->x, pr->y, wz + 0.90f * s, 0.18f * s, 0.18f * s, 1.80f * s, 0.1f, 0.04f, (float)TEX_LINDEN_BARK, lt, 0.0f, 0.0f);
                for (int f = 0; f < 6; f++) {
                    float a = (float)f * (FL_TAU / 6.0f) + pr->x * 0.7f;
                    emit_gpu_box(pr->x + cosf(a) * 0.36f * s, pr->y + sinf(a) * 0.36f * s, wz + 1.66f * s,
                                 0.74f * s, 0.18f * s, 0.08f * s, a, -0.32f, (float)TEX_LINDEN_LEAF, lt, 0.0f, 0.0f);
                }
                break;
            case PROP_FLAG_POL:
            case PROP_FLAG_GER:
                emit_gpu_box(pr->x, pr->y, wz + 0.95f, 0.06f, 0.06f, 1.90f, 0.0f, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x + 0.22f, pr->y, wz + 1.62f, 0.44f, 0.04f, 0.28f, sinf(g->battle_time * 4.5f + pr->x) * 0.12f, 0.0f,
                             (pr->kind == PROP_FLAG_POL) ? (float)TEX_SOLDIER_POL : (float)TEX_SOLDIER_GER, 1.0f, 0.15f,
                             (pr->kind == PROP_FLAG_POL) ? 1.0f : 0.0f);
                break;
            default: break;
        }
    }

    /* 2. Loot Chests & Glowing Rarity Pillars */
    for (int i = 0; i < MAX_CRATES; i++) {
        const LootCrate *cr = &g->crates[i];
        if (!cr->active) continue;
        float dx = cr->x - cam_x, dy = cr->y - cam_y;
        if (dx * dx + dy * dy > max_d2) continue;
        float ct = (cr->rarity >= RARITY_LEGENDARY) ? (float)TEX_CHEST_LEGEND : (float)TEX_CHEST_FRONT;
        emit_gpu_box(cr->x, cr->y, cr->z + 0.17f, 0.56f, 0.42f, 0.34f, 0.3f, 0.0f, ct, 1.0f, cr->opened ? 0.0f : 0.35f, 0.0f);
        emit_gpu_box(cr->x, cr->y, cr->z + 0.38f + cr->open_anim * 0.12f, 0.58f, 0.44f, 0.11f, 0.3f, -cr->open_anim * 1.1f, (float)TEX_CHEST_LID, 1.0f, 0.25f, 0.0f);
        if (!cr->opened || cr->beam_t > 0.0f) {
            emit_gpu_box(cr->x, cr->y, cr->z + 1.45f, 0.18f, 0.18f, 2.5f, g->battle_time, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 1.4f, 3.0f);
        }
    }

    /* 3. Vehicles: Scout Jeeps & Rotating-Turret Heavy WWII Tanks! */
    for (int i = 0; i < g->vehicle_count; i++) {
        const Vehicle *veh = &g->vehicles[i];
        if (!veh->active) continue;
        if (g->screen == SCREEN_PLAYING && g->player.vehicle_idx == i) continue;
        float dx = veh->x - cam_x, dy = veh->y - cam_y;
        if (dx * dx + dy * dy > max_d2) continue;
        float lt = (float)map_at(&g->map, (int)veh->x, (int)veh->y)->light * (1.0f / 255.0f);
        float cy = cosf(veh->yaw), sy = sinf(veh->yaw);
        if (veh->kind == VEH_TANK) {
            emit_gpu_box(veh->x - sy * 0.68f, veh->y + cy * 0.68f, veh->z + 0.24f, 2.56f, 0.44f, 0.48f, veh->yaw, 0.0f, (float)TEX_TANK_TREAD, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + sy * 0.68f, veh->y - cy * 0.68f, veh->z + 0.24f, 2.56f, 0.44f, 0.48f, veh->yaw, 0.0f, (float)TEX_TANK_TREAD, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x, veh->y, veh->z + 0.48f, 2.44f, 1.24f, 0.48f, veh->yaw, 0.0f, (float)TEX_TANK_ARMOR, lt, 0.0f, 0.0f);
            float tcy = cosf(veh->turret_yaw), tsy = sinf(veh->turret_yaw);
            emit_gpu_box(veh->x, veh->y, veh->z + 0.88f, 1.18f, 0.96f, 0.44f, veh->turret_yaw, 0.0f, (float)TEX_TANK_ARMOR, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + tcy * 1.18f, veh->y + tsy * 1.18f, veh->z + 0.90f, 1.65f, 0.14f, 0.14f, veh->turret_yaw, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
        } else {
            emit_gpu_box(veh->x, veh->y, veh->z + 0.34f, 1.84f, 0.96f, 0.32f, veh->yaw, 0.0f, (float)TEX_JEEP_BODY, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + cy * 0.52f, veh->y + sy * 0.52f, veh->z + 0.54f, 0.78f, 0.76f, 0.26f, veh->yaw, 0.0f, (float)TEX_JEEP_BODY, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + cy * 0.94f, veh->y + sy * 0.94f, veh->z + 0.48f, 0.10f, 0.76f, 0.28f, veh->yaw, 0.0f, (float)TEX_JEEP_GRILLE, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x - cy * 0.35f, veh->y - sy * 0.35f, veh->z + 0.54f, 0.34f, 0.82f, 0.36f, veh->yaw, 0.0f, (float)TEX_JEEP_INTERIOR, lt, 0.0f, 0.0f);
            const float wx_o[4] = {0.62f, 0.62f, -0.60f, -0.60f};
            const float wy_o[4] = {-0.50f, 0.50f, -0.50f, 0.50f};
            for (int w = 0; w < 4; w++) {
                float px = veh->x + cy * wx_o[w] - sy * wy_o[w];
                float py = veh->y + sy * wx_o[w] + cy * wy_o[w];
                emit_gpu_box(px, py, veh->z + 0.22f, 0.42f, 0.18f, 0.42f, veh->yaw, 0.0f, (float)TEX_JEEP_TIRE, lt, 0.0f, 0.0f);
            }
        }
    }

    /* 4. Sculpted Textured Soldiers, Heavy Bombers, Ace Snipers & P2P Remote Friends! */
    const NpcPool *np = &g->npcs;
    for (int i = 0; i < np->count; i++) {
        if (!np->active[i] || np->state[i] == AI_DEAD) continue;
        float dx = np->x[i] - cam_x, dy = np->y[i] - cam_y;
        if (dx * dx + dy * dy > max_d2) continue;
        float sc = np->is_bomber[i] ? 1.24f : 1.0f;
        float lt = (float)map_at(&g->map, (int)np->x[i], (int)np->y[i])->light * (1.0f / 255.0f);
        float uni = np->is_bomber[i] ? (float)TEX_SOLDIER_BOMBER
                                     : ((np->side[i] == SIDE_ATTACKER) ? (float)TEX_SOLDIER_GER : (float)TEX_SOLDIER_POL);
        float tint = (np->hurt_t[i] > 0.0f) ? 1.0f : 0.0f;
        float cz = np->crouching[i] ? 0.36f : 0.54f;
        float leg_h = np->crouching[i] ? 0.28f : 0.42f;
        float cy = cosf(np->yaw[i]), sy = sinf(np->yaw[i]);
        float sw = sinf(np->anim_t[i] * 5.0f) * 0.08f;
        /* Legs, Torso, Steel Helmet, Weapon + Bomber Pauldrons + Ace Sniper Glint */
        emit_gpu_box(np->x[i] - sy * 0.09f * sc + cy * sw, np->y[i] + cy * 0.09f * sc + sy * sw, np->z[i] + leg_h * 0.5f * sc,
                     0.13f * sc, 0.12f * sc, leg_h * sc, np->yaw[i], 0.0f, uni, lt * 0.82f, 0.0f, tint);
        emit_gpu_box(np->x[i] + sy * 0.09f * sc - cy * sw, np->y[i] - cy * 0.09f * sc - sy * sw, np->z[i] + leg_h * 0.5f * sc,
                     0.13f * sc, 0.12f * sc, leg_h * sc, np->yaw[i], 0.0f, uni, lt * 0.82f, 0.0f, tint);
        emit_gpu_box(np->x[i], np->y[i], np->z[i] + (cz + 0.06f) * sc,
                     0.22f * sc, 0.34f * sc, 0.36f * sc, np->yaw[i], 0.0f, uni, lt, 0.0f, tint);
        if (np->is_bomber[i]) {
            emit_gpu_box(np->x[i] - sy * 0.22f * sc, np->y[i] + cy * 0.22f * sc, np->z[i] + (cz + 0.16f) * sc,
                         0.20f * sc, 0.14f * sc, 0.16f * sc, np->yaw[i], 0.0f, (float)TEX_TANK_ARMOR, lt, 0.0f, 0.0f);
            emit_gpu_box(np->x[i] + sy * 0.22f * sc, np->y[i] - cy * 0.22f * sc, np->z[i] + (cz + 0.16f) * sc,
                         0.20f * sc, 0.14f * sc, 0.16f * sc, np->yaw[i], 0.0f, (float)TEX_TANK_ARMOR, lt, 0.0f, 0.0f);
        }
        emit_gpu_box(np->x[i], np->y[i], np->z[i] + (cz + 0.33f) * sc,
                     0.19f * sc, 0.19f * sc, 0.18f * sc, np->yaw[i], 0.0f,
                     np->helmet_off[i] ? (float)TEX_GUN_WOOD : (float)TEX_HELMET_STEEL, lt, 0.0f, tint);
        emit_gpu_box(np->x[i] + cy * 0.28f * sc, np->y[i] + sy * 0.28f * sc, np->z[i] + (cz + 0.08f) * sc,
                     0.56f * sc, 0.07f * sc, 0.08f * sc, np->yaw[i], 0.0f, (float)TEX_GUN_METAL, lt, np->flash_t[i] > 0.0f ? 2.0f : 0.0f, 0.0f);
        if (np->is_sniper[i]) {
            emit_gpu_box(np->x[i] + cy * 0.32f, np->y[i] + sy * 0.32f, np->z[i] + (cz + 0.28f),
                         0.22f, 0.22f, 0.22f, g->battle_time * 4.0f, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 3.0f, 4.0f);
        }
    }

    /* Remote P2P Friends */
    for (int i = 0; i < MAX_REMOTE; i++) {
        const RemotePlayer *rp = &g->remote_players[i];
        if (!rp->active) continue;
        float uni = (rp->side == SIDE_ATTACKER) ? (float)TEX_SOLDIER_GER : (float)TEX_SOLDIER_POL;
        emit_gpu_box(rp->x, rp->y, rp->z + 0.56f, 0.24f, 0.36f, 0.52f, rp->yaw, 0.0f, uni, 1.0f, 0.1f, 0.0f);
        emit_gpu_box(rp->x, rp->y, rp->z + 0.90f, 0.20f, 0.20f, 0.19f, rp->yaw, 0.0f, (float)TEX_HELMET_STEEL, 1.0f, 0.1f, 0.0f);
        emit_gpu_box(rp->x, rp->y, rp->z + 1.18f, 0.12f, 0.12f, 0.12f, g->battle_time * 3.0f, 0.0f, (float)TEX_OASIS_WATER, 1.0f, 1.6f, 4.0f);
    }

    /* 5. Verlet Ragdolls, Bouncing Brick Debris, Gadgets, Drops, Planes, Stuka, Convoy, Explosions & Volumetric Smoke! */
    for (int i = 0; i < MAX_RAGDOLLS; i++) {
        const Ragdoll *rg = &g->ragdolls[i];
        if (!rg->active) continue;
        float uni = rg->is_bomber ? (float)TEX_SOLDIER_BOMBER
                                  : ((rg->side == SIDE_ATTACKER) ? (float)TEX_SOLDIER_GER : (float)TEX_SOLDIER_POL);
        float by = atan2f(rg->py[1] - rg->py[0], rg->px[1] - rg->px[0]);
        emit_gpu_box((rg->px[0] + rg->px[1]) * 0.5f, (rg->py[0] + rg->py[1]) * 0.5f, (rg->pz[0] + rg->pz[1]) * 0.5f,
                     0.36f, 0.28f, 0.18f, by, 0.0f, uni, 0.85f, 0.0f, 0.0f);
        emit_gpu_box(rg->px[2], rg->py[2], rg->pz[2], 0.18f, 0.18f, 0.18f, by, 0.0f, (float)TEX_HELMET_STEEL, 0.85f, 0.0f, 0.0f);
        emit_gpu_box((rg->px[0] + rg->px[3]) * 0.5f, (rg->py[0] + rg->py[3]) * 0.5f, (rg->pz[0] + rg->pz[3]) * 0.5f,
                     0.36f, 0.22f, 0.14f, by, 0.0f, uni, 0.72f, 0.0f, 0.0f);
    }
    for (int i = 0; i < MAX_DEBRIS; i++) {
        const DebrisChunk *db = &g->debris[i];
        if (!db->active) continue;
        emit_gpu_box(db->x, db->y, db->z, db->size * 2.0f, db->size * 1.4f, db->size * 1.1f,
                     db->rot, db->rot * 0.6f, (float)db->tex_id, 0.9f, 0.0f, 0.0f);
    }
    for (int i = 0; i < MAX_GADGETS; i++) {
        const GadgetCrate *gc = &g->gadgets[i];
        if (!gc->active) continue;
        emit_gpu_box(gc->x, gc->y, gc->z + 0.16f, 0.52f, 0.40f, 0.32f, 0.3f, 0.0f,
                     (gc->kind == 0) ? (float)TEX_MEDKIT_CASE : (float)TEX_AMMO_CRATE, 1.0f, 0.25f, 0.0f);
    }
    for (int i = 0; i < MAX_DROPS; i++) {
        const SupplyDrop *sd = &g->drops[i];
        if (!sd->active) continue;
        emit_gpu_box(sd->x, sd->y, sd->z + 0.38f, 0.86f, 0.86f, 0.76f, sd->sway_t * 0.2f, 0.0f, (float)TEX_CHEST_LEGEND, 1.0f, 0.5f, 0.0f);
        emit_gpu_box(sd->x, sd->y, sd->z + 2.35f, 2.8f, 2.8f, 0.45f, 0.0f, 0.0f, (float)TEX_SOBORAS_STONE, 1.0f, 0.15f, 0.0f);
    }
    for (int i = 0; i < MAX_PLANES; i++) {
        const SkyPlane *sp = &g->planes[i];
        if (!sp->active) continue;
        emit_gpu_box(sp->x, sp->y, sp->z, 3.8f, 0.55f, 0.50f, sp->yaw, 0.0f, (float)TEX_TANK_ARMOR, 1.0f, 0.0f, 0.0f);
        emit_gpu_box(sp->x, sp->y, sp->z, 1.1f, 4.90f, 0.16f, sp->yaw, 0.0f, (float)TEX_TANK_ARMOR, 1.0f, 0.0f, 0.0f);
    }
    if (g->stuka.active) {
        const StukaEvent *st = &g->stuka;
        float pt = (st->vz < 0.0f) ? 0.36f : -0.30f;
        emit_gpu_box(st->x, st->y, st->z, 4.4f, 0.68f, 0.64f, st->yaw, pt, (float)TEX_TANK_ARMOR, 1.0f, 0.2f, 0.0f);
        emit_gpu_box(st->x, st->y, st->z, 1.2f, 6.20f, 0.18f, st->yaw, pt, (float)TEX_TANK_ARMOR, 1.0f, 0.2f, 0.0f);
    }
    if (g->convoy.active) {
        const ArmoredConvoy *cv = &g->convoy;
        emit_gpu_box(cv->x, cv->y, cv->z + 0.46f, 2.96f, 1.36f, 0.68f, cv->yaw, 0.0f, (float)TEX_TANK_ARMOR, 1.0f, 0.1f, 1.0f);
        emit_gpu_box(cv->x, cv->y, cv->z + 0.94f, 0.96f, 0.84f, 0.40f, cv->yaw, 0.0f, (float)TEX_GUN_METAL, 1.0f, cv->flash_t > 0.0f ? 2.0f : 0.0f, 0.0f);
    }
    for (int i = 0; i < MAX_ROCKETS; i++) {
        const Rocket *rk = &g->rockets[i];
        if (!rk->active) continue;
        emit_gpu_box(rk->x, rk->y, rk->z, 0.45f, 0.12f, 0.12f, rk->yaw, rk->pitch, (float)TEX_BONFIRE_LOGS, 1.0f, 2.8f, 3.0f);
    }
    for (int i = 0; i < MAX_GRENADES; i++) {
        const Grenade *gr = &g->grenades[i];
        if (!gr->active) continue;
        emit_gpu_box(gr->x, gr->y, gr->z, 0.12f, 0.12f, 0.16f, gr->spin, gr->spin * 0.7f, (float)TEX_GUN_METAL, 1.0f, 0.8f, 2.0f);
    }
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        const Explosion *ex = &g->explosions[i];
        if (!ex->active) continue;
        float u = ex->age / ex->max_age;
        float rad = ex->radius * 0.44f * (0.25f + 0.75f * sinf(fl_clampf(u * 1.45f, 0.0f, 1.0f) * FL_HALF_PI));
        if (u < 0.62f) {
            emit_gpu_box(ex->x, ex->y, ex->z + 0.2f + u * 0.5f, rad, rad, rad * 1.1f, ex->age * 5.0f, 0.35f, (float)TEX_BONFIRE_LOGS, 1.0f, 3.0f, 3.0f);
        }
        emit_gpu_box(ex->x, ex->y, ex->z + 0.5f + u * 1.6f, rad * 1.1f, rad * 1.1f, rad * 0.9f, -ex->age * 2.0f, 0.2f, (float)TEX_SCORCH_RUBBLE, 0.45f, 0.0f, 0.0f);
    }
    for (int i = 0; i < MAX_SMOKES; i++) {
        const SmokeCloud *sm = &g->smokes[i];
        if (!sm->active) continue;
        float r = sm->radius * (0.5f + 0.5f * (1.0f - sm->life / sm->max_life));
        emit_gpu_box(sm->x, sm->y, sm->z + 0.6f, r * 1.2f, r * 1.2f, r * 0.95f, g->battle_time * 0.25f + (float)i, 0.0f, (float)TEX_SCORCH_RUBBLE, 0.65f, 0.0f, 5.0f);
    }
    for (int i = 0; i < MAX_TRACERS; i++) {
        const Tracer *tr = &g->tracers[i];
        if (!tr->active) continue;
        float mx = (tr->x0 + tr->x1) * 0.5f, my = (tr->y0 + tr->y1) * 0.5f, mz = (tr->z0 + tr->z1) * 0.5f;
        float dx = tr->x1 - tr->x0, dy = tr->y1 - tr->y0;
        float len = fminf(sqrtf(dx * dx + dy * dy), 18.0f);
        emit_gpu_box(mx, my, mz, len, 0.035f, 0.035f, atan2f(dy, dx), 0.0f, (float)TEX_GUN_GOLD, 1.0f, 2.8f, 3.0f);
    }
}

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

    if (g_gl_mode) {
        renderer_draw_hud_only(g_rend, g_game);
        build_gpu_frame_data(g_game);
    } else {
        renderer_draw_frame(g_rend, g_game);
    }

    /* Fast ARGB -> Canvas RGBA8888 swizzle (preserving transparent alpha in WebGL2 HUD-overlay mode!) */
    int n = g_rend->width * g_rend->height;
    const uint32_t *src = g_rend->fb;
    uint32_t *dst = g_rgba;
    if (g_gl_mode) {
        for (int i = 0; i < n; i++) {
            uint32_t c = src[i];
            uint32_t a = (c >> 24) & 0xFFu;
            if (a == 0u) { dst[i] = 0u; continue; }
            uint32_t r = (c >> 16) & 0xFFu;
            uint32_t g = (c >> 8)  & 0xFFu;
            uint32_t b = c & 0xFFu;
            dst[i] = (a << 24) | (b << 16) | (g << 8) | r;
        }
    } else {
        for (int i = 0; i < n; i++) {
            uint32_t c = src[i];
            uint32_t r = (c >> 16) & 0xFFu;
            uint32_t g = (c >> 8)  & 0xFFu;
            uint32_t b = c & 0xFFu;
            dst[i] = 0xFF000000u | (b << 16) | (g << 8) | r;
        }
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

/* Native 4K WebGL2 Zero-Copy Exports */
WASM_EXPORT("web_set_render_mode") void web_set_render_mode(int gl_mode) { g_gl_mode = gl_mode ? 1 : 0; }
WASM_EXPORT("web_get_tex_count")   int  web_get_tex_count(void) { return TEX_COUNT; }
WASM_EXPORT("web_get_tex_rgba")
uint32_t *web_get_tex_rgba(int idx) {
    if (!g_game || idx < 0 || idx >= TEX_COUNT) return g_tex_tmp;
    const uint32_t *src = g_game->assets.textures[idx];
    for (int i = 0; i < TEX_SIZE * TEX_SIZE; i++) {
        uint32_t c = src[i];
        uint32_t r = (c >> 16) & 0xFFu, g = (c >> 8) & 0xFFu, b = c & 0xFFu;
        g_tex_tmp[i] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
    return g_tex_tmp;
}
WASM_EXPORT("web_get_map_rev") uint32_t web_get_map_rev(void) { return g_game ? g_game->map_rev : 0u; }
WASM_EXPORT("web_get_map_w")   int      web_get_map_w(void)   { return g_game ? g_game->map.width : 0; }
WASM_EXPORT("web_get_map_h")   int      web_get_map_h(void)   { return g_game ? g_game->map.height : 0; }
WASM_EXPORT("web_pack_map_grid")
uint8_t *web_pack_map_grid(void) {
    if (!g_game) return g_map_pack;
    int W = g_game->map.width, H = g_game->map.height;
    int k = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const MapCell *c = &g_game->map.cells[y * MAP_W + x];
            g_map_pack[k++] = c->kind;
            g_map_pack[k++] = c->wall_tex;
            g_map_pack[k++] = c->upper_tex;
            g_map_pack[k++] = c->floor_tex;
            g_map_pack[k++] = c->height_q;
            g_map_pack[k++] = c->floor_h_q;
            g_map_pack[k++] = c->flags;
            g_map_pack[k++] = c->light;
            g_map_pack[k++] = c->scorch;
            g_map_pack[k++] = c->roof_tex;
        }
    }
    return g_map_pack;
}
WASM_EXPORT("web_get_gpu_hdr")       float *web_get_gpu_hdr(void)       { return g_gpu_hdr; }
WASM_EXPORT("web_get_gpu_boxes")     float *web_get_gpu_boxes(void)     { return g_gpu_boxes; }
WASM_EXPORT("web_get_gpu_box_count") int    web_get_gpu_box_count(void) { return g_gpu_box_count; }

/* #10 Serverless Peer-to-Peer WebRTC Multiplayer Sync Exports */
WASM_EXPORT("web_net_get_local")
float *web_net_get_local(void) {
    if (!g_game) return g_net_local;
    g_net_local[0] = g_game->player.x;
    g_net_local[1] = g_game->player.y;
    g_net_local[2] = g_game->player.pos_z;
    g_net_local[3] = g_game->player.yaw;
    g_net_local[4] = (float)g_game->player.weapon;
    g_net_local[5] = (g_game->player.flash_t > 0.0f) ? 1.0f : 0.0f;
    g_net_local[6] = (float)g_game->cfg.player_side;
    g_net_local[7] = g_game->player.hp;
    return g_net_local;
}
WASM_EXPORT("web_net_set_remote")
void web_net_set_remote(int slot, float x, float y, float z, float yaw, int weapon, int firing, int side) {
    if (!g_game || slot < 0 || slot >= MAX_REMOTE) return;
    RemotePlayer *rp = &g_game->remote_players[slot];
    rp->active = true;
    rp->x = x; rp->y = y; rp->z = z; rp->yaw = yaw;
    rp->weapon = (uint8_t)weapon; rp->firing = (uint8_t)firing; rp->side = (uint8_t)side;
    rp->hp = 100.0f; rp->timeout = 5.0f;
}
