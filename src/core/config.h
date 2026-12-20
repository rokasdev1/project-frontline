#ifndef FRONTLINE_CONFIG_H
#define FRONTLINE_CONFIG_H

#include "types.h"

typedef struct {
    char country[16];
    int  manpower;
    int  organisation;
    int  equipment;
    int  experience;
    int  supply;
} ForceConfig;

typedef enum {
    MODE_CONQUEST = 0,       /* 3 Capture Points across Airfield -> Iron Viaduct -> Citadel */
    MODE_BATTLE_ROYALE = 1,  /* 48-Player FFA + Shrinking 3D Storm Ring + Loot Chests */
    MODE_TDM = 2,            /* 24v24 Team Deathmatch (First to 50 Kills) */
    MODE_LAST_STAND = 3,     /* Escalating Wave Survival Defense */
    MODE_COUNT = 4
} GameMode;

typedef struct {
    char        battle_id[64];
    char        map[32];
    uint32_t    seed;
    Side        player_side;
    GameMode    mode;
    ForceConfig attacker;
    ForceConfig defender;
    WeatherType weather;
    TimeOfDay   time_of_day;
    int         fortification;

    /* Runtime / CLI options */
    int         npc_override;      /* >0 forces specific active NPC count */
    bool        benchmark_mode;
    float       benchmark_duration;
    bool        headless_mode;
    char        config_path[256];
    char        result_path[256];
    char        screenshot_path[256];
    int         screenshot_frames;
    int         res_preset;        /* 0=320x180, 1=480x270, 2=640x360 */
} BattleConfig;

typedef struct {
    char  battle_id[64];
    Side  winner;
    int   duration_seconds;
    int   objectives_captured;
    int   attacker_casualties;
    int   defender_casualties;
    int   attacker_equipment_losses;
    int   defender_equipment_losses;
    int   attacker_organisation_remaining;
    int   defender_organisation_remaining;
    bool  player_survived;
    int   player_kills;
    int   player_shots_fired;
    int   player_shots_hit;
} BattleResult;

typedef struct {
    float mouse_sensitivity;  /* 0.2 .. 3.0, default 1.0 */
    bool  invert_y;
    float audio_volume;       /* 0.0 .. 1.0, default 0.50 (SFX master) */
    float music_volume;       /* 0.0 .. 1.0, default 0.50 (BG Music) */
    float fov_deg;            /* 60 .. 105 degrees, default 78 */
    int   res_preset;         /* 0=640x360, 1=800x450, 2=960x540 */
    bool  smooth_textures;    /* GTA 3 bilinear texture filtering toggle */
    bool  show_minimap;
    bool  show_fps;
} UserSettings;

void config_set_defaults(BattleConfig *cfg);
void settings_set_defaults(UserSettings *s);
bool config_load_json(BattleConfig *cfg, const char *path);
bool config_save_result_json(const BattleResult *res, const char *path);
bool config_parse_cli(BattleConfig *cfg, int argc, char **argv);
void config_res_dims(int preset, int *out_w, int *out_h);

#endif /* FRONTLINE_CONFIG_H */
