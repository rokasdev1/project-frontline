#include "game.h"
#include <stdio.h>
#include <string.h>

const char *game_class_name(PlayerClass c) {
    switch (c) {
        case CLASS_ASSAULT: return "ASSAULT";
        case CLASS_MEDIC:   return "MEDIC";
        case CLASS_SUPPORT: return "SUPPORT";
        case CLASS_RECON:   return "RECON";
        default:            return "ASSAULT";
    }
}

const char *game_class_desc(PlayerClass c) {
    switch (c) {
        case CLASS_ASSAULT: return "MP38 SMG + PANZERFAUST 60 WALL BREACHER";
        case CLASS_MEDIC:   return "RIFLE + FIELD MEDKIT [F] + FAST REGEN";
        case CLASS_SUPPORT: return "MG-134 MINIGUN + AMMO BOX [F] + SHIELD";
        case CLASS_RECON:   return "3.5X OPTICAL SNIPER + SPOT FLARE [F]";
        default:            return "MP38 SMG + PANZERFAUST 60 WALL BREACHER";
    }
}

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
    g->player.squad_points += pts;
    if (g->player.squad_points > 2500) g->player.squad_points = 2500;
    snprintf(g->player.score_popup, sizeof(g->player.score_popup), "%s", reason);
    g->player.score_popup_t = 2.2f;
}

void game_push_feed(GameState *g, const char *text, uint32_t color) {
    for (int i = MAX_FEED - 1; i > 0; i--) g->feed[i] = g->feed[i - 1];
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
    pt->active = true; pt->kind = (uint8_t)kind;
    pt->x = x; pt->y = y; pt->z = z;
    pt->vx = vx; pt->vy = vy; pt->vz = vz;
    pt->life = life; pt->max_life = life; pt->color = color;
}

void game_spawn_tracer(GameState *g, float x0, float y0, float z0,
                       float x1, float y1, float z1, uint32_t color) {
    Tracer *tr = &g->tracers[g->tracer_cursor];
    g->tracer_cursor = (g->tracer_cursor + 1) % MAX_TRACERS;
    tr->active = true;
    tr->x0 = x0; tr->y0 = y0; tr->z0 = z0;
    tr->x1 = x1; tr->y1 = y1; tr->z1 = z1;
    tr->life = 0.09f; tr->color = color;
}

void game_spawn_helmet(GameState *g, Side side, float x, float y, float z, float from_x, float from_y) {
    FlyingHelmet *fh = &g->helmets[g->helmet_cursor];
    g->helmet_cursor = (g->helmet_cursor + 1) % MAX_HELMETS;
    float dx = x - from_x, dy = y - from_y;
    float d = sqrtf(dx * dx + dy * dy) + 0.001f;
    fh->active = true; fh->side = (uint8_t)side;
    fh->x = x; fh->y = y; fh->z = z;
    fh->vx = (dx / d) * rng_range(&g->rng, 1.4f, 2.8f) + rng_range(&g->rng, -0.8f, 0.8f);
    fh->vy = (dy / d) * rng_range(&g->rng, 1.4f, 2.8f) + rng_range(&g->rng, -0.8f, 0.8f);
    fh->vz = rng_range(&g->rng, 2.9f, 4.2f);
    fh->spin = 0.0f; fh->life = 3.2f;
}

void game_spawn_ragdoll(GameState *g, Side side, bool is_bomber, float x, float y, float z,
                        float from_x, float from_y, float impulse) {
    Ragdoll *rg = &g->ragdolls[g->ragdoll_cursor];
    g->ragdoll_cursor = (g->ragdoll_cursor + 1) % MAX_RAGDOLLS;
    float dx = x - from_x, dy = y - from_y;
    float d = sqrtf(dx * dx + dy * dy) + 0.01f;
    float ix = (dx / d) * impulse * FIXED_DT;
    float iy = (dy / d) * impulse * FIXED_DT;
    float iz = fl_clampf(impulse * 0.42f, 1.4f, 5.4f) * FIXED_DT;
    rg->active = true;
    rg->side = (uint8_t)side;
    rg->is_bomber = is_bomber ? 1 : 0;
    rg->life = 9.0f;
    const float zoffs[4] = { 0.42f, 0.68f, 0.90f, 0.08f };
    for (int n = 0; n < 4; n++) {
        float sc = (n == 2) ? 1.25f : ((n == 3) ? 0.55f : 1.0f);
        rg->px[n] = x + rng_range(&g->rng, -0.05f, 0.05f);
        rg->py[n] = y + rng_range(&g->rng, -0.05f, 0.05f);
        rg->pz[n] = z + zoffs[n];
        rg->ox[n] = rg->px[n] - ix * sc;
        rg->oy[n] = rg->py[n] - iy * sc;
        rg->oz[n] = rg->pz[n] - iz * sc;
    }
}

void game_spawn_debris(GameState *g, uint8_t tex_id, float x, float y, float z,
                       float vx, float vy, float vz, float sz) {
    DebrisChunk *db = &g->debris[g->debris_cursor];
    g->debris_cursor = (g->debris_cursor + 1) % MAX_DEBRIS;
    db->active = true;
    db->tex_id = tex_id;
    db->x = x; db->y = y; db->z = z;
    db->vx = vx; db->vy = vy; db->vz = vz;
    db->rot = rng_range(&g->rng, 0.0f, FL_TAU);
    db->vrot = rng_range(&g->rng, -9.0f, 9.0f);
    db->size = sz;
    db->life = rng_range(&g->rng, 3.5f, 7.0f);
}

void game_spawn_smoke(GameState *g, float x, float y, float z, float radius, float life) {
    SmokeCloud *sm = &g->smokes[g->smoke_cursor];
    g->smoke_cursor = (g->smoke_cursor + 1) % MAX_SMOKES;
    sm->active = true;
    sm->x = x; sm->y = y; sm->z = z;
    sm->radius = radius;
    sm->life = life;
    sm->max_life = life;
}

bool game_smoke_blocks_los(const GameState *g, float x0, float y0, float x1, float y1) {
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    if (len2 < 1.0f) return false;
    float inv_len2 = 1.0f / len2;
    for (int i = 0; i < MAX_SMOKES; i++) {
        const SmokeCloud *sm = &g->smokes[i];
        if (!sm->active || sm->life < 1.2f) continue;
        float t = fl_clampf(((sm->x - x0) * dx + (sm->y - y0) * dy) * inv_len2, 0.0f, 1.0f);
        float px = x0 + dx * t - sm->x;
        float py = y0 + dy * t - sm->y;
        float r = sm->radius * 0.72f;
        if (px * px + py * py < r * r) return true;
    }
    return false;
}

void game_trigger_stuka(GameState *g, float tx, float ty) {
    StukaEvent *st = &g->stuka;
    st->active = true;
    st->target_x = fl_clampf(tx, 14.0f, (float)(g->map.width - 14));
    st->target_y = fl_clampf(ty, 14.0f, (float)(g->map.height - 14));
    st->yaw = 0.0f; /* Swoops straight East down Laisves Aleja! */
    st->x = st->target_x - 46.0f;
    st->y = st->target_y;
    st->z = 22.0f;
    st->vx = 24.0f;
    st->vy = 0.0f;
    st->vz = -8.5f;
    st->bomb_dropped = false;
    st->siren_cd = 0.0f;
    audio_play_2d(&g->audio, SFX_STUKA_SIREN, 0.92f, 1.0f, 10);
    set_banner(g, "WARNING: STUKA DIVE-BOMBER INBOUND!", 3.0f);
    game_push_feed(g, "BOSS EVENT: STUKA SIREN OVERHEAD - TAKE COVER!", fl_rgb(255, 118, 72));
}

void game_spawn_ace_sniper(GameState *g) {
    Side eside = (g->cfg.player_side == SIDE_ATTACKER) ? SIDE_DEFENDER : SIDE_ATTACKER;
    int oi = (int)(rng_f01(&g->rng) * (float)g->map.obj_count);
    if (oi >= g->map.obj_count) oi = g->map.obj_count - 1;
    float sx = fl_clampf(g->map.objectives[oi].x + rng_range(&g->rng, -5.0f, 5.0f), 10.0f, (float)(g->map.width - 10));
    float sy = fl_clampf(g->map.objectives[oi].y + rng_range(&g->rng, -5.0f, 5.0f), 10.0f, (float)(g->map.height - 10));
    map_resolve_circle_z(&g->map, &sx, &sy, 0.35f, map_floor_height(map_at(&g->map, (int)sx, (int)sy)));
    int id = npc_spawn(&g->npcs, eside, sx, sy, FL_PI, WEAP_RIFLE, 0, (uint8_t)oi);
    if (id >= 0) {
        g->npcs.is_sniper[id] = 1;
        g->npcs.hp[id] = 175.0f;
        g->npcs.z[id] = map_floor_height(map_at(&g->map, (int)sx, (int)sy));
        g->npcs.spotted_t[id] = 14.0f;
        game_push_feed(g, "BOSS EVENT: ENEMY ACE SNIPER SPOTTED (WATCH GLINT)!", fl_rgb(255, 224, 96));
    }
}

void game_spawn_convoy(GameState *g) {
    ArmoredConvoy *cv = &g->convoy;
    cv->active = true;
    cv->max_hp = 480.0f;
    cv->hp = 480.0f;
    cv->dir = -1.0f;
    if (g->map.id == MAP_METROPOLIS) {
        cv->x = 124.0f; cv->y = 80.5f; cv->yaw = FL_PI; /* Patrols right down Laisves Aleja! */
    } else {
        cv->x = (float)g->map.width * 0.5f; cv->y = 32.0f; cv->yaw = FL_HALF_PI;
    }
    cv->z = map_floor_height(map_at(&g->map, (int)cv->x, (int)cv->y));
    cv->fire_cd = 1.2f;
    cv->flash_t = 0.0f;
    game_push_feed(g, "BOSS EVENT: ARMORED PATROL CONVOY ON AVENUE!", fl_rgb(255, 162, 72));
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
        cr->active = true; cr->opened = false;
        cr->x = cx; cr->y = cy; cr->z = map_floor_height(mc);
        cr->open_anim = 0.0f; cr->beam_t = 0.0f;
        float roll = rng_f01(&g->rng);
        if (roll < 0.34f)      cr->rarity = RARITY_COMMON;
        else if (roll < 0.68f) cr->rarity = RARITY_RARE;
        else if (roll < 0.89f) cr->rarity = RARITY_EPIC;
        else                   cr->rarity = RARITY_LEGENDARY;
    }
}

static void spawn_vehicles(GameState *g) {
    memset(g->vehicles, 0, sizeof(g->vehicles));
    int count = g->map.vehicle_spawn_count;
    if (count > MAX_VEHICLES) count = MAX_VEHICLES;
    g->vehicle_count = count;
    for (int i = 0; i < count; i++) {
        Vehicle *v = &g->vehicles[i];
        float vx = g->map.vehicle_spawns[i].x;
        float vy = g->map.vehicle_spawns[i].y;
        const MapCell *mc = map_at(&g->map, (int)vx, (int)vy);
        v->active = true;
        v->occupied = false;
        v->kind = g->map.vehicle_kinds[i];
        v->x = vx; v->y = vy; v->z = map_floor_height(mc);
        v->yaw = g->map.vehicle_yaws[i];
        v->turret_yaw = v->yaw;
        v->speed = 0.0f;
        v->steer_vis = 0.0f;
        v->wheel_spin = 0.0f;
        v->max_hp = (v->kind == VEH_TANK) ? 650.0f : 250.0f;
        v->hp = v->max_hp;
        v->mg_cd = 0.0f;
        v->mg_flash_t = 0.0f;
        v->cannon_cd = 0.0f;
    }
}

bool game_spawn_point_available(const GameState *g, int slot, float *out_x, float *out_y, float *out_yaw) {
    Side s = g->cfg.player_side;
    float base_yaw = (s == SIDE_ATTACKER) ? -FL_HALF_PI : FL_HALF_PI;
    float mid_x = (float)g->map.width * 0.5f;
    float mid_y = (float)g->map.height * 0.5f;

    if (g->cfg.mode == MODE_TDM) {
        if (slot == 0) {
            *out_x = (s == SIDE_ATTACKER) ? (mid_x - 32.0f) : (mid_x + 32.0f);
            *out_y = mid_y + 12.0f;
            *out_yaw = (s == SIDE_ATTACKER) ? 0.0f : FL_PI;
            return true;
        }
        return false;
    }
    if (g->cfg.mode == MODE_LAST_STAND) {
        if (slot == 0) { *out_x = mid_x; *out_y = mid_y; *out_yaw = -FL_HALF_PI; return true; }
        return false;
    }

    if (slot == 0) {
        Vec2 sp = (s == SIDE_ATTACKER) ? g->map.attacker_spawns[0] : g->map.defender_spawns[0];
        *out_x = sp.x; *out_y = sp.y + ((s == SIDE_ATTACKER) ? -3.0f : 3.0f);
        *out_yaw = base_yaw;
        return true;
    }
    if (slot >= 1 && slot <= g->map.obj_count) {
        int oi = slot - 1;
        if (g->map.objectives[oi].owner != s) return false;
        *out_x = g->map.objectives[oi].x;
        *out_y = g->map.objectives[oi].y + (s == SIDE_ATTACKER ? 4.0f : -4.0f);
        *out_yaw = base_yaw;
        return true;
    }
    if (slot == g->map.obj_count + 1) {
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
        *out_y = g->npcs.y[best_i] + (s == SIDE_ATTACKER ? 2.0f : -2.0f);
        *out_yaw = base_yaw;
        return true;
    }
    return false;
}

static void reset_player_for_spawn(GameState *g, bool first_spawn) {
    Player *pl = &g->player;
    int prev_kills = pl->kills, prev_hs = pl->headshots, prev_deaths = pl->deaths;
    int prev_fired = pl->shots_fired, prev_hit = pl->shots_hit, prev_score = pl->score;
    int prev_sq = first_spawn ? 400 : pl->squad_points; /* Start with 400 pts so 1-2 kills unlock Call-Ins! */
    int prev_breach = first_spawn ? 0 : pl->walls_breached;
    PlayerClass prev_class = pl->pclass;
    bool ever_died = pl->ever_died;
    int sel_spawn = first_spawn ? 0 : pl->selected_spawn;
    uint8_t prev_rar[WEAP_COUNT];
    bool    prev_unl[WEAP_COUNT];
    memcpy(prev_rar, pl->weapon_rarity, sizeof(prev_rar));
    memcpy(prev_unl, pl->weapon_unlocked, sizeof(prev_unl));

    if (pl->vehicle_idx >= 0 && pl->vehicle_idx < MAX_VEHICLES) {
        g->vehicles[pl->vehicle_idx].occupied = false;
    }
    audio_set_engine(&g->audio, false, 0.0f);

    memset(pl, 0, sizeof(*pl));
    pl->vehicle_idx = -1;
    pl->pclass = prev_class;
    pl->squad_points = prev_sq;
    pl->walls_breached = prev_breach;
    if (!first_spawn) {
        pl->kills = prev_kills; pl->headshots = prev_hs; pl->deaths = prev_deaths;
        pl->shots_fired = prev_fired; pl->shots_hit = prev_hit; pl->score = prev_score;
        pl->ever_died = ever_died;
        memcpy(pl->weapon_rarity, prev_rar, sizeof(prev_rar));
        memcpy(pl->weapon_unlocked, prev_unl, sizeof(prev_unl));
    } else {
        for (int i = 0; i < WEAP_COUNT; i++) {
            pl->weapon_unlocked[i] = (i != WEAP_SHOTGUN && i != WEAP_STG44);
        }
    }
    pl->selected_spawn = sel_spawn;

    float sx = g->map.attacker_spawns[0].x;
    float sy = g->map.attacker_spawns[0].y - 5.0f;
    float syaw = -FL_HALF_PI;

    if (g->cfg.mode == MODE_BATTLE_ROYALE) {
        /* Drop at an outer road/camp with a nearby Scout Jeep & Loot Chest! */
        for (int tries = 0; tries < 24; tries++) {
            float tx = rng_range(&g->rng, 14.0f, (float)(g->map.width - 14));
            float ty = rng_range(&g->rng, 14.0f, (float)(g->map.height - 14));
            if (map_is_walkable(&g->map, (int)tx, (int)ty)) {
                sx = tx; sy = ty;
                syaw = atan2f((float)g->map.height * 0.5f - ty, (float)g->map.width * 0.5f - tx);
                break;
            }
        }
    } else if (g->cfg.mode == MODE_TDM) {
        float mid_x = (float)g->map.width * 0.5f, mid_y = (float)g->map.height * 0.5f;
        sx = (g->cfg.player_side == SIDE_ATTACKER) ? (mid_x - 32.0f) : (mid_x + 32.0f);
        sy = mid_y + 12.0f;
        syaw = (g->cfg.player_side == SIDE_ATTACKER) ? 0.0f : FL_PI;
    } else if (g->cfg.mode == MODE_LAST_STAND) {
        int mid_o = g->map.obj_count / 2;
        sx = g->map.objectives[mid_o].x;
        sy = g->map.objectives[mid_o].y + 2.0f;
        syaw = -FL_HALF_PI;
    } else if (first_spawn) {
        if (g->cfg.player_side == SIDE_ATTACKER) {
            sx = g->map.attacker_spawns[0].x;
            sy = g->map.attacker_spawns[0].y - 5.0f;
            syaw = -FL_HALF_PI;
        } else {
            sx = g->map.defender_spawns[0].x;
            sy = g->map.defender_spawns[0].y + 5.0f;
            syaw = FL_HALF_PI;
        }
    } else if (!game_spawn_point_available(g, sel_spawn, &sx, &sy, &syaw)) {
        game_spawn_point_available(g, 0, &sx, &sy, &syaw);
    }

    const MapCell *mc = map_at(&g->map, (int)sx, (int)sy);
    float fz = map_floor_height(mc);
    map_resolve_circle_z(&g->map, &sx, &sy, 0.35f, fz);
    mc = map_at(&g->map, (int)sx, (int)sy);
    fz = map_floor_height(mc);

    pl->x = sx; pl->y = sy; pl->yaw = syaw;
    pl->pos_z = fz; pl->vel_z = 0.0f; pl->grounded = true;
    pl->stance_z = 0.60f; pl->eye_z = fz + 0.60f;
    pl->max_hp = 100.0f; pl->hp = 100.0f;
    pl->shield = (g->cfg.mode == MODE_BATTLE_ROYALE || g->cfg.mode == MODE_LAST_STAND) ? 25.0f : 0.0f;
    pl->stamina = 100.0f; pl->alive = true; pl->fire_cd = 0.20f;
    pl->grenades = 3;
    for (int i = 0; i < WEAP_COUNT; i++) {
        const WeaponDef *wd = weapon_get_def((WeaponId)i);
        pl->ammo_mag[i] = wd->mag_size;
        pl->ammo_res[i] = wd->start_reserve;
    }
    /* Apply Battlefield Class Loadout Bonuses! */
    switch (pl->pclass) {
        case CLASS_ASSAULT:
            pl->weapon = WEAP_SMG;
            pl->ammo_res[WEAP_ROCKET] = 6;
            pl->grenades = 4;
            break;
        case CLASS_MEDIC:
            pl->weapon = WEAP_RIFLE;
            pl->shield = fmaxf(pl->shield, 25.0f);
            break;
        case CLASS_SUPPORT:
            pl->weapon = WEAP_MINIGUN;
            pl->shield = fmaxf(pl->shield, 50.0f);
            break;
        case CLASS_RECON:
            pl->weapon = WEAP_RIFLE;
            pl->ammo_res[WEAP_RIFLE] = 80;
            break;
        default:
            pl->weapon = WEAP_SMG;
            break;
    }
}

