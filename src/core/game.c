#include "game.h"
#include <stdio.h>
#include <string.h>

const char *game_mode_name(GameMode m) {
    switch (m) {
        case MODE_CONQUEST:      return "CONQUEST";
        case MODE_BATTLE_ROYALE: return "BATTLE ROYALE";
        case MODE_TDM:           return "TEAM DEATHMATCH";
        case MODE_LAST_STAND:    return "WAVE SURVIVAL";
        default:                 return "CONQUEST";
    }
}

const char *game_rarity_name(uint8_t r) {
    switch (r) {
        case RARITY_COMMON:    return "COMMON";
        case RARITY_RARE:      return "RARE";
        case RARITY_EPIC:      return "EPIC";
        case RARITY_LEGENDARY: return "LEGENDARY";
        default:               return "COMMON";
    }
}

uint32_t game_rarity_color(uint8_t r) {
    switch (r) {
        case RARITY_COMMON:    return fl_rgb(186, 196, 204);
        case RARITY_RARE:      return fl_rgb(56, 168, 255);
        case RARITY_EPIC:      return fl_rgb(196, 86, 255);
        case RARITY_LEGENDARY: return fl_rgb(255, 198, 42);
        default:               return fl_rgb(186, 196, 204);
    }
}

void game_award_score(GameState *g, int pts, const char *reason) {
    g->player.score += pts;
    snprintf(g->player.score_popup, sizeof(g->player.score_popup), "%s", reason);
    g->player.score_popup_t = 2.0f;
}

void game_push_feed(GameState *g, const char *text, uint32_t color) {
    for (int i = MAX_FEED - 1; i > 0; i--) {
        g->feed[i] = g->feed[i - 1];
    }
    snprintf(g->feed[0].text, sizeof(g->feed[0].text), "%s", text);
    g->feed[0].timer = 5.5f;
    g->feed[0].color = color;
}

static void set_banner(GameState *g, const char *text, float dur) {
    snprintf(g->banner_text, sizeof(g->banner_text), "%s", text);
    g->banner_timer = dur;
}

void game_spawn_particle(GameState *g, ParticleKind kind, float x, float y, float z,
                         float vx, float vy, float vz, float life, uint32_t color) {
    Particle *pt = &g->particles[g->particle_cursor];
    g->particle_cursor = (g->particle_cursor + 1) % MAX_PARTICLES;
    pt->active = true;
    pt->kind = (uint8_t)kind;
    pt->x = x; pt->y = y; pt->z = z;
    pt->vx = vx; pt->vy = vy; pt->vz = vz;
    pt->life = life;
    pt->max_life = life;
    pt->color = color;
}

void game_spawn_tracer(GameState *g, float x0, float y0, float z0,
                       float x1, float y1, float z1, uint32_t color) {
    Tracer *tr = &g->tracers[g->tracer_cursor];
    g->tracer_cursor = (g->tracer_cursor + 1) % MAX_TRACERS;
    tr->active = true;
    tr->x0 = x0; tr->y0 = y0; tr->z0 = z0;
    tr->x1 = x1; tr->y1 = y1; tr->z1 = z1;
    tr->life = 0.09f;
    tr->color = color;
}

void game_spawn_helmet(GameState *g, Side side, float x, float y, float z, float from_x, float from_y) {
    FlyingHelmet *fh = &g->helmets[g->helmet_cursor];
    g->helmet_cursor = (g->helmet_cursor + 1) % MAX_HELMETS;
    float dx = x - from_x, dy = y - from_y;
    float d = sqrtf(dx * dx + dy * dy) + 0.001f;
    fh->active = true;
    fh->side = (uint8_t)side;
    fh->x = x;
    fh->y = y;
    fh->z = z;
    fh->vx = (dx / d) * rng_range(&g->rng, 1.4f, 2.8f) + rng_range(&g->rng, -0.8f, 0.8f);
    fh->vy = (dy / d) * rng_range(&g->rng, 1.4f, 2.8f) + rng_range(&g->rng, -0.8f, 0.8f);
    fh->vz = rng_range(&g->rng, 2.9f, 4.2f);
    fh->spin = 0.0f;
    fh->life = 3.2f;
}

static void spawn_loot_crates(GameState *g) {
    memset(g->crates, 0, sizeof(g->crates));
    int count = g->map.chest_spawn_count;
    if (count > MAX_CRATES) count = MAX_CRATES;
    for (int i = 0; i < count; i++) {
        LootCrate *cr = &g->crates[i];
        float cx = g->map.chest_spawns[i].x;
        float cy = g->map.chest_spawns[i].y;
        const MapCell *mc = map_at(&g->map, (int)cx, (int)cy);
        cr->active = true;
        cr->opened = false;
        cr->x = cx;
        cr->y = cy;
        cr->z = map_floor_height(mc);
        cr->open_anim = 0.0f;
        cr->beam_t = 0.0f;

        /* Weighted Fortnite rarity roll (boosted slightly in Battle Royale) */
        float roll = rng_f01(&g->rng);
        if (roll < 0.34f)      cr->rarity = RARITY_COMMON;
        else if (roll < 0.68f) cr->rarity = RARITY_RARE;
        else if (roll < 0.89f) cr->rarity = RARITY_EPIC;
        else                   cr->rarity = RARITY_LEGENDARY;
    }
}

bool game_spawn_point_available(const GameState *g, int slot, float *out_x, float *out_y, float *out_yaw) {
    Side s = g->cfg.player_side;
    float base_yaw = (s == SIDE_ATTACKER) ? -FL_HALF_PI : FL_HALF_PI;

    if (g->cfg.mode == MODE_TDM) {
        if (slot == 0) {
            *out_x = (s == SIDE_ATTACKER) ? 31.5f : 96.5f;
            *out_y = 63.5f;
            *out_yaw = (s == SIDE_ATTACKER) ? 0.0f : FL_PI;
            return true;
        }
        if (slot == 1) {
            *out_x = (s == SIDE_ATTACKER) ? 46.5f : 82.5f;
            *out_y = 78.5f;
            *out_yaw = -FL_HALF_PI;
            return true;
        }
        return false;
    }
    if (g->cfg.mode == MODE_LAST_STAND) {
        if (slot == 0) {
            *out_x = 63.5f; *out_y = 64.5f; *out_yaw = -FL_HALF_PI;
            return true;
        }
        return false;
    }

    if (slot == 0) {
        /* Forward HQ */
        if (s == SIDE_ATTACKER) { *out_x = 63.5f; *out_y = 113.5f; }
        else                    { *out_x = 63.5f; *out_y = 22.5f; }
        *out_yaw = base_yaw;
        return true;
    }
    if (slot == 1) {
        /* Airfield & Ridge */
        if (g->map.objectives[0].owner != s) return false;
        *out_x = 63.5f; *out_y = (s == SIDE_ATTACKER) ? 97.5f : 90.5f;
        *out_yaw = base_yaw;
        return true;
    }
    if (slot == 2) {
        /* Iron Viaduct */
        if (g->map.objectives[1].owner != s) return false;
        *out_x = 63.5f; *out_y = (s == SIDE_ATTACKER) ? 66.5f : 60.5f;
        *out_yaw = base_yaw;
        return true;
    }
    if (slot == 3) {
        /* Forward Combat Squad */
        int best_i = -1;
        float best_score = (s == SIDE_ATTACKER) ? 1e9f : -1e9f;
        for (int i = 0; i < g->npcs.count; i++) {
            if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
            if (g->npcs.side[i] != (uint8_t)s) continue;
            if (s == SIDE_ATTACKER ? (g->npcs.y[i] < best_score) : (g->npcs.y[i] > best_score)) {
                best_score = g->npcs.y[i];
                best_i = i;
            }
        }
        if (best_i < 0) return false;
        *out_x = g->npcs.x[best_i];
        *out_y = g->npcs.y[best_i] + (s == SIDE_ATTACKER ? 1.8f : -1.8f);
        *out_yaw = base_yaw;
        return true;
    }
    return false;
}

static void reset_player_for_spawn(GameState *g, bool first_spawn) {
    Player *pl = &g->player;
    int prev_kills = pl->kills;
    int prev_hs = pl->headshots;
    int prev_deaths = pl->deaths;
    int prev_fired = pl->shots_fired;
    int prev_hit = pl->shots_hit;
    int prev_score = pl->score;
    bool ever_died = pl->ever_died;
    int sel_spawn = first_spawn ? 0 : pl->selected_spawn;
    uint8_t prev_rar[WEAP_COUNT];
    memcpy(prev_rar, pl->weapon_rarity, sizeof(prev_rar));

    memset(pl, 0, sizeof(*pl));
    if (!first_spawn) {
        pl->kills = prev_kills;
        pl->headshots = prev_hs;
        pl->deaths = prev_deaths;
        pl->shots_fired = prev_fired;
        pl->shots_hit = prev_hit;
        pl->score = prev_score;
        pl->ever_died = ever_died;
        memcpy(pl->weapon_rarity, prev_rar, sizeof(prev_rar));
    }
    pl->selected_spawn = sel_spawn;

    float sx = 63.5f, sy = 109.5f, syaw = -FL_HALF_PI;
    if (g->cfg.mode == MODE_BATTLE_ROYALE) {
        /* Drop at a scenic outer zone with a nearby Loot Chest! */
        const float br_drops[6][3] = {
            {23.5f, 102.5f, -0.5f}, {99.5f, 107.5f, -2.1f}, {18.5f, 64.5f, 0.0f},
            {106.5f, 60.5f, FL_PI}, {32.5f, 24.5f, 0.8f},   {96.5f, 24.5f, 2.3f}
        };
        int di = (int)(rng_u32(&g->rng) % 6u);
        sx = br_drops[di][0];
        sy = br_drops[di][1];
        syaw = br_drops[di][2];
    } else if (g->cfg.mode == MODE_TDM) {
        if (g->cfg.player_side == SIDE_ATTACKER) { sx = 34.5f; sy = 63.5f; syaw = 0.0f; }
        else                                     { sx = 93.5f; sy = 63.5f; syaw = FL_PI; }
    } else if (g->cfg.mode == MODE_LAST_STAND) {
        sx = 63.5f; sy = 64.5f; syaw = -FL_HALF_PI;
    } else if (first_spawn) {
        if (g->cfg.player_side == SIDE_ATTACKER) {
            sx = 63.5f; sy = 109.5f; syaw = -FL_HALF_PI;
        } else {
            sx = 63.5f; sy = 44.5f; syaw = FL_HALF_PI;
        }
    } else if (!game_spawn_point_available(g, sel_spawn, &sx, &sy, &syaw)) {
        game_spawn_point_available(g, 0, &sx, &sy, &syaw);
    }

    const MapCell *mc = map_at(&g->map, (int)sx, (int)sy);
    float fz = map_floor_height(mc);
    map_resolve_circle_z(&g->map, &sx, &sy, 0.35f, fz);
    mc = map_at(&g->map, (int)sx, (int)sy);
    fz = map_floor_height(mc);

    pl->x = sx;
    pl->y = sy;
    pl->yaw = syaw;
    pl->pos_z = fz;
    pl->vel_z = 0.0f;
    pl->grounded = true;
    pl->stance_z = 0.60f;
    pl->eye_z = fz + 0.60f;
    pl->max_hp = 100.0f;
    pl->hp = 100.0f;
    pl->shield = (g->cfg.mode == MODE_BATTLE_ROYALE || g->cfg.mode == MODE_LAST_STAND) ? 25.0f : 0.0f;
    pl->stamina = 100.0f;
    pl->alive = true;
    pl->fire_cd = 0.20f;
    pl->weapon = WEAP_RIFLE;
    pl->grenades = 3;
    for (int i = 0; i < WEAP_COUNT; i++) {
        const WeaponDef *wd = weapon_get_def((WeaponId)i);
        pl->ammo_mag[i] = wd->mag_size;
        pl->ammo_res[i] = wd->start_reserve;
    }
}

