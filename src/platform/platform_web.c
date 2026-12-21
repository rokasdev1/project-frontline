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

#define MAX_GPU_BOXES   4096
#define MAX_GPU_SPRITES 1024

static GameState *g_game = NULL;
static Renderer  *g_rend = NULL;
static uint32_t  *g_rgba = NULL;
static int16_t    g_audio_buf[2048 * 2];
static int        g_gl_mode = 0;

/* Zero-copy WebGL2 GPU Bridge Buffers (all static BSS -> zero heap churn!) */
static uint32_t   g_tex_tmp[TEX_SIZE * TEX_SIZE];
static uint8_t    g_map_pack[MAP_W * MAP_H * 10];
static float      g_gpu_hdr[112]; /* Camera, weather, sky/fog, 16 dynamic lights */
static float      g_gpu_boxes[MAX_GPU_BOXES * 12];     /* x,y,z, sx,sy,sz, yaw,pitch, tex, light, glow, tint */
static int        g_gpu_box_count = 0;
static float      g_gpu_sprites[MAX_GPU_SPRITES * 8];  /* x,y,z, w,h, tex, light, flags (1=fullbright,2=hurt,4=flipX,8=smoke) */
static int        g_gpu_sprite_count = 0;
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

static inline void emit_gpu_sprite(float x, float y, float z, float w, float h,
                                   float tex_id, float light, float flags) {
    if (g_gpu_sprite_count >= MAX_GPU_SPRITES) return;
    float *o = &g_gpu_sprites[g_gpu_sprite_count++ * 8];
    o[0] = x; o[1] = y; o[2] = z;
    o[3] = w; o[4] = h;
    o[5] = tex_id; o[6] = light; o[7] = flags;
}