void game_fire_rocket(GameState *g, Side side, bool by_player,
                      float x, float y, float z, float yaw, float pitch) {
    for (int i = 0; i < MAX_ROCKETS; i++) {
        if (!g->rockets[i].active) {
            Rocket *rk = &g->rockets[i];
            float cp = cosf(pitch), sp = sinf(pitch);
            rk->active = true; rk->by_player = by_player; rk->side = (uint8_t)side;
            rk->x = x + cosf(yaw) * 0.55f;
            rk->y = y + sinf(yaw) * 0.55f;
            rk->z = z - 0.04f;
            float rspd = by_player ? 34.0f : 22.0f;
            rk->vx = cosf(yaw) * cp * rspd;
            rk->vy = sinf(yaw) * cp * rspd;
            rk->vz = sp * rspd + (by_player ? 0.25f : 0.45f);
            rk->yaw = yaw; rk->pitch = pitch;
            rk->life = 3.5f;
            return;
        }
    }
}

void game_call_artillery(GameState *g) {
    Player *pl = &g->player;
    if (pl->squad_points < 500 || pl->callin_cd > 0.0f) {
        if (pl->squad_points < 500) game_push_feed(g, "NEED 500 SQUAD PTS FOR ARTILLERY BARRAGE [X]", fl_rgb(232, 168, 92));
        return;
    }
    pl->squad_points -= 500;
    pl->callin_cd = 6.0f;
    float rdx = cosf(pl->yaw), rdy = sinf(pl->yaw);
    float dist = 34.0f, tx = pl->x + rdx * 34.0f, ty = pl->y + rdy * 34.0f;
    map_raycast(&g->map, pl->x, pl->y, tx, ty, false, &dist, &tx, &ty, NULL);
    tx = fl_clampf(tx, 6.0f, (float)(g->map.width - 6));
    ty = fl_clampf(ty, 6.0f, (float)(g->map.height - 6));

    int spawned = 0;
    for (int i = 0; i < MAX_SHELLS && spawned < 6; i++) {
        if (!g->shells[i].active) {
            g->shells[i].active = true;
            g->shells[i].x = fl_clampf(tx + rng_range(&g->rng, -7.5f, 7.5f), 5.0f, (float)(g->map.width - 5));
            g->shells[i].y = fl_clampf(ty + rng_range(&g->rng, -7.5f, 7.5f), 5.0f, (float)(g->map.height - 5));
            g->shells[i].timer = 1.35f + (float)spawned * 0.42f;
            spawned++;
        }
    }
    audio_play_2d(&g->audio, SFX_RADIO_CALLIN, 0.92f, 1.0f, 10);
    audio_play_3d(&g->audio, SFX_SHELL_WHISTLE, tx, ty, 1.1f, 9);
    set_banner(g, "HEAVY ARTILLERY BARRAGE INBOUND!", 2.8f);
    game_push_feed(g, "RADIO: 6-SHELL ARTILLERY STRIKE ON TARGET!", fl_rgb(255, 198, 72));
}

void game_call_supply_drop(GameState *g) {
    Player *pl = &g->player;
    if (pl->squad_points < 350 || pl->callin_cd > 0.0f) {
        if (pl->squad_points < 350) game_push_feed(g, "NEED 350 SQUAD PTS FOR SUPPLY DROP [C]", fl_rgb(232, 168, 92));
        return;
    }
    for (int i = 0; i < MAX_DROPS; i++) {
        if (!g->drops[i].active) {
            pl->squad_points -= 350;
            pl->callin_cd = 4.5f;
            float dx = fl_clampf(pl->x + cosf(pl->yaw) * 6.5f, 6.0f, (float)(g->map.width - 6));
            float dy = fl_clampf(pl->y + sinf(pl->yaw) * 6.5f, 6.0f, (float)(g->map.height - 6));
            if (!map_is_walkable(&g->map, (int)dx, (int)dy)) { dx = pl->x; dy = pl->y; }
            SupplyDrop *sd = &g->drops[i];
            sd->active = true;
            sd->x = dx; sd->y = dy;
            sd->target_z = map_floor_height(map_at(&g->map, (int)dx, (int)dy));
            sd->z = sd->target_z + 16.0f;
            sd->sway_t = 0.0f;
            audio_play_2d(&g->audio, SFX_RADIO_CALLIN, 0.88f, 1.12f, 10);
            set_banner(g, "LEGENDARY SUPPLY DROP INBOUND!", 2.8f);
            game_push_feed(g, "RADIO: PARACHUTE SUPPLY CRATE DROPPING!", fl_rgb(108, 224, 255));
            return;
        }
    }
}

void game_deploy_gadget(GameState *g) {
    Player *pl = &g->player;
    if (pl->gadget_cd > 0.0f) return;

    if (pl->pclass == CLASS_ASSAULT) {
        pl->weapon = WEAP_ROCKET;
        pl->reload_t = 0.0f; pl->switch_t = 0.20f;
        audio_play_2d(&g->audio, SFX_UI_CLICK, 0.55f, 0.92f, 8);
        game_push_feed(g, "PANZERFAUST 60 READY - BLAST WALLS!", fl_rgb(255, 206, 86));
        return;
    }
    if (pl->pclass == CLASS_RECON) {
        pl->gadget_cd = 12.0f;
        int spotted = game_spot_enemies(g, 42.0f, -1.0f);
        audio_play_2d(&g->audio, SFX_SPOT_PING, 0.92f, 1.18f, 9);
        for (int k = 0; k < 14; k++) {
            float a = rng_range(&g->rng, 0.0f, FL_TAU);
            game_spawn_particle(g, PARTICLE_SPARK, pl->x, pl->y, pl->eye_z + 0.5f,
                                cosf(a) * 1.6f, sinf(a) * 1.6f, rng_range(&g->rng, 3.2f, 6.0f),
                                1.2f, fl_rgb(255, 92, 64));
        }
        char msg[64];
        snprintf(msg, sizeof(msg), "RECON FLARE: %d HOSTILES REVEALED!", spotted);
        game_push_feed(g, msg, fl_rgb(255, 138, 92));
        if (spotted > 0) game_award_score(g, spotted * 20, "RECON FLARE BONUS!");
        return;
    }

    /* MEDIC drops Field Medkit (kind=0), SUPPORT drops Ammo Crate (kind=1) */
    pl->gadget_cd = 10.0f;
    int slot = 0;
    for (int i = 0; i < MAX_GADGETS; i++) {
        if (!g->gadgets[i].active) { slot = i; break; }
    }
    GadgetCrate *gc = &g->gadgets[slot];
    float gx = pl->x + cosf(pl->yaw) * 1.2f;
    float gy = pl->y + sinf(pl->yaw) * 1.2f;
    if (!map_is_walkable(&g->map, (int)gx, (int)gy)) { gx = pl->x; gy = pl->y; }
    gc->active = true;
    gc->kind = (pl->pclass == CLASS_MEDIC) ? 0 : 1;
    gc->side = (uint8_t)g->cfg.player_side;
    gc->x = gx; gc->y = gy;
    gc->z = map_floor_height(map_at(&g->map, (int)gx, (int)gy));
    gc->life = 28.0f;
    gc->pulse_t = 0.0f;
    audio_play_2d(&g->audio, SFX_GADGET_DROP, 0.85f, 1.0f, 8);
    if (gc->kind == 0) {
        pl->hp = fminf(pl->max_hp, pl->hp + 45.0f);
        game_push_feed(g, "FIELD MEDKIT DEPLOYED - HEALING SQUAD!", fl_rgb(104, 238, 134));
    } else {
        for (int w = 0; w < WEAP_COUNT; w++) pl->ammo_res[w] = weapon_get_def((WeaponId)w)->start_reserve;
        pl->grenades = 4;
        game_push_feed(g, "AMMO CRATE DEPLOYED - FULL RESUPPLY!", fl_rgb(246, 212, 92));
    }
}

int game_spot_enemies(GameState *g, float max_range, float cone_cos) {
    Player *pl = &g->player;
    float fx = cosf(pl->yaw), fy = sinf(pl->yaw);
    bool is_br = (g->cfg.mode == MODE_BATTLE_ROYALE);
    int count = 0;
    float max_r2 = max_range * max_range;
    for (int i = 0; i < g->npcs.count; i++) {
        if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
        if (!is_br && g->npcs.side[i] == (uint8_t)g->cfg.player_side) continue;
        float dx = g->npcs.x[i] - pl->x, dy = g->npcs.y[i] - pl->y;
        float d2 = dx * dx + dy * dy;
        if (d2 > max_r2 || d2 < 0.1f) continue;
        float inv_d = 1.0f / sqrtf(d2);
        if (cone_cos > -0.99f) {
            float dot = (dx * fx + dy * fy) * inv_d;
            if (dot < cone_cos) continue;
            if (map_raycast(&g->map, pl->x, pl->y, g->npcs.x[i], g->npcs.y[i], false, NULL, NULL, NULL, NULL)) continue;
        }
        g->npcs.spotted_t[i] = 9.5f;
        count++;
    }
    return count;
}

void game_throw_grenade(GameState *g, Side side, bool by_player,
                        float x, float y, float z, float yaw, float pitch, float speed) {
    for (int i = 0; i < MAX_GRENADES; i++) {
        if (!g->grenades[i].active) {
            Grenade *gr = &g->grenades[i];
            gr->active = true; gr->side = (uint8_t)side; gr->by_player = by_player;
            gr->x = x + cosf(yaw) * 0.35f; gr->y = y + sinf(yaw) * 0.35f; gr->z = z;
            gr->vx = cosf(yaw) * speed; gr->vy = sinf(yaw) * speed;
            gr->vz = fl_clampf(2.2f + pitch * 8.5f, 0.85f, 9.2f);
            gr->fuse = by_player ? 2.25f : 2.15f; gr->spin = 0.0f;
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
            g->explosions[i].x = x; g->explosions[i].y = y; g->explosions[i].z = z;
            g->explosions[i].age = 0.0f; g->explosions[i].max_age = 0.65f; g->explosions[i].radius = radius;
            break;
        }
    }

    audio_play_3d(&g->audio, SFX_EXPLOSION, x, y, 1.38f, 10);

    float pdx = g->player.x - x, pdy = g->player.y - y;
    float pdist = sqrtf(pdx * pdx + pdy * pdy);
    if (pdist < 26.0f) {
        float shake = (1.0f - pdist / 26.0f) * 0.095f;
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
                                x + rng_range(&g->rng, -0.6f, 0.6f), y + rng_range(&g->rng, -0.6f, 0.6f), z + 0.35f,
                                cosf(ang) * 0.6f, sinf(ang) * 0.6f, rng_range(&g->rng, 0.7f, 1.6f),
                                rng_range(&g->rng, 1.4f, 2.5f), fl_rgb(44, 42, 40));
        }
    }

    float r2 = radius * radius;
    for (int i = 0; i < g->npcs.count; i++) {
        if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
        float dx = g->npcs.x[i] - x, dy = g->npcs.y[i] - y;
        float d2 = dx * dx + dy * dy;
        if (d2 < r2) {
            float dmg = max_dmg * (1.0f - sqrtf(d2) / radius);
            bool credit = by_player && (g->cfg.mode == MODE_BATTLE_ROYALE || g->npcs.side[i] != (uint8_t)g->cfg.player_side);
            npc_apply_damage(g, i, dmg, x, y, credit, false);
        }
    }

    /* Damage Boss Armored Convoy if caught in blast! */
    if (g->convoy.active) {
        float cdx = g->convoy.x - x, cdy = g->convoy.y - y;
        float cd = sqrtf(cdx * cdx + cdy * cdy);
        if (cd < radius + 1.4f) {
            g->convoy.hp -= max_dmg * (1.0f - cd / (radius + 1.6f));
            if (g->convoy.hp <= 0.0f) {
                g->convoy.active = false;
                if (by_player) {
                    game_award_score(g, 500, "ARMORED CONVOY DESTROYED! +500");
                    g->player.shield = 100.0f;
                    g->hitstop_t = 0.055f;
                }
                set_banner(g, "ARMORED PATROL CONVOY DESTROYED!", 3.0f);
                game_push_feed(g, "CONVOY KNOCKED OUT! +500 PTS + FULL SHIELD", fl_rgb(255, 214, 72));
                game_spawn_smoke(g, g->convoy.x, g->convoy.y, g->convoy.z + 0.7f, 4.4f, 16.0f);
            }
        }
    }

    if (g->player.alive && pdist < radius) {
        float mult = (g->player.vehicle_idx >= 0) ? ((g->vehicles[g->player.vehicle_idx].kind == VEH_TANK) ? 0.18f : 0.38f) : 0.65f;
        game_damage_player_ex(g, max_dmg * mult * (1.0f - pdist / radius), x, y, z + 0.3f, "EXPLOSIVE BLAST");
    }

    /* #8 Tactical Volumetric Smoke Cloud that genuinely blocks AI vision! */
    if (radius >= 4.4f) {
        game_spawn_smoke(g, x, y, z + 0.65f, fl_clampf(radius * 0.52f, 2.5f, 4.8f), 11.5f);
    }

    /* BATTLEFIELD DESTRUCTIBLE WALLS + LIVE SUNLIGHT RADIANCE + FULL BUILDING COLLAPSE! */
    Vec2 broken[48];
    int collapsed_bld = 0;
    float breach_r = (radius >= 7.0f) ? (radius * 0.72f) : (radius * 0.56f);
    int n_broken = map_blast_radius(&g->map, x, y, breach_r, broken, 48, &collapsed_bld);
    if (n_broken > 0) {
        g->map_rev++;
        audio_play_3d(&g->audio, SFX_WALL_CRUMBLE, x, y, 1.20f, 9);
        int db_lim = (n_broken > 28) ? 28 : n_broken;
        for (int b = 0; b < db_lim; b++) {
            /* #4 Bouncing Textured Masonry Brick Chunks! */
            for (int k = 0; k < 2; k++) {
                float a = rng_range(&g->rng, 0.0f, FL_TAU);
                float sp = rng_range(&g->rng, 1.8f, 6.2f);
                game_spawn_debris(g, (k == 0) ? TEX_KAUNAS_BRICK : TEX_SCORCH_RUBBLE,
                                  broken[b].x, broken[b].y, z + rng_range(&g->rng, 0.3f, 1.9f),
                                  cosf(a) * sp, sinf(a) * sp, rng_range(&g->rng, 2.0f, 6.4f),
                                  rng_range(&g->rng, 0.11f, 0.22f));
            }
            for (int k = 0; k < 3; k++) {
                float a = rng_range(&g->rng, 0.0f, FL_TAU);
                float sp = rng_range(&g->rng, 1.0f, 4.2f);
                game_spawn_particle(g, PARTICLE_DUST, broken[b].x, broken[b].y, z + rng_range(&g->rng, 0.2f, 1.4f),
                                    cosf(a) * sp, sinf(a) * sp, rng_range(&g->rng, 1.6f, 4.6f),
                                    rng_range(&g->rng, 0.6f, 1.25f), fl_rgb(154, 92, 72));
            }
        }
        if (collapsed_bld > 0) {
            /* #3 FULL STRUCTURAL BUILDING COLLAPSE AVALANCHE! */
            g->player.cam_shake = fmaxf(g->player.cam_shake, 0.12f);
            game_spawn_smoke(g, x, y, z + 1.4f, 5.2f, 15.0f);
            set_banner(g, "BUILDING COLLAPSED!", 2.8f);
            game_push_feed(g, "STRUCTURAL COLLAPSE! BUILDING DEMOLISHED!", fl_rgb(255, 198, 76));
            if (by_player) game_award_score(g, 200, "BUILDING COLLAPSED! +200");
            /* Crush any enemy soldiers trapped inside the collapsing building! */
            for (int i = 0; i < g->npcs.count; i++) {
                if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
                const MapCell *nc = map_at(&g->map, (int)g->npcs.x[i], (int)g->npcs.y[i]);
                if (nc->bld_id == (uint8_t)collapsed_bld) {
                    npc_apply_damage(g, i, 350.0f, x, y, by_player, false);
                }
            }
        } else if (by_player) {
            g->player.walls_breached += n_broken;
            game_award_score(g, 40 * n_broken, "WALL BREACHED! +40");
        }
    }

    int bx0 = fl_clampi((int)floorf(x - radius * 0.55f), 4, g->map.width - 5);
    int bx1 = fl_clampi((int)ceilf(x + radius * 0.55f),  4, g->map.width - 5);
    int by0 = fl_clampi((int)floorf(y - radius * 0.55f), 4, g->map.height - 5);
    int by1 = fl_clampi((int)ceilf(y + radius * 0.55f),  4, g->map.height - 5);
    for (int ty = by0; ty <= by1; ty++) {
        for (int tx = bx0; tx <= bx1; tx++) {
            MapCell *mc = &g->map.cells[ty * MAP_W + tx];
            if (mc->flags & CELL_FLAG_WATER) continue;
            float ddx = ((float)tx + 0.5f) - x, ddy = ((float)ty + 0.5f) - y;
            if (mc->kind == CELL_OPEN && ddx * ddx + ddy * ddy < radius * radius * 0.25f) {
                mc->floor_tex = TEX_DIRT_CRATER;
            }
        }
    }

    for (int i = 0; i < g->map.prop_count; i++) {
        MapProp *pr = &g->map.props[i];
        if (pr->kind != PROP_BARREL) continue;
        float dx = pr->x - x, dy = pr->y - y;
        if (dx * dx + dy * dy < r2 * 0.85f) {
            pr->kind = PROP_SMOKE_FIRE;
            game_trigger_explosion(g, pr->x, pr->y, 0.35f, 4.8f, 135.0f, by_player);
        }
    }
}

static WeaponId pick_npc_weapon(Rng *rng, int equip_pct) {
    float r = rng_f01(rng);
    if (r < 0.24f + (float)equip_pct * 0.002f) return WEAP_SMG;
    if (r < 0.90f) return WEAP_RIFLE;
    return WEAP_PISTOL;
}

