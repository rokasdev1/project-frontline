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
    MODE_CONQUEST = 0,
    MODE_BATTLE_ROYALE = 1,
    MODE_TDM = 2,
    MODE_LAST_STAND = 3,
    MODE_COUNT = 4
} GameMode;

typedef enum {
    MAP_CITADEL = 0,     /* Original 6-Zone Operation Citadel (128x128) */
    MAP_METROPOLIS = 1,  /* Kaunas Laisves Aleja 1:1 Midnight City (160x160) */
    MAP_ARDENNES = 2,    /* Deep Pine Forest, Ridges & River (160x160) */
    MAP_SUNSCORCH = 3,   /* Desert Canyon, Oasis Kasbah & Harbor (160x160) */
    MAP_FORTRESS = 4,    /* Indoor Stone Citadel / Kaunas IX Fort (DOOM Ref #2 Halls!) */
    MAP_COUNT = 5
} MapId;

typedef struct {
    char        battle_id[64];
    char        map[32];
    MapId       map_id;
    uint32_t    seed;
    Side        player_side;
    GameMode    mode;
    ForceConfig attacker;
    ForceConfig defender;
    WeatherType weather;
    TimeOfDay   time_of_day;
    int         fortification;

    int         npc_override;
    bool        benchmark_mode;
    float       benchmark_duration;
    bool        headless_mode;
    char        config_path[256];
    char        result_path[256];
    char        screenshot_path[256];
    int         screenshot_frames;
    int         res_preset;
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
    float mouse_sensitivity;
    bool  invert_y;
    float audio_volume;
    float music_volume;
    float fov_deg;
    int   res_preset;
    bool  smooth_textures;
    bool  show_minimap;
    bool  show_fps;
} UserSettings;

void config_set_defaults(BattleConfig *cfg);
void settings_set_defaults(UserSettings *s);
bool config_load_json(BattleConfig *cfg, const char *path);
bool config_save_result_json(const BattleResult *res, const char *path);
bool config_parse_cli(BattleConfig *cfg, int argc, char **argv);
void config_res_dims(int preset, int *out_w, int *out_h);
const char *config_map_name(MapId id);

#endif /* FRONTLINE_CONFIG_H */