void game_throw_grenade(GameState *g, Side side, bool by_player,
                        float x, float y, float z, float yaw, float pitch, float speed) {
    for (int i = 0; i < MAX_GRENADES; i++) {
        if (!g->grenades[i].active) {
            Grenade *gr = &g->grenades[i];
            gr->active = true;
            gr->side = (uint8_t)side;
            gr->by_player = by_player;
            gr->x = x + cosf(yaw) * 0.35f;
            gr->y = y + sinf(yaw) * 0.35f;
            gr->z = z;
            gr->vx = cosf(yaw) * speed;
            gr->vy = sinf(yaw) * speed;
            gr->vz = 2.6f + pitch * 3.8f;
            gr->fuse = 2.15f;
            gr->spin = 0.0f;
            audio_play_3d(&g->audio, SFX_FOOTSTEP, x, y, 0.55f, 5);
            return;
        }
    }
}

void game_trigger_explosion(GameState *g, float x, float y, float z, float radius,
                            float max_dmg, bool by_player) {
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        if (!g->explosions[i].active) {
            g->explosions[i].active = true;
            g->explosions[i].x = x;
            g->explosions[i].y = y;
            g->explosions[i].z = z;
            g->explosions[i].age = 0.0f;
            g->explosions[i].max_age = 0.65f;
            g->explosions[i].radius = radius;
            break;
        }
    }

    audio_play_3d(&g->audio, SFX_EXPLOSION, x, y, 1.35f, 10);

    float pdx = g->player.x - x;
    float pdy = g->player.y - y;
    float pdist = sqrtf(pdx * pdx + pdy * pdy);
    if (pdist < 24.0f) {
        float shake = (1.0f - pdist / 24.0f) * 0.095f;
        if (shake > g->player.cam_shake) g->player.cam_shake = shake;
    }

    for (int k = 0; k < 26; k++) {
        float ang = rng_range(&g->rng, 0.0f, FL_TAU);
        float spd = rng_range(&g->rng, 1.2f, 5.5f);
        if (k < 10) {
            game_spawn_particle(g, PARTICLE_SPARK, x, y, z + 0.15f,
                                cosf(ang) * spd, sinf(ang) * spd, rng_range(&g->rng, 1.8f, 4.8f),
                                rng_range(&g->rng, 0.30f, 0.65f), fl_rgb(255, 208, 86));
        } else if (k < 18) {
            game_spawn_particle(g, PARTICLE_DUST, x, y, z + 0.10f,
                                cosf(ang) * spd * 0.7f, sinf(ang) * spd * 0.7f, rng_range(&g->rng, 1.4f, 3.8f),
                                rng_range(&g->rng, 0.45f, 0.90f), fl_rgb(138, 78, 62));
        } else {
            game_spawn_particle(g, PARTICLE_SMOKE,
                                x + rng_range(&g->rng, -0.6f, 0.6f),
                                y + rng_range(&g->rng, -0.6f, 0.6f),
                                z + 0.35f,
                                cosf(ang) * 0.6f, sinf(ang) * 0.6f, rng_range(&g->rng, 0.7f, 1.6f),
                                rng_range(&g->rng, 1.4f, 2.5f), fl_rgb(44, 42, 40));
        }
    }

    /* Splash damage to NPCs */
    float r2 = radius * radius;
    for (int i = 0; i < g->npcs.count; i++) {
        if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
        float dx = g->npcs.x[i] - x;
        float dy = g->npcs.y[i] - y;
        float d2 = dx * dx + dy * dy;
        if (d2 < r2) {
            float d = sqrtf(d2);
            float falloff = 1.0f - (d / radius);
            float dmg = max_dmg * falloff;
            bool credit = by_player && (g->cfg.mode == MODE_BATTLE_ROYALE || g->npcs.side[i] != (uint8_t)g->cfg.player_side);
            npc_apply_damage(g, i, dmg, x, y, credit, false);
        }
    }

    if (g->player.alive && pdist < radius) {
        float falloff = 1.0f - (pdist / radius);
        game_damage_player_ex(g, max_dmg * 0.65f * falloff, x, y, z + 0.3f, "EXPLOSIVE BLAST");
    }

    /* Persistent Battle Scars (#6): scorch floor craters & blast apart sandbags/barricades! */
    int bx0 = fl_clampi((int)floorf(x - radius * 0.65f), 4, MAP_W - 5);
    int bx1 = fl_clampi((int)ceilf(x + radius * 0.65f),  4, MAP_W - 5);
    int by0 = fl_clampi((int)floorf(y - radius * 0.65f), 4, MAP_H - 5);
    int by1 = fl_clampi((int)ceilf(y + radius * 0.65f),  4, MAP_H - 5);
    for (int ty = by0; ty <= by1; ty++) {
        for (int tx = bx0; tx <= bx1; tx++) {
            MapCell *mc = &g->map.cells[ty * MAP_W + tx];
            float ddx = ((float)tx + 0.5f) - x;
            float ddy = ((float)ty + 0.5f) - y;
            float d2 = ddx * ddx + ddy * ddy;
            if (mc->kind == CELL_LOW_COVER &&
                (mc->wall_tex == TEX_SANDBAG || mc->wall_tex == TEX_BARRICADE || mc->wall_tex == TEX_RUBBLE)) {
                if (d2 < radius * radius * 0.48f) {
                    mc->kind = CELL_OPEN;
                    mc->floor_tex = TEX_DIRT_CRATER;
                    mc->height_q = 0;
                    g->map_rev++;
                }
            } else if (mc->kind == CELL_OPEN && d2 < radius * radius * 0.25f) {
                mc->floor_tex = TEX_DIRT_CRATER;
            }
        }
    }

    for (int i = 0; i < g->map.prop_count; i++) {
        MapProp *pr = &g->map.props[i];
        if (pr->kind != PROP_BARREL) continue;
        float dx = pr->x - x;
        float dy = pr->y - y;
        if (dx * dx + dy * dy < r2 * 0.85f) {
            pr->kind = PROP_SMOKE_FIRE;
            game_trigger_explosion(g, pr->x, pr->y, 0.35f, 4.8f, 135.0f, by_player);
        }
    }
}

static WeaponId pick_npc_weapon(Rng *rng, int equip_pct) {
    float r = rng_f01(rng);
    float smg_chance = 0.24f + (float)equip_pct * 0.002f;
    if (r < smg_chance) return WEAP_SMG;
    if (r < 0.90f) return WEAP_RIFLE;
    return WEAP_PISTOL;
}

static void spawn_wave_for_side(GameState *g, Side side, int count, bool initial) {
    const ForceConfig *fc = (side == SIDE_ATTACKER) ? &g->cfg.attacker : &g->cfg.defender;
    int *mp_rem = (side == SIDE_ATTACKER) ? &g->attacker_manpower_rem : &g->defender_manpower_rem;

    for (int i = 0; i < count; i++) {
        if (g->cfg.mode == MODE_CONQUEST && *mp_rem <= 0 && !g->cfg.benchmark_mode) break;
        Vec2 base;
        float yaw;
        uint8_t squad = (uint8_t)(i & 3);
        uint8_t obj = (side == SIDE_ATTACKER) ? 0 : (uint8_t)(i % 3);

        if (g->cfg.mode == MODE_TDM) {
            const Vec2 tdm_a[4] = {{26.5f, 58.5f}, {34.5f, 66.5f}, {44.5f, 76.5f}, {22.5f, 70.5f}};
            const Vec2 tdm_d[4] = {{100.5f, 58.5f}, {92.5f, 66.5f}, {84.5f, 76.5f}, {104.5f, 48.5f}};
            base = (side == SIDE_ATTACKER) ? tdm_a[i & 3] : tdm_d[i & 3];
            yaw = (side == SIDE_ATTACKER) ? 0.0f : FL_PI;
            obj = 1;
        } else if (g->cfg.mode == MODE_LAST_STAND) {
            if (side == g->cfg.player_side) {
                const Vec2 ls_f[4] = {{60.5f, 62.5f}, {66.5f, 62.5f}, {60.5f, 66.5f}, {66.5f, 66.5f}};
                base = ls_f[i & 3];
                yaw = -FL_HALF_PI;
                obj = 1;
            } else {
                const Vec2 ls_e[6] = {
                    {63.5f, 34.5f}, {32.5f, 58.5f}, {95.5f, 58.5f},
                    {63.5f, 94.5f}, {38.5f, 82.5f}, {88.5f, 82.5f}
                };
                base = ls_e[i % 6];
                yaw = atan2f(63.5f - base.y, 63.5f - base.x);
                obj = 1;
            }
        } else if (side == SIDE_ATTACKER) {
            if (initial) {
                const Vec2 init_pts[6] = {
                    {61.5f, 108.5f}, {66.5f, 108.5f}, {42.5f, 104.5f},
                    {84.5f, 104.5f}, {26.5f, 106.5f}, {98.5f, 108.5f}
                };
                base = init_pts[i % 6];
            } else {
                base = g->map.attacker_spawns[i % g->map.attacker_spawn_count];
            }
            yaw = -FL_HALF_PI;
        } else {
            if (initial) {
                const Vec2 def_pts[8] = {
                    {61.5f, 92.5f}, {66.5f, 92.5f}, {32.5f, 84.5f}, {96.5f, 90.5f},
                    {58.5f, 63.5f}, {68.5f, 63.5f}, {63.5f, 30.5f}, {63.5f, 20.5f}
                };
                int di = i % 8;
                base = def_pts[di];
                obj = (di < 4) ? 0 : ((di < 6) ? 1 : 2);
            } else {
                base = g->map.defender_spawns[i % g->map.defender_spawn_count];
                obj = 2;
            }
            yaw = FL_HALF_PI;
        }

        float sx = base.x + rng_range(&g->rng, -3.0f, 3.0f);
        float sy = base.y + rng_range(&g->rng, -3.0f, 3.0f);
        const MapCell *mc = map_at(&g->map, (int)sx, (int)sy);
        map_resolve_circle_z(&g->map, &sx, &sy, 0.35f, map_floor_height(mc));
        WeaponId w = pick_npc_weapon(&g->rng, fc->equipment);
        int id = npc_spawn(&g->npcs, side, sx, sy, yaw, w, squad, obj);
        if (id >= 0) {
            g->npcs.z[id] = map_floor_height(map_at(&g->map, (int)sx, (int)sy));
            if (g->cfg.mode == MODE_CONQUEST && !g->cfg.benchmark_mode && *mp_rem > 0) (*mp_rem)--;
        }
    }
}

