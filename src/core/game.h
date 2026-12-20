#ifndef FRONTLINE_GAME_H
#define FRONTLINE_GAME_H

#include "types.h"
#include "config.h"
#include "map.h"
#include "assets.h"
#include "audio.h"
#include "weapon.h"
#include "npc.h"
#include "../platform/platform.h"

typedef enum {
    SCREEN_MAIN_MENU = 0,
    SCREEN_PLAYING,
    SCREEN_PAUSED,
    SCREEN_SETTINGS,
    SCREEN_VICTORY,
    SCREEN_DEFEAT,
    SCREEN_DEPLOY
} ScreenMode;

typedef enum {
    CLASS_ASSAULT = 0,  /* SMG + Panzerfaust 60 Rocket Launcher (wall breacher!) */
    CLASS_MEDIC   = 1,  /* Rifle + Deployable Field Medkit [F] + Fast Regen */
    CLASS_SUPPORT = 2,  /* MG-134 Rotary Minigun + Deployable Ammo Crate [F] + Shield */
    CLASS_RECON   = 3,  /* Scoped Sniper Rifle (3.5x Optics!) + Recon Spot Flare [F] */
    CLASS_COUNT   = 4
} PlayerClass;

typedef enum {
    PARTICLE_SPARK = 0,
    PARTICLE_DUST,
    PARTICLE_BLOOD,
    PARTICLE_SMOKE
} ParticleKind;

typedef struct {
    bool    active;
    uint8_t kind;
    float   x, y, z;
    float   vx, vy, vz;
    float   life, max_life;
    uint32_t color;
} Particle;

typedef struct {
    bool     active;
    float    x0, y0, z0;
    float    x1, y1, z1;
    float    life;
    uint32_t color;
} Tracer;

#define MAX_GRENADES     24
#define MAX_EXPLOSIONS   16
#define MAX_SHELLS       12
#define MAX_DECALS       48
#define MAX_CRATES       48
#define MAX_HELMETS      16
#define MAX_ROCKETS      12
#define MAX_GADGETS      12
#define MAX_DROPS        4
#define MAX_PLANES       4
#define MAX_DYN_LIGHTS   16
#define MAX_RAGDOLLS     24
#define MAX_DEBRIS       96
#define MAX_SMOKES       16
#define MAX_REMOTE       4

typedef enum {
    VEH_JEEP = 0,
    VEH_TANK = 1
} VehicleKind;

typedef struct {
    bool    active;
    uint8_t side;
    uint8_t is_bomber;
    float   px[4], py[4], pz[4];       /* 4-node Verlet ragdoll: 0=pelvis, 1=torso, 2=head, 3=feet */
    float   ox[4], oy[4], oz[4];       /* previous positions */
    float   life;
} Ragdoll;

typedef struct {
    bool    active;
    uint8_t tex_id;
    float   x, y, z;
    float   vx, vy, vz;
    float   rot, vrot;
    float   size;
    float   life;
} DebrisChunk;

typedef struct {
    bool  active;
    float x, y, z;
    float radius;
    float life, max_life;
} SmokeCloud;

typedef struct {
    bool  active;
    float x, y, z;
    float vx, vy, vz;
    float yaw;
    float target_x, target_y;
    bool  bomb_dropped;
    float siren_cd;
} StukaEvent;

typedef struct {
    bool  active;
    float x, y, z;
    float yaw;
    float hp, max_hp;
    float dir;
    float fire_cd;
    float flash_t;
} ArmoredConvoy;

typedef struct {
    bool    active;
    uint8_t side;
    uint8_t weapon;
    uint8_t firing;
    float   x, y, z;
    float   yaw;
    float   hp;
    float   timeout;
} RemotePlayer;

typedef struct {
    bool    active;
    bool    by_player;
    uint8_t side;
    float   x, y, z;
    float   vx, vy, vz;
    float   yaw, pitch;
    float   life;
} Rocket;

typedef struct {
    bool    active;
    uint8_t kind;   /* 0 = Field Medkit (Medic), 1 = Ammo Box (Support) */
    uint8_t side;
    float   x, y, z;
    float   life;
    float   pulse_t;
} GadgetCrate;

