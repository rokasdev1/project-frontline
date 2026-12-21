#include "npc.h"
#include "game.h"
#include <stdio.h>
#include <string.h>

static inline int spatial_idx(float x, float y) {
    int gx = fl_clampi((int)(x * 0.25f), 0, SPATIAL_DIM - 1);
    int gy = fl_clampi((int)(y * 0.25f), 0, SPATIAL_DIM - 1);
    return gy * SPATIAL_DIM + gx;
}

void npc_pool_reset(NpcPool *pool) {
    memset(pool, 0, sizeof(*pool));
    for (int i = 0; i < SPATIAL_CELLS; i++) pool->grid_head[i] = -1;
    for (int i = 0; i < MAX_NPCS; i++) {
        pool->target_id[i] = -1;
        pool->grid_next[i] = -1;
    }
}

int npc_spawn(NpcPool *pool, Side side, float x, float y, float yaw,
              WeaponId weap, uint8_t squad, uint8_t target_obj) {
    int slot = -1;
    float oldest_dead = -1.0f;
    int dead_slot = -1;
    for (int i = 0; i < MAX_NPCS; i++) {
        if (!pool->active[i]) { slot = i; break; }
        if (pool->state[i] == AI_DEAD && pool->dead_t[i] > oldest_dead) {
            oldest_dead = pool->dead_t[i];
            dead_slot = i;
        }
    }
    if (slot < 0) slot = dead_slot;
    if (slot < 0) return -1;

    const WeaponDef *wd = weapon_get_def(weap);
    bool bomber = (weap == WEAP_ROCKET);
    pool->active[slot]      = 1;
    pool->side[slot]        = (uint8_t)side;
    pool->state[slot]       = (side == SIDE_ATTACKER) ? AI_ADVANCE : AI_DEFEND;
    pool->weapon[slot]      = (uint8_t)weap;
    pool->ammo[slot]        = (uint8_t)wd->mag_size;
    pool->squad[slot]       = squad;
    pool->target_obj[slot]  = target_obj;
    pool->crouching[slot]   = 0;
    pool->helmet_off[slot]  = 0;
    pool->is_bomber[slot]   = bomber ? 1 : 0;
    pool->is_sniper[slot]   = 0;
    pool->target_id[slot]   = -1;

    pool->x[slot]           = x;
    pool->y[slot]           = y;
    pool->z[slot]           = 0.0f;
    pool->vx[slot]          = 0.0f;
    pool->vy[slot]          = 0.0f;
    pool->yaw[slot]         = yaw;
    pool->hp[slot]          = bomber ? 320.0f : 100.0f;
    pool->suppression[slot] = 0.0f;
    pool->fire_cd[slot]     = bomber ? 0.95f : 0.35f;
    pool->reload_t[slot]    = 0.0f;
    pool->anim_t[slot]      = (float)(slot & 7) * 0.4f;
    pool->flash_t[slot]     = 0.0f;
    pool->hurt_t[slot]      = 0.0f;
    pool->state_t[slot]     = 0.0f;
    pool->cover_x[slot]     = x;
    pool->cover_y[slot]     = y;
    pool->last_seen_x[slot] = x;
    pool->last_seen_y[slot] = y;
    pool->chase_t[slot]     = 0.0f;
    pool->dead_t[slot]      = 0.0f;
    pool->step_t[slot]      = 0.0f;
    pool->spotted_t[slot]   = 0.0f;

    if (slot + 1 > pool->count) pool->count = slot + 1;
    return slot;
}

void npc_rebuild_spatial(NpcPool *pool) {
    for (int i = 0; i < SPATIAL_CELLS; i++) pool->grid_head[i] = -1;
    for (int i = 0; i < pool->count; i++) {
        if (!pool->active[i] || pool->state[i] == AI_DEAD) {
            pool->grid_next[i] = -1;
            continue;
        }
        int cell = spatial_idx(pool->x[i], pool->y[i]);
        pool->grid_next[i] = pool->grid_head[cell];
        pool->grid_head[cell] = (int16_t)i;
    }
}