static void spawn_battle_royale_lobby(GameState *g) {
    /* Spawn 47 FFA bots spread evenly across all 6 Operation Citadel zones! */
    int bot_count = (g->cfg.npc_override > 0) ? fl_clampi(g->cfg.npc_override, 8, MAX_NPCS - 1) : 47;
    g->br_total_players = bot_count + 1;
    g->br_alive_count = g->br_total_players;

    /* Pick a random safe-zone destination inside the central districts */
    g->storm_cx = rng_range(&g->rng, 42.0f, 86.0f);
    g->storm_cy = rng_range(&g->rng, 36.0f, 86.0f);
    g->storm_r = 86.0f;
    g->storm_target_r = 4.5f;

    for (int i = 0; i < bot_count; i++) {
        float sx = 63.5f, sy = 63.5f;
        for (int tries = 0; tries < 24; tries++) {
            float tx = rng_range(&g->rng, 10.0f, (float)(MAP_W - 10));
            float ty = rng_range(&g->rng, 10.0f, (float)(MAP_H - 10));
            if (!map_is_walkable(&g->map, (int)tx, (int)ty)) continue;
            float pdx = tx - g->player.x, pdy = ty - g->player.y;
            if (pdx * pdx + pdy * pdy < 16.0f * 16.0f) continue; /* keep drop fair */
            sx = tx; sy = ty;
            break;
        }
        const MapCell *mc = map_at(&g->map, (int)sx, (int)sy);
        map_resolve_circle_z(&g->map, &sx, &sy, 0.35f, map_floor_height(mc));
        Side vis_side = (i & 1) ? SIDE_ATTACKER : SIDE_DEFENDER;
        WeaponId w = pick_npc_weapon(&g->rng, 75);
        int id = npc_spawn(&g->npcs, vis_side, sx, sy, rng_range(&g->rng, -FL_PI, FL_PI), w, (uint8_t)(i & 3), 1);
        if (id >= 0) {
            g->npcs.z[id] = map_floor_height(map_at(&g->map, (int)sx, (int)sy));
        }
    }
}

void game_init(GameState *g, const BattleConfig *cfg) {
    memset(g, 0, sizeof(*g));
    g->cfg = *cfg;
    settings_set_defaults(&g->settings);
    g->settings.res_preset = cfg->res_preset;
    g->screen = cfg->headless_mode ? SCREEN_PLAYING : SCREEN_MAIN_MENU;

#ifndef FRONTLINE_WEBGL
    assets_generate(&g->assets, cfg->seed);
#endif
    audio_init(&g->audio, cfg->seed);
    audio_set_volume(&g->audio, g->settings.audio_volume);
    audio_set_music_volume(&g->audio, g->settings.music_volume);

    game_start_battle(g);
}

void game_shutdown(GameState *g) {
    audio_shutdown(&g->audio);
}

void game_start_battle(GameState *g) {
    rng_seed(&g->rng, g->cfg.seed);
    map_build_warsaw(&g->map, g->cfg.seed, g->cfg.fortification);
    npc_pool_reset(&g->npcs);
    memset(g->particles, 0, sizeof(g->particles));
    memset(g->tracers, 0, sizeof(g->tracers));
    memset(g->grenades, 0, sizeof(g->grenades));
    memset(g->explosions, 0, sizeof(g->explosions));
    memset(g->shells, 0, sizeof(g->shells));
    memset(g->decals, 0, sizeof(g->decals));
    memset(g->helmets, 0, sizeof(g->helmets));
    g->decal_cursor = 0;
    g->helmet_cursor = 0;
    g->map_rev++;
    memset(g->feed, 0, sizeof(g->feed));

    g->tick_count = 0;
    g->battle_time = 0.0f;
    g->reinforce_timer = 10.0f;
    g->arty_timer = 5.0f;
    g->battle_over = false;
    g->result_exported = false;

    g->attacker_manpower_rem = g->cfg.attacker.manpower;
    g->defender_manpower_rem = g->cfg.defender.manpower;
    g->attacker_org = (float)g->cfg.attacker.organisation;
    g->defender_org = (float)g->cfg.defender.organisation;
    g->attacker_casualties = 0;
    g->defender_casualties = 0;
    g->tdm_atk_kills = 0;
    g->tdm_def_kills = 0;
    g->wave_num = 1;
    g->wave_break_t = 0.0f;
    g->storm_r = 200.0f;

    if (g->cfg.npc_override > 0) {
        g->target_active_per_side = fl_clampi(g->cfg.npc_override / 2, 1, MAX_NPCS / 2);
        if (g->attacker_manpower_rem < g->target_active_per_side * 2)
            g->attacker_manpower_rem = g->target_active_per_side * 2;
        if (g->defender_manpower_rem < g->target_active_per_side * 2)
            g->defender_manpower_rem = g->target_active_per_side * 2;
    } else {
        g->target_active_per_side = (g->cfg.mode == MODE_TDM) ? 24 : 40;
    }

    spawn_loot_crates(g);
    reset_player_for_spawn(g, true);

    if (g->cfg.mode == MODE_BATTLE_ROYALE) {
        spawn_battle_royale_lobby(g);
        set_banner(g, "BATTLE ROYALE - 48 SOLDIERS", 3.6f);
        game_push_feed(g, "OPEN GOLDEN CHESTS [E] FOR LOOT", fl_rgb(255, 206, 74));
        game_push_feed(g, "STAY INSIDE THE CRIMSON STORM!", fl_rgb(246, 108, 96));
    } else if (g->cfg.mode == MODE_TDM) {
        spawn_wave_for_side(g, SIDE_ATTACKER, g->target_active_per_side, true);
        spawn_wave_for_side(g, SIDE_DEFENDER, g->target_active_per_side, true);
        set_banner(g, "TEAM DEATHMATCH - FIRST TO 50", 3.4f);
        game_push_feed(g, "CONTROL IRON VIADUCT & FOUNDRY - OPEN CHESTS [E]", fl_rgb(232, 206, 134));
    } else if (g->cfg.mode == MODE_LAST_STAND) {
        g->attacker_manpower_rem = 120;
        g->defender_manpower_rem = 200;
        spawn_wave_for_side(g, g->cfg.player_side, 10, true);
        Side eside = (g->cfg.player_side == SIDE_ATTACKER) ? SIDE_DEFENDER : SIDE_ATTACKER;
        spawn_wave_for_side(g, eside, 12, true);
        set_banner(g, "WAVE SURVIVAL - WAVE 1 INCOMING!", 3.5f);
        game_push_feed(g, "HOLD IRON VIADUCT AGAINST 5 ESCALATING WAVES", fl_rgb(244, 184, 96));
    } else {
        spawn_wave_for_side(g, SIDE_ATTACKER, g->target_active_per_side, true);
        spawn_wave_for_side(g, SIDE_DEFENDER, g->target_active_per_side, true);
        set_banner(g, "OPERATION CITADEL - 1939", 3.5f);
        game_push_feed(g, "OBJ: AIRFIELD -> VIADUCT -> CITADEL", fl_rgb(232, 206, 134));
        game_push_feed(g, "OPEN GOLDEN CHESTS [E] FOR LOOT", fl_rgb(122, 198, 255));
    }
}

void game_damage_player_ex(GameState *g, float dmg, float from_x, float from_y, float from_z, const char *killer_label) {
    Player *pl = &g->player;
    if (!pl->alive) return;

    /* Fortnite-style blue Armor Shield absorbs incoming damage first! */
    float rem = dmg;
    if (pl->shield > 0.0f) {
        float absorb = fminf(pl->shield, rem);
        pl->shield -= absorb;
        rem -= absorb;
        if (pl->shield <= 0.01f && absorb > 0.0f) {
            pl->shield = 0.0f;
            audio_play_2d(&g->audio, SFX_HELMET_PING, 0.85f, 0.82f, 9);
            game_push_feed(g, "ARMOR SHIELD BROKEN!", fl_rgb(86, 186, 255));
        }
    }
    pl->hp -= rem;
    pl->hurt_flash = 0.52f;
    pl->hurt_dir = atan2f(from_y - pl->y, from_x - pl->x);
    pl->cam_shake = fmaxf(pl->cam_shake, 0.028f);
    audio_play_2d(&g->audio, SFX_PLAYER_HURT, 1.18f, rng_range(&g->rng, 0.92f, 1.08f), 10);

    if (pl->hp <= 0.0f) {
        pl->hp = 0.0f;
        pl->alive = false;
        pl->deaths++;
        pl->ever_died = true;
        pl->death_timer = 0.0f;
        pl->death_roll = 0.0f;
        pl->death_cam_yaw = pl->yaw;
        pl->death_cam_pitch = pl->pitch;
        pl->killer_x = from_x;
        pl->killer_y = from_y;
        pl->killer_z = from_z;
        float kdx = from_x - pl->x, kdy = from_y - pl->y;
        pl->killer_dist = sqrtf(kdx * kdx + kdy * kdy) * 3.5f;
        snprintf(pl->killer_name, sizeof(pl->killer_name), "%s",
                 (killer_label && killer_label[0]) ? killer_label : "ENEMY SOLDIER");

        if (g->cfg.mode == MODE_BATTLE_ROYALE) {
            pl->br_placement = g->br_alive_count > 0 ? g->br_alive_count : 1;
            if (g->br_alive_count > 0) g->br_alive_count--;
        } else if (g->cfg.mode == MODE_TDM) {
            if (g->cfg.player_side == SIDE_ATTACKER) g->tdm_def_kills++;
            else g->tdm_atk_kills++;
        }

        if (g->cfg.player_side == SIDE_ATTACKER) {
            g->attacker_casualties++;
            g->attacker_org = fl_clampf(g->attacker_org - 3.0f, 0.0f, 100.0f);
        } else {
            g->defender_casualties++;
            g->defender_org = fl_clampf(g->defender_org - 3.0f, 0.0f, 100.0f);
        }
        game_push_feed(g, "YOU HAVE BEEN ELIMINATED!", fl_rgb(242, 82, 74));
    }
}

void game_damage_player(GameState *g, float dmg, float from_x, float from_y) {
    game_damage_player_ex(g, dmg, from_x, from_y, g->player.pos_z + 0.6f, "ENEMY INFANTRY");
}