typedef struct {
    bool  active;
    float x, y, z;
    float target_z;
    float sway_t;
} SupplyDrop;

typedef struct {
    bool  active;
    float x, y, z;
    float vx, vy;
    float yaw;
    float flak_t;
} SkyPlane;

typedef struct {
    float    x, y, z;
    float    radius;
    float    intensity; /* 0..1 */
    uint32_t color;
} DynamicLight;

typedef struct {
    bool    active;
    bool    occupied;
    uint8_t kind;        /* VEH_JEEP or VEH_TANK */
    float x, y, z;
    float yaw;
    float turret_yaw;    /* Independent 360-deg Heavy Tank turret heading! */
    float speed;
    float steer_vis;
    float wheel_spin;
    float hp;
    float max_hp;
    float mg_cd;
    float mg_flash_t;
    float cannon_cd;     /* 88mm HE Tank Cannon cooldown */
} Vehicle;

typedef enum {
    RARITY_COMMON = 0,
    RARITY_RARE = 1,
    RARITY_EPIC = 2,
    RARITY_LEGENDARY = 3
} LootRarity;

typedef struct {
    bool    active;
    bool    opened;
    uint8_t rarity;     /* 0=Common, 1=Rare, 2=Epic, 3=Legendary */
    float   x, y, z;
    float   open_anim;  /* 0.0=closed -> 1.0=flung open with rarity light beam! */
    float   beam_t;     /* glowing rarity pillar timer after opening */
} LootCrate;

typedef struct {
    bool    active;
    uint8_t side;
    float   x, y, z;
    float   vx, vy, vz;
    float   spin;
    float   life;
} FlyingHelmet;

typedef struct {
    float x, y, z;
    float nx, ny;
    uint8_t active;
} BulletDecal;

typedef struct {
    bool    active;
    uint8_t side;
    bool    by_player;
    float   x, y, z;
    float   vx, vy, vz;
    float   fuse;
    float   spin;
} Grenade;

typedef struct {
    bool  active;
    float x, y, z;
    float age;
    float max_age;
    float radius;
} Explosion;

typedef struct {
    bool  active;
    float x, y;
    float timer;
} IncomingShell;

typedef struct {
    float x, y;
    float vx, vy;
    float pos_z;        /* feet height above ground (for jumping & vaulting) */
    float vel_z;
    bool  grounded;
    float yaw;
    float pitch;        /* vertical look (-0.55 .. +0.55) */
    float eye_z;        /* pos_z + stance offset (0.60 standing, 0.33 crouching) */
    float stance_z;
    float hp;
    float max_hp;
    float shield;          /* Fortnite-style blue armor shield from Loot Chests (0..100)! */
    float stamina;
    bool  crouching;
    bool  sprinting;
    bool  aiming;
    bool  alive;
    float death_timer;
    float death_roll;      /* Cinematic death fall & tilt camera animation! */
    float death_cam_yaw;
    float death_cam_pitch;
    float killer_x, killer_y, killer_z;
    float killer_dist;
    char  killer_name[48];
    int   br_placement;    /* #1..#48 placement in Battle Royale */
    float hurt_flash;
    float hurt_dir;        /* angle toward attacker for damage indicator */
    float hit_marker_t;
    float kill_marker_t;
    char  kill_popup[48];
    float kill_popup_t;
    /* Animated Fortnite Loot Roll Reveal! */
    float   loot_anim_t;
    uint8_t loot_rarity;
    char    loot_title[48];
    char    loot_sub[56];
    int   streak_count;
    float streak_timer;
    float bob_phase;
    float bob_amp;
    float recoil_pitch;
    float cam_shake;
    float step_dist;

    WeaponId weapon;
    uint8_t weapon_rarity[WEAP_COUNT]; /* 0=Common, 1=Rare, 2=Epic, 3=Legendary! */
    bool  weapon_unlocked[WEAP_COUNT]; /* Chests unlock brand-new Trench Shotgun & STG-44! */
    int   ammo_mag[WEAP_COUNT];
    int   ammo_res[WEAP_COUNT];
    int   grenades;
    float grenade_cd;
    bool  grenade_cooking;     /* Holding G to charge precision long-range throw! */
    float grenade_charge;      /* 0.0 (soft lob) .. 1.0 (full power hail-mary throw) */
    float inspect_t;           /* CS:GO-style [I] weapon inspect animation timer! */
    float w_last_tap_t;        /* Double-tap W to sprint timer */
    bool  w_sprint_lock;       /* Active double-tap-W sprint state */
    float speed_boost_t;       /* Special chest stim perk timer */
    float melee_t;
    float melee_cd;
    float suppression;
    float bolt_sfx_t;
    float minigun_spin_ang;
    float minigun_spin_vel;
    float fire_cd;
    float reload_t;
    float flash_t;
    float switch_t;

    int   selected_spawn; /* 0=HQ, 1..5=Captured Flags / Forward Squad */
    bool  grenade_warn;
    int   vehicle_idx;    /* -1 = on foot, >=0 = driving motorized WWII Scout Jeep! */
    float veh_look_yaw;   /* smooth free head-turn inside open-top Jeep */

    /* Battlefield V4 Class, Squad Requisition, Slide & Gadgets */
    PlayerClass pclass;
    int   squad_points;   /* Requisition points for [X] Artillery (500) & [C] Supply Drop (350)! */
    float slide_t;        /* Tactical sprint-slide timer */
    float slide_vx, slide_vy;
    float slide_roll;
    float gadget_cd;
    float spot_cd;
    float callin_cd;
    int   walls_breached;

    int   score;
    char  score_popup[48];
    float score_popup_t;
    int   kills;
    int   headshots;
    int   deaths;
    int   shots_fired;
    int   shots_hit;
    bool  ever_died;
} Player;