void npc_apply_damage(GameState *g, int idx, float dmg, float from_x, float from_y, bool by_player, bool headshot) {
    NpcPool *p = &g->npcs;
    if ((unsigned)idx >= (unsigned)p->count || !p->active[idx] || p->state[idx] == AI_DEAD) return;

    if (p->crouching[idx] && !by_player) dmg *= 0.58f;

    /* #1 Visceral Gunfeel: Headshot pops the enemy's 3D steel helmet off spinning with crisp metallic DING! */
    if (headshot && !p->helmet_off[idx]) {
        p->helmet_off[idx] = 1;
        game_spawn_helmet(g, (Side)p->side[idx], p->x[idx], p->y[idx], p->z[idx] + 0.90f, from_x, from_y);
        if (by_player) {
            audio_play_2d(&g->audio, SFX_HELMET_PING, 0.95f, rng_range(&g->rng, 0.95f, 1.08f), 10);
        } else {
            audio_play_3d(&g->audio, SFX_HELMET_PING, p->x[idx], p->y[idx], 0.70f, 5);
        }
    }

    p->hp[idx] -= dmg;
    p->hurt_t[idx] = 0.24f;
    p->suppression[idx] = fl_clampf(p->suppression[idx] + 0.45f, 0.0f, 1.0f);

    /* Heavier caliber-scaled ballistic stagger knockback */
    float sdx = p->x[idx] - from_x;
    float sdy = p->y[idx] - from_y;
    float slen = sqrtf(sdx * sdx + sdy * sdy);
    if (slen > 0.05f) {
        float push = fl_clampf(dmg * 0.028f, 0.9f, 2.6f);
        p->vx[idx] += (sdx / slen) * push;
        p->vy[idx] += (sdy / slen) * push;
    }

    /* Blood/spark impact feedback */
    for (int k = 0; k < 6; k++) {
        game_spawn_particle(g, PARTICLE_BLOOD,
                            p->x[idx], p->y[idx], p->z[idx] + (headshot ? 0.80f : 0.52f),
                            rng_range(&g->rng, -1.8f, 1.8f),
                            rng_range(&g->rng, -1.8f, 1.8f),
                            rng_range(&g->rng, 0.5f, 2.2f),
                            0.36f, fl_rgb(162, 26, 22));
    }

    if (p->hp[idx] <= 0.0f) {
        p->hp[idx] = 0.0f;
        p->state[idx] = AI_DEAD;
        p->crouching[idx] = 0;
        p->flash_t[idx] = 0.0f;
        p->dead_t[idx] = 0.0f;
        /* #4 Lightweight Verlet Ragdoll Physics Launch! */
        game_spawn_ragdoll(g, (Side)p->side[idx], p->is_bomber[idx] != 0,
                           p->x[idx], p->y[idx], p->z[idx], from_x, from_y,
                           fl_clampf(dmg * 0.048f, 2.2f, 11.5f));
        if (p->side[idx] == SIDE_ATTACKER) {
            g->attacker_casualties++;
            g->attacker_org = fl_clampf(g->attacker_org - 0.55f, 0.0f, 100.0f);
            if (g->cfg.mode == MODE_TDM) g->tdm_def_kills++;
        } else {
            g->defender_casualties++;
            g->defender_org = fl_clampf(g->defender_org - 0.55f, 0.0f, 100.0f);
            if (g->cfg.mode == MODE_TDM) g->tdm_atk_kills++;
        }
        if (by_player) {
            g->player.kills++;
            if (headshot) g->player.headshots++;
            bool killed_bomber = (p->is_bomber[idx] != 0);
            bool killed_sniper = (p->is_sniper[idx] != 0);
            if (headshot || killed_bomber || killed_sniper) g->hitstop_t = 0.040f; /* #7 Micro Hit-Stop! */
            if (killed_sniper) {
                game_award_score(g, 300, "ACE SNIPER DOWN! MYTHIC +300");
                g->player.shield = 100.0f;
                g->player.weapon_unlocked[WEAP_STG44] = true;
                g->player.weapon_rarity[g->player.weapon] = RARITY_LEGENDARY;
            } else if (killed_bomber) {
                game_award_score(g, 250, "HEAVY BOMBER DOWN! +250");
                g->player.shield = fminf(100.0f, g->player.shield + 30.0f);
                g->player.ammo_res[WEAP_ROCKET] += 2;
                if (g->player.grenades < 5) g->player.grenades++;
            } else {
                game_award_score(g, headshot ? 150 : 100, headshot ? "HEADSHOT KILL +150" : "ENEMY KILLED +100");
            }
            g->player.kill_marker_t = 0.36f;
            g->player.kill_popup_t = 2.4f;
            if (g->player.streak_timer > 0.0f) g->player.streak_count++;
            else g->player.streak_count = 1;
            g->player.streak_timer = 5.5f;

            const char *enemy_tag = (g->cfg.mode == MODE_BATTLE_ROYALE) ? "RIVAL" :
                                    ((p->side[idx] == SIDE_ATTACKER) ? g->cfg.attacker.country : g->cfg.defender.country);
            if (killed_sniper) {
                snprintf(g->player.kill_popup, sizeof(g->player.kill_popup), "ACE SNIPER DOWN! [%d]", g->player.kills);
            } else if (killed_bomber) {
                snprintf(g->player.kill_popup, sizeof(g->player.kill_popup), "HEAVY BOMBER DOWN! [%d]", g->player.kills);
            } else if (g->player.streak_count >= 3) {
                snprintf(g->player.kill_popup, sizeof(g->player.kill_popup), "TRIPLE KILL!  [%d]", g->player.kills);
            } else if (g->player.streak_count == 2) {
                snprintf(g->player.kill_popup, sizeof(g->player.kill_popup), "DOUBLE KILL!  [%d]", g->player.kills);
            } else if (headshot) {
                snprintf(g->player.kill_popup, sizeof(g->player.kill_popup), "HEADSHOT!  [%d]", g->player.kills);
            } else {
                snprintf(g->player.kill_popup, sizeof(g->player.kill_popup), "ELIMINATED  [%d]", g->player.kills);
            }
            char fmsg[64];
            if (killed_sniper) {
                snprintf(fmsg, sizeof(fmsg), "ACE SNIPER KILLED! LEGENDARY GUN + 100 SHIELD!");
                game_push_feed(g, fmsg, fl_rgb(255, 224, 92));
            } else if (killed_bomber) {
                snprintf(fmsg, sizeof(fmsg), "HEAVY BOMBER KILLED! +30 SHIELD +2 ROCKETS");
                game_push_feed(g, fmsg, fl_rgb(255, 206, 62));
            } else if (headshot) {
                snprintf(fmsg, sizeof(fmsg), "YOU [HEADSHOT] %s SOLDIER", enemy_tag);
                game_push_feed(g, fmsg, fl_rgb(255, 198, 96));
            } else {
                snprintf(fmsg, sizeof(fmsg), "YOU ELIMINATED %s (%s)",
                         enemy_tag, weapon_name_for_side(g->player.weapon, g->cfg.player_side));
                game_push_feed(g, fmsg, fl_rgb(246, 152, 118));
            }
            audio_play_2d(&g->audio, (killed_bomber || killed_sniper) ? SFX_LOOT_LEGENDARY : SFX_KILL_CHIME, 0.86f, headshot ? 1.28f : 1.0f, 9);
        }
        return;
    }

    float dx = from_x - p->x[idx];
    float dy = from_y - p->y[idx];
    p->yaw[idx] = atan2f(dy, dx);
    if (by_player) {
        /* Smarter AI: immediately lock onto attacker's position & hunt them around corners! */
        p->last_seen_x[idx] = from_x;
        p->last_seen_y[idx] = from_y;
        p->chase_t[idx] = 9.0f;
        p->target_id[idx] = -2;
        if (p->state[idx] == AI_ADVANCE || p->state[idx] == AI_DEFEND) {
            p->state[idx] = AI_ENGAGE;
            p->state_t[idx] = 0.0f;
        }
    } else if (p->state[idx] == AI_ADVANCE || p->state[idx] == AI_DEFEND) {
        if (map_find_cover(&g->map, p->x[idx], p->y[idx], from_x, from_y, 7.5f,
                           &p->cover_x[idx], &p->cover_y[idx])) {
            p->state[idx] = AI_SEEK_COVER;
            p->state_t[idx] = 0.0f;
        }
    }
}