static void open_loot_crate(GameState *g, LootCrate *cr) {
    Player *pl = &g->player;
    cr->opened = true;
    cr->beam_t = 4.2f;
    uint8_t r = cr->rarity;
    uint32_t col = game_rarity_color(r);

    audio_play_2d(&g->audio, (r >= RARITY_EPIC) ? SFX_LOOT_LEGENDARY : SFX_LOOT_OPEN, 0.95f, 1.0f, 10);

    /* Burst of glowing rarity sparkles shooting out of the chest! */
    for (int k = 0; k < 24; k++) {
        float ang = rng_range(&g->rng, 0.0f, FL_TAU);
        float spd = rng_range(&g->rng, 0.6f, 3.2f);
        game_spawn_particle(g, PARTICLE_SPARK,
                            cr->x, cr->y, cr->z + 0.45f,
                            cosf(ang) * spd, sinf(ang) * spd, rng_range(&g->rng, 1.8f, 4.4f),
                            rng_range(&g->rng, 0.55f, 1.15f), col);
    }

    /* Pick weapon to upgrade: prioritize current weapon or cool high-tier weapons */
    WeaponId w = pl->weapon;
    if (r == RARITY_LEGENDARY) {
        w = (rng_f01(&g->rng) < 0.55f) ? WEAP_MINIGUN : WEAP_SMG;
    } else if (r == RARITY_EPIC && rng_f01(&g->rng) < 0.5f) {
        w = (rng_f01(&g->rng) < 0.5f) ? WEAP_SMG : WEAP_RIFLE;
    }
    if (r > pl->weapon_rarity[w]) {
        pl->weapon_rarity[w] = r;
    }
    pl->weapon = w;
    pl->reload_t = 0.0f;
    const WeaponDef *wd = weapon_get_def(w);
    pl->ammo_mag[w] = wd->mag_size;
    for (int i = 0; i < WEAP_COUNT; i++) {
        pl->ammo_res[i] = weapon_get_def((WeaponId)i)->start_reserve;
    }
    pl->grenades = 3;

    /* Shield & HP reward scaling with rarity */
    float shield_add = (r == RARITY_LEGENDARY) ? 100.0f : (r == RARITY_EPIC ? 75.0f : (r == RARITY_RARE ? 50.0f : 25.0f));
    pl->shield = fminf(100.0f, pl->shield + shield_add);
    pl->hp = fminf(pl->max_hp, pl->hp + ((r >= RARITY_EPIC) ? 50.0f : 25.0f));

    pl->loot_anim_t = 3.4f;
    pl->loot_rarity = r;
    const char *wname = weapon_name_for_side(w, g->cfg.player_side);
    snprintf(pl->loot_title, sizeof(pl->loot_title), "%s %s", game_rarity_name(r), wname);
    snprintf(pl->loot_sub, sizeof(pl->loot_sub), "+%.0f SHIELD  DMG +%d%%  FULL AMMO",
             shield_add, r * 18);

    char msg[64];
    snprintf(msg, sizeof(msg), "%s CHEST: %s!", game_rarity_name(r), wname);
    game_push_feed(g, msg, col);
    game_award_score(g, 50 + (int)r * 50, msg);
}

static void player_fire_weapon(GameState *g) {
    Player *pl = &g->player;
    const WeaponDef *wd = weapon_get_def(pl->weapon);
    uint8_t rar = pl->weapon_rarity[pl->weapon];
    float dmg_mult    = 1.0f + (float)rar * 0.18f;
    float spread_mult = 1.0f - (float)rar * 0.12f;
    float reload_mult = 1.0f - (float)rar * 0.10f;

    if (pl->fire_cd > 0.0f || pl->reload_t > 0.0f || pl->switch_t > 0.0f) return;
    if (pl->ammo_mag[pl->weapon] <= 0) {
        if (pl->ammo_res[pl->weapon] > 0) {
            pl->reload_t = wd->reload_time * reload_mult;
            audio_play_2d(&g->audio, SFX_RELOAD, 0.72f, 1.0f, 8);
        }
        return;
    }

    pl->ammo_mag[pl->weapon]--;
    pl->shots_fired++;
    pl->fire_cd = wd->fire_interval;
    pl->flash_t = (pl->weapon == WEAP_MINIGUN) ? 0.045f : 0.078f;

    /* #1 Visceral Gunfeel: crisper recoil punch & camera kick! */
    pl->recoil_pitch = fl_clampf(pl->recoil_pitch + wd->recoil_kick * 1.18f, 0.0f, 0.16f);
    pl->cam_shake = fmaxf(pl->cam_shake, (pl->weapon == WEAP_RIFLE) ? 0.015f : 0.008f);
    if (pl->weapon == WEAP_MINIGUN) {
        pl->minigun_spin_vel = 30.0f;
    }
    if (pl->weapon == WEAP_RIFLE && pl->ammo_mag[pl->weapon] > 0) {
        pl->bolt_sfx_t = 0.24f;
    }

    /* Eject gleaming brass shell casing */
    float rx_s = -sinf(pl->yaw), ry_s = cosf(pl->yaw);
    game_spawn_particle(g, PARTICLE_SPARK,
                        pl->x + cosf(pl->yaw) * 0.35f + rx_s * 0.16f,
                        pl->y + sinf(pl->yaw) * 0.35f + ry_s * 0.16f,
                        pl->eye_z - 0.10f,
                        rx_s * rng_range(&g->rng, 1.1f, 1.8f),
                        ry_s * rng_range(&g->rng, 1.1f, 1.8f),
                        rng_range(&g->rng, 0.8f, 1.4f),
                        0.45f, fl_rgb(232, 198, 92));

    /* #5 Indoor acoustic gunfire echo punch */
    const MapCell *mc = map_at(&g->map, (int)pl->x, (int)pl->y);
    float sfx_gain = (mc->flags & CELL_FLAG_INDOOR) ? 1.08f : 0.94f;
    audio_play_2d(&g->audio, (SfxId)wd->sfx_id, sfx_gain, rng_range(&g->rng, 0.95f, 1.05f), 10);

    float spread = (pl->aiming ? wd->spread_ads : wd->spread_hip) * spread_mult;
    if (pl->crouching) spread *= 0.65f;
    if (pl->sprinting) spread *= 1.55f;

    float ang = pl->yaw + rng_range(&g->rng, -spread, spread);
    float rdx = cosf(ang);
    float rdy = sinf(ang);

    float wall_dist = wd->range;
    float wx = pl->x + rdx * wd->range;
    float wy = pl->y + rdy * wd->range;
    uint8_t hit_kind = CELL_OPEN;
    bool hit_wall = map_raycast(&g->map, pl->x, pl->y, wx, wy, true, &wall_dist, &wx, &wy, &hit_kind);

    /* Shootable red explosive fuel barrels */
    int hit_barrel = -1;
    float barrel_dist = wall_dist;
    for (int bi = 0; bi < g->map.prop_count; bi++) {
        if (g->map.props[bi].kind != PROP_BARREL) continue;
        float vx = g->map.props[bi].x - pl->x;
        float vy = g->map.props[bi].y - pl->y;
        float t = vx * rdx + vy * rdy;
        if (t > 0.25f && t < barrel_dist) {
            float perp2 = (vx * vx + vy * vy) - t * t;
            if (perp2 < 0.32f * 0.32f) {
                barrel_dist = t;
                hit_barrel = bi;
            }
        }
    }

    float npc_dist = barrel_dist;
    bool headshot = false;
    Side ignore_side = (g->cfg.mode == MODE_BATTLE_ROYALE) ? (Side)-1 : g->cfg.player_side;
    int hit_npc = npc_raycast_hit(&g->npcs, pl->x, pl->y, rdx, rdy, barrel_dist,
                                  ignore_side, -1, &npc_dist, &headshot, pl->pitch);

    float end_x = wx, end_y = wy;
    if (hit_npc >= 0) {
        end_x = pl->x + rdx * npc_dist;
        end_y = pl->y + rdy * npc_dist;
        pl->shots_hit++;
        pl->hit_marker_t = 0.16f;
        float dmg = (headshot ? wd->damage * 1.95f : wd->damage) * dmg_mult;
        npc_apply_damage(g, hit_npc, dmg, pl->x, pl->y, true, headshot);
        if (g->npcs.state[hit_npc] != AI_DEAD && !headshot) {
            audio_play_2d(&g->audio, SFX_HIT_CONFIRM, 0.45f, 1.0f, 7);
        }
    } else if (hit_barrel >= 0) {
        MapProp *bp = &g->map.props[hit_barrel];
        end_x = bp->x; end_y = bp->y;
        pl->shots_hit++;
        pl->hit_marker_t = 0.22f;
        bp->kind = PROP_SMOKE_FIRE;
        game_push_feed(g, "FUEL DRUM DETONATED!", fl_rgb(255, 186, 74));
        game_trigger_explosion(g, bp->x, bp->y, 0.35f, 5.2f, 145.0f, true);
    } else if (hit_wall) {
        audio_play_3d(&g->audio, SFX_IMPACT, end_x, end_y, 0.55f, 4);
        /* #6 Persistent Wall Bullet-Hole Scorch Decal */
        float hz = fl_clampf(pl->eye_z + tanf(pl->pitch) * wall_dist, 0.14f, 2.6f);
        float fx_d = end_x - floorf(end_x), fy_d = end_y - floorf(end_y);
        float dx_e = fminf(fx_d, 1.0f - fx_d), dy_e = fminf(fy_d, 1.0f - fy_d);
        float dnx = 0.0f, dny = 0.0f;
        if (dx_e < dy_e) dnx = (rdx > 0.0f) ? -1.0f : 1.0f;
        else             dny = (rdy > 0.0f) ? -1.0f : 1.0f;
        BulletDecal *dc = &g->decals[g->decal_cursor];
        g->decal_cursor = (g->decal_cursor + 1) % MAX_DECALS;
        dc->active = 1;
        dc->x = end_x + dnx * 0.016f;
        dc->y = end_y + dny * 0.016f;
        dc->z = hz;
        dc->nx = dnx;
        dc->ny = dny;

        for (int k = 0; k < 5; k++) {
            game_spawn_particle(g, (k < 2) ? PARTICLE_SPARK : PARTICLE_DUST,
                                end_x - rdx * 0.08f, end_y - rdy * 0.08f, hz,
                                rng_range(&g->rng, -1.8f, 1.8f),
                                rng_range(&g->rng, -1.8f, 1.8f),
                                rng_range(&g->rng, 0.4f, 2.0f),
                                0.34f, (k < 2) ? fl_rgb(255, 224, 124) : fl_rgb(168, 158, 144));
        }
    }

    uint32_t tcol = (rar >= RARITY_LEGENDARY) ? fl_rgb(255, 214, 72) :
                    (rar == RARITY_EPIC ? fl_rgb(220, 146, 255) : fl_rgb(255, 226, 134));
    game_spawn_tracer(g, pl->x + rdx * 0.35f + (-rdy) * 0.06f,
                         pl->y + rdy * 0.35f + ( rdx) * 0.06f,
                         pl->eye_z - 0.06f,
                         end_x, end_y, fl_clampf(pl->eye_z + pl->pitch * 3.0f, 0.2f, 2.2f),
                         tcol);
}