typedef struct {
    char  text[64];
    float timer;
    uint32_t color;
} FeedMessage;

#define MAX_FEED 4

typedef struct GameState {
    BattleConfig cfg;
    UserSettings settings;
    ScreenMode   screen;
    ScreenMode   settings_return;
    int          menu_sel;
    bool         want_quit;
    bool         want_fullscreen;
    bool         show_scoreboard;

    GameMap      map;
    AssetPack    assets;
    AudioEngine  audio;
    NpcPool      npcs;
    Player       player;

    Particle      particles[MAX_PARTICLES];
    int           particle_cursor;
    Tracer        tracers[MAX_TRACERS];
    int           tracer_cursor;
    Grenade        grenades[MAX_GRENADES];
    Explosion      explosions[MAX_EXPLOSIONS];
    IncomingShell  shells[MAX_SHELLS];
    BulletDecal    decals[MAX_DECALS];
    int            decal_cursor;
    LootCrate      crates[MAX_CRATES];
    FlyingHelmet   helmets[MAX_HELMETS];
    int            helmet_cursor;
    Vehicle        vehicles[MAX_VEHICLES];
    int            vehicle_count;
    Rocket         rockets[MAX_ROCKETS];
    GadgetCrate    gadgets[MAX_GADGETS];
    SupplyDrop     drops[MAX_DROPS];
    SkyPlane       planes[MAX_PLANES];
    DynamicLight   dyn_lights[MAX_DYN_LIGHTS];
    int            dyn_light_count;
    uint32_t       map_rev;

    /* V6 Tech-Breaking Systems: Ragdolls, Brick Debris, Tactical Smoke, Dynamic Weather, Boss Events & P2P MP! */
    Ragdoll        ragdolls[MAX_RAGDOLLS];
    int            ragdoll_cursor;
    DebrisChunk    debris[MAX_DEBRIS];
    int            debris_cursor;
    SmokeCloud     smokes[MAX_SMOKES];
    int            smoke_cursor;
    StukaEvent     stuka;
    ArmoredConvoy  convoy;
    float          boss_event_t;
    float          weather_phase;   /* 0=Golden Hour -> 1=Thunderstorm -> 2=Burning Night! */
    int            weather_mode;    /* 0=Auto Cycle, 1=Golden Hour, 2=Thunderstorm, 3=Burning Night */
    float          rain_intensity;  /* 0..1 */
    float          night_factor;    /* 0..1 */
    float          lightning_t;     /* Flash timer 0..1 */
    float          lightning_cd;
    float          hitstop_t;       /* Micro hit-stop slow-mo on headshots / Bomber / Tank kills! */
    RemotePlayer   remote_players[MAX_REMOTE];

    /* Game Mode Specific Live State (Battle Royale Storm, TDM Score, Wave Survival) */
    float          storm_cx, storm_cy;
    float          storm_r, storm_target_r;
    int            br_alive_count;
    int            br_total_players;
    int            tdm_atk_kills;
    int            tdm_def_kills;
    int            wave_num;
    float          wave_break_t;

    /* Battle strategic state */
    Rng          rng;
    uint32_t     tick_count;
    float        battle_time;
    float        reinforce_timer;
    float        arty_timer;

    int          attacker_manpower_rem;
    int          defender_manpower_rem;
    float        attacker_org;
    float        defender_org;
    int          attacker_casualties;
    int          defender_casualties;
    int          attacker_alive;
    int          defender_alive;
    int          target_active_per_side;
    bool         battle_over;
    Side         winner;
    bool         result_exported;

    FeedMessage  feed[MAX_FEED];
    char         banner_text[64];
    float        banner_timer;

    bool alarm;
    float alarm_t;
    float interaction_t;
    int objectives_done;
    int mission_guards;
    Vec2 extraction;
    /* Live telemetry */
    float        fps_smooth;
    double       last_sim_ms;
    double       last_render_ms;
} GameState;