int npc_raycast_hit(const NpcPool *pool, float x0, float y0, float dx, float dy,
                    float max_dist, Side ignore_side, int ignore_idx,
                    float *out_dist, bool *out_headshot, float aim_pitch) {
    int best = -1;
    float best_t = max_dist;
    bool best_head = false;

    float x1 = x0 + dx * max_dist;
    float y1 = y0 + dy * max_dist;
    int gx0 = fl_clampi((int)(fminf(x0, x1) * 0.25f) - 1, 0, SPATIAL_DIM - 1);
    int gx1 = fl_clampi((int)(fmaxf(x0, x1) * 0.25f) + 1, 0, SPATIAL_DIM - 1);
    int gy0 = fl_clampi((int)(fminf(y0, y1) * 0.25f) - 1, 0, SPATIAL_DIM - 1);
    int gy1 = fl_clampi((int)(fmaxf(y0, y1) * 0.25f) + 1, 0, SPATIAL_DIM - 1);

    for (int gy = gy0; gy <= gy1; gy++) {
        for (int gx = gx0; gx <= gx1; gx++) {
            for (int i = pool->grid_head[gy * SPATIAL_DIM + gx]; i >= 0; i = pool->grid_next[i]) {
                if (i == ignore_idx) continue;
                if ((int)ignore_side >= 0 && pool->side[i] == (uint8_t)ignore_side) continue;
                float vx = pool->x[i] - x0;
                float vy = pool->y[i] - y0;
                float t = vx * dx + vy * dy;
                if (t <= 0.15f || t >= best_t) continue;
                float perp2 = (vx * vx + vy * vy) - t * t;
                float rad = pool->is_bomber[i] ? 0.44f : (pool->crouching[i] ? 0.29f : 0.35f);
                if (perp2 <= rad * rad) {
                    /* Support elevated platforms cleanly: allow generous vertical hit window */
                    float target_h = pool->crouching[i] ? 0.44f : 0.64f;
                    float ray_z = 0.56f + aim_pitch * t * 0.55f;
                    if (ray_z >= -0.85f && ray_z <= target_h + 1.15f) {
                        best_t = t;
                        best = i;
                        best_head = (ray_z > target_h - 0.10f && perp2 < 0.048f);
                    }
                }
            }
        }
    }
    if (best >= 0) {
        if (out_dist) *out_dist = best_t;
        if (out_headshot) *out_headshot = best_head;
    }
    return best;
}

static uint8_t choose_objective_for_side(const GameState *g, Side side, uint8_t squad) {
    int oc = g->map.obj_count;
    if (oc < 1) oc = 1;
    if (g->cfg.mode == MODE_TDM) return (uint8_t)(oc / 2);
    if (g->cfg.mode == MODE_LAST_STAND) return (uint8_t)(oc / 2);

    /* Multi-area simultaneous frontline combat across massive 5-objective maps! */
    if (oc >= 5) {
        if (side == SIDE_ATTACKER) {
            /* Split squads across multiple uncaptured fronts (e.g. Market + Docklands + Grand Central) */
            int uncap[MAX_OBJECTIVES], un = 0;
            for (int i = 0; i < oc; i++) {
                if (g->map.objectives[i].owner != SIDE_ATTACKER) uncap[un++] = i;
            }
            if (un == 0) return (uint8_t)(oc - 1);
            int spread = (un >= 3) ? 3 : un;
            return (uint8_t)uncap[squad % spread];
        } else {
            int held[MAX_OBJECTIVES], hn = 0;
            for (int i = 0; i < oc; i++) {
                if (g->map.objectives[i].owner == SIDE_DEFENDER) held[hn++] = i;
            }
            if (hn == 0) return (uint8_t)(squad % oc);
            int spread = (hn >= 3) ? 3 : hn;
            return (uint8_t)held[squad % spread];
        }
    }

    if (side == SIDE_ATTACKER) {
        for (int i = 0; i < oc; i++) {
            if (g->map.objectives[i].owner != SIDE_ATTACKER) return (uint8_t)i;
        }
        return (uint8_t)(oc - 1);
    } else {
        for (int i = 0; i < oc; i++) {
            if (g->map.objectives[i].owner == SIDE_DEFENDER) {
                if (squad == 3 && i + 1 < oc) return (uint8_t)(i + 1);
                return (uint8_t)i;
            }
        }
        return (uint8_t)(squad % oc);
    }
}