static void update_player(GameState *g, const PlatformInput *in, float dt) {
    Player *pl = &g->player;

    if (!pl->alive) {
        /* Cinematic 3D Death Camera Animation: smooth drop + roll tilt + pan toward killer! */
        pl->death_timer += dt;
        pl->eye_z = fl_lerpf(pl->eye_z, pl->pos_z + 0.14f, fminf(1.0f, dt * 4.5f));
        pl->death_roll = fl_lerpf(pl->death_roll, 0.34f, fminf(1.0f, dt * 4.2f));
        pl->death_cam_pitch = fl_lerpf(pl->death_cam_pitch, 0.14f, fminf(1.0f, dt * 2.4f));
        float kdx = pl->killer_x - pl->x, kdy = pl->killer_y - pl->y;
        if (kdx * kdx + kdy * kdy > 0.25f) {
            float want_yaw = atan2f(kdy, kdx);
            float diff = fl_wrap_angle(want_yaw - pl->death_cam_yaw);
            pl->death_cam_yaw = fl_wrap_angle(pl->death_cam_yaw + diff * fminf(1.0f, dt * 2.8f));
        }
        pl->hurt_flash = fmaxf(0.22f, pl->hurt_flash - dt * 0.45f);

        /* Battle Royale & Wave Survival: death ends the run -> rematch on R/Enter/Space! */
        if (g->cfg.mode == MODE_BATTLE_ROYALE || g->cfg.mode == MODE_LAST_STAND) {
            if (pl->death_timer > 1.2f && (in->keys_pressed[KEY_R] || in->keys_pressed[KEY_SPACE] || in->keys_pressed[KEY_ENTER])) {
                game_start_battle(g);
                return;
            }
            return;
        }

        int *mp_rem = (g->cfg.player_side == SIDE_ATTACKER) ? &g->attacker_manpower_rem : &g->defender_manpower_rem;
        if (g->cfg.mode == MODE_CONQUEST && *mp_rem <= 0 && pl->death_timer > 2.6f) {
            g->battle_over = true;
            g->winner = (g->cfg.player_side == SIDE_ATTACKER) ? SIDE_DEFENDER : SIDE_ATTACKER;
            g->screen = SCREEN_DEFEAT;
            return;
        }
        if (in->keys_pressed[KEY_1]) pl->selected_spawn = 0;
        if (in->keys_pressed[KEY_2]) pl->selected_spawn = 1;
        if (in->keys_pressed[KEY_3]) pl->selected_spawn = 2;
        if (in->keys_pressed[KEY_4]) pl->selected_spawn = 3;
        if (pl->death_timer > 1.2f && (in->keys_pressed[KEY_R] || in->keys_pressed[KEY_SPACE] || in->keys_pressed[KEY_ENTER])) {
            if (g->cfg.mode == MODE_CONQUEST && *mp_rem > 0) (*mp_rem)--;
            reset_player_for_spawn(g, false);
            game_push_feed(g, "REINFORCEMENT DEPLOYED", fl_rgb(176, 206, 172));
        }
        return;
    }

    /* Timers */
    if (pl->fire_cd > 0.0f)       pl->fire_cd -= dt;
    if (pl->flash_t > 0.0f)       pl->flash_t -= dt;
    if (pl->switch_t > 0.0f)      pl->switch_t -= dt;
    if (pl->grenade_cd > 0.0f)    pl->grenade_cd -= dt;
    if (pl->melee_t > 0.0f)       pl->melee_t = fmaxf(0.0f, pl->melee_t - dt);
    if (pl->melee_cd > 0.0f)      pl->melee_cd -= dt;
    if (pl->hurt_flash > 0.0f)    pl->hurt_flash = fmaxf(0.0f, pl->hurt_flash - dt * 1.4f);
    if (pl->hit_marker_t > 0.0f)  pl->hit_marker_t -= dt;
    if (pl->kill_marker_t > 0.0f) pl->kill_marker_t -= dt;
    if (pl->kill_popup_t > 0.0f)  pl->kill_popup_t -= dt;
    if (pl->score_popup_t > 0.0f) pl->score_popup_t -= dt;
    if (pl->loot_anim_t > 0.0f)   pl->loot_anim_t = fmaxf(0.0f, pl->loot_anim_t - dt);
    if (pl->streak_timer > 0.0f)  pl->streak_timer -= dt;
    if (pl->suppression > 0.0f)   pl->suppression = fmaxf(0.0f, pl->suppression - dt * 0.42f);
    if (pl->cam_shake > 0.0f)     pl->cam_shake = fmaxf(0.0f, pl->cam_shake - dt * 0.22f);

    if (pl->weapon == WEAP_MINIGUN && pl->aiming && pl->reload_t <= 0.0f) {
        pl->minigun_spin_vel = fl_lerpf(pl->minigun_spin_vel, 18.0f, fminf(1.0f, dt * 8.0f));
    } else {
        pl->minigun_spin_vel = fmaxf(0.0f, pl->minigun_spin_vel - dt * 22.0f);
    }
    pl->minigun_spin_ang += pl->minigun_spin_vel * dt;
    if (pl->bolt_sfx_t > 0.0f) {
        pl->bolt_sfx_t -= dt;
        if (pl->bolt_sfx_t <= 0.0f) {
            audio_play_2d(&g->audio, SFX_BOLT_CYCLE, 0.55f, 1.0f, 6);
        }
    }
    pl->recoil_pitch = fl_lerpf(pl->recoil_pitch, 0.0f, fminf(1.0f, dt * 12.0f));

    /* Combat recovery (disabled outside Storm in Battle Royale) */
    bool in_storm = false;
    if (g->cfg.mode == MODE_BATTLE_ROYALE) {
        float sdx = pl->x - g->storm_cx, sdy = pl->y - g->storm_cy;
        if (sdx * sdx + sdy * sdy > g->storm_r * g->storm_r) {
            in_storm = true;
            pl->hp -= 7.5f * dt;
            pl->hurt_flash = fmaxf(pl->hurt_flash, 0.28f);
            if (pl->hp <= 0.0f) {
                game_damage_player_ex(g, 20.0f, g->storm_cx, g->storm_cy, pl->pos_z + 1.0f, "THE STORM");
                return;
            }
        }
    }
    if (!in_storm && pl->hurt_flash <= 0.0f && pl->hp < pl->max_hp && pl->hp > 0.0f) {
        pl->hp = fminf(pl->max_hp, pl->hp + dt * 2.4f);
    }

    /* Mouse look */
    float sens = 0.0024f * g->settings.mouse_sensitivity * (pl->aiming ? 0.58f : 1.0f);
    pl->yaw = fl_wrap_angle(pl->yaw + in->mouse_dx * sens);
    float dy_sign = g->settings.invert_y ? 1.0f : -1.0f;
    pl->pitch = fl_clampf(pl->pitch + in->mouse_dy * sens * 0.85f * dy_sign, -0.52f, 0.52f);

    if (in->keys[KEY_LEFT])  pl->yaw = fl_wrap_angle(pl->yaw - 2.1f * dt);
    if (in->keys[KEY_RIGHT]) pl->yaw = fl_wrap_angle(pl->yaw + 2.1f * dt);

    pl->crouching = in->keys[KEY_SHIFT] || in->keys[KEY_C];
    pl->aiming    = in->mouse_right && pl->reload_t <= 0.0f;

    float fwd = 0.0f, str = 0.0f;
    if (in->keys[KEY_W]) fwd += 1.0f;
    if (in->keys[KEY_S]) fwd -= 1.0f;
    if (in->keys[KEY_D]) str += 1.0f;
    if (in->keys[KEY_A]) str -= 1.0f;
    float mag = sqrtf(fwd * fwd + str * str);
    if (mag > 1.0f) { fwd /= mag; str /= mag; }

    bool want_sprint = in->keys[KEY_CTRL] && fwd > 0.2f && !pl->crouching && !pl->aiming && pl->stamina > 8.0f;
    pl->sprinting = want_sprint;
    if (pl->sprinting) pl->stamina = fmaxf(0.0f, pl->stamina - dt * 24.0f);
    else               pl->stamina = fminf(100.0f, pl->stamina + dt * 16.0f);

    float max_speed = 3.35f;
    if (pl->sprinting) max_speed = 4.95f;
    else if (pl->crouching) max_speed = 1.90f;
    else if (pl->aiming) max_speed = 2.15f;

    float cos_y = cosf(pl->yaw), sin_y = sinf(pl->yaw);
    float rx = -sin_y, ry = cos_y;
    float want_vx = (cos_y * fwd + rx * str) * max_speed;
    float want_vy = (sin_y * fwd + ry * str) * max_speed;

    float accel = (mag > 0.01f) ? 14.0f : 12.0f;
    pl->vx = fl_lerpf(pl->vx, want_vx, fminf(1.0f, accel * dt));
    pl->vy = fl_lerpf(pl->vy, want_vy, fminf(1.0f, accel * dt));

    /* Jump (Space) + Gravity + Smooth Multi-Elevation Ramp & Platform Climbing (#10)! */
    if (in->keys_pressed[KEY_SPACE] && pl->grounded && !pl->crouching && pl->stamina > 12.0f) {
        pl->vel_z = 2.75f;
        pl->grounded = false;
        pl->stamina = fmaxf(0.0f, pl->stamina - 10.0f);
        audio_play_2d(&g->audio, SFX_FOOTSTEP, 0.34f, 1.25f, 4);
    }
    if (!pl->grounded) {
        pl->vel_z -= 7.8f * dt;
        pl->pos_z += pl->vel_z * dt;
    }

    float nx = pl->x + pl->vx * dt;
    float ny = pl->y + pl->vy * dt;
    map_resolve_circle_z(&g->map, &nx, &ny, 0.30f, pl->pos_z);
    pl->x = nx;
    pl->y = ny;

    const MapCell *under = map_at(&g->map, (int)floorf(pl->x), (int)floorf(pl->y));
    float floor_h = map_floor_height(under);
    if (under->kind == CELL_LOW_COVER) {
        floor_h += map_cell_height(under);
    }

    if (pl->grounded && floor_h > pl->pos_z && (floor_h - pl->pos_z) <= 0.45f) {
        /* Silky step-up along elevated viaduct ramps, hills, catwalks & balconies */
        pl->pos_z = fl_lerpf(pl->pos_z, floor_h, fminf(1.0f, dt * 20.0f));
        pl->vel_z = 0.0f;
    } else if (pl->pos_z <= floor_h + 0.01f) {
        if (!pl->grounded && pl->vel_z < -1.2f) {
            audio_play_2d(&g->audio, SFX_FOOTSTEP, 0.40f, 0.82f, 4);
        }
        pl->pos_z = floor_h;
        pl->vel_z = 0.0f;
        pl->grounded = true;
    } else {
        pl->grounded = false;
    }

    float target_stance = pl->crouching ? 0.33f : 0.60f;
    pl->stance_z = fl_lerpf(pl->stance_z, target_stance, fminf(1.0f, dt * 12.0f));
    pl->eye_z = pl->pos_z + pl->stance_z;

    /* Footsteps & weapon bob */
    float spd = sqrtf(pl->vx * pl->vx + pl->vy * pl->vy);
    if (spd > 0.35f) {
        pl->bob_phase += dt * spd * 3.1f;
        pl->bob_amp = fl_lerpf(pl->bob_amp, fminf(1.0f, spd / 3.8f), dt * 10.0f);
        pl->step_dist += spd * dt;
        float stride = pl->sprinting ? 1.55f : 1.35f;
        if (pl->step_dist >= stride) {
            pl->step_dist = 0.0f;
            audio_play_2d(&g->audio, SFX_FOOTSTEP, pl->crouching ? 0.16f : 0.30f,
                          rng_range(&g->rng, 0.9f, 1.1f), 2);
        }
    } else {
        pl->bob_amp = fl_lerpf(pl->bob_amp, 0.0f, dt * 8.0f);
    }

    /* Weapon selection */
    WeaponId want_w = pl->weapon;
    if (in->keys_pressed[KEY_1]) want_w = WEAP_RIFLE;
    if (in->keys_pressed[KEY_2]) want_w = WEAP_SMG;
    if (in->keys_pressed[KEY_3]) want_w = WEAP_PISTOL;
    if (in->keys_pressed[KEY_4]) want_w = WEAP_MINIGUN;
    if (want_w != pl->weapon) {
        pl->weapon = want_w;
        pl->reload_t = 0.0f;
        pl->switch_t = 0.28f;
        audio_play_2d(&g->audio, SFX_UI_CLICK, 0.45f, 0.9f, 6);
    }

    /* Reload */
    const WeaponDef *wd = weapon_get_def(pl->weapon);
    float rel_mult = 1.0f - (float)pl->weapon_rarity[pl->weapon] * 0.10f;
    if (pl->reload_t > 0.0f) {
        pl->reload_t -= dt;
        if (pl->reload_t <= 0.0f) {
            pl->reload_t = 0.0f;
            int need = wd->mag_size - pl->ammo_mag[pl->weapon];
            int take = need < pl->ammo_res[pl->weapon] ? need : pl->ammo_res[pl->weapon];
            pl->ammo_mag[pl->weapon] += take;
            pl->ammo_res[pl->weapon] -= take;
        }
    } else if (in->keys_pressed[KEY_R] && pl->ammo_mag[pl->weapon] < wd->mag_size && pl->ammo_res[pl->weapon] > 0) {
        pl->reload_t = wd->reload_time * rel_mult;
        audio_play_2d(&g->audio, SFX_RELOAD, 0.72f, 1.0f, 8);
    }

    /* Interact (E): Priority 1 -> Open Fortnite-Style Loot Chest! Priority 2 -> Resupply! */
    if (in->keys_pressed[KEY_E]) {
        int best_cr = -1;
        float best_d2 = 3.2f * 3.2f;
        for (int i = 0; i < MAX_CRATES; i++) {
            LootCrate *cr = &g->crates[i];
            if (!cr->active || cr->opened) continue;
            float dx = cr->x - pl->x, dy = cr->y - pl->y;
            float d2 = dx * dx + dy * dy;
            if (d2 < best_d2) { best_d2 = d2; best_cr = i; }
        }
        if (best_cr >= 0) {
            open_loot_crate(g, &g->crates[best_cr]);
        } else {
            bool near_supply = false;
            for (int i = 0; i < g->map.prop_count; i++) {
                if (g->map.props[i].kind == PROP_CRATE) {
                    float dx = g->map.props[i].x - pl->x, dy = g->map.props[i].y - pl->y;
                    if (dx * dx + dy * dy < 3.4f * 3.4f) { near_supply = true; break; }
                }
            }
            if (g->cfg.mode == MODE_CONQUEST) {
                for (int i = 0; i < MAX_OBJECTIVES; i++) {
                    if (g->map.objectives[i].owner == g->cfg.player_side) {
                        float dx = g->map.objectives[i].x - pl->x, dy = g->map.objectives[i].y - pl->y;
                        if (dx * dx + dy * dy < g->map.objectives[i].radius * g->map.objectives[i].radius) near_supply = true;
                    }
                }
            }
            if (near_supply) {
                for (int w = 0; w < WEAP_COUNT; w++) pl->ammo_res[w] = weapon_get_def((WeaponId)w)->start_reserve;
                pl->grenades = 3;
                pl->hp = fminf(pl->max_hp, pl->hp + 35.0f);
                audio_play_2d(&g->audio, SFX_RELOAD, 0.7f, 1.15f, 8);
                game_push_feed(g, "RESUPPLIED AMMO, GRENADES & BANDAGES", fl_rgb(174, 214, 158));
            } else {
                game_push_feed(g, "FIND A GOLDEN LOOT CHEST [E] OR SUPPLY CRATE", fl_rgb(206, 198, 168));
            }
        }
    }

    /* Throw Frag Grenade (G) */
    if (in->keys_pressed[KEY_G] && pl->grenades > 0 && pl->grenade_cd <= 0.0f) {
        pl->grenades--;
        pl->grenade_cd = 0.85f;
        game_throw_grenade(g, g->cfg.player_side, true,
                           pl->x, pl->y, pl->eye_z - 0.05f, pl->yaw, pl->pitch, 8.5f);
        game_push_feed(g, "FRAG GRENADE OUT!", fl_rgb(246, 206, 114));
    }

    /* Close-Quarters Bayonet Melee (T) */
    if (in->keys_pressed[KEY_T] && pl->melee_cd <= 0.0f) {
        pl->melee_t = 0.24f;
        pl->melee_cd = 0.55f;
        audio_play_2d(&g->audio, SFX_MELEE_SWIPE, 0.85f, 1.0f, 9);
        float rdx = cosf(pl->yaw), rdy = sinf(pl->yaw);
        pl->vx += rdx * 2.8f;
        pl->vy += rdy * 2.8f;
        float nd = 2.2f;
        Side ignore_side = (g->cfg.mode == MODE_BATTLE_ROYALE) ? (Side)-1 : g->cfg.player_side;
        int hit_n = npc_raycast_hit(&g->npcs, pl->x, pl->y, rdx, rdy, 2.2f, ignore_side, -1, &nd, NULL, 0.0f);
        if (hit_n >= 0) {
            pl->hit_marker_t = 0.22f;
            npc_apply_damage(g, hit_n, 130.0f, pl->x, pl->y, true, false);
        }
    }

    bool fire_held = in->mouse_left || in->keys[KEY_F];
    bool fire_tap  = in->mouse_left_pressed || in->keys_pressed[KEY_F];
    if (wd->automatic ? fire_held : (fire_tap || fire_held)) {
        player_fire_weapon(g);
    }
}