void game_init(GameState *g, const BattleConfig *cfg);
void game_shutdown(GameState *g);
void game_start_battle(GameState *g);
void game_update(GameState *g, const PlatformInput *in, float dt);
void game_step_simulation(GameState *g, const PlatformInput *in, float dt);
void game_build_result(const GameState *g, BattleResult *out);

void game_spawn_particle(GameState *g, ParticleKind kind, float x, float y, float z,
                         float vx, float vy, float vz, float life, uint32_t color);
void game_spawn_tracer(GameState *g, float x0, float y0, float z0,
                       float x1, float y1, float z1, uint32_t color);
void game_push_feed(GameState *g, const char *text, uint32_t color);
void game_damage_player_ex(GameState *g, float dmg, float from_x, float from_y, float from_z, const char *killer_label);
void game_damage_player(GameState *g, float dmg, float from_x, float from_y);
void game_spawn_helmet(GameState *g, Side side, float x, float y, float z, float from_x, float from_y);
void game_spawn_ragdoll(GameState *g, Side side, bool is_bomber, float x, float y, float z, float from_x, float from_y, float impulse);
void game_spawn_debris(GameState *g, uint8_t tex_id, float x, float y, float z, float vx, float vy, float vz, float sz);
void game_spawn_smoke(GameState *g, float x, float y, float z, float radius, float life);
bool game_smoke_blocks_los(const GameState *g, float x0, float y0, float x1, float y1);
void game_trigger_stuka(GameState *g, float tx, float ty);
void game_spawn_ace_sniper(GameState *g);
void game_spawn_convoy(GameState *g);
void game_throw_grenade(GameState *g, Side side, bool by_player,
                        float x, float y, float z, float yaw, float pitch, float speed);
void game_award_score(GameState *g, int pts, const char *reason);
void game_trigger_explosion(GameState *g, float x, float y, float z, float radius,
                            float max_dmg, bool by_player);
bool game_spawn_point_available(const GameState *g, int slot, float *out_x, float *out_y, float *out_yaw);
void game_fire_rocket(GameState *g, Side side, bool by_player,
                      float x, float y, float z, float yaw, float pitch);
void game_call_artillery(GameState *g);
void game_call_supply_drop(GameState *g);
void game_deploy_gadget(GameState *g);
int  game_spot_enemies(GameState *g, float max_range, float cone_cos);
const char *game_class_name(PlayerClass c);
const char *game_class_desc(PlayerClass c);
const char *game_mode_name(GameMode m);
const char *game_rarity_name(uint8_t r);
uint32_t    game_rarity_color(uint8_t r);

#endif /* FRONTLINE_GAME_H */