static int find_visible_target(const GameState *g, int i, float detect_range, float *out_tx, float *out_ty) {
    const NpcPool *p = &g->npcs;
    float px = p->x[i], py = p->y[i];
    Side my_side = (Side)p->side[i];
    bool is_br = (g->cfg.mode == MODE_BATTLE_ROYALE);
    float best_d2 = detect_range * detect_range;
    int best_id = -1;
    float bx = 0.0f, by = 0.0f;

    /* Check player first if hostile (in Battle Royale, EVERYONE is hostile to player!) */
    if (g->player.alive && (is_br || g->cfg.player_side != my_side)) {
        float dx = g->player.x - px;
        float dy = g->player.y - py;
        float d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            if (!map_raycast(&g->map, px, py, g->player.x, g->player.y, false, NULL, NULL, NULL, NULL) &&
                !game_smoke_blocks_los(g, px, py, g->player.x, g->player.y)) {
                best_d2 = d2; best_id = -2; bx = g->player.x; by = g->player.y;
            }
        }
    }

    int r_cells = (int)ceilf(detect_range * 0.25f);
    int cx = fl_clampi((int)(px * 0.25f), 0, SPATIAL_DIM - 1);
    int cy = fl_clampi((int)(py * 0.25f), 0, SPATIAL_DIM - 1);
    int x0 = fl_clampi(cx - r_cells, 0, SPATIAL_DIM - 1);
    int x1 = fl_clampi(cx + r_cells, 0, SPATIAL_DIM - 1);
    int y0 = fl_clampi(cy - r_cells, 0, SPATIAL_DIM - 1);
    int y1 = fl_clampi(cy + r_cells, 0, SPATIAL_DIM - 1);

    int los_budget = 6;
    for (int gy = y0; gy <= y1 && los_budget > 0; gy++) {
        for (int gx = x0; gx <= x1 && los_budget > 0; gx++) {
            for (int j = p->grid_head[gy * SPATIAL_DIM + gx]; j >= 0; j = p->grid_next[j]) {
                if (j == i) continue;
                if (!is_br && p->side[j] == (uint8_t)my_side) continue;
                float dx = p->x[j] - px;
                float dy = p->y[j] - py;
                float d2 = dx * dx + dy * dy;
                if (d2 >= best_d2) continue;
                los_budget--;
                if (!map_raycast(&g->map, px, py, p->x[j], p->y[j], false, NULL, NULL, NULL, NULL) &&
                    !game_smoke_blocks_los(g, px, py, p->x[j], p->y[j])) {
                    best_d2 = d2; best_id = j; bx = p->x[j]; by = p->y[j];
                }
                if (los_budget <= 0) break;
            }
        }
    }

    if (best_id != -1) {
        *out_tx = bx; *out_ty = by;
    }
    return best_id;
}