static void spawn_wave_for_side(GameState *g, Side side, int count, bool initial) {
    const ForceConfig *fc = (side == SIDE_ATTACKER) ? &g->cfg.attacker : &g->cfg.defender;
    int *mp_rem = (side == SIDE_ATTACKER) ? &g->attacker_manpower_rem : &g->defender_manpower_rem;
    int oc = g->map.obj_count;

    for (int i = 0; i < count; i++) {
        if (g->cfg.mode == MODE_CONQUEST && *mp_rem <= 0 && !g->cfg.benchmark_mode) break;
        Vec2 base;
        float yaw;
        uint8_t squad = (uint8_t)(i & 3);
        uint8_t obj = (uint8_t)(i % oc);

        if (g->cfg.mode == MODE_TDM) {
            float mx = (float)g->map.width * 0.5f, my = (float)g->map.height * 0.5f;
            base.x = (side == SIDE_ATTACKER) ? (mx - 36.0f + (float)(i & 3) * 5.0f) : (mx + 36.0f - (float)(i & 3) * 5.0f);
            base.y = my + rng_range(&g->rng, -18.0f, 18.0f);
            yaw = (side == SIDE_ATTACKER) ? 0.0f : FL_PI;
            obj = (uint8_t)(oc / 2);
        } else if (g->cfg.mode == MODE_LAST_STAND) {
            int mo = oc / 2;
            float ox = g->map.objectives[mo].x, oy = g->map.objectives[mo].y;
            if (side == g->cfg.player_side) {
                base.x = ox + rng_range(&g->rng, -8.0f, 8.0f);
                base.y = oy + rng_range(&g->rng, -8.0f, 8.0f);
                yaw = -FL_HALF_PI;
            } else {
                float ang = (float)i * (FL_TAU / 12.0f);
                base.x = ox + cosf(ang) * 34.0f;
                base.y = oy + sinf(ang) * 34.0f;
                yaw = atan2f(oy - base.y, ox - base.x);
            }
            obj = (uint8_t)mo;
        } else if (side == SIDE_ATTACKER) {
            if (initial && oc >= 5) {
                /* Multi-area initial attack wave advancing across ALL southern & flank lanes simultaneously! */
                int oi = i % 3;
                base.x = g->map.objectives[oi].x + rng_range(&g->rng, -14.0f, 14.0f);
                base.y = fminf((float)(g->map.height - 12), g->map.objectives[oi].y + 24.0f);
            } else {
                base = g->map.attacker_spawns[i % g->map.attacker_spawn_count];
                if (initial) base.y -= 10.0f;
            }
            yaw = -FL_HALF_PI;
        } else {
            if (initial) {
                /* Garrison EVERY district objective simultaneously so combat erupts across the entire massive map! */
                int oi = i % oc;
                base.x = g->map.objectives[oi].x + rng_range(&g->rng, -10.0f, 10.0f);
                base.y = g->map.objectives[oi].y + rng_range(&g->rng, -10.0f, 10.0f);
                obj = (uint8_t)oi;
            } else {
                base = g->map.defender_spawns[i % g->map.defender_spawn_count];
                obj = (uint8_t)(oc - 1);
            }
            yaw = FL_HALF_PI;
        }

        float sx = fl_clampf(base.x + rng_range(&g->rng, -3.5f, 3.5f), 6.0f, (float)(g->map.width - 6));
        float sy = fl_clampf(base.y + rng_range(&g->rng, -3.5f, 3.5f), 6.0f, (float)(g->map.height - 6));
        /* Avoid spawning directly in canal/river water */
        for (int tries = 0; tries < 8 && !map_is_walkable(&g->map, (int)sx, (int)sy); tries++) {
            sy += (side == SIDE_ATTACKER) ? 4.0f : -4.0f;
            sy = fl_clampf(sy, 6.0f, (float)(g->map.height - 6));
        }
        const MapCell *mc = map_at(&g->map, (int)sx, (int)sy);
        map_resolve_circle_z(&g->map, &sx, &sy, 0.35f, map_floor_height(mc));
        WeaponId w = ((i % 10) == 4) ? WEAP_ROCKET : pick_npc_weapon(&g->rng, fc->equipment);
        int id = npc_spawn(&g->npcs, side, sx, sy, yaw, w, squad, obj);
        if (id >= 0) {
            g->npcs.z[id] = map_floor_height(map_at(&g->map, (int)sx, (int)sy));
            if (g->cfg.mode == MODE_CONQUEST && !g->cfg.benchmark_mode && *mp_rem > 0) (*mp_rem)--;
        }
    }
}