static void build_gpu_frame_data(const GameState *g) {
    g_gpu_box_count = 0;
    g_gpu_sprite_count = 0;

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
        if (g->map.id == MAP_FORTRESS) {
            cam_x = 56.5f; cam_y = 95.5f; cam_z = 0.85f;
            cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.20f) * 0.12f;
        } else if (g->map.id == MAP_METROPOLIS) {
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
            case PROP_TREE:
                /* Lush Hand-Drawn 128x128 DOOM Pixel-Art Linden Tree Sprite! */
                emit_gpu_sprite(pr->x, pr->y, wz + 1.48f * s, 2.75f * s, 3.05f * s,
                                (float)TEX_SPR_TREE, lt, (((int)pr->x) & 1) ? 4.0f : 0.0f);
                break;
            case PROP_BRAZIER: {
                /* Authentic 2-Frame Roaring DOOM Stone Torch Brazier (Ref #2!) */
                int bf = ((int)(g->battle_time * 7.5f + pr->x * 2.0f)) & 1;
                emit_gpu_sprite(pr->x, pr->y, wz + 0.92f * s, 1.05f * s, 1.88f * s,
                                bf ? (float)TEX_SPR_BRAZIER1 : (float)TEX_SPR_BRAZIER0, 1.0f, 1.0f);
                break;
            }
            case PROP_FOUNTAIN:
                /* Monumental Hand-Drawn 128x128 DOOM Pixel-Art Tiered Stone Fountain! */
                emit_gpu_sprite(pr->x, pr->y, wz + 1.25f * s, 3.20f * s, 2.60f * s,
                                (float)TEX_SPR_FOUNTAIN, 1.0f, 0.0f);
                break;
            case PROP_LAMP:
                if (g->map.id == MAP_FORTRESS) {
                    /* Wall-Mounted Glowing Crimson-Red Emergency Bunker Bulkhead Cage Light (Ref #3!) */
                    emit_gpu_box(pr->x, pr->y, wz + 1.92f, 0.14f, 0.22f, 0.16f, 0.0f, 0.0f, (float)TEX_GUN_METAL, 0.8f, 0.0f, 0.0f);
                    emit_gpu_box(pr->x, pr->y, wz + 1.90f, 0.16f, 0.16f, 0.12f, 0.0f, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 3.2f, 1.0f);
                } else {
                    /* Hand-Drawn Ornate Cast-Iron Night Street Lamp Sprite with Glowing Golden Lantern! */
                    emit_gpu_sprite(pr->x, pr->y, wz + 1.26f, 1.10f, 2.52f, (float)TEX_SPR_LAMP, 1.0f, 1.0f);
                }
                break;
            case PROP_BENCH:
                emit_gpu_box(pr->x, pr->y, wz + 0.20f * s, 0.88f * s, 0.32f * s, 0.07f * s, 0.0f, 0.0f, (float)TEX_GUN_WOOD, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x, pr->y - 0.14f * s, wz + 0.34f * s, 0.88f * s, 0.06f * s, 0.22f * s, 0.0f, 0.0f, (float)TEX_GUN_WOOD, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x - 0.34f * s, pr->y, wz + 0.10f * s, 0.07f * s, 0.32f * s, 0.20f * s, 0.0f, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
                emit_gpu_box(pr->x + 0.34f * s, pr->y, wz + 0.10f * s, 0.07f * s, 0.32f * s, 0.20f * s, 0.0f, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
                break;
            case PROP_CRATE:
                emit_gpu_box(pr->x, pr->y, wz + 0.28f * s, 0.58f * s, 0.58f * s, 0.56f * s, 0.08f, 0.0f, (float)TEX_CHEST_FRONT, lt, 0.0f, 0.0f);
                if (g->map.id == MAP_FORTRESS && (((int)(pr->x + pr->y)) & 1)) {
                    /* Double-stacked bunker crates like Ref #3! */
                    emit_gpu_box(pr->x + 0.04f, pr->y - 0.03f, wz + 0.80f * s, 0.50f * s, 0.50f * s, 0.48f * s, 0.22f, 0.0f, (float)TEX_CHEST_FRONT, lt, 0.0f, 0.0f);
                }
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

    /* 2. Weapon-Grade Sculpted Loot Chests + Spiraling Micro-Spark Rarity Fountain (NO blocky pillars!) */
    for (int i = 0; i < MAX_CRATES; i++) {
        const LootCrate *cr = &g->crates[i];
        if (!cr->active) continue;
        float dx = cr->x - cam_x, dy = cr->y - cam_y;
        if (dx * dx + dy * dy > max_d2) continue;
        float ct = (cr->rarity >= RARITY_LEGENDARY) ? (float)TEX_CHEST_LEGEND : (float)TEX_CHEST_FRONT;
        float cy = cosf(0.3f), sy = sinf(0.3f);
        /* Main chest box + iron reinforcement bands + brass lock clasp + beveled lid */
        emit_gpu_box(cr->x, cr->y, cr->z + 0.17f, 0.56f, 0.40f, 0.32f, 0.3f, 0.0f, ct, 1.0f, cr->opened ? 0.0f : 0.25f, 0.0f);
        emit_gpu_box(cr->x - cy * 0.22f, cr->y - sy * 0.22f, cr->z + 0.18f, 0.07f, 0.43f, 0.35f, 0.3f, 0.0f, (float)TEX_GUN_METAL, 1.0f, 0.0f, 0.0f);
        emit_gpu_box(cr->x + cy * 0.22f, cr->y + sy * 0.22f, cr->z + 0.18f, 0.07f, 0.43f, 0.35f, 0.3f, 0.0f, (float)TEX_GUN_METAL, 1.0f, 0.0f, 0.0f);
        emit_gpu_box(cr->x - sy * 0.21f, cr->y + cy * 0.21f, cr->z + 0.24f, 0.12f, 0.05f, 0.11f, 0.3f, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 0.9f, 3.0f);
        emit_gpu_box(cr->x, cr->y, cr->z + 0.37f + cr->open_anim * 0.14f, 0.60f, 0.44f, 0.10f, 0.3f, -cr->open_anim * 1.15f, (float)TEX_CHEST_LID, 1.0f, 0.22f, 0.0f);
        if (!cr->opened || cr->beam_t > 0.0f) {
            float tm = (cr->rarity >= RARITY_LEGENDARY) ? 3.0f : ((cr->rarity == RARITY_EPIC) ? 2.0f : 4.0f);
            for (int k = 0; k < 8; k++) {
                float ph = fmodf(g->battle_time * 1.1f + (float)k * 0.125f, 1.0f);
                float a = g->battle_time * 2.8f + (float)k * (FL_TAU / 8.0f);
                float rr = 0.26f * (1.0f - ph * 0.55f);
                float sz = 0.075f * (1.0f - ph * 0.5f);
                emit_gpu_box(cr->x + cosf(a) * rr, cr->y + sinf(a) * rr, cr->z + 0.44f + ph * 1.65f,
                             sz, sz, sz * 1.4f, a, ph * 1.2f, (float)TEX_GUN_GOLD, 1.0f, 2.2f * (1.0f - ph * 0.5f), tm);
            }
        }
    }

    /* 3. Weapon-Grade Sculpted Vehicles: 18-Part Heavy WWII Tanks & 16-Part Scout Jeeps! */
    for (int i = 0; i < g->vehicle_count; i++) {
        const Vehicle *veh = &g->vehicles[i];
        if (!veh->active) continue;
        if (g->screen == SCREEN_PLAYING && g->player.vehicle_idx == i) continue;
        float dx = veh->x - cam_x, dy = veh->y - cam_y;
        if (dx * dx + dy * dy > max_d2) continue;
        float lt = (float)map_at(&g->map, (int)veh->x, (int)veh->y)->light * (1.0f / 255.0f);
        float cy = cosf(veh->yaw), sy = sinf(veh->yaw);
        if (veh->kind == VEH_TANK) {
            /* Articulated Treads + Armored Side Skirts + 4 Roadwheel Bogies per side */
            emit_gpu_box(veh->x - sy * 0.68f, veh->y + cy * 0.68f, veh->z + 0.23f, 2.60f, 0.42f, 0.44f, veh->yaw, 0.0f, (float)TEX_TANK_TREAD, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + sy * 0.68f, veh->y - cy * 0.68f, veh->z + 0.23f, 2.60f, 0.42f, 0.44f, veh->yaw, 0.0f, (float)TEX_TANK_TREAD, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x - sy * 0.78f, veh->y + cy * 0.78f, veh->z + 0.42f, 2.48f, 0.10f, 0.24f, veh->yaw, 0.0f, (float)TEX_TANK_ARMOR, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + sy * 0.78f, veh->y - cy * 0.78f, veh->z + 0.42f, 2.48f, 0.10f, 0.24f, veh->yaw, 0.0f, (float)TEX_TANK_ARMOR, lt, 0.0f, 0.0f);
            /* Main Armored Hull + Sloped Front Glacis + Rear Engine Deck + Glowing Exhaust Louvers */
            emit_gpu_box(veh->x, veh->y, veh->z + 0.48f, 2.32f, 1.24f, 0.44f, veh->yaw, 0.0f, (float)TEX_TANK_ARMOR, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + cy * 1.18f, veh->y + sy * 1.18f, veh->z + 0.42f, 0.56f, 1.20f, 0.34f, veh->yaw, 0.38f, (float)TEX_TANK_ARMOR, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x - cy * 0.85f, veh->y - sy * 0.85f, veh->z + 0.72f, 0.62f, 0.96f, 0.09f, veh->yaw, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
            /* Twin Glowing Front Headlights */
            emit_gpu_box(veh->x + cy * 1.32f - sy * 0.46f, veh->y + sy * 1.32f + cy * 0.46f, veh->z + 0.56f, 0.12f, 0.14f, 0.14f, veh->yaw, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 1.8f + g->night_factor * 1.2f, 3.0f);
            emit_gpu_box(veh->x + cy * 1.32f + sy * 0.46f, veh->y + sy * 1.32f - cy * 0.46f, veh->z + 0.56f, 0.12f, 0.14f, 0.14f, veh->yaw, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 1.8f + g->night_factor * 1.2f, 3.0f);
            /* Rotating Turret + Rear Bustle + Commander Cupola + Mantlet + Stepped 88mm Barrel + Muzzle Brake */
            float tcy = cosf(veh->turret_yaw), tsy = sinf(veh->turret_yaw);
            emit_gpu_box(veh->x, veh->y, veh->z + 0.88f, 1.18f, 0.96f, 0.42f, veh->turret_yaw, 0.0f, (float)TEX_TANK_ARMOR, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x - tcy * 0.62f, veh->y - tsy * 0.62f, veh->z + 0.90f, 0.34f, 0.78f, 0.32f, veh->turret_yaw, 0.0f, (float)TEX_TANK_ARMOR, lt * 0.92f, 0.0f, 0.0f);
            emit_gpu_box(veh->x - tcy * 0.15f - tsy * 0.22f, veh->y - tsy * 0.15f + tcy * 0.22f, veh->z + 1.14f, 0.34f, 0.34f, 0.16f, veh->turret_yaw, 0.0f, (float)TEX_HELMET_STEEL, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + tcy * 0.60f, veh->y + tsy * 0.60f, veh->z + 0.88f, 0.24f, 0.56f, 0.26f, veh->turret_yaw, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + tcy * 1.24f, veh->y + tsy * 1.24f, veh->z + 0.89f, 1.48f, 0.13f, 0.13f, veh->turret_yaw, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + tcy * 2.02f, veh->y + tsy * 2.02f, veh->z + 0.89f, 0.22f, 0.19f, 0.18f, veh->turret_yaw, 0.0f, (float)TEX_GUN_METAL, lt, veh->mg_flash_t > 0.0f ? 2.5f : 0.0f, 0.0f);
        } else {
            /* Sculpted WWII Scout Jeep: Chassis + Bumper + Hood + Slatted Grille + Headlights + Windshield + Rollbar + Spare Tire + 4 Wheels */
            emit_gpu_box(veh->x, veh->y, veh->z + 0.34f, 1.86f, 0.96f, 0.30f, veh->yaw, 0.0f, (float)TEX_JEEP_BODY, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + cy * 1.00f, veh->y + sy * 1.00f, veh->z + 0.28f, 0.10f, 1.02f, 0.12f, veh->yaw, 0.0f, (float)TEX_GUN_METAL, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + cy * 0.52f, veh->y + sy * 0.52f, veh->z + 0.54f, 0.80f, 0.78f, 0.24f, veh->yaw, 0.0f, (float)TEX_JEEP_BODY, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + cy * 0.95f, veh->y + sy * 0.95f, veh->z + 0.48f, 0.09f, 0.76f, 0.28f, veh->yaw, 0.0f, (float)TEX_JEEP_GRILLE, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x + cy * 0.98f - sy * 0.30f, veh->y + sy * 0.98f + cy * 0.30f, veh->z + 0.52f, 0.09f, 0.12f, 0.12f, veh->yaw, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 1.5f + g->night_factor * 1.4f, 3.0f);
            emit_gpu_box(veh->x + cy * 0.98f + sy * 0.30f, veh->y + sy * 0.98f - cy * 0.30f, veh->z + 0.52f, 0.09f, 0.12f, 0.12f, veh->yaw, 0.0f, (float)TEX_GUN_GOLD, 1.0f, 1.5f + g->night_factor * 1.4f, 3.0f);
            /* Windshield Frame + Seats + Rear Spare Tire */
            emit_gpu_box(veh->x + cy * 0.14f, veh->y + sy * 0.14f, veh->z + 0.86f, 0.07f, 0.84f, 0.34f, veh->yaw, -0.18f, (float)TEX_OASIS_WATER, 1.0f, 0.15f, 4.0f);
            emit_gpu_box(veh->x + cy * 0.14f, veh->y + sy * 0.14f, veh->z + 1.04f, 0.08f, 0.88f, 0.07f, veh->yaw, 0.0f, (float)TEX_JEEP_BODY, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x - cy * 0.35f, veh->y - sy * 0.35f, veh->z + 0.54f, 0.36f, 0.82f, 0.34f, veh->yaw, 0.0f, (float)TEX_JEEP_INTERIOR, lt, 0.0f, 0.0f);
            emit_gpu_box(veh->x - cy * 0.96f, veh->y - sy * 0.96f, veh->z + 0.52f, 0.16f, 0.40f, 0.40f, veh->yaw, 0.0f, (float)TEX_JEEP_TIRE, lt, 0.0f, 0.0f);
            const float wx_o[4] = {0.62f, 0.62f, -0.60f, -0.60f};
            const float wy_o[4] = {-0.50f, 0.50f, -0.50f, 0.50f};
            for (int w = 0; w < 4; w++) {
                float px = veh->x + cy * wx_o[w] - sy * wy_o[w];
                float py = veh->y + sy * wx_o[w] + cy * wy_o[w];
                emit_gpu_box(px, py, veh->z + 0.22f, 0.42f, 0.18f, 0.42f, veh->yaw, 0.0f, (float)TEX_JEEP_TIRE, lt, 0.0f, 0.0f);
            }
        }
    }

    /* Overhead Rusted Iron Ceiling Pipes inside IX Fort Concrete Bunker Corridors (Ref #3!) */
    if (g->map.id == MAP_FORTRESS) {
        for (int y = 72; y <= 98; y += 4) {
            emit_gpu_box(55.4f, (float)y + 2.0f, 2.08f, 0.11f, 4.0f, 0.11f, 0.0f, 0.0f, (float)TEX_BUNKER_CONC, 0.72f, 0.0f, 0.0f);
            emit_gpu_box(57.6f, (float)y + 2.0f, 2.08f, 0.11f, 4.0f, 0.11f, 0.0f, 0.0f, (float)TEX_BUNKER_CONC, 0.72f, 0.0f, 0.0f);
            emit_gpu_box(59.2f, (float)y + 2.0f, 2.04f, 0.10f, 4.0f, 0.10f, 0.0f, 0.0f, (float)TEX_TANK_ARMOR, 0.85f, 0.0f, 0.0f);
        }
        for (int y = 30; y <= 42; y += 4) {
            emit_gpu_box(55.4f, (float)y + 2.0f, 2.08f, 0.11f, 4.0f, 0.11f, 0.0f, 0.0f, (float)TEX_BUNKER_CONC, 0.72f, 0.0f, 0.0f);
            emit_gpu_box(57.6f, (float)y + 2.0f, 2.08f, 0.11f, 4.0f, 0.11f, 0.0f, 0.0f, (float)TEX_BUNKER_CONC, 0.72f, 0.0f, 0.0f);
        }
    }

    /* 4. TRUE 8-DIRECTIONAL 128x128 DOOM PIXEL-ART SOLDIERS (Front / Side Aiming / 3/4 Rear / Full Back — NEVER magically staring at you!) */
    const NpcPool *np = &g->npcs;
    for (int i = 0; i < np->count; i++) {
        if (!np->active[i] || np->state[i] == AI_DEAD) continue;
        float dx = np->x[i] - cam_x, dy = np->y[i] - cam_y;
        float d2 = dx * dx + dy * dy;
        if (d2 > max_d2) continue;
        float sc = np->is_bomber[i] ? 1.28f : 1.0f;
        float lt = (float)map_at(&g->map, (int)np->x[i], (int)np->y[i])->light * (1.0f / 255.0f);

        /* Compute exact viewing angle relative to where this soldier is ACTUALLY aiming! */
        float to_cam = atan2f(cam_y - np->y[i], cam_x - np->x[i]);
        float rel = fl_wrap_angle(np->yaw[i] - to_cam);
        float abs_r = fabsf(rel);
        bool firing = (np->flash_t[i] > 0.0f);
        bool flip_x = false;
        TexId spr;

        if (np->is_bomber[i]) {
            if (abs_r < 0.55f)      { spr = TEX_SPR_BOMBER; }
            else if (abs_r < 1.85f) { spr = TEX_SPR_BOMB_SIDE;     flip_x = (rel > 0.0f); }
            else if (abs_r < 2.62f) { spr = TEX_SPR_BOMB_BACKDIAG; flip_x = (rel > 0.0f); }
            else                    { spr = TEX_SPR_BOMB_BACK; }
        } else if (np->side[i] == SIDE_ATTACKER) {
            if (abs_r < 0.52f)      { spr = firing ? TEX_SPR_GER_FIRE : TEX_SPR_GER; }
            else if (abs_r < 1.85f) { spr = TEX_SPR_GER_SIDE;      flip_x = (rel > 0.0f); }
            else if (abs_r < 2.62f) { spr = TEX_SPR_GER_BACKDIAG;  flip_x = (rel > 0.0f); }
            else                    { spr = TEX_SPR_GER_BACK; }
        } else {
            if (abs_r < 0.52f)      { spr = firing ? TEX_SPR_POL_FIRE : TEX_SPR_POL; }
            else if (abs_r < 1.85f) { spr = TEX_SPR_POL_SIDE;      flip_x = (rel > 0.0f); }
            else if (abs_r < 2.62f) { spr = TEX_SPR_POL_BACKDIAG;  flip_x = (rel > 0.0f); }
            else                    { spr = TEX_SPR_POL_BACK; }
        }

        float h = (np->crouching[i] ? 0.86f : 1.12f) * sc;
        float w = 1.04f * sc;
        float bob = fabsf(sinf(np->anim_t[i] * 5.2f)) * 0.035f;
        float flags = 0.0f;
        if (firing) flags += 1.0f; /* Muzzle flash lights up firing soldier! */
        if (np->hurt_t[i] > 0.0f) flags += 2.0f;
        if (flip_x) flags += 4.0f;
        emit_gpu_sprite(np->x[i], np->y[i], np->z[i] + h * 0.50f + bob, w, h, (float)spr, lt, flags);
        if (firing && abs_r >= 0.52f) {
            /* Side/diagonal firing muzzle flash right at their aimed barrel tip! */
            float cy = cosf(np->yaw[i]), sy = sinf(np->yaw[i]);
            emit_gpu_sprite(np->x[i] + cy * 0.44f * sc, np->y[i] + sy * 0.44f * sc, np->z[i] + h * 0.62f,
                            0.50f * sc, 0.50f * sc, (float)TEX_SPR_FLASH, 1.0f, 1.0f);
        }
        if (np->is_sniper[i] && abs_r < 1.2f) {
            emit_gpu_sprite(np->x[i], np->y[i], np->z[i] + h * 0.82f, 0.42f, 0.42f, (float)TEX_SPR_FLASH, 1.0f, 1.0f);
        }
    }

    /* Remote P2P Friends */
    for (int i = 0; i < MAX_REMOTE; i++) {
        const RemotePlayer *rp = &g->remote_players[i];
        if (!rp->active) continue;
        float spr_id = (rp->side == SIDE_ATTACKER) ? (float)TEX_SPR_GER : (float)TEX_SPR_POL;
        emit_gpu_sprite(rp->x, rp->y, rp->z + 0.58f, 1.05f, 1.14f, spr_id, 1.0f, 0.0f);
        if (rp->firing) emit_gpu_sprite(rp->x, rp->y, rp->z + 0.72f, 0.52f, 0.52f, (float)TEX_SPR_FLASH, 1.0f, 1.0f);
    }

    /* 5. DOOM Fallen Soldier Corpses, Brick Debris, Gadgets, Drops, Planes, Stuka, Convoy, 4-Frame Pixel Explosions & Smoke! */
    for (int i = 0; i < MAX_RAGDOLLS; i++) {
        const Ragdoll *rg = &g->ragdolls[i];
        if (!rg->active) continue;
        float lt = (float)map_at(&g->map, (int)rg->px[0], (int)rg->py[0])->light * (1.0f / 255.0f);
        emit_gpu_sprite(rg->px[0], rg->py[0], rg->pz[0] + 0.34f, 1.12f, 0.74f, (float)TEX_SPR_DEAD, lt, (i & 1) ? 4.0f : 0.0f);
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
    /* Authentic 4-Frame Hand-Drawn DOOM Pixel-Art Explosions + Flying Glowing Sparks! */
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        const Explosion *ex = &g->explosions[i];
        if (!ex->active) continue;
        float u = fl_clampf(ex->age / ex->max_age, 0.0f, 1.0f);
        float rad = ex->radius * 0.62f;
        int frame = fl_clampi((int)(u * 4.0f), 0, 3);
        float spr = (float)(TEX_SPR_EXP0 + frame);
        float sz = rad * (0.72f + 0.68f * sinf(fl_clampf(u * 1.4f, 0.0f, 1.0f) * FL_HALF_PI));
        /* Primary blazing DOOM explosion sprite + 3 layered secondary sub-blasts for volumetric punch! */
        emit_gpu_sprite(ex->x, ex->y, ex->z + sz * 0.42f + u * 0.65f, sz, sz, spr, 1.0f, 1.0f);
        for (int k = 0; k < 3; k++) {
            float a = (float)k * 2.094f + (float)i * 1.3f;
            float rr = rad * (0.28f + u * 0.35f);
            int sf = fl_clampi(frame + (k & 1), 0, 3);
            emit_gpu_sprite(ex->x + cosf(a) * rr, ex->y + sinf(a) * rr, ex->z + sz * 0.34f + (float)k * 0.16f + u * 0.8f,
                            sz * 0.68f, sz * 0.68f, (float)(TEX_SPR_EXP0 + sf), 1.0f, 1.0f + ((k & 1) ? 4.0f : 0.0f));
        }
        /* 8 Tiny arcing shrapnel sparks */
        for (int k = 0; k < 8; k++) {
            float a = (float)k * (FL_TAU / 8.0f) + (float)i;
            float v_h = (1.6f + (float)(k % 3) * 0.7f) * (rad * 0.7f);
            float t = ex->age;
            float pz = ex->z + 0.18f + (2.6f + (float)(k & 1)) * t - 4.4f * t * t;
            if (pz < ex->z + 0.04f) pz = ex->z + 0.04f;
            emit_gpu_box(ex->x + cosf(a) * v_h * t, ex->y + sinf(a) * v_h * t, pz,
                         0.055f, 0.055f, 0.09f, a, t * 6.0f, (float)TEX_GUN_GOLD, 1.0f, 2.8f * (1.0f - u), 3.0f);
        }
    }
    /* Layered Hand-Drawn Pixel-Art Tactical Smoke Clouds! */
    for (int i = 0; i < MAX_SMOKES; i++) {
        const SmokeCloud *sm = &g->smokes[i];
        if (!sm->active) continue;
        float r = sm->radius * (0.50f + 0.50f * (1.0f - sm->life / sm->max_life));
        for (int k = 0; k < 6; k++) {
            float a = (float)k * (FL_TAU / 6.0f) + g->battle_time * 0.25f + (float)i;
            float rr = (k == 0) ? 0.0f : r * 0.52f;
            float pz = sm->z + 0.55f + (float)(k % 3) * 0.34f;
            float sz = r * (0.72f + (float)(k & 1) * 0.24f);
            emit_gpu_sprite(sm->x + cosf(a) * rr, sm->y + sinf(a) * rr, pz, sz, sz, (float)TEX_SPR_SMOKE, 0.85f, 8.0f + ((k & 1) ? 4.0f : 0.0f));
        }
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
        uint32_t a = (c >> 24) & 0xFFu, r = (c >> 16) & 0xFFu, g = (c >> 8) & 0xFFu, b = c & 0xFFu;
        g_tex_tmp[i] = (a << 24) | (b << 16) | (g << 8) | r;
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
WASM_EXPORT("web_get_gpu_hdr")          float *web_get_gpu_hdr(void)          { return g_gpu_hdr; }
WASM_EXPORT("web_get_gpu_boxes")        float *web_get_gpu_boxes(void)        { return g_gpu_boxes; }
WASM_EXPORT("web_get_gpu_box_count")    int    web_get_gpu_box_count(void)    { return g_gpu_box_count; }
WASM_EXPORT("web_get_gpu_sprites")      float *web_get_gpu_sprites(void)      { return g_gpu_sprites; }
WASM_EXPORT("web_get_gpu_sprite_count") int    web_get_gpu_sprite_count(void) { return g_gpu_sprite_count; }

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