static void npc_fire_weapon(GameState *g, int i, float tx, float ty) {
    NpcPool *p = &g->npcs;
    const WeaponDef *wd = weapon_get_def((WeaponId)p->weapon[i]);
    const ForceConfig *fc = (p->side[i] == SIDE_ATTACKER) ? &g->cfg.attacker : &g->cfg.defender;
    bool is_br = (g->cfg.mode == MODE_BATTLE_ROYALE);

    /* HEAVY BOMBER / GRENADIER JUGGERNAUT: Fires real Rockets & Arcing Explosive Grenades! */
    if (p->is_bomber[i]) {
        float px = p->x[i], py = p->y[i];
        float dx = tx - px, dy = ty - py;
        float dist = sqrtf(dx * dx + dy * dy);
        float base_ang = atan2f(dy, dx) + rng_range(&g->rng, -0.055f, 0.055f);
        p->flash_t[i] = 0.14f;
        p->fire_cd[i] = rng_range(&g->rng, 2.25f, 3.05f);
        if (dist >= 8.5f && rng_f01(&g->rng) < 0.58f) {
            game_fire_rocket(g, (Side)p->side[i], false, px, py, p->z[i] + 0.72f, base_ang, 0.02f);
            audio_play_3d(&g->audio, SFX_ROCKET_FIRE, px, py, 1.05f, 8);
        } else {
            float spd = fl_clampf(dist * 0.78f, 5.2f, 15.5f);
            game_throw_grenade(g, (Side)p->side[i], false, px, py, p->z[i] + 0.78f, base_ang, 0.30f, spd);
            audio_play_3d(&g->audio, SFX_ROCKET_FIRE, px, py, 0.78f, 6);
        }
        return;
    }

    p->fire_cd[i] = wd->fire_interval * rng_range(&g->rng, 1.05f, 1.55f);
    p->flash_t[i] = 0.08f;
    if (p->ammo[i] > 0) p->ammo[i]--;
    if (p->ammo[i] == 0) p->reload_t[i] = wd->reload_time * 1.15f;

    float px = p->x[i], py = p->y[i];
    float base_ang = atan2f(ty - py, tx - px);
    float exp_factor = 1.25f - (float)fc->experience * 0.006f;
    float spread = (wd->spread_hip * 1.65f + p->suppression[i] * 0.08f) * exp_factor;
    float ang = base_ang + rng_range(&g->rng, -spread, spread);
    float rdx = cosf(ang), rdy = sinf(ang);

    float wall_dist = wd->range;
    float wx = px + rdx * wd->range;
    float wy = py + rdy * wd->range;
    bool hit_wall = map_raycast(&g->map, px, py, wx, wy, true, &wall_dist, &wx, &wy, NULL);

    float npc_dist = wall_dist;
    int hit_npc = npc_raycast_hit(p, px, py, rdx, rdy, wall_dist,
                                  is_br ? (Side)-1 : (Side)p->side[i], i, &npc_dist, NULL, 0.0f);

    bool hit_player = false;
    float player_dist = npc_dist;
    if (g->player.alive && (is_br || g->cfg.player_side != (Side)p->side[i])) {
        float vx = g->player.x - px;
        float vy = g->player.y - py;
        float t = vx * rdx + vy * rdy;
        if (t > 0.25f && t < player_dist) {
            float perp2 = (vx * vx + vy * vy) - t * t;
            float prad = g->player.crouching ? 0.26f : 0.34f;
            if (perp2 < prad * prad) {
                hit_player = true;
                player_dist = t;
            } else if (perp2 < 1.65f * 1.65f) {
                /* #5 Supersonic Bullet Whiz snapping past your left/right ear + suppression tension! */
                g->player.suppression = fl_clampf(g->player.suppression + 0.16f, 0.0f, 1.0f);
                float snap_x = px + rdx * t;
                float snap_y = py + rdy * t;
                audio_play_3d(&g->audio, SFX_BULLET_WHIZ, snap_x, snap_y, 0.92f, 8);
            }
        }
    }

    float end_x = px + rdx * wall_dist;
    float end_y = py + rdy * wall_dist;
    float muzzle_z = p->z[i] + (p->crouching[i] ? 0.36f : 0.56f);

    if (hit_player) {
        end_x = px + rdx * player_dist;
        end_y = py + rdy * player_dist;
        float pdmg = wd->damage * 0.34f;
        char kname[48];
        snprintf(kname, sizeof(kname), "%s (%s)",
                 is_br ? "RIVAL FIGHTER" : ((p->side[i] == SIDE_ATTACKER) ? "GER SOLDIER" : "POL SOLDIER"),
                 weapon_name_for_side((WeaponId)p->weapon[i], (Side)p->side[i]));
        game_damage_player_ex(g, pdmg, px, py, p->z[i] + 0.65f, kname);
    } else if (hit_npc >= 0) {
        end_x = px + rdx * npc_dist;
        end_y = py + rdy * npc_dist;
        float equip_scale = 0.72f + (float)fc->equipment * 0.004f;
        npc_apply_damage(g, hit_npc, wd->damage * 0.75f * equip_scale, px, py, false, false);
    } else if (hit_wall) {
        game_spawn_particle(g, PARTICLE_DUST, end_x - rdx * 0.08f, end_y - rdy * 0.08f, muzzle_z,
                            rng_range(&g->rng, -0.8f, 0.8f), rng_range(&g->rng, -0.8f, 0.8f),
                            rng_range(&g->rng, 0.3f, 1.2f), 0.35f, fl_rgb(172, 162, 146));
    }

    uint32_t tcol = (p->side[i] == SIDE_ATTACKER) ? fl_rgb(255, 198, 92) : fl_rgb(255, 232, 146);
    game_spawn_tracer(g, px + rdx * 0.35f, py + rdy * 0.35f, muzzle_z, end_x, end_y, muzzle_z, tcol);

    /* #5 Indoor acoustic gunfire boost when firing inside buildings/bunkers! */
    bool indoor = (map_at(&g->map, (int)px, (int)py)->flags & CELL_FLAG_INDOOR) != 0;
    audio_play_3d(&g->audio, (SfxId)wd->sfx_id, px, py, indoor ? 0.92f : 0.72f, 3);
}