static void spawn_battle_royale_lobby(GameState *g) {
    bool large = (g->map.width >= 200);
    int default_bots = large ? 63 : 47;
    int bot_count = (g->cfg.npc_override > 0) ? fl_clampi(g->cfg.npc_override, 8, MAX_NPCS - 1) : default_bots;
    g->br_total_players = bot_count + 1;
    g->br_alive_count = g->br_total_players;

    float mw = (float)g->map.width, mh = (float)g->map.height;
    g->storm_cx = rng_range(&g->rng, mw * 0.32f, mw * 0.68f);
    g->storm_cy = rng_range(&g->rng, mh * 0.30f, mh * 0.68f);
    g->storm_r = mw * 0.66f;
    g->storm_target_r = 6.0f;

    for (int i = 0; i < bot_count; i++) {
        float sx = mw * 0.5f, sy = mh * 0.5f;
        for (int tries = 0; tries < 28; tries++) {
            float tx = rng_range(&g->rng, 10.0f, mw - 10.0f);
            float ty = rng_range(&g->rng, 10.0f, mh - 10.0f);
            if (!map_is_walkable(&g->map, (int)tx, (int)ty)) continue;
            float pdx = tx - g->player.x, pdy = ty - g->player.y;
            if (pdx * pdx + pdy * pdy < 18.0f * 18.0f) continue;
            sx = tx; sy = ty; break;
        }
        const MapCell *mc = map_at(&g->map, (int)sx, (int)sy);
        map_resolve_circle_z(&g->map, &sx, &sy, 0.35f, map_floor_height(mc));
        Side vis_side = (i & 1) ? SIDE_ATTACKER : SIDE_DEFENDER;
        WeaponId w = ((i % 10) == 4) ? WEAP_ROCKET : pick_npc_weapon(&g->rng, 75);
        int id = npc_spawn(&g->npcs, vis_side, sx, sy, rng_range(&g->rng, -FL_PI, FL_PI), w, (uint8_t)(i & 3), 1);
        if (id >= 0) g->npcs.z[id] = map_floor_height(map_at(&g->map, (int)sx, (int)sy));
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
    map_build(&g->map, g->cfg.map_id, g->cfg.seed, g->cfg.fortification);
    npc_pool_reset(&g->npcs);
    memset(g->particles, 0, sizeof(g->particles));
    memset(g->tracers, 0, sizeof(g->tracers));
    memset(g->grenades, 0, sizeof(g->grenades));
    memset(g->explosions, 0, sizeof(g->explosions));
    memset(g->shells, 0, sizeof(g->shells));
    memset(g->decals, 0, sizeof(g->decals));
    memset(g->helmets, 0, sizeof(g->helmets));
    memset(g->rockets, 0, sizeof(g->rockets));
    memset(g->gadgets, 0, sizeof(g->gadgets));
    memset(g->drops, 0, sizeof(g->drops));
    memset(g->planes, 0, sizeof(g->planes));
    memset(g->ragdolls, 0, sizeof(g->ragdolls));
    memset(g->debris, 0, sizeof(g->debris));
    memset(g->smokes, 0, sizeof(g->smokes));
    memset(&g->stuka, 0, sizeof(g->stuka));
    memset(&g->convoy, 0, sizeof(g->convoy));
    g->ragdoll_cursor = 0; g->debris_cursor = 0; g->smoke_cursor = 0;
    g->boss_event_t = 22.0f;
    /* Default Nighttime Warfare across ALL maps ([N] still cycles Golden Hour / Storm / Night / Dynamic!) */
    g->weather_mode = 3; g->weather_phase = 2.0f; g->rain_intensity = 0.0f; g->night_factor = 1.0f;
    g->lightning_t = 0.0f; g->lightning_cd = 6.0f; g->hitstop_t = 0.0f;
    g->dyn_light_count = 0;
    g->decal_cursor = 0; g->helmet_cursor = 0;
    g->map_rev++;
    memset(g->feed, 0, sizeof(g->feed));

    /* Launch 3 WWII overhead fighter/bomber aircraft patrolling the battle sky! */
    for (int i = 0; i < 3; i++) {
        SkyPlane *sp = &g->planes[i];
        sp->active = true;
        float ang = (i == 0) ? -0.35f : ((i == 1) ? 2.85f : 0.72f);
        sp->yaw = ang;
        sp->x = rng_range(&g->rng, 20.0f, (float)(g->map.width - 20));
        sp->y = rng_range(&g->rng, 20.0f, (float)(g->map.height - 20));
        sp->z = 11.5f + (float)i * 2.2f;
        float spd = 14.0f + (float)i * 2.5f;
        sp->vx = cosf(ang) * spd;
        sp->vy = sinf(ang) * spd;
        sp->flak_t = 1.2f + (float)i * 1.4f;
    }

    g->tick_count = 0; g->battle_time = 0.0f;
    g->reinforce_timer = 10.0f; g->arty_timer = 5.0f;
    g->battle_over = false; g->result_exported = false;

    bool large = (g->map.width >= 150);
    g->attacker_manpower_rem = g->cfg.attacker.manpower;
    g->defender_manpower_rem = g->cfg.defender.manpower;
    if (large && g->attacker_manpower_rem < 240 && g->cfg.config_path[0] == '\0') {
        g->attacker_manpower_rem = 320;
        g->defender_manpower_rem = 300;
    }
    g->attacker_org = (float)g->cfg.attacker.organisation;
    g->defender_org = (float)g->cfg.defender.organisation;
    g->attacker_casualties = 0; g->defender_casualties = 0;
    g->tdm_atk_kills = 0; g->tdm_def_kills = 0;
    g->wave_num = 1; g->wave_break_t = 0.0f;
    g->storm_r = 400.0f;

    if (g->cfg.npc_override > 0) {
        g->target_active_per_side = fl_clampi(g->cfg.npc_override / 2, 1, MAX_NPCS / 2);
        if (g->attacker_manpower_rem < g->target_active_per_side * 2) g->attacker_manpower_rem = g->target_active_per_side * 2;
        if (g->defender_manpower_rem < g->target_active_per_side * 2) g->defender_manpower_rem = g->target_active_per_side * 2;
    } else {
        g->target_active_per_side = (g->cfg.mode == MODE_TDM) ? 28 : (large ? 56 : 40);
    }

    spawn_loot_crates(g);
    spawn_vehicles(g);
    reset_player_for_spawn(g, true);

    if (g->cfg.mode == MODE_BATTLE_ROYALE) {
        spawn_battle_royale_lobby(g);
        char b[64];
        snprintf(b, sizeof(b), "BATTLE ROYALE - %d FIGHTERS", g->br_total_players);
        set_banner(g, b, 3.6f);
        game_push_feed(g, "DRIVE SCOUT JEEPS [E] & LOOT CHESTS!", fl_rgb(255, 206, 74));
        game_push_feed(g, "STAY INSIDE THE CRIMSON STORM!", fl_rgb(246, 108, 96));
    } else if (g->cfg.mode == MODE_TDM) {
        spawn_wave_for_side(g, SIDE_ATTACKER, g->target_active_per_side, true);
        spawn_wave_for_side(g, SIDE_DEFENDER, g->target_active_per_side, true);
        set_banner(g, "TEAM DEATHMATCH - FIRST TO 50", 3.4f);
        game_push_feed(g, "DRIVE JEEPS [E] & OPEN LOOT CHESTS!", fl_rgb(232, 206, 134));
    } else if (g->cfg.mode == MODE_LAST_STAND) {
        g->attacker_manpower_rem = 120; g->defender_manpower_rem = 240;
        spawn_wave_for_side(g, g->cfg.player_side, 12, true);
        Side eside = (g->cfg.player_side == SIDE_ATTACKER) ? SIDE_DEFENDER : SIDE_ATTACKER;
        spawn_wave_for_side(g, eside, 14, true);
        set_banner(g, "WAVE SURVIVAL - WAVE 1 INCOMING!", 3.5f);
        game_push_feed(g, "HOLD CENTRAL SECTOR AGAINST 5 WAVES", fl_rgb(244, 184, 96));
    } else {
        spawn_wave_for_side(g, SIDE_ATTACKER, g->target_active_per_side, true);
        spawn_wave_for_side(g, SIDE_DEFENDER, g->target_active_per_side, true);
        game_spawn_convoy(g);
        game_spawn_ace_sniper(g);
        set_banner(g, config_map_name(g->cfg.map_id), 3.6f);
        game_push_feed(g, "[E]DRIVE TANK/JEEP  [N]WEATHER  [Q]INSPECT", fl_rgb(232, 206, 134));
        game_push_feed(g, (g->map.id == MAP_FORTRESS)
                       ? "IX FORT BUNKER: CLEAR THE RED CORRIDORS & SANCTUM!"
                       : "KAUNAS MIDNIGHT: BLOW WALLS TO COLLAPSE BUILDINGS!", fl_rgb(255, 132, 98));
    }
}

void game_damage_player_ex(GameState *g, float dmg, float from_x, float from_y, float from_z, const char *killer_label) {
    Player *pl = &g->player;
    if (!pl->alive) return;

    /* Driving a Scout Jeep grants light steel hull damage mitigation! */
    if (pl->vehicle_idx >= 0) dmg *= 0.65f;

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
        if (pl->vehicle_idx >= 0 && pl->vehicle_idx < MAX_VEHICLES) {
            g->vehicles[pl->vehicle_idx].occupied = false;
            pl->vehicle_idx = -1;
        }
        audio_set_engine(&g->audio, false, 0.0f);

        pl->hp = 0.0f; pl->alive = false; pl->deaths++; pl->ever_died = true;
        pl->death_timer = 0.0f; pl->death_roll = 0.0f;
        pl->death_cam_yaw = pl->yaw; pl->death_cam_pitch = pl->pitch;
        pl->killer_x = from_x; pl->killer_y = from_y; pl->killer_z = from_z;
        float kdx = from_x - pl->x, kdy = from_y - pl->y;
        pl->killer_dist = sqrtf(kdx * kdx + kdy * kdy) * TILE_METERS;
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
    cr->opened = true; cr->beam_t = 4.2f;
    uint8_t r = cr->rarity;
    uint32_t col = game_rarity_color(r);

    audio_play_2d(&g->audio, (r >= RARITY_EPIC) ? SFX_LOOT_LEGENDARY : SFX_LOOT_OPEN, 0.95f, 1.0f, 10);

    for (int k = 0; k < 24; k++) {
        float ang = rng_range(&g->rng, 0.0f, FL_TAU);
        float spd = rng_range(&g->rng, 0.6f, 3.2f);
        game_spawn_particle(g, PARTICLE_SPARK, cr->x, cr->y, cr->z + 0.45f,
                            cosf(ang) * spd, sinf(ang) * spd, rng_range(&g->rng, 1.8f, 4.4f),
                            rng_range(&g->rng, 0.55f, 1.15f), col);
    }

    /* ALWAYS drop an exciting NEW weapon (prioritizing Chest-Exclusive Trench Shotgun & STG-44!),
       NEVER duplicating the exact gun the player is already holding! */
    WeaponId pool[4] = { WEAP_SHOTGUN, WEAP_STG44, WEAP_MINIGUN, WEAP_ROCKET };
    WeaponId cand[4];
    int ncand = 0;
    /* First prioritize still-locked chest weapons so opening chests genuinely unlocks brand-new arsenal! */
    for (int i = 0; i < 2; i++) {
        if (!pl->weapon_unlocked[pool[i]] && pool[i] != pl->weapon) cand[ncand++] = pool[i];
    }
    if (ncand == 0) {
        for (int i = 0; i < 4; i++) {
            if (pool[i] != pl->weapon) cand[ncand++] = pool[i];
        }
    }
    int pick_i = (ncand > 0) ? fl_clampi((int)(rng_f01(&g->rng) * (float)ncand), 0, ncand - 1) : 0;
    WeaponId w = (ncand > 0) ? cand[pick_i] : WEAP_SHOTGUN;
    uint8_t drop_r = (r < RARITY_RARE) ? RARITY_RARE : r;
    if (drop_r > pl->weapon_rarity[w]) pl->weapon_rarity[w] = drop_r;
    bool newly_unlocked = !pl->weapon_unlocked[w];
    pl->weapon_unlocked[w] = true;
    pl->weapon = w;
    pl->reload_t = 0.0f;
    pl->inspect_t = 0.0f;
    pl->switch_t = 0.20f;
    const WeaponDef *wd = weapon_get_def(w);
    pl->ammo_mag[w] = wd->mag_size;
    for (int i = 0; i < WEAP_COUNT; i++) {
        int cap = weapon_get_def((WeaponId)i)->start_reserve;
        if (pl->ammo_res[i] < cap) pl->ammo_res[i] = cap;
    }
    pl->ammo_res[WEAP_ROCKET] += 2;
    pl->grenades = 4;

    float shield_add = (r == RARITY_LEGENDARY) ? 100.0f : (r == RARITY_EPIC ? 75.0f : (r == RARITY_RARE ? 50.0f : 35.0f));
    pl->shield = fminf(100.0f, pl->shield + shield_add);
    pl->hp = fminf(pl->max_hp, pl->hp + ((r >= RARITY_EPIC) ? 60.0f : 35.0f));
    bool got_stim = (r >= RARITY_EPIC);
    if (got_stim) pl->speed_boost_t = 12.0f;

    const char *wname = weapon_name_for_side(w, g->cfg.player_side);
    pl->loot_anim_t = 3.4f; pl->loot_rarity = drop_r;
    snprintf(pl->loot_title, sizeof(pl->loot_title), "%s %s",
             newly_unlocked ? "NEW!" : game_rarity_name(drop_r), wname);
    snprintf(pl->loot_sub, sizeof(pl->loot_sub), "+%.0f SHIELD  %s  +2 ROCKETS",
             shield_add, got_stim ? "SPEED STIM 12S" : "FULL AMMO");

    char msg[64];
    snprintf(msg, sizeof(msg), "%s CHEST: UNLOCKED %s!", game_rarity_name(drop_r), wname);
    game_push_feed(g, msg, col);
    game_award_score(g, 75 + (int)r * 50, msg);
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

    pl->inspect_t = 0.0f;
    pl->ammo_mag[pl->weapon]--;
    pl->shots_fired++;
    pl->fire_cd = wd->fire_interval;
    pl->flash_t = (pl->weapon == WEAP_MINIGUN) ? 0.045f : ((pl->weapon == WEAP_SHOTGUN) ? 0.11f : 0.078f);
    pl->recoil_pitch = fl_clampf(pl->recoil_pitch + wd->recoil_kick * 1.18f, 0.0f, 0.18f);
    pl->cam_shake = fmaxf(pl->cam_shake, (pl->weapon == WEAP_SHOTGUN) ? 0.026f : ((pl->weapon == WEAP_RIFLE) ? 0.015f : 0.008f));
    if (pl->weapon == WEAP_MINIGUN) pl->minigun_spin_vel = 30.0f;
    if ((pl->weapon == WEAP_RIFLE || pl->weapon == WEAP_SHOTGUN) && pl->ammo_mag[pl->weapon] > 0) pl->bolt_sfx_t = 0.24f;

    float rx_s = -sinf(pl->yaw), ry_s = cosf(pl->yaw);
    game_spawn_particle(g, PARTICLE_SPARK,
                        pl->x + cosf(pl->yaw) * 0.35f + rx_s * 0.16f,
                        pl->y + sinf(pl->yaw) * 0.35f + ry_s * 0.16f,
                        pl->eye_z - 0.10f,
                        rx_s * rng_range(&g->rng, 1.1f, 1.8f), ry_s * rng_range(&g->rng, 1.1f, 1.8f),
                        rng_range(&g->rng, 0.8f, 1.4f), 0.45f, fl_rgb(232, 198, 92));

    const MapCell *mc = map_at(&g->map, (int)pl->x, (int)pl->y);
    float sfx_gain = (mc->flags & CELL_FLAG_INDOOR) ? 1.08f : 0.94f;
    audio_play_2d(&g->audio, (SfxId)wd->sfx_id, sfx_gain, rng_range(&g->rng, 0.95f, 1.05f), 10);

    /* WEAP_ROCKET: Fires physical 3D Panzerfaust 60 warhead that destroys building walls! */
    if (pl->weapon == WEAP_ROCKET) {
        game_fire_rocket(g, g->cfg.player_side, true, pl->x, pl->y, pl->eye_z, pl->yaw, pl->pitch);
        pl->cam_shake = fmaxf(pl->cam_shake, 0.045f);
        for (int k = 0; k < 10; k++) {
            game_spawn_particle(g, PARTICLE_SMOKE,
                                pl->x - cosf(pl->yaw) * 0.45f, pl->y - sinf(pl->yaw) * 0.45f, pl->eye_z - 0.05f,
                                rng_range(&g->rng, -1.2f, 1.2f), rng_range(&g->rng, -1.2f, 1.2f),
                                rng_range(&g->rng, 0.3f, 1.2f), 0.75f, fl_rgb(168, 162, 152));
        }
        return;
    }

    float spread = (pl->aiming ? wd->spread_ads : wd->spread_hip) * spread_mult;
    if (pl->pclass == CLASS_RECON && pl->weapon == WEAP_RIFLE && pl->aiming) spread *= 0.25f;
    if (pl->crouching) spread *= 0.65f;
    if (pl->sprinting) spread *= 1.55f;

    int pellets = (pl->weapon == WEAP_SHOTGUN) ? 8 : 1;
    bool any_hit_sound = false;
    uint32_t tcol = (rar >= RARITY_LEGENDARY) ? fl_rgb(255, 214, 72) :
                    (rar == RARITY_EPIC ? fl_rgb(220, 146, 255) : fl_rgb(255, 226, 134));

    for (int pel = 0; pel < pellets; pel++) {
        float ang = pl->yaw + rng_range(&g->rng, -spread, spread);
        float rdx = cosf(ang), rdy = sinf(ang);

        float wall_dist = wd->range;
        float wx = pl->x + rdx * wd->range, wy = pl->y + rdy * wd->range;
        uint8_t hit_kind = CELL_OPEN;
        bool hit_wall = map_raycast(&g->map, pl->x, pl->y, wx, wy, true, &wall_dist, &wx, &wy, &hit_kind);

        int hit_barrel = -1;
        float barrel_dist = wall_dist;
        for (int bi = 0; bi < g->map.prop_count; bi++) {
            if (g->map.props[bi].kind != PROP_BARREL) continue;
            float vx = g->map.props[bi].x - pl->x, vy = g->map.props[bi].y - pl->y;
            float t = vx * rdx + vy * rdy;
            if (t > 0.25f && t < barrel_dist) {
                float perp2 = (vx * vx + vy * vy) - t * t;
                if (perp2 < 0.32f * 0.32f) { barrel_dist = t; hit_barrel = bi; }
            }
        }

        float npc_dist = barrel_dist;
        bool headshot = false;
        Side ignore_side = (g->cfg.mode == MODE_BATTLE_ROYALE) ? (Side)-1 : g->cfg.player_side;
        int hit_npc = npc_raycast_hit(&g->npcs, pl->x, pl->y, rdx, rdy, barrel_dist,
                                      ignore_side, -1, &npc_dist, &headshot, pl->pitch);

        float end_x = wx, end_y = wy;
        if (hit_npc >= 0) {
            end_x = pl->x + rdx * npc_dist; end_y = pl->y + rdy * npc_dist;
            if (pel == 0 || !any_hit_sound) pl->shots_hit++;
            pl->hit_marker_t = 0.16f;
            float hs_mult = (pl->pclass == CLASS_RECON && pl->weapon == WEAP_RIFLE) ? 2.55f : 1.95f;
            float dmg = (headshot ? wd->damage * hs_mult : wd->damage) * dmg_mult;
            npc_apply_damage(g, hit_npc, dmg, pl->x, pl->y, true, headshot);
            if (!any_hit_sound && g->npcs.state[hit_npc] != AI_DEAD && !headshot) {
                audio_play_2d(&g->audio, SFX_HIT_CONFIRM, 0.45f, 1.0f, 7);
                any_hit_sound = true;
            }
        } else if (hit_barrel >= 0) {
            MapProp *bp = &g->map.props[hit_barrel];
            end_x = bp->x; end_y = bp->y;
            pl->shots_hit++; pl->hit_marker_t = 0.22f;
            bp->kind = PROP_SMOKE_FIRE;
            game_push_feed(g, "FUEL DRUM DETONATED!", fl_rgb(255, 186, 74));
            game_trigger_explosion(g, bp->x, bp->y, 0.35f, 5.2f, 145.0f, true);
        } else if (hit_wall) {
            if (pel == 0) audio_play_3d(&g->audio, SFX_IMPACT, end_x, end_y, 0.55f, 4);
            float hz = fl_clampf(pl->eye_z + tanf(pl->pitch) * wall_dist + (pellets > 1 ? rng_range(&g->rng, -0.18f, 0.18f) : 0.0f), 0.14f, 2.6f);
            if (pel < 3) {
                float fx_d = end_x - floorf(end_x), fy_d = end_y - floorf(end_y);
                float dx_e = fminf(fx_d, 1.0f - fx_d), dy_e = fminf(fy_d, 1.0f - fy_d);
                float dnx = 0.0f, dny = 0.0f;
                if (dx_e < dy_e) dnx = (rdx > 0.0f) ? -1.0f : 1.0f;
                else             dny = (rdy > 0.0f) ? -1.0f : 1.0f;
                BulletDecal *dc = &g->decals[g->decal_cursor];
                g->decal_cursor = (g->decal_cursor + 1) % MAX_DECALS;
                dc->active = 1; dc->x = end_x + dnx * 0.016f; dc->y = end_y + dny * 0.016f; dc->z = hz; dc->nx = dnx; dc->ny = dny;
            }
            int spk = (pellets > 1) ? 2 : 5;
            for (int k = 0; k < spk; k++) {
                game_spawn_particle(g, (k == 0) ? PARTICLE_SPARK : PARTICLE_DUST,
                                    end_x - rdx * 0.08f, end_y - rdy * 0.08f, hz,
                                    rng_range(&g->rng, -1.8f, 1.8f), rng_range(&g->rng, -1.8f, 1.8f),
                                    rng_range(&g->rng, 0.4f, 2.0f), 0.34f,
                                    (k == 0) ? fl_rgb(255, 224, 124) : fl_rgb(168, 158, 144));
            }
        }

        if (pel < 4) {
            game_spawn_tracer(g, pl->x + rdx * 0.35f + (-rdy) * 0.06f,
                                 pl->y + rdy * 0.35f + ( rdx) * 0.06f,
                                 pl->eye_z - 0.06f,
                                 end_x, end_y, fl_clampf(pl->eye_z + pl->pitch * 3.0f, 0.2f, 2.2f), tcol);
        }
    }
}

/* ============================================================================
   ROCK-SOLID MOTORIZED WWII SCOUT JEEP DRIVING PHYSICS (ZERO SNAG, ZERO BUGS!)
   ============================================================================ */
static void update_player_driving(GameState *g, const PlatformInput *in, float dt) {
    Player *pl = &g->player;
    Vehicle *v = &g->vehicles[pl->vehicle_idx];
    bool is_tank = (v->kind == VEH_TANK);

    if (v->mg_cd > 0.0f)      v->mg_cd -= dt;
    if (v->mg_flash_t > 0.0f) v->mg_flash_t -= dt;
    if (v->cannon_cd > 0.0f)  v->cannon_cd -= dt;

    /* Exit Vehicle cleanly onto a guaranteed walkable tile beside hull (E)! */
    if (in->keys_pressed[KEY_E]) {
        const float exit_angs[8] = {
            -FL_HALF_PI, FL_HALF_PI, -2.35f, 2.35f, FL_PI, -0.78f, 0.78f, 0.0f
        };
        float ex = v->x, ey = v->y;
        float exit_r = is_tank ? 1.85f : 1.45f;
        for (int k = 0; k < 8; k++) {
            float a = v->yaw + exit_angs[k];
            float tx = v->x + cosf(a) * exit_r;
            float ty = v->y + sinf(a) * exit_r;
            if (map_is_walkable(&g->map, (int)tx, (int)ty)) {
                float tfh = map_floor_height(map_at(&g->map, (int)tx, (int)ty));
                if (fabsf(tfh - v->z) <= 0.45f) { ex = tx; ey = ty; break; }
            }
        }
        const MapCell *emc = map_at(&g->map, (int)ex, (int)ey);
        float efz = map_floor_height(emc);
        map_resolve_circle_z(&g->map, &ex, &ey, 0.32f, efz);
        pl->x = ex; pl->y = ey; pl->pos_z = efz; pl->eye_z = efz + 0.60f;
        pl->vx = 0.0f; pl->vy = 0.0f; pl->grounded = true;
        pl->yaw = is_tank ? v->turret_yaw : fl_wrap_angle(v->yaw + pl->veh_look_yaw);
        pl->veh_look_yaw = 0.0f;
        pl->vehicle_idx = -1;
        v->occupied = false;
        audio_set_engine(&g->audio, false, 0.0f);
        audio_play_2d(&g->audio, SFX_UI_CLICK, 0.65f, 0.85f, 8);
        game_push_feed(g, is_tank ? "EXITED HEAVY TANK" : "EXITED SCOUT JEEP", fl_rgb(186, 214, 174));
        return;
    }

    float max_fwd = is_tank ? 5.6f : 8.8f;
    float max_rev = is_tank ? -3.2f : -4.5f;
    float acc     = is_tank ? 6.2f : 10.5f;

    float throttle = 0.0f;
    if (in->keys[KEY_W]) throttle += 1.0f;
    if (in->keys[KEY_S]) throttle -= 1.0f;

    if (in->keys[KEY_SPACE]) {
        if (v->speed > 0.0f) v->speed = fmaxf(0.0f, v->speed - 26.0f * dt);
        else                 v->speed = fminf(0.0f, v->speed + 26.0f * dt);
    } else if (throttle > 0.1f) {
        if (v->speed < 0.0f) v->speed += 18.0f * dt;
        else                 v->speed = fminf(max_fwd, v->speed + acc * dt);
    } else if (throttle < -0.1f) {
        if (v->speed > 0.0f) v->speed -= 18.0f * dt;
        else                 v->speed = fmaxf(max_rev, v->speed - acc * 0.8f * dt);
    } else {
        if (v->speed > 0.0f) v->speed = fmaxf(0.0f, v->speed - 4.8f * dt);
        else                 v->speed = fminf(0.0f, v->speed + 4.8f * dt);
    }

    float steer = 0.0f;
    if (in->keys[KEY_D] || in->keys[KEY_RIGHT]) steer += 1.0f;
    if (in->keys[KEY_A] || in->keys[KEY_LEFT])  steer -= 1.0f;
    v->steer_vis = fl_lerpf(v->steer_vis, steer * 0.58f, fminf(1.0f, dt * 11.0f));

    if (fabsf(steer) > 0.01f) {
        float dir_sign = (v->speed < -0.25f) ? -1.0f : 1.0f;
        float speed_fac = is_tank ? 1.0f : (0.45f + 0.55f * fminf(1.0f, fabsf(v->speed) / 3.2f));
        float turn_rate = is_tank ? 1.28f : 2.05f;
        v->yaw = fl_wrap_angle(v->yaw + steer * turn_rate * speed_fac * dir_sign * dt);
    }

    float fwd_x = cosf(v->yaw), fwd_y = sinf(v->yaw);
    float right_x = -fwd_y, right_y = fwd_x;
    float old_x = v->x, old_y = v->y;
    float nx = old_x + fwd_x * v->speed * dt;
    float ny = old_y + fwd_y * v->speed * dt;

    /* Heavy Tank crushes sandbags & wooden barricades cleanly! */
    if (is_tank && fabsf(v->speed) > 1.2f) {
        int tx = (int)floorf(nx + fwd_x * 0.9f), ty = (int)floorf(ny + fwd_y * 0.9f);
        if (map_in_world(&g->map, tx, ty)) {
            MapCell *mc = &g->map.cells[ty * MAP_W + tx];
            if (mc->kind == CELL_LOW_COVER && (mc->flags & CELL_FLAG_DESTRUCTIBLE)) {
                mc->kind = CELL_OPEN; mc->height_q = 0; mc->floor_tex = TEX_SCORCH_RUBBLE;
                g->map_rev++;
                audio_play_2d(&g->audio, SFX_WALL_CRUMBLE, 0.7f, 1.15f, 7);
            }
        }
    }

    float col_r = is_tank ? 0.92f : 0.68f;
    bool bumped = map_resolve_circle_z(&g->map, &nx, &ny, col_r, v->z + 0.06f);
    v->x = nx; v->y = ny;

    if (bumped && dt > 0.0001f) {
        float adx = nx - old_x, ady = ny - old_y;
        float proj_spd = (adx * fwd_x + ady * fwd_y) / dt;
        if (fabsf(v->speed - proj_spd) > 6.5f) {
            audio_play_2d(&g->audio, SFX_VEHICLE_IMPACT, 0.55f, 1.05f, 6);
            pl->cam_shake = fmaxf(pl->cam_shake, 0.018f);
        }
        v->speed = fl_lerpf(v->speed, proj_spd, 0.55f);
    }

    const MapCell *under = map_at(&g->map, (int)floorf(v->x), (int)floorf(v->y));
    v->z = fl_lerpf(v->z, map_floor_height(under), fminf(1.0f, dt * 18.0f));
    v->wheel_spin += v->speed * dt * 3.8f;

    /* #8 Stamp Persistent Twin Tire & Tank Tread Tracks into the city streets! */
    if (fabsf(v->speed) > 1.2f && (g->tick_count & 3u) == 0u) {
        float tr_w = is_tank ? 0.72f : 0.45f;
        uint8_t amt = is_tank ? 24 : 12;
        map_stamp_track(&g->map, v->x + right_x * tr_w, v->y + right_y * tr_w, amt);
        map_stamp_track(&g->map, v->x - right_x * tr_w, v->y - right_y * tr_w, amt);
    }

    if (fabsf(v->speed) > 4.2f && (g->tick_count & 3u) == 0u) {
        game_spawn_particle(g, PARTICLE_DUST,
                            v->x - fwd_x * 0.95f + rng_range(&g->rng, -0.35f, 0.35f),
                            v->y - fwd_y * 0.95f + rng_range(&g->rng, -0.35f, 0.35f),
                            v->z + 0.08f,
                            rng_range(&g->rng, -0.6f, 0.6f), rng_range(&g->rng, -0.6f, 0.6f),
                            rng_range(&g->rng, 0.4f, 1.2f), 0.55f, fl_rgb(168, 152, 126));
    }

    float sens = 0.0022f * g->settings.mouse_sensitivity;
    if (is_tank) {
        /* Independent 360-deg Rotating Heavy Tank Turret! */
        v->turret_yaw = fl_wrap_angle(v->turret_yaw + in->mouse_dx * sens * 0.85f);
        pl->veh_look_yaw = fl_wrap_angle(v->turret_yaw - v->yaw);
    } else {
        if (fabsf(in->mouse_dx) > 0.01f) {
            pl->veh_look_yaw = fl_clampf(pl->veh_look_yaw + in->mouse_dx * sens, -1.15f, 1.15f);
        } else if (fabsf(v->speed) > 3.5f) {
            pl->veh_look_yaw = fl_lerpf(pl->veh_look_yaw, 0.0f, fminf(1.0f, dt * 1.8f));
        }
    }
    float dy_sign = g->settings.invert_y ? 1.0f : -1.0f;
    pl->pitch = fl_clampf(pl->pitch + in->mouse_dy * sens * 0.80f * dy_sign, -0.26f, 0.36f);

    pl->x = v->x; pl->y = v->y; pl->pos_z = v->z;
    pl->eye_z = v->z + (is_tank ? 1.08f : 0.80f);
    pl->yaw = is_tank ? v->turret_yaw : fl_wrap_angle(v->yaw + pl->veh_look_yaw);
    pl->vx = fwd_x * v->speed; pl->vy = fwd_y * v->speed;
    pl->grounded = true; pl->crouching = false; pl->sprinting = false; pl->aiming = false;
    pl->bob_amp = fl_clampf(fabsf(v->speed) / max_fwd, 0.0f, 0.28f);
    pl->bob_phase += dt * (4.0f + fabsf(v->speed) * 1.6f);

    audio_set_engine(&g->audio, true, fabsf(v->speed) / max_fwd);

    if (in->keys_pressed[KEY_Q]) {
        audio_play_2d(&g->audio, SFX_VEHICLE_HORN, 0.78f, is_tank ? 0.65f : 1.0f, 9);
    }

    /* HEAVY TANK 88mm HIGH-EXPLOSIVE CANNON (LMB)! */
    if (is_tank && (in->mouse_left_pressed || in->mouse_left) && v->cannon_cd <= 0.0f) {
        v->cannon_cd = 2.15f;
        v->mg_flash_t = 0.14f;
        pl->shots_fired++;
        pl->cam_shake = fmaxf(pl->cam_shake, 0.075f);
        audio_play_2d(&g->audio, SFX_TANK_CANNON, 1.15f, rng_range(&g->rng, 0.96f, 1.04f), 10);
        float c_yaw = v->turret_yaw;
        for (int i = 0; i < MAX_ROCKETS; i++) {
            if (!g->rockets[i].active) {
                Rocket *rk = &g->rockets[i];
                float cp = cosf(pl->pitch), sp = sinf(pl->pitch);
                rk->active = true; rk->by_player = true; rk->side = (uint8_t)g->cfg.player_side;
                rk->x = v->x + cosf(c_yaw) * 1.55f;
                rk->y = v->y + sinf(c_yaw) * 1.55f;
                rk->z = v->z + 0.95f;
                rk->vx = cosf(c_yaw) * cp * 42.0f;
                rk->vy = sinf(c_yaw) * cp * 42.0f;
                rk->vz = sp * 42.0f + 0.15f;
                rk->yaw = c_yaw; rk->pitch = pl->pitch;
                rk->life = 4.0f;
                break;
            }
        }
        game_spawn_smoke(g, v->x + cosf(c_yaw) * 1.8f, v->y + sinf(c_yaw) * 1.8f, v->z + 0.9f, 2.2f, 3.2f);
    }

    /* Coaxial .30 MG (Tank: RMB/F; Jeep: LMB/F) */
    bool fire_mg = is_tank ? (in->mouse_right || in->keys[KEY_F]) : (in->mouse_left || in->keys[KEY_F]);
    if (fire_mg && v->mg_cd <= 0.0f) {
        v->mg_cd = 0.105f;
        v->mg_flash_t = 0.055f;
        pl->shots_fired++;
        audio_play_2d(&g->audio, SFX_SMG, 0.88f, rng_range(&g->rng, 0.86f, 0.94f), 9);

        float m_yaw = is_tank ? v->turret_yaw : v->yaw;
        float ang = m_yaw + rng_range(&g->rng, -0.022f, 0.022f);
        float rdx = cosf(ang), rdy = sinf(ang);
        float mx = v->x + cosf(m_yaw) * (is_tank ? 1.35f : 0.95f);
        float my = v->y + sinf(m_yaw) * (is_tank ? 1.35f : 0.95f);
        float wall_d = 46.0f, wx = mx + rdx * 46.0f, wy = my + rdy * 46.0f;
        map_raycast(&g->map, mx, my, wx, wy, true, &wall_d, &wx, &wy, NULL);

        Side ignore_side = (g->cfg.mode == MODE_BATTLE_ROYALE) ? (Side)-1 : g->cfg.player_side;
        float nd = wall_d; bool hs = false;
        int hit = npc_raycast_hit(&g->npcs, mx, my, rdx, rdy, wall_d, ignore_side, -1, &nd, &hs, 0.0f);
        float ex = wx, ey = wy;
        if (hit >= 0) {
            ex = mx + rdx * nd; ey = my + rdy * nd;
            pl->shots_hit++; pl->hit_marker_t = 0.16f;
            npc_apply_damage(g, hit, hs ? 78.0f : 42.0f, mx, my, true, hs);
        }
        game_spawn_tracer(g, mx, my, v->z + (is_tank ? 0.92f : 0.62f), ex, ey, v->z + 0.56f, fl_rgb(255, 224, 112));
    }

    /* Roadkill / Heavy Tank Crush! */
    float crush_spd = is_tank ? 1.8f : 3.4f;
    float crush_r   = is_tank ? 1.48f : 1.12f;
    if (fabsf(v->speed) > crush_spd) {
        bool is_br = (g->cfg.mode == MODE_BATTLE_ROYALE);
        for (int i = 0; i < g->npcs.count; i++) {
            if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
            if (!is_br && g->npcs.side[i] == (uint8_t)g->cfg.player_side) continue;
            float dx = g->npcs.x[i] - v->x, dy = g->npcs.y[i] - v->y;
            if (dx * dx + dy * dy < crush_r * crush_r) {
                npc_apply_damage(g, i, is_tank ? 380.0f : 180.0f, v->x, v->y, true, false);
                audio_play_2d(&g->audio, SFX_VEHICLE_IMPACT, 0.92f, 1.0f, 10);
                game_award_score(g, 125, is_tank ? "TANK CRUSH! +125" : "ROADKILL! +125");
                pl->cam_shake = fmaxf(pl->cam_shake, 0.025f);
            }
        }
    }
}

static void update_player(GameState *g, const PlatformInput *in, float dt) {
    Player *pl = &g->player;

    if (!pl->alive) {
        audio_set_engine(&g->audio, false, 0.0f);
        pl->death_timer += dt;
        pl->eye_z = fl_lerpf(pl->eye_z, pl->pos_z + 0.14f, fminf(1.0f, dt * 4.5f));
        pl->death_roll = fl_lerpf(pl->death_roll, 0.34f, fminf(1.0f, dt * 4.2f));
        pl->death_cam_pitch = fl_lerpf(pl->death_cam_pitch, 0.14f, fminf(1.0f, dt * 2.4f));
        float kdx = pl->killer_x - pl->x, kdy = pl->killer_y - pl->y;
        if (kdx * kdx + kdy * kdy > 0.25f) {
            float want_yaw = atan2f(kdy, kdx);
            pl->death_cam_yaw = fl_wrap_angle(pl->death_cam_yaw + fl_wrap_angle(want_yaw - pl->death_cam_yaw) * fminf(1.0f, dt * 2.8f));
        }
        pl->hurt_flash = fmaxf(0.22f, pl->hurt_flash - dt * 0.45f);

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
        if (in->keys_pressed[KEY_5]) pl->selected_spawn = 4;
        if (in->keys_pressed[KEY_V]) { g->screen = SCREEN_DEPLOY; return; }
        if (pl->death_timer > 1.2f && (in->keys_pressed[KEY_R] || in->keys_pressed[KEY_SPACE] || in->keys_pressed[KEY_ENTER])) {
            if (g->cfg.mode == MODE_CONQUEST && *mp_rem > 0) (*mp_rem)--;
            reset_player_for_spawn(g, false);
            game_push_feed(g, "REINFORCEMENT DEPLOYED", fl_rgb(176, 206, 172));
        }
        return;
    }

    /* Shared Timers */
    if (pl->fire_cd > 0.0f)       pl->fire_cd -= dt;
    if (pl->flash_t > 0.0f)       pl->flash_t -= dt;
    if (pl->switch_t > 0.0f)      pl->switch_t -= dt;
    if (pl->grenade_cd > 0.0f)    pl->grenade_cd -= dt;
    if (pl->melee_t > 0.0f)       pl->melee_t = fmaxf(0.0f, pl->melee_t - dt);
    if (pl->melee_cd > 0.0f)      pl->melee_cd -= dt;
    if (pl->gadget_cd > 0.0f)     pl->gadget_cd = fmaxf(0.0f, pl->gadget_cd - dt);
    if (pl->spot_cd > 0.0f)       pl->spot_cd = fmaxf(0.0f, pl->spot_cd - dt);
    if (pl->callin_cd > 0.0f)     pl->callin_cd = fmaxf(0.0f, pl->callin_cd - dt);
    if (pl->hurt_flash > 0.0f)    pl->hurt_flash = fmaxf(0.0f, pl->hurt_flash - dt * 1.4f);
    if (pl->hit_marker_t > 0.0f)  pl->hit_marker_t -= dt;
    if (pl->kill_marker_t > 0.0f) pl->kill_marker_t -= dt;
    if (pl->kill_popup_t > 0.0f)  pl->kill_popup_t -= dt;
    if (pl->score_popup_t > 0.0f) pl->score_popup_t -= dt;
    if (pl->loot_anim_t > 0.0f)   pl->loot_anim_t = fmaxf(0.0f, pl->loot_anim_t - dt);
    if (pl->streak_timer > 0.0f)  pl->streak_timer -= dt;
    if (pl->suppression > 0.0f)   pl->suppression = fmaxf(0.0f, pl->suppression - dt * 0.42f);
    if (pl->cam_shake > 0.0f)     pl->cam_shake = fmaxf(0.0f, pl->cam_shake - dt * 0.22f);
    if (pl->w_last_tap_t > 0.0f)  pl->w_last_tap_t = fmaxf(0.0f, pl->w_last_tap_t - dt);
    if (pl->inspect_t > 0.0f)     pl->inspect_t = fmaxf(0.0f, pl->inspect_t - dt);
    if (pl->speed_boost_t > 0.0f) pl->speed_boost_t = fmaxf(0.0f, pl->speed_boost_t - dt);

    /* Storm Ring check (applies on foot AND while driving Jeep!) */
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
        float regen = (pl->pclass == CLASS_MEDIC) ? 4.8f : 2.4f;
        pl->hp = fminf(pl->max_hp, pl->hp + dt * regen);
    }

    /* Battlefield Squad Call-Ins ([X] Artillery, [C] Supply Drop) + [N] Live Weather Cycle! */
    if (in->keys_pressed[KEY_X]) game_call_artillery(g);
    if (in->keys_pressed[KEY_C]) game_call_supply_drop(g);
    if (in->keys_pressed[KEY_N]) {
        g->weather_mode = (g->weather_mode + 1) % 4;
        const char *wn[4] = { "WEATHER: DYNAMIC LIVE CYCLE", "WEATHER: GOLDEN HOUR", "WEATHER: THUNDERSTORM", "WEATHER: BURNING NIGHT" };
        game_push_feed(g, wn[g->weather_mode], fl_rgb(138, 212, 255));
        audio_play_2d(&g->audio, SFX_UI_CLICK, 0.50f, 1.12f, 7);
    }

    /* If currently driving a Motorized WWII Scout Jeep, run clean Vehicle Physics! */
    if (pl->vehicle_idx >= 0 && pl->vehicle_idx < g->vehicle_count) {
        update_player_driving(g, in, dt);
        return;
    }

    audio_set_engine(&g->audio, false, 0.0f);

    if (pl->weapon == WEAP_MINIGUN && pl->aiming && pl->reload_t <= 0.0f) {
        pl->minigun_spin_vel = fl_lerpf(pl->minigun_spin_vel, 18.0f, fminf(1.0f, dt * 8.0f));
    } else {
        pl->minigun_spin_vel = fmaxf(0.0f, pl->minigun_spin_vel - dt * 22.0f);
    }
    pl->minigun_spin_ang += pl->minigun_spin_vel * dt;
    if (pl->bolt_sfx_t > 0.0f) {
        pl->bolt_sfx_t -= dt;
        if (pl->bolt_sfx_t <= 0.0f) audio_play_2d(&g->audio, SFX_BOLT_CYCLE, 0.55f, 1.0f, 6);
    }
    pl->recoil_pitch = fl_lerpf(pl->recoil_pitch, 0.0f, fminf(1.0f, dt * 12.0f));

    /* Mouse look */
    float sens = 0.0024f * g->settings.mouse_sensitivity * (pl->aiming ? 0.58f : 1.0f);
    pl->yaw = fl_wrap_angle(pl->yaw + in->mouse_dx * sens);
    float dy_sign = g->settings.invert_y ? 1.0f : -1.0f;
    pl->pitch = fl_clampf(pl->pitch + in->mouse_dy * sens * 0.85f * dy_sign, -0.52f, 0.52f);

    if (in->keys[KEY_LEFT])  pl->yaw = fl_wrap_angle(pl->yaw - 2.1f * dt);
    if (in->keys[KEY_RIGHT]) pl->yaw = fl_wrap_angle(pl->yaw + 2.1f * dt);

    bool was_sprinting = pl->sprinting;
    pl->crouching = in->keys[KEY_SHIFT];
    pl->aiming    = in->mouse_right && pl->reload_t <= 0.0f;

    /* Battlefield Tactical Sprint-Slide! Press Shift while sprinting forward! */
    if (in->keys_pressed[KEY_SHIFT] && was_sprinting && pl->grounded && pl->slide_t <= 0.0f && pl->stamina > 15.0f) {
        pl->slide_t = 0.48f;
        pl->slide_vx = cosf(pl->yaw) * 7.8f;
        pl->slide_vy = sinf(pl->yaw) * 7.8f;
        pl->stamina = fmaxf(0.0f, pl->stamina - 16.0f);
        audio_play_2d(&g->audio, SFX_FOOTSTEP, 0.55f, 0.72f, 5);
        for (int k = 0; k < 5; k++) {
            game_spawn_particle(g, PARTICLE_DUST, pl->x, pl->y, pl->pos_z + 0.06f,
                                rng_range(&g->rng, -1.0f, 1.0f), rng_range(&g->rng, -1.0f, 1.0f),
                                rng_range(&g->rng, 0.4f, 1.1f), 0.45f, fl_rgb(164, 152, 134));
        }
    }

    float fwd = 0.0f, str = 0.0f;
    if (in->keys[KEY_W]) fwd += 1.0f;
    if (in->keys[KEY_S]) fwd -= 1.0f;
    if (in->keys[KEY_D]) str += 1.0f;
    if (in->keys[KEY_A]) str -= 1.0f;
    float mag = sqrtf(fwd * fwd + str * str);
    if (mag > 1.0f) { fwd /= mag; str /= mag; }

    /* Double-Tap W to Sprint! (Plus Ctrl fallback) */
    if (in->keys_pressed[KEY_W]) {
        if (pl->w_last_tap_t > 0.0f) {
            pl->w_sprint_lock = true;
            pl->w_last_tap_t = 0.0f;
        } else {
            pl->w_last_tap_t = 0.34f;
        }
    }
    if (!in->keys[KEY_W] || pl->crouching || pl->aiming || pl->stamina <= 2.0f) {
        pl->w_sprint_lock = false;
    }

    bool want_sprint = (in->keys[KEY_CTRL] || pl->w_sprint_lock) && fwd > 0.2f && !pl->crouching && !pl->aiming && pl->stamina > 4.0f && pl->slide_t <= 0.0f;
    pl->sprinting = want_sprint;
    if (pl->sprinting) pl->stamina = fmaxf(0.0f, pl->stamina - dt * 20.0f);
    else               pl->stamina = fminf(100.0f, pl->stamina + dt * 18.0f);

    if (pl->slide_t > 0.0f) {
        pl->slide_t = fmaxf(0.0f, pl->slide_t - dt);
        pl->crouching = true;
        float dec = 0.45f + 0.55f * (pl->slide_t / 0.48f);
        pl->vx = pl->slide_vx * dec;
        pl->vy = pl->slide_vy * dec;
        pl->slide_roll = fl_lerpf(pl->slide_roll, 0.09f, fminf(1.0f, dt * 14.0f));
    } else {
        pl->slide_roll = fl_lerpf(pl->slide_roll, 0.0f, fminf(1.0f, dt * 12.0f));
        float max_speed = 3.70f;
        if (pl->sprinting) max_speed = 5.85f;
        else if (pl->crouching) max_speed = 2.05f;
        else if (pl->aiming) max_speed = 2.25f;
        if (pl->speed_boost_t > 0.0f) max_speed *= 1.22f;

        float cos_y = cosf(pl->yaw), sin_y = sinf(pl->yaw);
        float rx = -sin_y, ry = cos_y;
        float want_vx = (cos_y * fwd + rx * str) * max_speed;
        float want_vy = (sin_y * fwd + ry * str) * max_speed;

        float accel = (mag > 0.01f) ? 14.0f : 12.0f;
        pl->vx = fl_lerpf(pl->vx, want_vx, fminf(1.0f, accel * dt));
        pl->vy = fl_lerpf(pl->vy, want_vy, fminf(1.0f, accel * dt));
    }

    if (in->keys_pressed[KEY_SPACE] && pl->grounded && !pl->crouching && pl->stamina > 12.0f) {
        pl->vel_z = 2.75f; pl->grounded = false;
        pl->stamina = fmaxf(0.0f, pl->stamina - 10.0f);
        audio_play_2d(&g->audio, SFX_FOOTSTEP, 0.34f, 1.25f, 4);
    }
    if (!pl->grounded) { pl->vel_z -= 7.8f * dt; pl->pos_z += pl->vel_z * dt; }

    float nx = pl->x + pl->vx * dt, ny = pl->y + pl->vy * dt;
    map_resolve_circle_z(&g->map, &nx, &ny, 0.30f, pl->pos_z);
    pl->x = nx; pl->y = ny;

    const MapCell *under = map_at(&g->map, (int)floorf(pl->x), (int)floorf(pl->y));
    float floor_h = map_floor_height(under);
    if (under->kind == CELL_LOW_COVER) floor_h += map_cell_height(under);

    if (pl->grounded && floor_h > pl->pos_z && (floor_h - pl->pos_z) <= 0.45f) {
        pl->pos_z = fl_lerpf(pl->pos_z, floor_h, fminf(1.0f, dt * 20.0f));
        pl->vel_z = 0.0f;
    } else if (pl->pos_z <= floor_h + 0.01f) {
        if (!pl->grounded && pl->vel_z < -1.2f) audio_play_2d(&g->audio, SFX_FOOTSTEP, 0.40f, 0.82f, 4);
        pl->pos_z = floor_h; pl->vel_z = 0.0f; pl->grounded = true;
    } else {
        pl->grounded = false;
    }

    float target_stance = pl->crouching ? 0.33f : 0.60f;
    pl->stance_z = fl_lerpf(pl->stance_z, target_stance, fminf(1.0f, dt * 12.0f));
    pl->eye_z = pl->pos_z + pl->stance_z;

    float spd = sqrtf(pl->vx * pl->vx + pl->vy * pl->vy);
    if (spd > 0.35f) {
        pl->bob_phase += dt * spd * 3.1f;
        pl->bob_amp = fl_lerpf(pl->bob_amp, fminf(1.0f, spd / 3.8f), dt * 10.0f);
        pl->step_dist += spd * dt;
        float stride = pl->sprinting ? 1.55f : 1.35f;
        if (pl->step_dist >= stride) {
            pl->step_dist = 0.0f;
            audio_play_2d(&g->audio, SFX_FOOTSTEP, pl->crouching ? 0.16f : 0.30f, rng_range(&g->rng, 0.9f, 1.1f), 2);
        }
    } else {
        pl->bob_amp = fl_lerpf(pl->bob_amp, 0.0f, dt * 8.0f);
    }

    WeaponId want_w = pl->weapon;
    if (in->keys_pressed[KEY_1]) want_w = WEAP_RIFLE;
    if (in->keys_pressed[KEY_2]) want_w = WEAP_SMG;
    if (in->keys_pressed[KEY_3]) want_w = WEAP_PISTOL;
    if (in->keys_pressed[KEY_4]) want_w = WEAP_MINIGUN;
    if (in->keys_pressed[KEY_5]) want_w = WEAP_ROCKET;
    if (in->keys_pressed[KEY_6]) {
        if (pl->weapon_unlocked[WEAP_SHOTGUN]) want_w = WEAP_SHOTGUN;
        else game_push_feed(g, "FIND TRENCH SHOTGUN [6] IN LOOT CHESTS!", fl_rgb(244, 198, 86));
    }
    if (in->keys_pressed[KEY_7]) {
        if (pl->weapon_unlocked[WEAP_STG44]) want_w = WEAP_STG44;
        else game_push_feed(g, "FIND STG-44 RIFLE [7] IN LOOT CHESTS!", fl_rgb(244, 198, 86));
    }
    if (want_w != pl->weapon) {
        pl->weapon = want_w; pl->reload_t = 0.0f; pl->inspect_t = 0.0f; pl->switch_t = 0.26f;
        audio_play_2d(&g->audio, SFX_UI_CLICK, 0.45f, 0.9f, 6);
    }

    /* CS:GO-Style [Q] Weapon Inspect Animation ([I] kept as secondary alias)! */
    if ((in->keys_pressed[KEY_Q] || in->keys_pressed[KEY_I]) && pl->reload_t <= 0.0f && !pl->aiming) {
        pl->inspect_t = 2.60f;
        audio_play_2d(&g->audio, SFX_UI_CLICK, 0.48f, 1.18f, 6);
    }
    if (pl->aiming || pl->reload_t > 0.0f || pl->melee_t > 0.0f) pl->inspect_t = 0.0f;

    const WeaponDef *wd = weapon_get_def(pl->weapon);
    float rel_mult = 1.0f - (float)pl->weapon_rarity[pl->weapon] * 0.10f;
    if (pl->reload_t > 0.0f) {
        pl->reload_t -= dt;
        if (pl->reload_t <= 0.0f) {
            pl->reload_t = 0.0f;
            int need = wd->mag_size - pl->ammo_mag[pl->weapon];
            int take = need < pl->ammo_res[pl->weapon] ? need : pl->ammo_res[pl->weapon];
            pl->ammo_mag[pl->weapon] += take; pl->ammo_res[pl->weapon] -= take;
        }
    } else if (in->keys_pressed[KEY_R] && pl->ammo_mag[pl->weapon] < wd->mag_size && pl->ammo_res[pl->weapon] > 0) {
        pl->reload_t = wd->reload_time * rel_mult;
        audio_play_2d(&g->audio, SFX_RELOAD, 0.72f, 1.0f, 8);
    }

    /* Interact (E): 1 -> Open Loot Chest, 2 -> Enter Motorized Scout Jeep, 3 -> Resupply! */
    if (in->keys_pressed[KEY_E]) {
        int best_cr = -1;
        float best_cd2 = 3.2f * 3.2f;
        for (int i = 0; i < MAX_CRATES; i++) {
            LootCrate *cr = &g->crates[i];
            if (!cr->active || cr->opened) continue;
            float dx = cr->x - pl->x, dy = cr->y - pl->y;
            float d2 = dx * dx + dy * dy;
            if (d2 < best_cd2) { best_cd2 = d2; best_cr = i; }
        }
        int best_veh = -1;
        float best_vd2 = 3.8f * 3.8f;
        for (int i = 0; i < g->vehicle_count; i++) {
            Vehicle *v = &g->vehicles[i];
            if (!v->active || v->occupied) continue;
            float dx = v->x - pl->x, dy = v->y - pl->y;
            float d2 = dx * dx + dy * dy;
            if (d2 < best_vd2) { best_vd2 = d2; best_veh = i; }
        }

        if (best_cr >= 0 && (best_veh < 0 || best_cd2 <= best_vd2)) {
            open_loot_crate(g, &g->crates[best_cr]);
        } else if (best_veh >= 0) {
            Vehicle *v = &g->vehicles[best_veh];
            v->occupied = true;
            pl->vehicle_idx = best_veh;
            pl->veh_look_yaw = 0.0f;
            if (v->kind == VEH_TANK) v->turret_yaw = v->yaw;
            pl->reload_t = 0.0f;
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.75f, 1.1f, 8);
            audio_set_engine(&g->audio, true, 0.08f);
            game_push_feed(g, (v->kind == VEH_TANK)
                           ? "HEAVY TANK: WASD HULL | MOUSE TURRET | LMB 88MM | RMB MG | E EXIT"
                           : "SCOUT JEEP: WASD DRIVE | LMB MG | Q HORN | E EXIT", fl_rgb(138, 224, 152));
        } else {
            bool near_supply = false;
            for (int i = 0; i < g->map.prop_count; i++) {
                if (g->map.props[i].kind == PROP_CRATE) {
                    float dx = g->map.props[i].x - pl->x, dy = g->map.props[i].y - pl->y;
                    if (dx * dx + dy * dy < 3.4f * 3.4f) { near_supply = true; break; }
                }
            }
            if (g->cfg.mode == MODE_CONQUEST) {
                for (int i = 0; i < g->map.obj_count; i++) {
                    if (g->map.objectives[i].owner == g->cfg.player_side) {
                        float dx = g->map.objectives[i].x - pl->x, dy = g->map.objectives[i].y - pl->y;
                        if (dx * dx + dy * dy < g->map.objectives[i].radius * g->map.objectives[i].radius) near_supply = true;
                    }
                }
            }
            if (near_supply) {
                for (int w = 0; w < WEAP_COUNT; w++) pl->ammo_res[w] = weapon_get_def((WeaponId)w)->start_reserve;
                pl->grenades = 3; pl->hp = fminf(pl->max_hp, pl->hp + 35.0f);
                audio_play_2d(&g->audio, SFX_RELOAD, 0.7f, 1.15f, 8);
                game_push_feed(g, "RESUPPLIED AMMO, GRENADES & BANDAGES", fl_rgb(174, 214, 158));
            } else {
                game_push_feed(g, "APPROACH A SCOUT JEEP OR LOOT CHEST [E]", fl_rgb(206, 198, 168));
            }
        }
    }

    /* Aimable & Chargeable Precision Grenade Throw: HOLD [G] to charge power, AIM vertically, RELEASE to throw! */
    if (in->keys_pressed[KEY_G] && pl->grenades > 0 && pl->grenade_cd <= 0.0f && !pl->grenade_cooking) {
        pl->grenade_cooking = true;
        pl->grenade_charge = 0.25f;
        audio_play_2d(&g->audio, SFX_UI_CLICK, 0.55f, 1.35f, 7);
    }
    if (pl->grenade_cooking) {
        if (in->keys[KEY_G]) {
            pl->grenade_charge = fminf(1.0f, pl->grenade_charge + dt * 0.95f);
        } else {
            pl->grenade_cooking = false;
            pl->grenades--;
            pl->grenade_cd = 0.75f;
            float throw_spd = 5.5f + pl->grenade_charge * 15.0f; /* 5.5 (short lob) .. 20.5 (long bomb!) */
            float aim_p = pl->pitch + 0.14f + pl->grenade_charge * 0.20f;
            game_throw_grenade(g, g->cfg.player_side, true, pl->x, pl->y, pl->eye_z - 0.04f, pl->yaw, aim_p, throw_spd);
            game_push_feed(g, (pl->grenade_charge > 0.75f) ? "LONG FRAG OUT!" : "FRAG GRENADE OUT!", fl_rgb(246, 206, 114));
            pl->grenade_charge = 0.0f;
        }
    }

    if (in->keys_pressed[KEY_T] && pl->melee_cd <= 0.0f) {
        pl->melee_t = 0.24f; pl->melee_cd = 0.55f;
        audio_play_2d(&g->audio, SFX_MELEE_SWIPE, 0.85f, 1.0f, 9);
        float rdx = cosf(pl->yaw), rdy = sinf(pl->yaw);
        pl->vx += rdx * 2.8f; pl->vy += rdy * 2.8f;
        float nd = 2.2f;
        Side ignore_side = (g->cfg.mode == MODE_BATTLE_ROYALE) ? (Side)-1 : g->cfg.player_side;
        int hit_n = npc_raycast_hit(&g->npcs, pl->x, pl->y, rdx, rdy, 2.2f, ignore_side, -1, &nd, NULL, 0.0f);
        if (hit_n >= 0) { pl->hit_marker_t = 0.22f; npc_apply_damage(g, hit_n, 130.0f, pl->x, pl->y, true, false); }
    }

    /* Battlefield Auto-Spotting while Aiming (RMB) & [F] Class Gadget! */
    if (pl->aiming && pl->spot_cd <= 0.0f) {
        int nsp = game_spot_enemies(g, (pl->pclass == CLASS_RECON) ? 62.0f : 42.0f, 0.88f);
        if (nsp > 0) {
            pl->spot_cd = 2.5f;
            audio_play_2d(&g->audio, SFX_SPOT_PING, 0.65f, 1.0f, 8);
            char sm[56];
            snprintf(sm, sizeof(sm), "ENEMY SPOTTED (%d) +%d", nsp, nsp * 25);
            game_award_score(g, nsp * 25, sm);
            game_push_feed(g, sm, fl_rgb(255, 118, 86));
        }
    }
    if (in->keys_pressed[KEY_F]) {
        game_deploy_gadget(g);
    }

    bool fire_held = in->mouse_left;
    bool fire_tap  = in->mouse_left_pressed;
    if (wd->automatic ? fire_held : (fire_tap || fire_held)) player_fire_weapon(g);
}

