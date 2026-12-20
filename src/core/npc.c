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
                    float *out_dist, bool *out_headshot, float aim_pitch, float shooter_z) {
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
                    float target_h = (pool->crouching[i] ? 0.86f : 1.12f) * (pool->is_bomber[i] ? 1.30f : 1.0f);
                    float ray_z = shooter_z + tanf(aim_pitch) * t - pool->z[i];
                    if (ray_z >= 0.0f && ray_z <= target_h) {
                        best_t = t;
                        best = i;
                        best_head = (ray_z > target_h * 0.80f && perp2 < 0.048f);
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

void npc_update_all(GameState*g,float dt){
 NpcPool*p=&g->npcs;
 if(g->alarm_t>0)g->alarm_t=fmaxf(0,g->alarm_t-dt);g->alarm=g->alarm_t>0;
 if(g->alarm&&(g->tick_count%30)==0){Vec2 keep=g->map.attacker_spawns[0];g->map.attacker_spawns[0]=(Vec2){g->player.x,g->player.y};map_build_flow_fields(&g->map);g->map.attacker_spawns[0]=keep;}
 for(int i=0;i<p->count;i++){
  if(!p->active[i])continue;
  p->flash_t[i]=fmaxf(0,p->flash_t[i]-dt);p->hurt_t[i]=fmaxf(0,p->hurt_t[i]-dt);p->spotted_t[i]=fmaxf(0,p->spotted_t[i]-dt);
  if(p->state[i]==AI_DEAD){p->dead_t[i]+=dt;continue;}
  p->anim_t[i]+=dt;p->fire_cd[i]-=dt;
  float dx=g->player.x-p->x[i],dy=g->player.y-p->y[i],d=sqrtf(dx*dx+dy*dy);
  float facing=(dx*cosf(p->yaw[i])+dy*sinf(p->yaw[i]))/fmaxf(d,.01f);
  float range=g->player.crouching?15:24;
  bool sees=g->player.alive&&d<range&&(facing>.35f||g->alarm||d<3)&&!map_raycast(&g->map,p->x[i],p->y[i],g->player.x,g->player.y,false,NULL,NULL,NULL,NULL);
  if(sees){g->alarm=true;g->alarm_t=16;p->chase_t[i]=9;p->last_seen_x[i]=g->player.x;p->last_seen_y[i]=g->player.y;p->spotted_t[i]=1;}
  p->chase_t[i]=fmaxf(0,p->chase_t[i]-dt);
  float mx=0,my=0,speed=0;
  if(sees){p->state[i]=AI_ENGAGE;p->yaw[i]=atan2f(dy,dx);
   if(d>9){mx=dx/fmaxf(d,.1f);my=dy/fmaxf(d,.1f);speed=1.6f;}
   if(p->fire_cd[i]<=0&&d<25){p->fire_cd[i]=rng_range(&g->rng,.65f,1.3f);p->flash_t[i]=.07f;
    audio_play_3d(&g->audio,SFX_SMG,p->x[i],p->y[i],.45f,7);
    game_spawn_tracer(g,p->x[i],p->y[i],p->z[i]+.65f,g->player.x,g->player.y,g->player.eye_z,fl_rgb(255,208,124));
    if(rng_f01(&g->rng)<(g->player.crouching?.38f:.58f))game_damage_player_ex(g,rng_range(&g->rng,4,8),p->x[i],p->y[i],p->z[i]+.6f,"BASE SECURITY");
   }
  }else if(g->alarm||p->chase_t[i]>0){p->state[i]=AI_ADVANCE;map_sample_flow(&g->map,5,p->x[i],p->y[i],&mx,&my);speed=1.7f;}
  else{p->state[i]=AI_DEFEND;float t=g->battle_time*.26f+(float)i;float tx=p->cover_x[i]+cosf(t)*2,ty=p->cover_y[i]+sinf(t)*2;
   mx=tx-p->x[i];my=ty-p->y[i];float l=sqrtf(mx*mx+my*my);if(l>.2f){mx/=l;my/=l;speed=.65f;}}
  if(speed>0){if(!sees)p->yaw[i]=atan2f(my,mx);float x=p->x[i]+mx*speed*dt,y=p->y[i]+my*speed*dt;
   map_resolve_circle_z(&g->map,&x,&y,.28f,p->z[i]);p->vx[i]=(x-p->x[i])/dt;p->vy[i]=(y-p->y[i])/dt;p->x[i]=x;p->y[i]=y;p->z[i]=map_floor_height(map_at(&g->map,(int)x,(int)y));
  }else p->vx[i]=p->vy[i]=0;
 }
 npc_rebuild_spatial(p);
}