void npc_update_all(GameState *g, float dt) {
    NpcPool *p = &g->npcs;
    npc_rebuild_spatial(p);

    int alive_atk = 0, alive_def = 0, total_alive = 0;
    uint32_t tick = g->tick_count;
    bool is_br = (g->cfg.mode == MODE_BATTLE_ROYALE);

    for (int i = 0; i < p->count; i++) {
        if (!p->active[i]) continue;
        if (p->state[i] == AI_DEAD) {
            p->dead_t[i] += dt;
            continue;
        }
        total_alive++;
        if (p->side[i] == SIDE_ATTACKER) alive_atk++;
        else alive_def++;

        /* Battle Royale Shrinking Storm Ring damages NPCs caught outside! */
        if (is_br) {
            float sdx = p->x[i] - g->storm_cx;
            float sdy = p->y[i] - g->storm_cy;
            if (sdx * sdx + sdy * sdy > g->storm_r * g->storm_r) {
                p->hp[i] -= dt * 7.5f;
                if (p->hp[i] <= 0.0f) {
                    p->hp[i] = 0.0f;
                    p->state[i] = AI_DEAD;
                    p->dead_t[i] = 0.0f;
                    continue;
                }
            }
        }

        if (p->fire_cd[i] > 0.0f) p->fire_cd[i] -= dt;
        if (p->flash_t[i] > 0.0f) p->flash_t[i] -= dt;
        if (p->hurt_t[i] > 0.0f)  p->hurt_t[i] -= dt;
        if (p->spotted_t[i] > 0.0f) p->spotted_t[i] -= dt;
        if (p->chase_t[i] > 0.0f)   p->chase_t[i] = fmaxf(0.0f, p->chase_t[i] - dt);
        if (p->suppression[i] > 0.0f) p->suppression[i] = fmaxf(0.0f, p->suppression[i] - dt * 0.22f);
        if (p->reload_t[i] > 0.0f) {
            p->reload_t[i] -= dt;
            if (p->reload_t[i] <= 0.0f) p->ammo[i] = (uint8_t)weapon_get_def((WeaponId)p->weapon[i])->mag_size;
        }
        p->state_t[i] += dt;

        float pdx = p->x[i] - g->player.x;
        float pdy = p->y[i] - g->player.y;
        float pdist2 = pdx * pdx + pdy * pdy;
        bool close_duel = (pdist2 < 18.0f * 18.0f);
        bool near_player = (pdist2 < 32.0f * 32.0f);
        uint32_t think_period = close_duel ? 3u : (near_player ? 6u : 15u);

        if ((tick + (uint32_t)i) % think_period == 0u) {
            p->target_obj[i] = choose_objective_for_side(g, (Side)p->side[i], p->squad[i]);
            float tx = 0.0f, ty = 0.0f;
            float detect = p->is_bomber[i] ? 36.0f : ((p->weapon[i] == WEAP_RIFLE) ? 32.0f : 26.0f);
            int tid = find_visible_target(g, i, detect, &tx, &ty);
            p->target_id[i] = (int16_t)tid;
            if (tid == -2 && g->player.alive) {
                /* Lock onto player's live coordinates so we actively chase if they duck behind cover! */
                p->last_seen_x[i] = g->player.x;
                p->last_seen_y[i] = g->player.y;
                p->chase_t[i] = 8.5f;
            }

            if (p->hp[i] < 24.0f && !p->is_bomber[i] && p->suppression[i] > 0.65f && !is_br) {
                p->state[i] = AI_RETREAT;
                p->state_t[i] = 0.0f;
            } else if (tid != -1) {
                if (!p->is_bomber[i] && p->suppression[i] > 0.58f && p->state[i] != AI_SEEK_COVER && p->state[i] != AI_IN_COVER) {
                    if (map_find_cover(&g->map, p->x[i], p->y[i], tx, ty, 7.0f, &p->cover_x[i], &p->cover_y[i])) {
                        p->state[i] = AI_SEEK_COVER;
                        p->state_t[i] = 0.0f;
                    } else {
                        p->state[i] = AI_ENGAGE;
                    }
                } else if (p->state[i] != AI_SEEK_COVER && p->state[i] != AI_IN_COVER) {
                    p->state[i] = AI_ENGAGE;
                }
            } else if (p->chase_t[i] > 0.0f && g->player.alive &&
                       (is_br || p->side[i] != (uint8_t)g->cfg.player_side)) {
                /* Smarter AI: actively hunt player's last seen corner instead of forgetting them! */
                p->state[i] = AI_ENGAGE;
            } else {
                if (p->state[i] == AI_ENGAGE || (p->state[i] == AI_IN_COVER && p->state_t[i] > 3.2f)) {
                    p->state[i] = (p->side[i] == SIDE_ATTACKER || is_br) ? AI_ADVANCE : AI_DEFEND;
                    p->state_t[i] = 0.0f;
                } else if (p->state[i] == AI_RETREAT && p->state_t[i] > 4.0f) {
                    p->state[i] = (p->side[i] == SIDE_ATTACKER) ? AI_ADVANCE : AI_DEFEND;
                    p->state_t[i] = 0.0f;
                }
            }
        }

        float want_vx = 0.0f, want_vy = 0.0f;
        float move_speed = 2.15f;
        p->crouching[i] = 0;

        bool has_target = false;
        float tx = 0.0f, ty = 0.0f;
        if (p->target_id[i] == -2 && g->player.alive) {
            has_target = true; tx = g->player.x; ty = g->player.y;
        } else if (p->target_id[i] >= 0 && p->active[p->target_id[i]] && p->state[p->target_id[i]] != AI_DEAD) {
            has_target = true; tx = p->x[p->target_id[i]]; ty = p->y[p->target_id[i]];
        } else {
            p->target_id[i] = -1;
        }

        switch (p->state[i]) {
            case AI_ADVANCE:
            case AI_DEFEND: {
                if (is_br) {
                    /* Battle Royale AI: rotate inward smoothly toward safe zone center + patrol flanks! */
                    float sdx = g->storm_cx - p->x[i];
                    float sdy = g->storm_cy - p->y[i];
                    float sd = sqrtf(sdx * sdx + sdy * sdy);
                    if (sd > g->storm_r * 0.72f) {
                        want_vx = (sdx / (sd + 0.01f)) * (move_speed * 1.15f);
                        want_vy = (sdy / (sd + 0.01f)) * (move_speed * 1.15f);
                    } else {
                        /* Patrol actively across zones to hunt rivals */
                        float ang = p->state_t[i] * 0.35f + (float)(i * 1.7f);
                        want_vx = cosf(ang) * (move_speed * 0.85f);
                        want_vy = sinf(ang) * (move_speed * 0.85f);
                    }
                    p->yaw[i] = atan2f(want_vy, want_vx);
                    break;
                }
                int obj_idx = p->target_obj[i];
                const Objective *obj = &g->map.objectives[obj_idx];
                float odx = obj->x - p->x[i];
                float ody = obj->y - p->y[i];
                float odist = sqrtf(odx * odx + ody * ody);
                if (p->state[i] == AI_DEFEND && odist < obj->radius * 0.90f && g->cfg.mode == MODE_CONQUEST) {
                    const MapCell *mc = map_at(&g->map, (int)p->x[i], (int)p->y[i]);
                    if (mc->flags & CELL_FLAG_COVER_SPOT) {
                        p->crouching[i] = 1;
                        p->yaw[i] = FL_HALF_PI;
                    } else if (p->state_t[i] > 1.5f) {
                        if (map_find_cover(&g->map, p->x[i], p->y[i], p->x[i], p->y[i] + 10.0f, 8.0f,
                                           &p->cover_x[i], &p->cover_y[i])) {
                            p->state[i] = AI_SEEK_COVER;
                            p->state_t[i] = 0.0f;
                        }
                    }
                } else {
                    float fdx = 0.0f, fdy = 0.0f;
                    map_sample_flow(&g->map, obj_idx, p->x[i], p->y[i], &fdx, &fdy);
                    /* #2 Smarter Flanking: squads 0..3 split cleanly across West/Center/East lanes! */
                    float lane_bias = ((float)(p->squad[i] & 3) - 1.5f) * 0.42f;
                    want_vx = (fdx + lane_bias * fabsf(fdy)) * move_speed;
                    want_vy = (fdy + lane_bias * fabsf(fdx) * 0.5f) * move_speed;
                    if (fabsf(want_vx) + fabsf(want_vy) > 0.1f) p->yaw[i] = atan2f(want_vy, want_vx);
                }
                break;
            }
            case AI_SEEK_COVER: {
                float cdx = p->cover_x[i] - p->x[i];
                float cdy = p->cover_y[i] - p->y[i];
                float cd = sqrtf(cdx * cdx + cdy * cdy);
                if (cd < 0.45f || p->state_t[i] > 3.2f) {
                    p->state[i] = AI_IN_COVER;
                    p->state_t[i] = 0.0f;
                } else {
                    want_vx = (cdx / cd) * (move_speed * 1.28f);
                    want_vy = (cdy / cd) * (move_speed * 1.28f);
                    p->yaw[i] = atan2f(want_vy, want_vx);
                }
                break;
            }
            case AI_IN_COVER: {
                /* #2 Corner-Peeking rhythm: pop up from cover to fire a burst, then duck back! */
                float peek_cycle = fmodf(p->state_t[i] + (float)(i & 3) * 0.4f, 2.4f);
                bool peeking = (peek_cycle < 1.15f);
                p->crouching[i] = peeking ? 0 : 1;
                if (has_target) {
                    p->yaw[i] = atan2f(ty - p->y[i], tx - p->x[i]);
                    if (peeking && p->fire_cd[i] <= 0.0f && p->reload_t[i] <= 0.0f && p->suppression[i] < 0.80f) {
                        npc_fire_weapon(g, i, tx, ty);
                    }
                }
                if (p->state_t[i] > 4.2f && !has_target) {
                    p->state[i] = (p->side[i] == SIDE_ATTACKER || is_br) ? AI_ADVANCE : AI_DEFEND;
                    p->state_t[i] = 0.0f;
                }
                break;
            }
            case AI_ENGAGE: {
                if (has_target) {
                    float dx = tx - p->x[i];
                    float dy = ty - p->y[i];
                    float dist = sqrtf(dx * dx + dy * dy);
                    p->yaw[i] = atan2f(dy, dx);
                    if (p->weapon[i] == WEAP_RIFLE && !p->is_bomber[i] && dist > 16.0f) {
                        p->crouching[i] = 1;
                    } else {
                        float phase = sinf(p->state_t[i] * 2.4f + (float)i);
                        float strafe = (phase >= 0.0f ? 1.0f : -1.0f) * (dist < 11.0f ? 1.25f : 0.80f);
                        float adv = 0.0f;
                        if (p->is_bomber[i]) adv = (dist > 9.0f) ? 1.10f : (dist < 5.0f ? -0.45f : 0.25f);
                        else if (p->weapon[i] == WEAP_SMG || p->weapon[i] == WEAP_SHOTGUN) adv = (dist > 5.0f) ? 1.45f : 0.20f;
                        else if (dist > 8.5f) adv = 0.72f;
                        want_vx = (dx / (dist + 0.01f)) * adv + (-dy / (dist + 0.01f)) * strafe;
                        want_vy = (dy / (dist + 0.01f)) * adv + ( dx / (dist + 0.01f)) * strafe;
                    }
                    if (p->fire_cd[i] <= 0.0f && p->reload_t[i] <= 0.0f) {
                        if (!p->is_bomber[i] && dist > 4.8f && dist < 14.5f && (tick & 31u) == 0u && rng_f01(&g->rng) < 0.08f) {
                            game_throw_grenade(g, (Side)p->side[i], false,
                                               p->x[i], p->y[i], p->z[i] + 0.62f, p->yaw[i], 0.26f,
                                               fl_clampf(dist * 0.76f, 4.8f, 10.5f));
                            p->fire_cd[i] = 1.25f;
                        } else {
                            npc_fire_weapon(g, i, tx, ty);
                        }
                    }
                } else if (p->chase_t[i] > 0.0f && g->player.alive &&
                           (is_br || p->side[i] != (uint8_t)g->cfg.player_side)) {
                    /* Active Corner-Chasing Pursuit! Hunt the player around buildings & flush cover! */
                    float cdx = p->last_seen_x[i] - p->x[i];
                    float cdy = p->last_seen_y[i] - p->y[i];
                    float cd = sqrtf(cdx * cdx + cdy * cdy);
                    if (cd < 1.35f) {
                        /* Reached last-seen corner: pivot straight toward live player to sweep the corner! */
                        p->last_seen_x[i] = fl_lerpf(p->last_seen_x[i], g->player.x, 0.65f);
                        p->last_seen_y[i] = fl_lerpf(p->last_seen_y[i], g->player.y, 0.65f);
                        cdx = p->last_seen_x[i] - p->x[i];
                        cdy = p->last_seen_y[i] - p->y[i];
                        cd = sqrtf(cdx * cdx + cdy * cdy) + 0.01f;
                    }
                    float chase_spd = p->is_bomber[i] ? (move_speed * 1.10f) : (move_speed * 1.34f);
                    want_vx = (cdx / (cd + 0.01f)) * chase_spd;
                    want_vy = (cdy / (cd + 0.01f)) * chase_spd;
                    p->yaw[i] = atan2f(want_vy, want_vx);
                    /* Toss flushing grenade around corners while chasing! */
                    if (cd > 4.5f && cd < 13.5f && p->fire_cd[i] <= 0.0f && (tick & 31u) == 0u && rng_f01(&g->rng) < 0.10f) {
                        game_throw_grenade(g, (Side)p->side[i], false,
                                           p->x[i], p->y[i], p->z[i] + 0.65f, p->yaw[i], 0.30f,
                                           fl_clampf(cd * 0.78f, 5.0f, 11.0f));
                        p->fire_cd[i] = 2.0f;
                    }
                } else {
                    p->state[i] = (p->side[i] == SIDE_ATTACKER || is_br) ? AI_ADVANCE : AI_DEFEND;
                }
                break;
            }
            case AI_RETREAT: {
                int base_flow = (p->side[i] == SIDE_ATTACKER) ? 5 : 6;
                float fdx = 0.0f, fdy = 0.0f;
                map_sample_flow(&g->map, base_flow, p->x[i], p->y[i], &fdx, &fdy);
                want_vx = fdx * (move_speed * 1.22f);
                want_vy = fdy * (move_speed * 1.22f);
                if (fabsf(want_vx) + fabsf(want_vy) > 0.1f) p->yaw[i] = atan2f(want_vy, want_vx);
                break;
            }
            default: break;
        }

        int sc = spatial_idx(p->x[i], p->y[i]);
        float sep_x = 0.0f, sep_y = 0.0f;
        int sep_checks = 0;
        for (int j = p->grid_head[sc]; j >= 0 && sep_checks < 6; j = p->grid_next[j]) {
            if (j == i) continue;
            float dx = p->x[i] - p->x[j];
            float dy = p->y[i] - p->y[j];
            float d2 = dx * dx + dy * dy;
            if (d2 > 1e-4f && d2 < 0.75f * 0.75f) {
                float inv = 1.0f / sqrtf(d2);
                float push = (0.75f - sqrtf(d2)) * 2.2f;
                sep_x += dx * inv * push;
                sep_y += dy * inv * push;
                sep_checks++;
            }
        }

        p->vx[i] = fl_lerpf(p->vx[i], want_vx + sep_x, 0.22f);
        p->vy[i] = fl_lerpf(p->vy[i], want_vy + sep_y, 0.22f);

        float nx = p->x[i] + p->vx[i] * dt;
        float ny = p->y[i] + p->vy[i] * dt;
        map_resolve_circle_z(&g->map, &nx, &ny, 0.28f, p->z[i]);
        p->x[i] = nx;
        p->y[i] = ny;

        /* Smoothly follow walkable ramps & elevated decks! */
        const MapCell *mc_u = map_at(&g->map, (int)floorf(nx), (int)floorf(ny));
        float target_z = map_floor_height(mc_u);
        p->z[i] = fl_lerpf(p->z[i], target_z, fminf(1.0f, dt * 10.0f));

        float spd = sqrtf(p->vx[i] * p->vx[i] + p->vy[i] * p->vy[i]);
        if (spd > 0.25f) {
            p->anim_t[i] += dt * spd * 3.2f;
            /* #5 Audible enemy footsteps around corners within 11 tiles! */
            if (pdist2 < 11.0f * 11.0f && (is_br || p->side[i] != (uint8_t)g->cfg.player_side)) {
                p->step_t[i] += spd * dt;
                if (p->step_t[i] >= 1.55f) {
                    p->step_t[i] = 0.0f;
                    audio_play_3d(&g->audio, SFX_FOOTSTEP, nx, ny, 0.42f, 2);
                }
            }
        }
    }

    g->attacker_alive = alive_atk;
    g->defender_alive = alive_def;
    g->br_alive_count = total_alive + (g->player.alive ? 1 : 0);
}