static void update_objectives_and_battle(GameState *g, float dt) {
    if (g->cfg.mode == MODE_BATTLE_ROYALE) {
        float shrink_rate = (g->map.width >= 200) ? 0.55f : 0.34f;
        if (g->storm_r > g->storm_target_r) g->storm_r = fmaxf(g->storm_target_r, g->storm_r - shrink_rate * dt);
        int alive = g->player.alive ? 1 : 0;
        for (int i = 0; i < g->npcs.count; i++) {
            if (g->npcs.active[i] && g->npcs.state[i] != AI_DEAD) alive++;
        }
        g->br_alive_count = alive;
        if (!g->cfg.benchmark_mode && !g->battle_over && g->player.alive && alive <= 1) {
            g->player.br_placement = 1; g->battle_over = true;
            g->winner = g->cfg.player_side; g->screen = SCREEN_VICTORY;
            audio_play_2d(&g->audio, SFX_LOOT_LEGENDARY, 1.0f, 1.0f, 10);
            BattleResult res; game_build_result(g, &res);
            config_save_result_json(&res, g->cfg.result_path); g->result_exported = true;
        }
        return;
    }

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
                BattleResult res; game_build_result(g, &res);
                config_save_result_json(&res, g->cfg.result_path); g->result_exported = true;
            }
        }
        return;
    }

    if (g->cfg.mode == MODE_LAST_STAND) {
        Side eside = (g->cfg.player_side == SIDE_ATTACKER) ? SIDE_DEFENDER : SIDE_ATTACKER;
        int enemy_alive = (eside == SIDE_ATTACKER) ? g->attacker_alive : g->defender_alive;
        if (enemy_alive == 0) {
            if (g->wave_num >= 5) {
                if (!g->cfg.benchmark_mode && !g->battle_over) {
                    g->battle_over = true; g->winner = g->cfg.player_side; g->screen = SCREEN_VICTORY;
                    BattleResult res; game_build_result(g, &res);
                    config_save_result_json(&res, g->cfg.result_path); g->result_exported = true;
                }
                return;
            }
            if (g->wave_break_t <= 0.0f) {
                g->wave_break_t = 6.0f;
                char b[64];
                snprintf(b, sizeof(b), "WAVE %d CLEARED! CHESTS REFRESHED", g->wave_num);
                set_banner(g, b, 3.8f); game_push_feed(g, b, fl_rgb(138, 224, 148));
                audio_play_2d(&g->audio, SFX_OBJ_CAPTURE, 0.9f, 1.08f, 10);
                spawn_loot_crates(g); g->player.hp = g->player.max_hp; g->player.grenades = 3;
                int f_alive = (g->cfg.player_side == SIDE_ATTACKER) ? g->attacker_alive : g->defender_alive;
                if (f_alive < 10) spawn_wave_for_side(g, g->cfg.player_side, 10 - f_alive, false);
            } else {
                g->wave_break_t -= dt;
                if (g->wave_break_t <= 0.0f) {
                    g->wave_num++;
                    int wave_cnt = 12 + g->wave_num * 7;
                    spawn_wave_for_side(g, eside, wave_cnt, false);
                    char b[64];
                    snprintf(b, sizeof(b), "WAVE %d / 5 - %d HOSTILES INCOMING!", g->wave_num, wave_cnt);
                    set_banner(g, b, 3.4f); game_push_feed(g, b, fl_rgb(246, 128, 96));
                }
            }
        }
        return;
    }

    /* CONQUEST MODE (3 Objectives on Citadel, 5 Multi-Area Objectives on Massive 256x256 Maps!) */
    int oc = g->map.obj_count;
    int objs_attacker = 0;
    for (int o = 0; o < oc; o++) {
        Objective *ob = &g->map.objectives[o];
        ob->attacker_count = 0; ob->defender_count = 0;
        float r2 = ob->radius * ob->radius;

        if (g->player.alive) {
            float dx = g->player.x - ob->x, dy = g->player.y - ob->y;
            if (dx * dx + dy * dy <= r2) {
                if (g->cfg.player_side == SIDE_ATTACKER) ob->attacker_count += 2;
                else ob->defender_count += 2;
            }
        }
        for (int i = 0; i < g->npcs.count; i++) {
            if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
            float dx = g->npcs.x[i] - ob->x, dy = g->npcs.y[i] - ob->y;
            if (dx * dx + dy * dy <= r2) {
                if (g->npcs.side[i] == SIDE_ATTACKER) ob->attacker_count++;
                else ob->defender_count++;
            }
        }

        int diff = ob->attacker_count - ob->defender_count;
        if (diff != 0) {
            float cap_scale = (oc >= 5) ? 0.011f : 0.018f; /* Longer, epic tug-of-war on massive maps! */
            float rate = fl_clampf((float)diff * cap_scale, -0.11f, 0.11f);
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
            if (friendly_cap) game_award_score(g, 250, "SECTOR SECURED +250");

            for (int p = 0; p < g->map.prop_count; p++) {
                MapProp *mp = &g->map.props[p];
                if (mp->kind == PROP_FLAG_POL || mp->kind == PROP_FLAG_GER) {
                    float dx = mp->x - ob->x, dy = mp->y - ob->y;
                    if (dx * dx + dy * dy < 24.0f) {
                        mp->kind = (ob->owner == SIDE_ATTACKER) ? PROP_FLAG_GER : PROP_FLAG_POL;
                    }
                }
            }

            if (ob->owner == SIDE_ATTACKER) {
                g->defender_org = fl_clampf(g->defender_org - 8.0f, 0.0f, 100.0f);
                g->attacker_org = fl_clampf(g->attacker_org + 5.0f, 0.0f, 100.0f);
                for (int i = 0; i < g->npcs.count; i++) {
                    if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
                    if (g->npcs.side[i] == SIDE_DEFENDER) {
                        float dx = g->npcs.x[i] - ob->x, dy = g->npcs.y[i] - ob->y;
                        if (dx * dx + dy * dy < 32.0f * 32.0f) {
                            g->npcs.state[i] = AI_RETREAT; g->npcs.state_t[i] = 4.5f;
                            if (o + 1 < oc) g->npcs.target_obj[i] = (uint8_t)(o + 1);
                        }
                    }
                }
            } else {
                g->attacker_org = fl_clampf(g->attacker_org - 8.0f, 0.0f, 100.0f);
            }
        }
        if (ob->owner == SIDE_ATTACKER) objs_attacker++;
    }

    g->reinforce_timer -= dt;
    if (g->reinforce_timer <= 0.0f) {
        g->reinforce_timer = 10.0f;
        int need_atk = g->target_active_per_side - g->attacker_alive;
        int need_def = g->target_active_per_side - g->defender_alive;
        if (need_atk > 0 && g->attacker_manpower_rem > 0 && g->attacker_org > 5.0f) {
            spawn_wave_for_side(g, SIDE_ATTACKER, need_atk > 10 ? 10 : need_atk, false);
        }
        if (need_def > 0 && g->defender_manpower_rem > 0 && g->defender_org > 5.0f) {
            spawn_wave_for_side(g, SIDE_DEFENDER, need_def > 10 ? 10 : need_def, false);
        }
    }

    g->arty_timer -= dt;
    if (g->arty_timer <= 0.0f) {
        g->arty_timer = rng_range(&g->rng, 14.0f, 24.0f);
        int target_o = 0;
        for (int o = 0; o < oc; o++) { if (g->map.objectives[o].owner != SIDE_ATTACKER) { target_o = o; break; } }
        float sx = g->map.objectives[target_o].x + rng_range(&g->rng, -12.0f, 12.0f);
        float sy = g->map.objectives[target_o].y + rng_range(&g->rng, -10.0f, 10.0f);
        if (map_is_walkable(&g->map, (int)sx, (int)sy) &&
            !(map_at(&g->map, (int)sx, (int)sy)->flags & CELL_FLAG_INDOOR)) {
            for (int s = 0; s < MAX_SHELLS; s++) {
                if (!g->shells[s].active) {
                    g->shells[s].active = true; g->shells[s].x = sx; g->shells[s].y = sy; g->shells[s].timer = 0.90f;
                    audio_play_3d(&g->audio, SFX_SHELL_WHISTLE, sx, sy, 1.15f, 7);
                    break;
                }
            }
        } else {
            audio_play_2d(&g->audio, SFX_DISTANT_ARTY, rng_range(&g->rng, 0.25f, 0.50f), rng_range(&g->rng, 0.85f, 1.15f), 2);
        }
    }

    if (!g->cfg.benchmark_mode && !g->battle_over) {
        float time_lim = (oc >= 5) ? 1800.0f : 720.0f;
        bool atk_win = (objs_attacker == oc) ||
                       (g->defender_alive == 0 && g->defender_manpower_rem <= 0) ||
                       (g->defender_org <= 0.5f && g->defender_alive <= 4);
        bool def_win = (g->attacker_alive == 0 && g->attacker_manpower_rem <= 0 && !g->player.alive) ||
                       (g->attacker_org <= 0.5f && g->attacker_alive <= 4) ||
                       (g->battle_time > time_lim && objs_attacker < oc);

        if (atk_win || def_win) {
            g->battle_over = true;
            g->winner = atk_win ? SIDE_ATTACKER : SIDE_DEFENDER;
            g->screen = (g->winner == g->cfg.player_side) ? SCREEN_VICTORY : SCREEN_DEFEAT;
            BattleResult res; game_build_result(g, &res);
            config_save_result_json(&res, g->cfg.result_path); g->result_exported = true;
        }
    }
}