static void update_objectives_and_battle(GameState *g, float dt) {
    /* ---------- BATTLE ROYALE MODE ---------- */
    if (g->cfg.mode == MODE_BATTLE_ROYALE) {
        if (g->storm_r > g->storm_target_r) {
            g->storm_r = fmaxf(g->storm_target_r, g->storm_r - 0.34f * dt);
        }
        int alive = g->player.alive ? 1 : 0;
        for (int i = 0; i < g->npcs.count; i++) {
            if (g->npcs.active[i] && g->npcs.state[i] != AI_DEAD) alive++;
        }
        g->br_alive_count = alive;
        if (!g->cfg.benchmark_mode && !g->battle_over && g->player.alive && alive <= 1) {
            g->player.br_placement = 1;
            g->battle_over = true;
            g->winner = g->cfg.player_side;
            g->screen = SCREEN_VICTORY;
            audio_play_2d(&g->audio, SFX_LOOT_LEGENDARY, 1.0f, 1.0f, 10);
            BattleResult res;
            game_build_result(g, &res);
            config_save_result_json(&res, g->cfg.result_path);
            g->result_exported = true;
        }
        return;
    }

    /* ---------- TEAM DEATHMATCH MODE (First to 50 Kills) ---------- */
    if (g->cfg.mode == MODE_TDM) {
        g->reinforce_timer -= dt;
        if (g->reinforce_timer <= 0.0f) {
            g->reinforce_timer = 4.5f;
            int need_atk = g->target_active_per_side - g->attacker_alive;
            int need_def = g->target_active_per_side - g->defender_alive;
            if (need_atk > 0) spawn_wave_for_side(g, SIDE_ATTACKER, need_atk > 6 ? 6 : need_atk, false);
            if (need_def > 0) spawn_wave_for_side(g, SIDE_DEFENDER, need_def > 6 ? 6 : need_def, false);
        }
        if (!g->cfg.benchmark_mode && !g->battle_over) {
            if (g->tdm_atk_kills >= 50 || g->tdm_def_kills >= 50) {
                g->battle_over = true;
                g->winner = (g->tdm_atk_kills >= 50) ? SIDE_ATTACKER : SIDE_DEFENDER;
                g->screen = (g->winner == g->cfg.player_side) ? SCREEN_VICTORY : SCREEN_DEFEAT;
                BattleResult res;
                game_build_result(g, &res);
                config_save_result_json(&res, g->cfg.result_path);
                g->result_exported = true;
            }
        }
        return;
    }

    /* ---------- WAVE SURVIVAL (LAST STAND) MODE ---------- */
    if (g->cfg.mode == MODE_LAST_STAND) {
        Side eside = (g->cfg.player_side == SIDE_ATTACKER) ? SIDE_DEFENDER : SIDE_ATTACKER;
        int enemy_alive = (eside == SIDE_ATTACKER) ? g->attacker_alive : g->defender_alive;
        if (enemy_alive == 0) {
            if (g->wave_num >= 5) {
                if (!g->cfg.benchmark_mode && !g->battle_over) {
                    g->battle_over = true;
                    g->winner = g->cfg.player_side;
                    g->screen = SCREEN_VICTORY;
                    BattleResult res;
                    game_build_result(g, &res);
                    config_save_result_json(&res, g->cfg.result_path);
                    g->result_exported = true;
                }
                return;
            }
            if (g->wave_break_t <= 0.0f) {
                g->wave_break_t = 6.0f;
                char b[64];
                snprintf(b, sizeof(b), "WAVE %d CLEARED! RESUPPLY & CHESTS REFRESHED", g->wave_num);
                set_banner(g, b, 3.8f);
                game_push_feed(g, b, fl_rgb(138, 224, 148));
                audio_play_2d(&g->audio, SFX_OBJ_CAPTURE, 0.9f, 1.08f, 10);
                /* Refresh loot chests & heal player between waves */
                spawn_loot_crates(g);
                g->player.hp = g->player.max_hp;
                g->player.grenades = 3;
                /* Reinforce friendly squad up to 8 */
                int f_alive = (g->cfg.player_side == SIDE_ATTACKER) ? g->attacker_alive : g->defender_alive;
                if (f_alive < 8) spawn_wave_for_side(g, g->cfg.player_side, 8 - f_alive, false);
            } else {
                g->wave_break_t -= dt;
                if (g->wave_break_t <= 0.0f) {
                    g->wave_num++;
                    int wave_cnt = 10 + g->wave_num * 6;
                    spawn_wave_for_side(g, eside, wave_cnt, false);
                    char b[64];
                    snprintf(b, sizeof(b), "WAVE %d / 5 - %d HOSTILES INCOMING!", g->wave_num, wave_cnt);
                    set_banner(g, b, 3.4f);
                    game_push_feed(g, b, fl_rgb(246, 128, 96));
                }
            }
        }
        return;
    }

    /* ---------- CONQUEST MODE (3 Objectives + #9 Frontline Momentum Retreat) ---------- */
    int objs_attacker = 0;
    for (int o = 0; o < MAX_OBJECTIVES; o++) {
        Objective *ob = &g->map.objectives[o];
        ob->attacker_count = 0;
        ob->defender_count = 0;
        float r2 = ob->radius * ob->radius;

        if (g->player.alive) {
            float dx = g->player.x - ob->x;
            float dy = g->player.y - ob->y;
            if (dx * dx + dy * dy <= r2) {
                if (g->cfg.player_side == SIDE_ATTACKER) ob->attacker_count += 2;
                else ob->defender_count += 2;
            }
        }
        for (int i = 0; i < g->npcs.count; i++) {
            if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
            float dx = g->npcs.x[i] - ob->x;
            float dy = g->npcs.y[i] - ob->y;
            if (dx * dx + dy * dy <= r2) {
                if (g->npcs.side[i] == SIDE_ATTACKER) ob->attacker_count++;
                else ob->defender_count++;
            }
        }

        int diff = ob->attacker_count - ob->defender_count;
        if (diff != 0) {
            float rate = fl_clampf((float)diff * 0.018f, -0.14f, 0.14f);
            ob->capture = fl_clampf(ob->capture + rate * dt, -1.0f, 1.0f);
        }

        Side prev = ob->owner;
        if (ob->capture >= 0.85f) ob->owner = SIDE_ATTACKER;
        else if (ob->capture <= -0.85f) ob->owner = SIDE_DEFENDER;

        if (ob->owner != prev) {
            char msg[64];
            snprintf(msg, sizeof(msg), "%s SECURED BY %s",
                     ob->name, ob->owner == SIDE_ATTACKER ? g->cfg.attacker.country : g->cfg.defender.country);
            bool friendly_cap = (ob->owner == g->cfg.player_side);
            game_push_feed(g, msg, friendly_cap ? fl_rgb(162, 224, 146) : fl_rgb(232, 108, 92));
            set_banner(g, msg, 3.2f);
            audio_play_2d(&g->audio, SFX_OBJ_CAPTURE, 0.85f, friendly_cap ? 1.0f : 0.78f, 10);
            if (friendly_cap) {
                game_award_score(g, 250, "OBJECTIVE SECURED +250");
            }

            /* Update objective flag prop on map */
            for (int p = 0; p < g->map.prop_count; p++) {
                MapProp *mp = &g->map.props[p];
                if (mp->kind == PROP_FLAG_POL || mp->kind == PROP_FLAG_GER) {
                    float dx = mp->x - ob->x;
                    float dy = mp->y - ob->y;
                    if (dx * dx + dy * dy < 20.0f) {
                        mp->kind = (ob->owner == SIDE_ATTACKER) ? PROP_FLAG_GER : PROP_FLAG_POL;
                    }
                }
            }

            /* #9 True Frontline Momentum: surviving defenders physically fall back street-by-street! */
            if (ob->owner == SIDE_ATTACKER) {
                g->defender_org = fl_clampf(g->defender_org - 12.0f, 0.0f, 100.0f);
                g->attacker_org = fl_clampf(g->attacker_org + 6.0f, 0.0f, 100.0f);
                for (int i = 0; i < g->npcs.count; i++) {
                    if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
                    if (g->npcs.side[i] == SIDE_DEFENDER) {
                        float dx = g->npcs.x[i] - ob->x, dy = g->npcs.y[i] - ob->y;
                        if (dx * dx + dy * dy < 28.0f * 28.0f) {
                            g->npcs.state[i] = AI_RETREAT;
                            g->npcs.state_t[i] = 4.5f;
                            if (o + 1 < MAX_OBJECTIVES) g->npcs.target_obj[i] = (uint8_t)(o + 1);
                        }
                    }
                }
                if (o + 1 < MAX_OBJECTIVES) {
                    game_push_feed(g, "ENEMY FALLING BACK TO NEXT LINE - PUSH FORWARD!", fl_rgb(248, 212, 118));
                }
            } else {
                g->attacker_org = fl_clampf(g->attacker_org - 10.0f, 0.0f, 100.0f);
            }
        }
        if (ob->owner == SIDE_ATTACKER) objs_attacker++;
    }

    /* Reinforcement waves */
    g->reinforce_timer -= dt;
    if (g->reinforce_timer <= 0.0f) {
        g->reinforce_timer = 11.0f;
        int need_atk = g->target_active_per_side - g->attacker_alive;
        int need_def = g->target_active_per_side - g->defender_alive;
        if (need_atk > 0 && g->attacker_manpower_rem > 0 && g->attacker_org > 5.0f) {
            int n = need_atk > 8 ? 8 : need_atk;
            spawn_wave_for_side(g, SIDE_ATTACKER, n, false);
        }
        if (need_def > 0 && g->defender_manpower_rem > 0 && g->defender_org > 5.0f) {
            int n = need_def > 8 ? 8 : need_def;
            spawn_wave_for_side(g, SIDE_DEFENDER, n, false);
        }
    }

    /* Live Whistling Mortar / Artillery Strikes */
    g->arty_timer -= dt;
    if (g->arty_timer <= 0.0f) {
        g->arty_timer = rng_range(&g->rng, 14.0f, 24.0f);
        int target_o = 0;
        for (int o = 0; o < MAX_OBJECTIVES; o++) {
            if (g->map.objectives[o].owner != SIDE_ATTACKER) { target_o = o; break; }
        }
        float sx = g->map.objectives[target_o].x + rng_range(&g->rng, -10.0f, 10.0f);
        float sy = g->map.objectives[target_o].y + rng_range(&g->rng, -8.0f, 8.0f);
        if (map_is_walkable(&g->map, (int)sx, (int)sy) &&
            !(map_at(&g->map, (int)sx, (int)sy)->flags & CELL_FLAG_INDOOR)) {
            for (int s = 0; s < MAX_SHELLS; s++) {
                if (!g->shells[s].active) {
                    g->shells[s].active = true;
                    g->shells[s].x = sx;
                    g->shells[s].y = sy;
                    g->shells[s].timer = 0.90f;
                    audio_play_3d(&g->audio, SFX_SHELL_WHISTLE, sx, sy, 1.15f, 7);
                    break;
                }
            }
        } else {
            audio_play_2d(&g->audio, SFX_DISTANT_ARTY, rng_range(&g->rng, 0.25f, 0.50f),
                          rng_range(&g->rng, 0.85f, 1.15f), 2);
        }
    }

    if (!g->cfg.benchmark_mode && !g->battle_over) {
        bool atk_win = (objs_attacker == MAX_OBJECTIVES) ||
                       (g->defender_alive == 0 && g->defender_manpower_rem <= 0) ||
                       (g->defender_org <= 0.5f && g->defender_alive <= 4);
        bool def_win = (g->attacker_alive == 0 && g->attacker_manpower_rem <= 0 && !g->player.alive) ||
                       (g->attacker_org <= 0.5f && g->attacker_alive <= 4) ||
                       (g->battle_time > 720.0f && objs_attacker < MAX_OBJECTIVES);

        if (atk_win || def_win) {
            g->battle_over = true;
            g->winner = atk_win ? SIDE_ATTACKER : SIDE_DEFENDER;
            g->screen = (g->winner == g->cfg.player_side) ? SCREEN_VICTORY : SCREEN_DEFEAT;
            BattleResult res;
            game_build_result(g, &res);
            config_save_result_json(&res, g->cfg.result_path);
            g->result_exported = true;
        }
    }
}

