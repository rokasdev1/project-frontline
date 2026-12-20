#include "game.h"
#include <stdio.h>
#include <string.h>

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

bool game_spawn_point_available(const GameState *g, int slot, float *out_x, float *out_y, float *out_yaw) {
    Side s = g->cfg.player_side;
    float base_yaw = (s == SIDE_ATTACKER) ? -FL_HALF_PI : FL_HALF_PI;
    if (slot == 0) {
        /* Forward HQ */
        if (s == SIDE_ATTACKER) { *out_x = 47.5f; *out_y = 83.5f; }
        else                    { *out_x = 47.5f; *out_y = 16.5f; }
        *out_yaw = base_yaw;
        return true;
    }
    if (slot == 1) {
        /* Transport District (available when held by player's side) */
        if (g->map.objectives[0].owner != s) return false;
        *out_x = 47.5f; *out_y = (s == SIDE_ATTACKER) ? 64.5f : 59.5f;
        *out_yaw = base_yaw;
        return true;
    }
    if (slot == 2) {
        /* Central Market Square (available when held by player's side) */
        if (g->map.objectives[1].owner != s) return false;
        *out_x = 42.5f; *out_y = (s == SIDE_ATTACKER) ? 45.5f : 36.5f;
        *out_yaw = base_yaw;
        return true;
    }
    if (slot == 3) {
        /* Forward Combat Squad: deploy right behind the furthest advancing friendly soldier! */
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
        *out_y = g->npcs.y[best_i] + (s == SIDE_ATTACKER ? 1.5f : -1.5f);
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

    memset(pl, 0, sizeof(*pl));
    if (!first_spawn) {
        pl->kills = prev_kills;
        pl->headshots = prev_hs;
        pl->deaths = prev_deaths;
        pl->shots_fired = prev_fired;
        pl->shots_hit = prev_hit;
        pl->score = prev_score;
        pl->ever_died = ever_died;
    }
    pl->selected_spawn = sel_spawn;

    float sx = 47.5f, sy = 83.5f, syaw = -FL_HALF_PI;
    if (first_spawn) {
        if (g->cfg.player_side == SIDE_ATTACKER) {
            sx = 47.5f; sy = 81.5f; syaw = -FL_HALF_PI;
        } else {
            sx = 47.5f; sy = 58.5f; syaw = FL_HALF_PI;
        }
    } else if (!game_spawn_point_available(g, sel_spawn, &sx, &sy, &syaw)) {
        game_spawn_point_available(g, 0, &sx, &sy, &syaw);
    }
    map_resolve_circle(&g->map, &sx, &sy, 0.35f);
    pl->x = sx;
    pl->y = sy;
    pl->yaw = syaw;

    pl->pos_z = 0.0f;
    pl->vel_z = 0.0f;
    pl->grounded = true;
    pl->stance_z = 0.60f;
    pl->eye_z = 0.60f;
    pl->max_hp = 100.0f;
    pl->hp = 100.0f;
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
    /* Register visual 3D fireball + dynamic point light */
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

    /* Camera shake proportional to proximity */
    float pdx = g->player.x - x;
    float pdy = g->player.y - y;
    float pdist = sqrtf(pdx * pdx + pdy * pdy);
    if (pdist < 22.0f) {
        float shake = (1.0f - pdist / 22.0f) * 0.095f;
        if (shake > g->player.cam_shake) g->player.cam_shake = shake;
    }

    /* Flying 3D sparks, brick shrapnel & billowing black smoke */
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
            bool credit = by_player && (g->npcs.side[i] != (uint8_t)g->cfg.player_side);
            npc_apply_damage(g, i, dmg, x, y, credit, false);
        }
    }

    /* Splash damage to Player */
    if (g->player.alive && pdist < radius) {
        float falloff = 1.0f - (pdist / radius);
        game_damage_player(g, max_dmg * 0.65f * falloff, x, y);
    }

    /* Micro-Destruction: blast apart sandbags & wooden barricades into open shell craters! */
    int bx0 = fl_clampi((int)floorf(x - radius * 0.65f), 4, MAP_W - 5);
    int bx1 = fl_clampi((int)ceilf(x + radius * 0.65f),  4, MAP_W - 5);
    int by0 = fl_clampi((int)floorf(y - radius * 0.65f), 4, MAP_H - 5);
    int by1 = fl_clampi((int)ceilf(y + radius * 0.65f),  4, MAP_H - 5);
    for (int ty = by0; ty <= by1; ty++) {
        for (int tx = bx0; tx <= bx1; tx++) {
            MapCell *mc = &g->map.cells[ty * MAP_W + tx];
            if (mc->kind == CELL_LOW_COVER &&
                (mc->wall_tex == TEX_SANDBAG || mc->wall_tex == TEX_BARRICADE || mc->wall_tex == TEX_RUBBLE)) {
                float ddx = ((float)tx + 0.5f) - x;
                float ddy = ((float)ty + 0.5f) - y;
                if (ddx * ddx + ddy * ddy < radius * radius * 0.45f) {
                    mc->kind = CELL_OPEN;
                    mc->floor_tex = TEX_DIRT_CRATER;
                    mc->height_q = 0;
                    g->map_rev++;
                }
            }
        }
    }

    /* Chain-reaction detonation of nearby explosive fuel/munition barrels! */
    for (int i = 0; i < g->map.prop_count; i++) {
        MapProp *pr = &g->map.props[i];
        if (pr->kind != PROP_BARREL) continue;
        float dx = pr->x - x;
        float dy = pr->y - y;
        if (dx * dx + dy * dy < r2 * 0.85f) {
            pr->kind = PROP_SMOKE_FIRE; /* turns into burning wreckage! */
            game_trigger_explosion(g, pr->x, pr->y, 0.35f, 4.8f, 135.0f, by_player);
        }
    }
}