static void update_fx(GameState *g, float dt) {
    /* Coast unoccupied vehicles gently to a stop */
    for (int i = 0; i < g->vehicle_count; i++) {
        Vehicle *v = &g->vehicles[i];
        if (!v->active || v->occupied) continue;
        if (v->mg_flash_t > 0.0f) v->mg_flash_t = fmaxf(0.0f, v->mg_flash_t - dt);
        if (fabsf(v->speed) > 0.05f) {
            v->speed *= (1.0f - fminf(1.0f, dt * 3.5f));
            float nx = v->x + cosf(v->yaw) * v->speed * dt;
            float ny = v->y + sinf(v->yaw) * v->speed * dt;
            map_resolve_circle_z(&g->map, &nx, &ny, 0.68f, v->z + 0.06f);
            v->x = nx; v->y = ny;
            v->z = fl_lerpf(v->z, map_floor_height(map_at(&g->map, (int)nx, (int)ny)), fminf(1.0f, dt * 14.0f));
        } else {
            v->speed = 0.0f;
        }
    }

    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle *pt = &g->particles[i];
        if (!pt->active) continue;
        pt->life -= dt;
        if (pt->life <= 0.0f) { pt->active = false; continue; }
        pt->x += pt->vx * dt; pt->y += pt->vy * dt; pt->z += pt->vz * dt;
        if (pt->kind == PARTICLE_SMOKE) pt->vz += 0.35f * dt;
        else {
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

    for (int i = 0; i < MAX_CRATES; i++) {
        LootCrate *cr = &g->crates[i];
        if (!cr->active || !cr->opened) continue;
        if (cr->open_anim < 1.0f) cr->open_anim = fminf(1.0f, cr->open_anim + dt * 3.4f);
        if (cr->beam_t > 0.0f) cr->beam_t = fmaxf(0.0f, cr->beam_t - dt);
    }

    for (int i = 0; i < MAX_HELMETS; i++) {
        FlyingHelmet *fh = &g->helmets[i];
        if (!fh->active) continue;
        fh->life -= dt;
        if (fh->life <= 0.0f) { fh->active = false; continue; }
        fh->spin += dt * 13.0f; fh->vz -= 9.8f * dt;
        fh->x += fh->vx * dt; fh->y += fh->vy * dt; fh->z += fh->vz * dt;
        float floor_z = map_floor_height(map_at(&g->map, (int)fh->x, (int)fh->y));
        if (fh->z < floor_z + 0.06f) {
            fh->z = floor_z + 0.06f;
            if (fabsf(fh->vz) > 0.7f) { fh->vz = -fh->vz * 0.40f; fh->vx *= 0.65f; fh->vy *= 0.65f; }
            else { fh->vz = 0.0f; fh->vx *= 0.82f; fh->vy *= 0.82f; }
        }
    }

    g->player.grenade_warn = false;
    for (int i = 0; i < MAX_GRENADES; i++) {
        Grenade *gr = &g->grenades[i];
        if (!gr->active) continue;
        gr->fuse -= dt; gr->spin += dt * 11.0f; gr->vz -= 9.2f * dt;
        float nx = gr->x + gr->vx * dt, ny = gr->y + gr->vy * dt;
        if (!map_is_walkable(&g->map, (int)floorf(nx), (int)floorf(gr->y))) {
            gr->vx = -gr->vx * 0.48f; audio_play_3d(&g->audio, SFX_GRENADE_BOUNCE, gr->x, gr->y, 0.55f, 4);
        } else gr->x = nx;
        if (!map_is_walkable(&g->map, (int)floorf(gr->x), (int)floorf(ny))) {
            gr->vy = -gr->vy * 0.48f; audio_play_3d(&g->audio, SFX_GRENADE_BOUNCE, gr->x, gr->y, 0.55f, 4);
        } else gr->y = ny;
        gr->z += gr->vz * dt;
        float gz_floor = map_floor_height(map_at(&g->map, (int)gr->x, (int)gr->y));
        if (gr->z < gz_floor + 0.06f) {
            gr->z = gz_floor + 0.06f;
            if (fabsf(gr->vz) > 0.8f) { gr->vz = -gr->vz * 0.42f; audio_play_3d(&g->audio, SFX_GRENADE_BOUNCE, gr->x, gr->y, 0.50f, 4); }
            else gr->vz = 0.0f;
            gr->vx *= 0.82f; gr->vy *= 0.82f;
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
        if (g->explosions[i].age >= g->explosions[i].max_age) g->explosions[i].active = false;
    }

    for (int i = 0; i < MAX_SHELLS; i++) {
        if (!g->shells[i].active) continue;
        g->shells[i].timer -= dt;
        if (g->shells[i].timer <= 0.0f) {
            g->shells[i].active = false;
            float sz = map_floor_height(map_at(&g->map, (int)g->shells[i].x, (int)g->shells[i].y));
            game_trigger_explosion(g, g->shells[i].x, g->shells[i].y, sz + 0.25f, 6.2f, 165.0f, true);
        }
    }

    /* Update 3D Panzerfaust Rockets (smoke trail + impact detonation + wall destruction!) */
    for (int i = 0; i < MAX_ROCKETS; i++) {
        Rocket *rk = &g->rockets[i];
        if (!rk->active) continue;
        rk->life -= dt;
        rk->vz -= 1.6f * dt;
        float nx = rk->x + rk->vx * dt;
        float ny = rk->y + rk->vy * dt;
        float nz = rk->z + rk->vz * dt;
        bool boom = (rk->life <= 0.0f);
        if (!boom) {
            const MapCell *mc = map_at(&g->map, (int)floorf(nx), (int)floorf(ny));
            float fh = map_floor_height(mc);
            if (!map_in_world(&g->map, (int)floorf(nx), (int)floorf(ny)) ||
                mc->kind == CELL_SOLID || mc->kind == CELL_PILLAR ||
                (mc->kind == CELL_LOW_COVER && nz <= fh + map_cell_height(mc)) ||
                nz <= fh + 0.05f) {
                boom = true;
            }
        }
        if (!boom) {
            bool is_br = (g->cfg.mode == MODE_BATTLE_ROYALE);
            for (int j = 0; j < g->npcs.count; j++) {
                if (!g->npcs.active[j] || g->npcs.state[j] == AI_DEAD) continue;
                if (!is_br && g->npcs.side[j] == rk->side) continue;
                float dx = g->npcs.x[j] - nx, dy = g->npcs.y[j] - ny;
                if (dx * dx + dy * dy < 0.72f * 0.72f && fabsf(nz - (g->npcs.z[j] + 0.5f)) < 0.65f) {
                    boom = true; break;
                }
            }
        }
        if (boom) {
            rk->active = false;
            bool is_tank_shell = (rk->vx * rk->vx + rk->vy * rk->vy > 1400.0f);
            float rad = is_tank_shell ? 9.5f : (rk->by_player ? 8.0f : 5.8f);
            float dmg = is_tank_shell ? 340.0f : (rk->by_player ? 260.0f : 145.0f);
            game_trigger_explosion(g, rk->x, rk->y, fmaxf(0.24f, rk->z), rad, dmg, rk->by_player);
        } else {
            rk->x = nx; rk->y = ny; rk->z = nz;
            if ((g->tick_count & 1u) == 0u) {
                game_spawn_particle(g, PARTICLE_SMOKE, rk->x, rk->y, rk->z,
                                    rng_range(&g->rng, -0.3f, 0.3f), rng_range(&g->rng, -0.3f, 0.3f),
                                    0.35f, 0.55f, fl_rgb(186, 178, 168));
            }
        }
    }

    /* Update Deployable Medkits & Ammo Boxes (healing & resupply auras!) */
    for (int i = 0; i < MAX_GADGETS; i++) {
        GadgetCrate *gc = &g->gadgets[i];
        if (!gc->active) continue;
        gc->life -= dt;
        gc->pulse_t += dt;
        if (gc->life <= 0.0f) { gc->active = false; continue; }
        if (gc->pulse_t >= 1.2f) {
            gc->pulse_t = 0.0f;
            float pdx = g->player.x - gc->x, pdy = g->player.y - gc->y;
            if (g->player.alive && pdx * pdx + pdy * pdy < 3.6f * 3.6f) {
                if (gc->kind == 0 && g->player.hp < g->player.max_hp) {
                    g->player.hp = fminf(g->player.max_hp, g->player.hp + 18.0f);
                } else if (gc->kind == 1) {
                    for (int w = 0; w < WEAP_COUNT; w++) {
                        int cap = weapon_get_def((WeaponId)w)->start_reserve;
                        if (g->player.ammo_res[w] < cap) g->player.ammo_res[w] = cap;
                    }
                }
            }
            if (gc->kind == 0) {
                int healed = 0;
                for (int j = 0; j < g->npcs.count; j++) {
                    if (!g->npcs.active[j] || g->npcs.state[j] == AI_DEAD || g->npcs.side[j] != gc->side) continue;
                    float dx = g->npcs.x[j] - gc->x, dy = g->npcs.y[j] - gc->y;
                    if (dx * dx + dy * dy < 4.5f * 4.5f && g->npcs.hp[j] < 95.0f) {
                        g->npcs.hp[j] = fminf(100.0f, g->npcs.hp[j] + 22.0f);
                        healed++;
                    }
                }
                if (healed > 0) game_award_score(g, 35 * healed, "SQUAD HEAL +35");
            }
        }
    }

    /* Update Parachute Supply Drops -> touches down as a Legendary Loot Chest! */
    for (int i = 0; i < MAX_DROPS; i++) {
        SupplyDrop *sd = &g->drops[i];
        if (!sd->active) continue;
        sd->sway_t += dt * 2.4f;
        sd->z -= dt * 3.8f;
        if (sd->z <= sd->target_z) {
            sd->active = false;
            audio_play_3d(&g->audio, SFX_GADGET_DROP, sd->x, sd->y, 1.0f, 8);
            int slot = MAX_CRATES - 1;
            for (int c = 0; c < MAX_CRATES; c++) {
                if (!g->crates[c].active || g->crates[c].opened) { slot = c; break; }
            }
            LootCrate *cr = &g->crates[slot];
            cr->active = true; cr->opened = false; cr->rarity = RARITY_LEGENDARY;
            cr->x = sd->x; cr->y = sd->y; cr->z = sd->target_z;
            cr->open_anim = 0.0f; cr->beam_t = 12.0f;
            game_push_feed(g, "LEGENDARY SUPPLY CRATE LANDED - PRESS [E]!", fl_rgb(255, 206, 62));
        }
    }

    /* Update Overhead WWII Fighter/Bomber Squadrons + Distant AA Flak Bursts! */
    for (int i = 0; i < MAX_PLANES; i++) {
        SkyPlane *sp = &g->planes[i];
        if (!sp->active) continue;
        sp->x += sp->vx * dt;
        sp->y += sp->vy * dt;
        if (sp->x < -30.0f) sp->x = (float)g->map.width + 28.0f;
        if (sp->x > (float)g->map.width + 30.0f) sp->x = -28.0f;
        if (sp->y < -30.0f) sp->y = (float)g->map.height + 28.0f;
        if (sp->y > (float)g->map.height + 30.0f) sp->y = -28.0f;
        sp->flak_t -= dt;
        if (sp->flak_t <= 0.0f) {
            sp->flak_t = rng_range(&g->rng, 2.2f, 4.8f);
            float fx = sp->x + rng_range(&g->rng, -9.0f, 9.0f);
            float fy = sp->y + rng_range(&g->rng, -9.0f, 9.0f);
            float fz = sp->z + rng_range(&g->rng, -2.5f, 1.5f);
            game_spawn_particle(g, PARTICLE_SMOKE, fx, fy, fz, 0.0f, 0.0f, 0.15f, 2.4f, fl_rgb(28, 28, 30));
            game_spawn_particle(g, PARTICLE_SPARK, fx, fy, fz, 0.0f, 0.0f, 0.0f, 0.22f, fl_rgb(255, 198, 92));
        }
    }

    /* #4 Update 4-Node Verlet Physics Ragdolls! */
    for (int i = 0; i < MAX_RAGDOLLS; i++) {
        Ragdoll *rg = &g->ragdolls[i];
        if (!rg->active) continue;
        rg->life -= dt;
        if (rg->life <= 0.0f) { rg->active = false; continue; }
        for (int n = 0; n < 4; n++) {
            float vx = (rg->px[n] - rg->ox[n]) * 0.96f;
            float vy = (rg->py[n] - rg->oy[n]) * 0.96f;
            float vz = (rg->pz[n] - rg->oz[n]) * 0.98f - 11.5f * dt * dt;
            rg->ox[n] = rg->px[n]; rg->oy[n] = rg->py[n]; rg->oz[n] = rg->pz[n];
            float nx = rg->px[n] + vx, ny = rg->py[n] + vy, nz = rg->pz[n] + vz;
            if (!map_is_walkable(&g->map, (int)floorf(nx), (int)floorf(ny))) {
                nx = rg->px[n] - vx * 0.35f; ny = rg->py[n] - vy * 0.35f;
            }
            float fh = map_floor_height(map_at(&g->map, (int)floorf(nx), (int)floorf(ny))) + 0.07f;
            if (nz < fh) {
                nz = fh;
                rg->ox[n] = nx - vx * 0.58f;
                rg->oy[n] = ny - vy * 0.58f;
            }
            rg->px[n] = nx; rg->py[n] = ny; rg->pz[n] = nz;
        }
        /* Distance stick constraints: pelvis(0)-torso(1), torso(1)-head(2), pelvis(0)-feet(3) */
        static const int EA[3] = {0, 1, 0};
        static const int EB[3] = {1, 2, 3};
        static const float EL[3] = {0.28f, 0.24f, 0.36f};
        for (int it = 0; it < 2; it++) {
            for (int e = 0; e < 3; e++) {
                int a = EA[e], b = EB[e];
                float dx = rg->px[b] - rg->px[a], dy = rg->py[b] - rg->py[a], dz = rg->pz[b] - rg->pz[a];
                float d = sqrtf(dx * dx + dy * dy + dz * dz) + 1e-4f;
                float diff = (d - EL[e]) / d * 0.5f;
                rg->px[a] += dx * diff; rg->py[a] += dy * diff; rg->pz[a] += dz * diff;
                rg->px[b] -= dx * diff; rg->py[b] -= dy * diff; rg->pz[b] -= dz * diff;
            }
        }
    }

    /* #4 Update Bouncing Textured Masonry Brick Debris Chunks! */
    for (int i = 0; i < MAX_DEBRIS; i++) {
        DebrisChunk *db = &g->debris[i];
        if (!db->active) continue;
        db->life -= dt;
        if (db->life <= 0.0f) { db->active = false; continue; }
        db->vz -= 12.5f * dt;
        db->rot += db->vrot * dt;
        float nx = db->x + db->vx * dt, ny = db->y + db->vy * dt, nz = db->z + db->vz * dt;
        if (!map_is_walkable(&g->map, (int)floorf(nx), (int)floorf(ny))) {
            db->vx = -db->vx * 0.45f; db->vy = -db->vy * 0.45f;
        } else { db->x = nx; db->y = ny; }
        float fh = map_floor_height(map_at(&g->map, (int)floorf(db->x), (int)floorf(db->y))) + db->size * 0.5f;
        if (nz < fh) {
            nz = fh;
            if (fabsf(db->vz) > 0.7f) { db->vz = -db->vz * 0.38f; db->vx *= 0.65f; db->vy *= 0.65f; db->vrot *= 0.6f; }
            else { db->vz = 0.0f; db->vx *= 0.78f; db->vy *= 0.78f; db->vrot *= 0.75f; }
        }
        db->z = nz;
    }

    /* #8 Update Tactical Volumetric Smoke Clouds! */
    for (int i = 0; i < MAX_SMOKES; i++) {
        if (!g->smokes[i].active) continue;
        g->smokes[i].life -= dt;
        g->smokes[i].z += dt * 0.08f;
        if (g->smokes[i].life <= 0.0f) g->smokes[i].active = false;
    }

    /* #6 Dynamic Live Weather & Burning Night Cycle (Golden Hour -> Thunderstorm -> Burning Night!) */
    if (g->weather_mode == 0) {
        g->weather_phase = fmodf(g->battle_time * 0.011f, 3.0f); /* 90s per cinematic phase */
    } else {
        float target_p = (float)(g->weather_mode - 1);
        g->weather_phase = fl_lerpf(g->weather_phase, target_p, fminf(1.0f, dt * 1.8f));
    }
    float w_storm = fl_clampf(1.0f - fabsf(g->weather_phase - 1.0f), 0.0f, 1.0f);
    float w_night = fl_clampf(1.0f - fabsf(g->weather_phase - 2.0f), 0.0f, 1.0f);
    g->rain_intensity = w_storm;
    g->night_factor   = w_night;
    if (g->lightning_t > 0.0f) g->lightning_t = fmaxf(0.0f, g->lightning_t - dt * 3.8f);
    if (g->rain_intensity > 0.35f) {
        g->lightning_cd -= dt;
        if (g->lightning_cd <= 0.0f) {
            g->lightning_cd = rng_range(&g->rng, 5.0f, 11.0f);
            g->lightning_t = 1.0f;
            audio_play_2d(&g->audio, SFX_THUNDER, 0.85f, rng_range(&g->rng, 0.90f, 1.08f), 7);
        }
    }
    /* Glowing drifting embers during Burning Night battles! */
    if (g->night_factor > 0.35f && (g->tick_count & 3u) == 0u) {
        game_spawn_particle(g, PARTICLE_SPARK,
                            g->player.x + rng_range(&g->rng, -16.0f, 16.0f),
                            g->player.y + rng_range(&g->rng, -16.0f, 16.0f),
                            g->player.pos_z + rng_range(&g->rng, 0.4f, 4.0f),
                            rng_range(&g->rng, -0.4f, 0.8f), rng_range(&g->rng, -0.4f, 0.4f),
                            rng_range(&g->rng, 0.5f, 1.4f), 2.0f, fl_rgb(255, 164, 52));
    }

    /* #9 Mid-Match Dynamic Boss Events: Stuka Dive-Bomber, Armored Patrol Convoy & Ace Sniper! */
    g->boss_event_t -= dt;
    if (g->boss_event_t <= 0.0f && !g->cfg.benchmark_mode) {
        g->boss_event_t = 48.0f;
        int ev = (int)(rng_f01(&g->rng) * 3.0f);
        if (ev == 0 && !g->stuka.active) {
            int oi = (int)(rng_f01(&g->rng) * (float)g->map.obj_count);
            if (oi >= g->map.obj_count) oi = 0;
            game_trigger_stuka(g, g->map.objectives[oi].x, g->map.objectives[oi].y);
        } else if (ev == 1 && !g->convoy.active) {
            game_spawn_convoy(g);
        } else {
            game_spawn_ace_sniper(g);
        }
    }
    if (g->stuka.active) {
        StukaEvent *st = &g->stuka;
        st->x += st->vx * dt; st->y += st->vy * dt; st->z += st->vz * dt;
        if (!st->bomb_dropped && st->x >= st->target_x - 3.0f) {
            st->bomb_dropped = true;
            st->vz = 11.5f; /* Dramatic pull-up climb after releasing 250kg bomb! */
            float bz = map_floor_height(map_at(&g->map, (int)st->target_x, (int)st->target_y));
            game_trigger_explosion(g, st->target_x, st->target_y, bz + 0.3f, 9.2f, 240.0f, false);
        }
        if (st->x > (float)g->map.width + 32.0f || st->z > 34.0f) st->active = false;
    }
    if (g->convoy.active) {
        ArmoredConvoy *cv = &g->convoy;
        if (cv->flash_t > 0.0f) cv->flash_t -= dt;
        if (cv->fire_cd > 0.0f) cv->fire_cd -= dt;
        float spd = 2.6f * cv->dir;
        if (g->map.id == MAP_METROPOLIS) {
            cv->x += spd * dt;
            if (cv->x < 22.0f) { cv->dir = 1.0f; cv->yaw = 0.0f; }
            if (cv->x > 128.0f) { cv->dir = -1.0f; cv->yaw = FL_PI; }
        } else {
            cv->y += spd * dt;
            if (cv->y < 24.0f) { cv->dir = 1.0f; cv->yaw = FL_HALF_PI; }
            if (cv->y > (float)(g->map.height - 28)) { cv->dir = -1.0f; cv->yaw = -FL_HALF_PI; }
        }
        cv->z = map_floor_height(map_at(&g->map, (int)cv->x, (int)cv->y));
        /* Fire bursts at player if visible & within 26 tiles */
        if (cv->fire_cd <= 0.0f && g->player.alive) {
            float pdx = g->player.x - cv->x, pdy = g->player.y - cv->y;
            float pd2 = pdx * pdx + pdy * pdy;
            if (pd2 < 26.0f * 26.0f && !map_raycast(&g->map, cv->x, cv->y, g->player.x, g->player.y, false, NULL, NULL, NULL, NULL)) {
                cv->fire_cd = 0.55f;
                cv->flash_t = 0.08f;
                game_spawn_tracer(g, cv->x, cv->y, cv->z + 0.9f, g->player.x, g->player.y, g->player.eye_z, fl_rgb(255, 186, 62));
                audio_play_3d(&g->audio, SFX_MINIGUN, cv->x, cv->y, 0.95f, 6);
                if (rng_f01(&g->rng) < 0.25f) {
                    game_damage_player_ex(g, 9.0f, cv->x, cv->y, cv->z + 0.9f, "ARMORED CONVOY");
                }
            }
        }
    }

    /* Expire stale P2P remote players */
    for (int i = 0; i < MAX_REMOTE; i++) {
        if (!g->remote_players[i].active) continue;
        g->remote_players[i].timeout -= dt;
        if (g->remote_players[i].timeout <= 0.0f) g->remote_players[i].active = false;
    }

    /* Collect Real-Time Dynamic Point Lights (Muzzle, Explosions, Rockets, Tank/Jeep Headlights, Bonfires, Night Street Lamps!) */
    g->dyn_light_count = 0;
    if (g->player.flash_t > 0.0f && g->dyn_light_count < MAX_DYN_LIGHTS) {
        DynamicLight *dl = &g->dyn_lights[g->dyn_light_count++];
        dl->x = g->player.x + cosf(g->player.yaw) * 0.7f;
        dl->y = g->player.y + sinf(g->player.yaw) * 0.7f;
        dl->z = g->player.eye_z;
        dl->radius = 8.5f; dl->intensity = 0.95f; dl->color = fl_rgb(255, 208, 118);
    }
    /* Vehicle Headlight Beam illuminating dark Burning Night streets! */
    if (g->player.vehicle_idx >= 0 && g->player.vehicle_idx < g->vehicle_count && g->dyn_light_count < MAX_DYN_LIGHTS) {
        const Vehicle *v = &g->vehicles[g->player.vehicle_idx];
        DynamicLight *dl = &g->dyn_lights[g->dyn_light_count++];
        dl->x = v->x + cosf(v->yaw) * 5.2f;
        dl->y = v->y + sinf(v->yaw) * 5.2f;
        dl->z = v->z + 0.75f;
        dl->radius = 12.5f; dl->intensity = 0.65f + g->night_factor * 0.55f; dl->color = fl_rgb(255, 244, 212);
    }
    for (int i = 0; i < MAX_EXPLOSIONS && g->dyn_light_count < MAX_DYN_LIGHTS; i++) {
        if (!g->explosions[i].active) continue;
        float fade = 1.0f - (g->explosions[i].age / g->explosions[i].max_age);
        if (fade <= 0.05f) continue;
        DynamicLight *dl = &g->dyn_lights[g->dyn_light_count++];
        dl->x = g->explosions[i].x; dl->y = g->explosions[i].y; dl->z = g->explosions[i].z + 0.5f;
        dl->radius = g->explosions[i].radius * 2.4f; dl->intensity = fade * 1.25f; dl->color = fl_rgb(255, 162, 64);
    }
    for (int i = 0; i < MAX_ROCKETS && g->dyn_light_count < MAX_DYN_LIGHTS; i++) {
        if (!g->rockets[i].active) continue;
        DynamicLight *dl = &g->dyn_lights[g->dyn_light_count++];
        dl->x = g->rockets[i].x; dl->y = g->rockets[i].y; dl->z = g->rockets[i].z;
        dl->radius = 7.0f; dl->intensity = 0.95f; dl->color = fl_rgb(255, 186, 82);
    }
    /* Pick the NEAREST glowing lights around the camera (Red Emergency Bulkheads, Stone Braziers, Bonfires, Street Lamps!) */
    {
        float ref_x = g->player.x, ref_y = g->player.y;
        if (g->screen == SCREEN_MAIN_MENU && g->map.id == MAP_FORTRESS) { ref_x = 56.5f; ref_y = 95.5f; }
        int best_idx[MAX_DYN_LIGHTS];
        float best_d2[MAX_DYN_LIGHTS];
        int cand = 0;
        int slots = MAX_DYN_LIGHTS - g->dyn_light_count;
        for (int i = 0; i < g->map.prop_count && slots > 0; i++) {
            uint8_t pk = g->map.props[i].kind;
            bool is_bunker_red = (g->map.id == MAP_FORTRESS && pk == PROP_LAMP);
            if (pk != PROP_SMOKE_FIRE && pk != PROP_BRAZIER && !(pk == PROP_LAMP && (g->night_factor > 0.15f || is_bunker_red))) continue;
            float dx = g->map.props[i].x - ref_x, dy = g->map.props[i].y - ref_y;
            float d2 = dx * dx + dy * dy;
            if (d2 > 38.0f * 38.0f) continue;
            int ins = cand;
            if (cand < slots) { cand++; }
            else if (d2 < best_d2[cand - 1]) { ins = cand - 1; }
            else continue;
            while (ins > 0 && d2 < best_d2[ins - 1]) {
                best_d2[ins] = best_d2[ins - 1]; best_idx[ins] = best_idx[ins - 1];
                ins--;
            }
            best_d2[ins] = d2; best_idx[ins] = i;
        }
        for (int k = 0; k < cand && g->dyn_light_count < MAX_DYN_LIGHTS; k++) {
            int i = best_idx[k];
            uint8_t pk = g->map.props[i].kind;
            bool is_bunker_red = (g->map.id == MAP_FORTRESS && pk == PROP_LAMP);
            DynamicLight *dl = &g->dyn_lights[g->dyn_light_count++];
            dl->x = g->map.props[i].x; dl->y = g->map.props[i].y;
            if (is_bunker_red) {
                /* Dramatic crimson-red emergency bulkhead light inside IX Fort Bunker corridors (Ref #3!) */
                dl->z = 1.82f;
                dl->radius = 10.5f;
                dl->intensity = 1.05f + 0.08f * sinf(g->battle_time * 9.0f + (float)i);
                dl->color = fl_rgb(255, 58, 32);
            } else if (pk == PROP_BRAZIER) {
                /* Roaring DOOM Stone Torch Brazier warm firelight (Ref #2!) */
                dl->z = 1.48f;
                dl->radius = 11.0f;
                dl->intensity = 0.96f + 0.22f * sinf(g->battle_time * 13.0f + (float)i * 2.1f);
                dl->color = fl_rgb(255, 148, 46);
            } else if (pk == PROP_LAMP) {
                dl->z = 2.15f;
                dl->radius = 12.0f;
                dl->intensity = 0.88f * fmaxf(0.45f, g->night_factor);
                dl->color = fl_rgb(255, 206, 122);
            } else {
                dl->z = 0.78f;
                dl->radius = 9.5f;
                dl->intensity = 0.86f + 0.22f * sinf(g->battle_time * 15.0f + (float)i);
                dl->color = fl_rgb(255, 134, 42);
            }
        }
    }

    for (int i = 0; i < MAX_FEED; i++) if (g->feed[i].timer > 0.0f) g->feed[i].timer -= dt;
    if (g->banner_timer > 0.0f) g->banner_timer -= dt;

    if ((g->tick_count & 7u) == 0u) {
        for (int i = 0; i < g->map.prop_count; i++) {
            if (g->map.props[i].kind == PROP_SMOKE_FIRE) {
                float pz = map_floor_height(map_at(&g->map, (int)g->map.props[i].x, (int)g->map.props[i].y));
                game_spawn_particle(g, PARTICLE_SMOKE,
                                    g->map.props[i].x + rng_range(&g->rng, -0.2f, 0.2f),
                                    g->map.props[i].y + rng_range(&g->rng, -0.2f, 0.2f), pz + 0.85f,
                                    rng_range(&g->rng, -0.15f, 0.25f), rng_range(&g->rng, -0.15f, 0.15f),
                                    rng_range(&g->rng, 0.45f, 0.75f), 2.2f, fl_rgb(56, 54, 52));
            }
        }
    }
}

void game_step_simulation(GameState *g, const PlatformInput *in, float dt) {
    if (g->hitstop_t > 0.0f) {
        g->hitstop_t = fmaxf(0.0f, g->hitstop_t - dt);
        dt *= 0.22f; /* Crisp cinematic micro slow-mo impact feel! */
    }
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
        if (in->keys_pressed[KEY_V] && g->cfg.mode != MODE_BATTLE_ROYALE) {
            g->show_scoreboard = false;
            g->screen = SCREEN_DEPLOY;
            audio_set_engine(&g->audio, false, 0.0f);
            return;
        }
        if (in->keys_pressed[KEY_ESC] || in->focus_lost) {
            g->show_scoreboard = false;
            g->screen = SCREEN_PAUSED;
            g->menu_sel = 0;
            audio_set_engine(&g->audio, false, 0.0f);
            return;
        }
        game_step_simulation(g, in, dt);
        return;
    }
    g->show_scoreboard = false;

    if (g->screen == SCREEN_DEPLOY) {
        /* Live Tactical Deploy Screen: Choose Class (1..4 / Up/Down) & Captured Spawn Flag (Left/Right)! */
        if (in->keys_pressed[KEY_ESC] || in->keys_pressed[KEY_V]) {
            if (g->player.alive) { g->screen = SCREEN_PLAYING; return; }
        }
        if (in->keys_pressed[KEY_1]) g->player.pclass = CLASS_ASSAULT;
        if (in->keys_pressed[KEY_2]) g->player.pclass = CLASS_MEDIC;
        if (in->keys_pressed[KEY_3]) g->player.pclass = CLASS_SUPPORT;
        if (in->keys_pressed[KEY_4]) g->player.pclass = CLASS_RECON;
        if (in->keys_pressed[KEY_UP] || in->keys_pressed[KEY_W]) {
            g->player.pclass = (PlayerClass)(((int)g->player.pclass + CLASS_COUNT - 1) % CLASS_COUNT);
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.50f, 1.05f, 8);
        }
        if (in->keys_pressed[KEY_DOWN] || in->keys_pressed[KEY_S]) {
            g->player.pclass = (PlayerClass)(((int)g->player.pclass + 1) % CLASS_COUNT);
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.50f, 1.05f, 8);
        }
        int max_slots = g->map.obj_count + 2;
        if (in->keys_pressed[KEY_LEFT] || in->keys_pressed[KEY_A]) {
            g->player.selected_spawn = (g->player.selected_spawn + max_slots - 1) % max_slots;
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.50f, 1.12f, 8);
        }
        if (in->keys_pressed[KEY_RIGHT] || in->keys_pressed[KEY_D]) {
            g->player.selected_spawn = (g->player.selected_spawn + 1) % max_slots;
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.50f, 1.12f, 8);
        }
        if (in->keys_pressed[KEY_ENTER] || in->keys_pressed[KEY_SPACE] || in->mouse_left_pressed) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.60f, 1.15f, 8);
            reset_player_for_spawn(g, false);
            g->screen = SCREEN_PLAYING;
            char dm[64];
            snprintf(dm, sizeof(dm), "DEPLOYED AS %s!", game_class_name(g->player.pclass));
            game_push_feed(g, dm, fl_rgb(138, 224, 152));
        }
        return;
    }

    if (g->screen == SCREEN_MAIN_MENU) {
        /* 6-Row Main Menu: BEGIN BATTLE / MAP / MODE / CLASS / SETTINGS / QUIT */
        handle_menu_nav(g, in, 6);
        int delta = 0;
        if (in->keys_pressed[KEY_LEFT]  || in->keys_pressed[KEY_A]) delta = -1;
        if (in->keys_pressed[KEY_RIGHT] || in->keys_pressed[KEY_D]) delta = 1;
        if (delta != 0 && (g->menu_sel == 1 || g->menu_sel == 2 || g->menu_sel == 3)) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.50f, 1.12f, 8);
            if (g->menu_sel == 1) {
                g->cfg.map_id = (MapId)(((int)g->cfg.map_id + delta + MAP_COUNT) % MAP_COUNT);
                game_start_battle(g);
            } else if (g->menu_sel == 2) {
                g->cfg.mode = (GameMode)(((int)g->cfg.mode + delta + MODE_COUNT) % MODE_COUNT);
            } else {
                g->player.pclass = (PlayerClass)(((int)g->player.pclass + delta + CLASS_COUNT) % CLASS_COUNT);
            }
            return;
        }
        bool confirm = in->keys_pressed[KEY_ENTER] || in->keys_pressed[KEY_SPACE] || in->mouse_left_pressed;
        if (in->mouse_left_pressed && in->win_h > 0) {
            float ny = (float)in->mouse_y / (float)in->win_h;
            if (ny > 0.37f && ny < 0.44f) g->menu_sel = 0;
            else if (ny >= 0.44f && ny < 0.51f) g->menu_sel = 1;
            else if (ny >= 0.51f && ny < 0.58f) g->menu_sel = 2;
            else if (ny >= 0.58f && ny < 0.65f) g->menu_sel = 3;
            else if (ny >= 0.65f && ny < 0.72f) g->menu_sel = 4;
            else if (ny >= 0.72f && ny < 0.80f) g->menu_sel = 5;
            else confirm = false;
        }
        if (confirm) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.55f, 1.15f, 8);
            if (g->menu_sel == 0) {
                PlayerClass keep = g->player.pclass;
                game_start_battle(g);
                g->player.pclass = keep;
                reset_player_for_spawn(g, true);
                g->screen = SCREEN_PLAYING;
            } else if (g->menu_sel == 1) {
                g->cfg.map_id = (MapId)(((int)g->cfg.map_id + 1) % MAP_COUNT);
                game_start_battle(g);
            } else if (g->menu_sel == 2) {
                g->cfg.mode = (GameMode)(((int)g->cfg.mode + 1) % MODE_COUNT);
            } else if (g->menu_sel == 3) {
                g->player.pclass = (PlayerClass)(((int)g->player.pclass + 1) % CLASS_COUNT);
            } else if (g->menu_sel == 4) {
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
        if (in->keys_pressed[KEY_ESC]) { g->screen = SCREEN_PLAYING; return; }
        handle_menu_nav(g, in, 4);
        if (in->keys_pressed[KEY_ENTER] || in->keys_pressed[KEY_SPACE]) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.55f, 1.1f, 8);
            if (g->menu_sel == 0) g->screen = SCREEN_PLAYING;
            else if (g->menu_sel == 1) { game_start_battle(g); g->screen = SCREEN_PLAYING; }
            else if (g->menu_sel == 2) { g->settings_return = SCREEN_PAUSED; g->screen = SCREEN_SETTINGS; g->menu_sel = 0; }
            else { g->screen = SCREEN_MAIN_MENU; g->menu_sel = 0; }
        }
        return;
    }

    if (g->screen == SCREEN_SETTINGS) {
        if (in->keys_pressed[KEY_ESC]) { g->screen = g->settings_return; g->menu_sel = 0; return; }
        handle_menu_nav(g, in, 9);
        int delta = 0;
        if (in->keys_pressed[KEY_LEFT] || in->keys_pressed[KEY_A]) delta = -1;
        if (in->keys_pressed[KEY_RIGHT] || in->keys_pressed[KEY_D] || in->keys_pressed[KEY_ENTER]) delta = 1;
        if (delta != 0) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.45f, 1.05f, 8);
            switch (g->menu_sel) {
                case 0: g->settings.mouse_sensitivity = fl_clampf(g->settings.mouse_sensitivity + delta * 0.15f, 0.25f, 3.0f); break;
                case 1: g->settings.invert_y = !g->settings.invert_y; break;
                case 2: g->settings.audio_volume = fl_clampf(g->settings.audio_volume + delta * 0.1f, 0.0f, 1.0f); audio_set_volume(&g->audio, g->settings.audio_volume); break;
                case 3: g->settings.music_volume = fl_clampf(g->settings.music_volume + delta * 0.1f, 0.0f, 1.0f); audio_set_music_volume(&g->audio, g->settings.music_volume); break;
                case 4: g->settings.fov_deg = fl_clampf(g->settings.fov_deg + delta * 5.0f, 60.0f, 105.0f); break;
                case 5: g->settings.res_preset = (g->settings.res_preset + delta + 3) % 3; break;
                case 6: g->settings.smooth_textures = !g->settings.smooth_textures; break;
                case 7: g->settings.show_fps = !g->settings.show_fps; break;
                case 8: g->screen = g->settings_return; g->menu_sel = 0; break;
            }
        }
        return;
    }

    if (g->screen == SCREEN_VICTORY || g->screen == SCREEN_DEFEAT) {
        handle_menu_nav(g, in, 2);
        if (in->keys_pressed[KEY_ENTER] || in->keys_pressed[KEY_SPACE]) {
            audio_play_2d(&g->audio, SFX_UI_CLICK, 0.55f, 1.1f, 8);
            if (g->menu_sel == 0) { game_start_battle(g); g->screen = SCREEN_PLAYING; }
            else { g->screen = SCREEN_MAIN_MENU; g->menu_sel = 0; }
        }
    }
}

void game_build_result(const GameState *g, BattleResult *out) {
    memset(out, 0, sizeof(*out));
    snprintf(out->battle_id, sizeof(out->battle_id), "%s", g->cfg.battle_id);
    out->winner = g->winner;
    out->duration_seconds = (int)g->battle_time;
    int caps = 0;
    for (int i = 0; i < g->map.obj_count; i++) {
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