static void update_fx(GameState *g, float dt) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle *pt = &g->particles[i];
        if (!pt->active) continue;
        pt->life -= dt;
        if (pt->life <= 0.0f) { pt->active = false; continue; }
        pt->x += pt->vx * dt;
        pt->y += pt->vy * dt;
        pt->z += pt->vz * dt;
        if (pt->kind == PARTICLE_SMOKE) {
            pt->vz += 0.35f * dt;
        } else {
            pt->vz -= 4.8f * dt;
            float fh = map_floor_height(map_at(&g->map, (int)pt->x, (int)pt->y));
            if (pt->z < fh + 0.02f) { pt->z = fh + 0.02f; pt->vx *= 0.4f; pt->vy *= 0.4f; pt->vz = 0.0f; }
        }
    }
    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!g->tracers[i].active) continue;
        g->tracers[i].life -= dt;
        if (g->tracers[i].life <= 0.0f) g->tracers[i].active = false;
    }

    /* Update Fortnite Loot Crate lid & glowing rarity pillar animations */
    for (int i = 0; i < MAX_CRATES; i++) {
        LootCrate *cr = &g->crates[i];
        if (!cr->active) continue;
        if (cr->opened) {
            if (cr->open_anim < 1.0f) cr->open_anim = fminf(1.0f, cr->open_anim + dt * 3.4f);
            if (cr->beam_t > 0.0f) cr->beam_t = fmaxf(0.0f, cr->beam_t - dt);
        }
    }

    /* Update flying popped-off steel helmets! (#1 Visceral Headshots) */
    for (int i = 0; i < MAX_HELMETS; i++) {
        FlyingHelmet *fh = &g->helmets[i];
        if (!fh->active) continue;
        fh->life -= dt;
        if (fh->life <= 0.0f) { fh->active = false; continue; }
        fh->spin += dt * 13.0f;
        fh->vz -= 9.8f * dt;
        fh->x += fh->vx * dt;
        fh->y += fh->vy * dt;
        fh->z += fh->vz * dt;
        float floor_z = map_floor_height(map_at(&g->map, (int)fh->x, (int)fh->y));
        if (fh->z < floor_z + 0.06f) {
            fh->z = floor_z + 0.06f;
            if (fabsf(fh->vz) > 0.7f) {
                fh->vz = -fh->vz * 0.40f;
                fh->vx *= 0.65f;
                fh->vy *= 0.65f;
            } else {
                fh->vz = 0.0f;
                fh->vx *= 0.82f;
                fh->vy *= 0.82f;
            }
        }
    }

    /* Bouncing hand grenades */
    g->player.grenade_warn = false;
    for (int i = 0; i < MAX_GRENADES; i++) {
        Grenade *gr = &g->grenades[i];
        if (!gr->active) continue;
        gr->fuse -= dt;
        gr->spin += dt * 11.0f;
        gr->vz -= 9.2f * dt;

        float nx = gr->x + gr->vx * dt;
        float ny = gr->y + gr->vy * dt;
        if (!map_is_walkable(&g->map, (int)floorf(nx), (int)floorf(gr->y))) {
            gr->vx = -gr->vx * 0.48f;
            audio_play_3d(&g->audio, SFX_GRENADE_BOUNCE, gr->x, gr->y, 0.55f, 4);
        } else {
            gr->x = nx;
        }
        if (!map_is_walkable(&g->map, (int)floorf(gr->x), (int)floorf(ny))) {
            gr->vy = -gr->vy * 0.48f;
            audio_play_3d(&g->audio, SFX_GRENADE_BOUNCE, gr->x, gr->y, 0.55f, 4);
        } else {
            gr->y = ny;
        }
        gr->z += gr->vz * dt;
        float gz_floor = map_floor_height(map_at(&g->map, (int)gr->x, (int)gr->y));
        if (gr->z < gz_floor + 0.06f) {
            gr->z = gz_floor + 0.06f;
            if (fabsf(gr->vz) > 0.8f) {
                gr->vz = -gr->vz * 0.42f;
                audio_play_3d(&g->audio, SFX_GRENADE_BOUNCE, gr->x, gr->y, 0.50f, 4);
            } else {
                gr->vz = 0.0f;
            }
            gr->vx *= 0.82f;
            gr->vy *= 0.82f;
        }
        float pdx = gr->x - g->player.x, pdy = gr->y - g->player.y;
        if (pdx * pdx + pdy * pdy < 25.0f) g->player.grenade_warn = true;

        if (gr->fuse <= 0.0f) {
            gr->active = false;
            game_trigger_explosion(g, gr->x, gr->y, gr->z + 0.15f, 4.6f, 130.0f, gr->by_player);
        }
    }

    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        if (!g->explosions[i].active) continue;
        g->explosions[i].age += dt;
        if (g->explosions[i].age >= g->explosions[i].max_age) {
            g->explosions[i].active = false;
        }
    }

    for (int i = 0; i < MAX_SHELLS; i++) {
        if (!g->shells[i].active) continue;
        g->shells[i].timer -= dt;
        if (g->shells[i].timer <= 0.0f) {
            g->shells[i].active = false;
            float sz = map_floor_height(map_at(&g->map, (int)g->shells[i].x, (int)g->shells[i].y));
            game_trigger_explosion(g, g->shells[i].x, g->shells[i].y, sz + 0.25f, 6.2f, 155.0f, false);
        }
    }
    for (int i = 0; i < MAX_FEED; i++) {
        if (g->feed[i].timer > 0.0f) g->feed[i].timer -= dt;
    }
    if (g->banner_timer > 0.0f) g->banner_timer -= dt;

    if ((g->tick_count & 7u) == 0u) {
        for (int i = 0; i < g->map.prop_count; i++) {
            if (g->map.props[i].kind == PROP_SMOKE_FIRE) {
                float pz = map_floor_height(map_at(&g->map, (int)g->map.props[i].x, (int)g->map.props[i].y));
                game_spawn_particle(g, PARTICLE_SMOKE,
                                    g->map.props[i].x + rng_range(&g->rng, -0.2f, 0.2f),
                                    g->map.props[i].y + rng_range(&g->rng, -0.2f, 0.2f),
                                    pz + 0.85f,
                                    rng_range(&g->rng, -0.15f, 0.25f),
                                    rng_range(&g->rng, -0.15f, 0.15f),
                                    rng_range(&g->rng, 0.45f, 0.75f),
                                    2.2f, fl_rgb(56, 54, 52));
            }
        }
    }
}