static WeaponId pick_npc_weapon(Rng *rng, int equip_pct) {
    float r = rng_f01(rng);
    float smg_chance = 0.22f + (float)equip_pct * 0.002f;
    if (r < smg_chance) return WEAP_SMG;
    if (r < 0.90f) return WEAP_RIFLE;
    return WEAP_PISTOL;
}

static void spawn_wave_for_side(GameState *g, Side side, int count, bool initial) {
    const ForceConfig *fc = (side == SIDE_ATTACKER) ? &g->cfg.attacker : &g->cfg.defender;
    int *mp_rem = (side == SIDE_ATTACKER) ? &g->attacker_manpower_rem : &g->defender_manpower_rem;

    for (int i = 0; i < count; i++) {
        if (*mp_rem <= 0 && !g->cfg.benchmark_mode) break;
        Vec2 base;
        float yaw;
        uint8_t squad = (uint8_t)(i & 3);
        uint8_t obj = (side == SIDE_ATTACKER) ? 0 : (uint8_t)(i % 3);

        if (side == SIDE_ATTACKER) {
            if (initial) {
                /* Spread initial attackers across southern Warsaw approach streets */
                const Vec2 init_pts[6] = {
                    {45.5f, 79.5f}, {50.5f, 79.5f}, {33.5f, 74.5f},
                    {61.5f, 74.5f}, {11.5f, 77.5f}, {84.5f, 77.5f}
                };
                base = init_pts[i % 6];
            } else {
                base = g->map.attacker_spawns[i % g->map.attacker_spawn_count];
            }
            yaw = -FL_HALF_PI;
        } else {
            if (initial) {
                /* Garrison all 3 Warsaw districts with heavier front presence */
                const Vec2 def_pts[8] = {
                    {45.5f, 61.5f}, {50.5f, 61.5f}, {22.5f, 61.5f}, {72.5f, 60.5f},
                    {44.5f, 41.5f}, {52.5f, 41.5f}, {47.5f, 20.5f}, {47.5f, 11.5f}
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

        float sx = base.x + rng_range(&g->rng, -2.5f, 2.5f);
        float sy = base.y + rng_range(&g->rng, -2.5f, 2.5f);
        map_resolve_circle(&g->map, &sx, &sy, 0.35f);
        WeaponId w = pick_npc_weapon(&g->rng, fc->equipment);
        if (npc_spawn(&g->npcs, side, sx, sy, yaw, w, squad, obj) >= 0) {
            if (!g->cfg.benchmark_mode && *mp_rem > 0) (*mp_rem)--;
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
    g->decal_cursor = 0;
    g->map_rev++;
    memset(g->feed, 0, sizeof(g->feed));

    g->tick_count = 0;
    g->battle_time = 0.0f;
    g->reinforce_timer = 10.0f;
    g->arty_timer = 4.5f;
    g->battle_over = false;
    g->result_exported = false;

    g->attacker_manpower_rem = g->cfg.attacker.manpower;
    g->defender_manpower_rem = g->cfg.defender.manpower;
    g->attacker_org = (float)g->cfg.attacker.organisation;
    g->defender_org = (float)g->cfg.defender.organisation;
    g->attacker_casualties = 0;
    g->defender_casualties = 0;

    if (g->cfg.npc_override > 0) {
        g->target_active_per_side = fl_clampi(g->cfg.npc_override / 2, 1, MAX_NPCS / 2);
        if (g->attacker_manpower_rem < g->target_active_per_side * 2)
            g->attacker_manpower_rem = g->target_active_per_side * 2;
        if (g->defender_manpower_rem < g->target_active_per_side * 2)
            g->defender_manpower_rem = g->target_active_per_side * 2;
    } else {
        /* Default Warsaw battle: 40 vs 40 active (80 simultaneous combatants!) with deep reserves */
        g->target_active_per_side = 40;
    }

    reset_player_for_spawn(g, true);
    spawn_wave_for_side(g, SIDE_ATTACKER, g->target_active_per_side, true);
    spawn_wave_for_side(g, SIDE_DEFENDER, g->target_active_per_side, true);

    set_banner(g, "WARSAW - SEPTEMBER 1939", 3.5f);
    game_push_feed(g, "OBJ 1: SECURE TRANSPORT DISTRICT", fl_rgb(232, 206, 134));
    game_push_feed(g, "ADVANCE WITH FRIENDLY SQUADS", fl_rgb(176, 206, 172));
}

void game_damage_player(GameState *g, float dmg, float from_x, float from_y) {
    Player *pl = &g->player;
    if (!pl->alive) return;
    pl->hp -= dmg;
    pl->hurt_flash = 0.50f;
    pl->hurt_dir = atan2f(from_y - pl->y, from_x - pl->x);
    pl->cam_shake = fmaxf(pl->cam_shake, 0.022f);
    audio_play_2d(&g->audio, SFX_PLAYER_HURT, 1.18f, rng_range(&g->rng, 0.92f, 1.08f), 10);

    if (pl->hp <= 0.0f) {
        pl->hp = 0.0f;
        pl->alive = false;
        pl->deaths++;
        pl->ever_died = true;
        pl->death_timer = 0.0f;
        if (g->cfg.player_side == SIDE_ATTACKER) {
            g->attacker_casualties++;
            g->attacker_org = fl_clampf(g->attacker_org - 3.0f, 0.0f, 100.0f);
        } else {
            g->defender_casualties++;
            g->defender_org = fl_clampf(g->defender_org - 3.0f, 0.0f, 100.0f);
        }
        game_push_feed(g, "YOU HAVE BEEN KILLED IN ACTION", fl_rgb(232, 86, 74));
    }
}

static void player_fire_weapon(GameState *g) {
    Player *pl = &g->player;
    const WeaponDef *wd = weapon_get_def(pl->weapon);
    if (pl->fire_cd > 0.0f || pl->reload_t > 0.0f || pl->switch_t > 0.0f) return;
    if (pl->ammo_mag[pl->weapon] <= 0) {
        /* Auto-trigger reload on empty click */
        if (pl->ammo_res[pl->weapon] > 0) {
            pl->reload_t = wd->reload_time;
            audio_play_2d(&g->audio, SFX_RELOAD, 0.72f, 1.0f, 8);
        }
        return;
    }

    pl->ammo_mag[pl->weapon]--;
    pl->shots_fired++;
    pl->fire_cd = wd->fire_interval;
    pl->flash_t = (pl->weapon == WEAP_MINIGUN) ? 0.045f : 0.075f;
    pl->recoil_pitch = fl_clampf(pl->recoil_pitch + wd->recoil_kick, 0.0f, 0.14f);
    if (pl->weapon == WEAP_MINIGUN) {
        pl->minigun_spin_vel = 28.0f;
        pl->cam_shake = fmaxf(pl->cam_shake, 0.008f);
    }
    if (pl->weapon == WEAP_RIFLE && pl->ammo_mag[pl->weapon] > 0) {
        pl->bolt_sfx_t = 0.24f;
    }

    /* Eject gleaming brass shell casing to right of weapon */
    float rx_s = -sinf(pl->yaw), ry_s = cosf(pl->yaw);
    game_spawn_particle(g, PARTICLE_SPARK,
                        pl->x + cosf(pl->yaw) * 0.35f + rx_s * 0.16f,
                        pl->y + sinf(pl->yaw) * 0.35f + ry_s * 0.16f,
                        pl->eye_z - 0.10f,
                        rx_s * rng_range(&g->rng, 1.1f, 1.8f),
                        ry_s * rng_range(&g->rng, 1.1f, 1.8f),
                        rng_range(&g->rng, 0.8f, 1.4f),
                        0.45f, fl_rgb(232, 198, 92));

    audio_play_2d(&g->audio, (SfxId)wd->sfx_id, 0.95f, rng_range(&g->rng, 0.96f, 1.04f), 10);

    float spread = pl->aiming ? wd->spread_ads : wd->spread_hip;
    if (pl->crouching) spread *= 0.65f;
    if (pl->sprinting) spread *= 1.6f;

    float ang = pl->yaw + rng_range(&g->rng, -spread, spread);
    float rdx = cosf(ang);
    float rdy = sinf(ang);

    float wall_dist = wd->range;
    float wx = pl->x + rdx * wd->range;
    float wy = pl->y + rdy * wd->range;
    uint8_t hit_kind = CELL_OPEN;
    bool hit_wall = map_raycast(&g->map, pl->x, pl->y, wx, wy, true, &wall_dist, &wx, &wy, &hit_kind);

    /* Check shootable red explosive fuel barrels along ray! */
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
    int hit_npc = npc_raycast_hit(&g->npcs, pl->x, pl->y, rdx, rdy, barrel_dist,
                                  g->cfg.player_side, -1, &npc_dist, &headshot, pl->pitch);

    float end_x = wx, end_y = wy;
    if (hit_npc >= 0) {
        end_x = pl->x + rdx * npc_dist;
        end_y = pl->y + rdy * npc_dist;
        pl->shots_hit++;
        pl->hit_marker_t = 0.16f;
        float dmg = headshot ? wd->damage * 1.85f : wd->damage;
        npc_apply_damage(g, hit_npc, dmg, pl->x, pl->y, true, headshot);
        if (g->npcs.state[hit_npc] != AI_DEAD) {
            audio_play_2d(&g->audio, SFX_HIT_CONFIRM, 0.45f, headshot ? 1.25f : 1.0f, 7);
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
        /* Record persistent 3D bullet-hole scorch decal on impacted wall face */
        float hz = fl_clampf(pl->eye_z + tanf(pl->pitch) * wall_dist, 0.14f, 1.85f);
        float fx_d = end_x - floorf(end_x), fy_d = end_y - floorf(end_y);
        float dx_e = fminf(fx_d, 1.0f - fx_d), dy_e = fminf(fy_d, 1.0f - fy_d);
        float dnx = 0.0f, dny = 0.0f;
        if (dx_e < dy_e) dnx = (rdx > 0.0f) ? -1.0f : 1.0f;
        else             dny = (rdy > 0.0f) ? -1.0f : 1.0f;
        BulletDecal *dc = &g->decals[g->decal_cursor];
        g->decal_cursor = (g->decal_cursor + 1) % MAX_DECALS;
        dc->active = 1;
        dc->x = end_x + dnx * 0.014f;
        dc->y = end_y + dny * 0.014f;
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

    game_spawn_tracer(g, pl->x + rdx * 0.35f + (-rdy) * 0.06f,
                         pl->y + rdy * 0.35f + ( rdx) * 0.06f,
                         pl->eye_z - 0.06f,
                         end_x, end_y, fl_clampf(pl->eye_z + pl->pitch * 3.0f, 0.2f, 1.2f),
                         fl_rgb(255, 226, 134));
}

static void update_player(GameState *g, const PlatformInput *in, float dt) {
    Player *pl = &g->player;

    if (!pl->alive) {
        pl->death_timer += dt;
        pl->eye_z = fl_lerpf(pl->eye_z, 0.14f, dt * 4.5f);
        pl->hurt_flash = fmaxf(0.25f, pl->hurt_flash - dt * 0.5f);

        int *mp_rem = (g->cfg.player_side == SIDE_ATTACKER) ? &g->attacker_manpower_rem : &g->defender_manpower_rem;
        if (*mp_rem <= 0 && pl->death_timer > 2.2f) {
            /* No reinforcements left: defeat */
            g->battle_over = true;
            g->winner = (g->cfg.player_side == SIDE_ATTACKER) ? SIDE_DEFENDER : SIDE_ATTACKER;
            g->screen = SCREEN_DEFEAT;
            return;
        }
        /* Tactical Spawn Point Selection (1-4) while KIA */
        if (in->keys_pressed[KEY_1]) pl->selected_spawn = 0;
        if (in->keys_pressed[KEY_2]) pl->selected_spawn = 1;
        if (in->keys_pressed[KEY_3]) pl->selected_spawn = 2;
        if (in->keys_pressed[KEY_4]) pl->selected_spawn = 3;
        if (pl->death_timer > 1.0f && (in->keys_pressed[KEY_R] || in->keys_pressed[KEY_SPACE] || in->keys_pressed[KEY_ENTER])) {
            if (*mp_rem > 0) (*mp_rem)--;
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
    if (pl->streak_timer > 0.0f)  pl->streak_timer -= dt;
    if (pl->suppression > 0.0f)   pl->suppression = fmaxf(0.0f, pl->suppression - dt * 0.42f);
    if (pl->cam_shake > 0.0f)     pl->cam_shake = fmaxf(0.0f, pl->cam_shake - dt * 0.22f);
    /* Minigun rotary barrel momentum (also pre-spins when aiming RMB!) */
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
    pl->recoil_pitch = fl_lerpf(pl->recoil_pitch, 0.0f, dt * 11.0f);

    /* Slow combat field recovery when not hurt recently and out of heavy sprint */
    if (pl->hurt_flash <= 0.0f && pl->hp < pl->max_hp && pl->hp > 0.0f) {
        pl->hp = fminf(pl->max_hp, pl->hp + dt * 2.4f);
    }

    /* Mouse look */
    float sens = 0.0024f * g->settings.mouse_sensitivity * (pl->aiming ? 0.58f : 1.0f);
    pl->yaw = fl_wrap_angle(pl->yaw + in->mouse_dx * sens);
    float dy_sign = g->settings.invert_y ? 1.0f : -1.0f;
    pl->pitch = fl_clampf(pl->pitch + in->mouse_dy * sens * 0.85f * dy_sign, -0.52f, 0.52f);

    /* Keyboard fallback turn for accessibility/testing */
    if (in->keys[KEY_LEFT])  pl->yaw = fl_wrap_angle(pl->yaw - 2.1f * dt);
    if (in->keys[KEY_RIGHT]) pl->yaw = fl_wrap_angle(pl->yaw + 2.1f * dt);

    /* Crouch (Shift or C), Sprint (Ctrl) & ADS (RMB) */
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
    if (pl->sprinting) {
        pl->stamina = fmaxf(0.0f, pl->stamina - dt * 24.0f);
    } else {
        pl->stamina = fminf(100.0f, pl->stamina + dt * 16.0f);
    }

    float max_speed = 3.15f;
    if (pl->sprinting) max_speed = 4.65f;
    else if (pl->crouching) max_speed = 1.85f;
    else if (pl->aiming) max_speed = 2.05f;

    float cos_y = cosf(pl->yaw), sin_y = sinf(pl->yaw);
    float rx = -sin_y, ry = cos_y;
    float want_vx = (cos_y * fwd + rx * str) * max_speed;
    float want_vy = (sin_y * fwd + ry * str) * max_speed;

    float accel = (mag > 0.01f) ? 14.0f : 12.0f;
    pl->vx = fl_lerpf(pl->vx, want_vx, fminf(1.0f, accel * dt));
    pl->vy = fl_lerpf(pl->vy, want_vy, fminf(1.0f, accel * dt));

    /* Jump (Space) + Gravity + Landing on low cover or ground */
    if (in->keys_pressed[KEY_SPACE] && pl->grounded && !pl->crouching && pl->stamina > 12.0f) {
        pl->vel_z = 2.65f;
        pl->grounded = false;
        pl->stamina = fmaxf(0.0f, pl->stamina - 10.0f);
        audio_play_2d(&g->audio, SFX_FOOTSTEP, 0.34f, 1.25f, 4);
    }
    if (!pl->grounded || pl->pos_z > 0.0f) {
        pl->vel_z -= 7.8f * dt;
        pl->pos_z += pl->vel_z * dt;
    }

    float nx = pl->x + pl->vx * dt;
    float ny = pl->y + pl->vy * dt;
    map_resolve_circle_z(&g->map, &nx, &ny, 0.30f, pl->pos_z);
    pl->x = nx;
    pl->y = ny;

    /* Determine floor height under player (allows standing/vaulting across sandbags & low barricades!) */
    float floor_h = 0.0f;
    const MapCell *under = map_at(&g->map, (int)floorf(pl->x), (int)floorf(pl->y));
    if (under->kind == CELL_LOW_COVER) {
        floor_h = map_cell_height(under);
    }
    if (pl->pos_z <= floor_h) {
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

    /* Weapon selection (1=Rifle, 2=SMG, 3=Pistol, 4=Minigun) */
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
        pl->reload_t = wd->reload_time;
        audio_play_2d(&g->audio, SFX_RELOAD, 0.72f, 1.0f, 8);
    }

    /* Interact (E): Resupply ammo, grenades & bandages near supply crates or friendly objectives */
    if (in->keys_pressed[KEY_E]) {
        bool near_supply = false;
        for (int i = 0; i < g->map.prop_count; i++) {
            if (g->map.props[i].kind == PROP_CRATE) {
                float dx = g->map.props[i].x - pl->x, dy = g->map.props[i].y - pl->y;
                if (dx * dx + dy * dy < 3.4f * 3.4f) { near_supply = true; break; }
            }
        }
        for (int i = 0; i < MAX_OBJECTIVES; i++) {
            if (g->map.objectives[i].owner == g->cfg.player_side) {
                float dx = g->map.objectives[i].x - pl->x, dy = g->map.objectives[i].y - pl->y;
                if (dx * dx + dy * dy < g->map.objectives[i].radius * g->map.objectives[i].radius) near_supply = true;
            }
        }
        if (near_supply) {
            for (int w = 0; w < WEAP_COUNT; w++) pl->ammo_res[w] = weapon_get_def((WeaponId)w)->start_reserve;
            pl->grenades = 3;
            pl->hp = fminf(pl->max_hp, pl->hp + 35.0f);
            audio_play_2d(&g->audio, SFX_RELOAD, 0.7f, 1.15f, 8);
            game_push_feed(g, "RESUPPLIED AMMO, GRENADES & BANDAGES", fl_rgb(174, 214, 158));
        } else {
            game_push_feed(g, "MOVE NEAR CRATE OR FRIENDLY OBJECTIVE TO RESUPPLY", fl_rgb(206, 198, 168));
        }
    }

    /* Throw Frag Grenade (G) */
    if (in->keys_pressed[KEY_G] && pl->grenades > 0 && pl->grenade_cd <= 0.0f) {
        pl->grenades--;
        pl->grenade_cd = 0.85f;
        game_throw_grenade(g, g->cfg.player_side, true,
                           pl->x, pl->y, pl->eye_z - 0.05f, pl->yaw, pl->pitch, 8.2f);
        game_push_feed(g, "FRAG GRENADE OUT!", fl_rgb(246, 206, 114));
    }

    /* Close-Quarters Bayonet Melee Takedown (T) */
    if (in->keys_pressed[KEY_T] && pl->melee_cd <= 0.0f) {
        pl->melee_t = 0.24f;
        pl->melee_cd = 0.55f;
        audio_play_2d(&g->audio, SFX_MELEE_SWIPE, 0.85f, 1.0f, 9);
        float rdx = cosf(pl->yaw), rdy = sinf(pl->yaw);
        /* Forward lunge impulse */
        pl->vx += rdx * 2.8f;
        pl->vy += rdy * 2.8f;
        float nd = 2.2f;
        int hit_n = npc_raycast_hit(&g->npcs, pl->x, pl->y, rdx, rdy, 2.2f, g->cfg.player_side, -1, &nd, NULL, 0.0f);
        if (hit_n >= 0) {
            pl->hit_marker_t = 0.22f;
            npc_apply_damage(g, hit_n, 125.0f, pl->x, pl->y, true, false);
        }
    }

    /* Firing: Left Click (or F as keyboard alternate; Space is Jump!) */
    bool fire_held = in->mouse_left || in->keys[KEY_F];
    bool fire_tap  = in->mouse_left_pressed || in->keys_pressed[KEY_F];
    if (wd->automatic ? fire_held : (fire_tap || fire_held)) {
        player_fire_weapon(g);
    }
}

static void update_objectives_and_battle(GameState *g, float dt) {
    /* Count units inside each objective */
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
                    if (dx * dx + dy * dy < 16.0f) {
                        mp->kind = (ob->owner == SIDE_ATTACKER) ? PROP_FLAG_GER : PROP_FLAG_POL;
                    }
                }
            }
            /* Organisation swing on district capture */
            if (ob->owner == SIDE_ATTACKER) {
                g->defender_org = fl_clampf(g->defender_org - 12.0f, 0.0f, 100.0f);
                g->attacker_org = fl_clampf(g->attacker_org + 6.0f, 0.0f, 100.0f);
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

    /* Live Whistling Mortar / Artillery Strikes onto contested Warsaw districts! */
    g->arty_timer -= dt;
    if (g->arty_timer <= 0.0f) {
        g->arty_timer = rng_range(&g->rng, 14.0f, 24.0f);
        /* Pick an active frontline objective to shell (outside direct HQ spawn) */
        int target_o = 0;
        for (int o = 0; o < MAX_OBJECTIVES; o++) {
            if (g->map.objectives[o].owner != SIDE_ATTACKER) { target_o = o; break; }
        }
        float sx = g->map.objectives[target_o].x + rng_range(&g->rng, -9.0f, 9.0f);
        float sy = g->map.objectives[target_o].y + rng_range(&g->rng, -7.0f, 7.0f);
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

    /* Victory & Defeat evaluation (disabled in benchmark mode so full duration runs) */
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
            if (pt->z < 0.02f) { pt->z = 0.02f; pt->vx *= 0.4f; pt->vy *= 0.4f; pt->vz = 0.0f; }
        }
    }
    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!g->tracers[i].active) continue;
        g->tracers[i].life -= dt;
        if (g->tracers[i].life <= 0.0f) g->tracers[i].active = false;
    }

    /* Update 3D bouncing hand grenades + nearby grenade danger alert */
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
        if (gr->z < 0.06f) {
            gr->z = 0.06f;
            if (fabsf(gr->vz) > 0.8f) {
                gr->vz = -gr->vz * 0.42f;
                audio_play_3d(&g->audio, SFX_GRENADE_BOUNCE, gr->x, gr->y, 0.50f, 4);
            } else {
                gr->vz = 0.0f;
            }
            gr->vx *= 0.82f;
            gr->vy *= 0.82f;
        }
        /* Warn player if live grenade is within 5 tiles */
        float pdx = gr->x - g->player.x, pdy = gr->y - g->player.y;
        if (pdx * pdx + pdy * pdy < 25.0f) g->player.grenade_warn = true;

        if (gr->fuse <= 0.0f) {
            gr->active = false;
            game_trigger_explosion(g, gr->x, gr->y, gr->z + 0.15f, 4.6f, 130.0f, gr->by_player);
        }
    }

    /* Update live explosions */
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        if (!g->explosions[i].active) continue;
        g->explosions[i].age += dt;
        if (g->explosions[i].age >= g->explosions[i].max_age) {
            g->explosions[i].active = false;
        }
    }

    /* Update incoming whistling mortar/artillery shells */
    for (int i = 0; i < MAX_SHELLS; i++) {
        if (!g->shells[i].active) continue;
        g->shells[i].timer -= dt;
        if (g->shells[i].timer <= 0.0f) {
            g->shells[i].active = false;
            game_trigger_explosion(g, g->shells[i].x, g->shells[i].y, 0.25f, 6.2f, 155.0f, false);
        }
    }
    for (int i = 0; i < MAX_FEED; i++) {
        if (g->feed[i].timer > 0.0f) g->feed[i].timer -= dt;
    }
    if (g->banner_timer > 0.0f) g->banner_timer -= dt;

    /* Emit gentle rising smoke particles from burning wrecks */
    if ((g->tick_count & 7u) == 0u) {
        for (int i = 0; i < g->map.prop_count; i++) {
            if (g->map.props[i].kind == PROP_SMOKE_FIRE) {
                game_spawn_particle(g, PARTICLE_SMOKE,
                                    g->map.props[i].x + rng_range(&g->rng, -0.2f, 0.2f),
                                    g->map.props[i].y + rng_range(&g->rng, -0.2f, 0.2f),
                                    0.85f,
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
        handle_menu_nav(g, in, 3);
        bool confirm = in->keys_pressed[KEY_ENTER] || in->keys_pressed[KEY_SPACE] || in->mouse_left_pressed;
        if (in->mouse_left_pressed && in->win_h > 0) {
            float ny = (float)in->mouse_y / (float)in->win_h;
            if (ny > 0.45f && ny < 0.56f) g->menu_sel = 0;
            else if (ny >= 0.56f && ny < 0.66f) g->menu_sel = 1;
            else if (ny >= 0.66f && ny < 0.77f) g->menu_sel = 2;
            else confirm = false;
        }
        if (confirm) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.55f, 1.15f, 8);
            if (g->menu_sel == 0) {
                game_start_battle(g);
                g->screen = SCREEN_PLAYING;
            } else if (g->menu_sel == 1) {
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