void game_step_simulation(GameState *g, const PlatformInput *in, float dt) {
    g->tick_count++;
    g->battle_time += dt;
    update_player(g, in, dt);
    npc_update_all(g, dt);
    update_objectives_and_battle(g, dt);
    update_fx(g, dt);
    audio_set_listener(&g->audio, g->player.x, g->player.y, g->player.yaw);
}

static void handle_menu_nav(GameState *g, const PlatformInput *in, int item_count) {
    if (in->keys_pressed[KEY_UP] || in->keys_pressed[KEY_W]) {
        g->menu_sel = (g->menu_sel + item_count - 1) % item_count;
        audio_play_2d(&g->audio, SFX_UI_CLICK, 0.45f, 1.0f, 8);
    }
    if (in->keys_pressed[KEY_DOWN] || in->keys_pressed[KEY_S]) {
        g->menu_sel = (g->menu_sel + 1) % item_count;
        audio_play_2d(&g->audio, SFX_UI_CLICK, 0.45f, 1.0f, 8);
    }
}

void game_update(GameState *g, const PlatformInput *in, float dt) {
    if (in->keys_pressed[KEY_F11]) g->want_fullscreen = true;
    if (in->keys_pressed[KEY_M])   g->settings.show_minimap = !g->settings.show_minimap;
    if (in->keys_pressed[KEY_F12]) g->settings.show_fps = !g->settings.show_fps;

    if (g->screen == SCREEN_PLAYING) {
        g->show_scoreboard = in->keys[KEY_TAB];
        if (in->keys_pressed[KEY_ESC] || in->focus_lost) {
            g->show_scoreboard = false;
            g->screen = SCREEN_PAUSED;
            g->menu_sel = 0;
            return;
        }
        game_step_simulation(g, in, dt);
        return;
    }
    g->show_scoreboard = false;

    if (g->screen == SCREEN_MAIN_MENU) {
        handle_menu_nav(g, in, 4);
        int mode_delta = 0;
        if (g->menu_sel == 1) {
            if (in->keys_pressed[KEY_LEFT]  || in->keys_pressed[KEY_A]) mode_delta = -1;
            if (in->keys_pressed[KEY_RIGHT] || in->keys_pressed[KEY_D]) mode_delta = 1;
        }
        if (mode_delta != 0) {
            g->cfg.mode = (GameMode)(((int)g->cfg.mode + mode_delta + MODE_COUNT) % MODE_COUNT);
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.50f, 1.12f, 8);
            return;
        }
        bool confirm = in->keys_pressed[KEY_ENTER] || in->keys_pressed[KEY_SPACE] || in->mouse_left_pressed;
        if (in->mouse_left_pressed && in->win_h > 0) {
            float ny = (float)in->mouse_y / (float)in->win_h;
            if (ny > 0.42f && ny < 0.51f) g->menu_sel = 0;
            else if (ny >= 0.51f && ny < 0.60f) g->menu_sel = 1;
            else if (ny >= 0.60f && ny < 0.69f) g->menu_sel = 2;
            else if (ny >= 0.69f && ny < 0.78f) g->menu_sel = 3;
            else confirm = false;
        }
        if (confirm) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.55f, 1.15f, 8);
            if (g->menu_sel == 0) {
                game_start_battle(g);
                g->screen = SCREEN_PLAYING;
            } else if (g->menu_sel == 1) {
                g->cfg.mode = (GameMode)(((int)g->cfg.mode + 1) % MODE_COUNT);
            } else if (g->menu_sel == 2) {
                g->settings_return = SCREEN_MAIN_MENU;
                g->screen = SCREEN_SETTINGS;
                g->menu_sel = 0;
            } else {
                g->want_quit = true;
            }
        }
        return;
    }

    if (g->screen == SCREEN_PAUSED) {
        if (in->keys_pressed[KEY_ESC]) {
            g->screen = SCREEN_PLAYING;
            return;
        }
        handle_menu_nav(g, in, 4);
        bool confirm = in->keys_pressed[KEY_ENTER] || in->keys_pressed[KEY_SPACE];
        if (confirm) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.55f, 1.1f, 8);
            if (g->menu_sel == 0) g->screen = SCREEN_PLAYING;
            else if (g->menu_sel == 1) { game_start_battle(g); g->screen = SCREEN_PLAYING; }
            else if (g->menu_sel == 2) { g->settings_return = SCREEN_PAUSED; g->screen = SCREEN_SETTINGS; g->menu_sel = 0; }
            else { g->screen = SCREEN_MAIN_MENU; g->menu_sel = 0; }
        }
        return;
    }

    if (g->screen == SCREEN_SETTINGS) {
        if (in->keys_pressed[KEY_ESC]) {
            g->screen = g->settings_return;
            g->menu_sel = 0;
            return;
        }
        handle_menu_nav(g, in, 9);
        int delta = 0;
        if (in->keys_pressed[KEY_LEFT] || in->keys_pressed[KEY_A]) delta = -1;
        if (in->keys_pressed[KEY_RIGHT] || in->keys_pressed[KEY_D] || in->keys_pressed[KEY_ENTER]) delta = 1;
        if (delta != 0) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.45f, 1.05f, 8);
            switch (g->menu_sel) {
                case 0:
                    g->settings.mouse_sensitivity = fl_clampf(g->settings.mouse_sensitivity + delta * 0.15f, 0.25f, 3.0f);
                    break;
                case 1:
                    g->settings.invert_y = !g->settings.invert_y;
                    break;
                case 2:
                    g->settings.audio_volume = fl_clampf(g->settings.audio_volume + delta * 0.1f, 0.0f, 1.0f);
                    audio_set_volume(&g->audio, g->settings.audio_volume);
                    break;
                case 3:
                    g->settings.music_volume = fl_clampf(g->settings.music_volume + delta * 0.1f, 0.0f, 1.0f);
                    audio_set_music_volume(&g->audio, g->settings.music_volume);
                    break;
                case 4:
                    g->settings.fov_deg = fl_clampf(g->settings.fov_deg + delta * 5.0f, 60.0f, 105.0f);
                    break;
                case 5:
                    g->settings.res_preset = (g->settings.res_preset + delta + 3) % 3;
                    break;
                case 6:
                    g->settings.smooth_textures = !g->settings.smooth_textures;
                    break;
                case 7:
                    g->settings.show_fps = !g->settings.show_fps;
                    break;
                case 8:
                    g->screen = g->settings_return;
                    g->menu_sel = 0;
                    break;
            }
        }
        return;
    }

    if (g->screen == SCREEN_VICTORY || g->screen == SCREEN_DEFEAT) {
        handle_menu_nav(g, in, 2);
        if (in->keys_pressed[KEY_ENTER] || in->keys_pressed[KEY_SPACE]) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.55f, 1.1f, 8);
            if (g->menu_sel == 0) {
                game_start_battle(g);
                g->screen = SCREEN_PLAYING;
            } else {
                g->screen = SCREEN_MAIN_MENU;
                g->menu_sel = 0;
            }
        }
    }
}

void game_build_result(const GameState *g, BattleResult *out) {
    memset(out, 0, sizeof(*out));
    snprintf(out->battle_id, sizeof(out->battle_id), "%s", g->cfg.battle_id);
    out->winner = g->winner;
    out->duration_seconds = (int)g->battle_time;
    int caps = 0;
    for (int i = 0; i < MAX_OBJECTIVES; i++) {
        if (g->map.objectives[i].owner == SIDE_ATTACKER) caps++;
    }
    out->objectives_captured = caps;
    out->attacker_casualties = g->attacker_casualties;
    out->defender_casualties = g->defender_casualties;
    out->attacker_equipment_losses = (g->attacker_casualties * 6) / 10;
    out->defender_equipment_losses = (g->defender_casualties * 6) / 10;
    out->attacker_organisation_remaining = (int)g->attacker_org;
    out->defender_organisation_remaining = (int)g->defender_org;
    out->player_survived = !g->player.ever_died && g->player.alive;
    out->player_kills = g->player.kills;
    out->player_shots_fired = g->player.shots_fired;
    out->player_shots_hit = g->player.shots_hit;
}
