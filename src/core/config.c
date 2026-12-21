#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

const char *config_map_name(MapId id) {
    switch (id) {
        case MAP_CITADEL:    return "OPERATION CITADEL (NIGHT)";
        case MAP_METROPOLIS: return "KAUNAS - LAISVES ALEJA (MIDNIGHT)";
        case MAP_ARDENNES:   return "ARDENNES WOODS (NIGHT)";
        case MAP_SUNSCORCH:  return "SUNSCORCH HARBOR (NIGHT)";
        case MAP_FORTRESS:   return "IX FORT BUNKER (INDOOR NIGHT)";
        default:             return "IX FORT BUNKER (INDOOR NIGHT)";
    }
}

void config_set_defaults(BattleConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->battle_id, sizeof(cfg->battle_id), "warsaw_1939_001");
    snprintf(cfg->map, sizeof(cfg->map), "fortress");
    cfg->map_id = MAP_FORTRESS; /* Launch straight into the Red-Lit Indoor WWII Bunker & Stepped DOOM Stone Citadel! */
    cfg->seed = 19390901u;
    cfg->player_side = SIDE_ATTACKER;
    cfg->mode = MODE_CONQUEST;

    snprintf(cfg->attacker.country, sizeof(cfg->attacker.country), "GER");
    cfg->attacker.manpower = 260;
    cfg->attacker.organisation = 85;
    cfg->attacker.equipment = 85;
    cfg->attacker.experience = 45;
    cfg->attacker.supply = 90;

    snprintf(cfg->defender.country, sizeof(cfg->defender.country), "POL");
    cfg->defender.manpower = 240;
    cfg->defender.organisation = 88;
    cfg->defender.equipment = 74;
    cfg->defender.experience = 48;
    cfg->defender.supply = 75;

    cfg->weather = WEATHER_CLEAR;
    cfg->time_of_day = TIME_MORNING;
    cfg->fortification = 2;

    cfg->npc_override = 0;
    cfg->benchmark_mode = false;
    cfg->benchmark_duration = 30.0f;
    cfg->headless_mode = false;
    cfg->res_preset = 1;
    snprintf(cfg->result_path, sizeof(cfg->result_path), "battle_result.json");
}

void settings_set_defaults(UserSettings *s) {
    s->mouse_sensitivity = 1.0f;
    s->invert_y = false;
    s->audio_volume = 0.50f;
    s->music_volume = 0.50f;
    s->fov_deg = 78.0f;
    s->res_preset = 1;
    s->smooth_textures = true;
    s->show_minimap = true;
    s->show_fps = false;
}

void config_res_dims(int preset, int *out_w, int *out_h) {
    switch (preset) {
        case 0:  *out_w = 640; *out_h = 360; break;
        case 2:  *out_w = 960; *out_h = 540; break;
        default: *out_w = 800; *out_h = 450; break;
    }
}

static const char *find_key_in_span(const char *start, const char *end, const char *key) {
    char pat[80];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    size_t plen = strlen(pat);
    const char *p = start;
    while (p < end) {
        const char *hit = strstr(p, pat);
        if (!hit || hit >= end) return NULL;
        const char *after = hit + plen;
        while (after < end && isspace((unsigned char)*after)) after++;
        if (after < end && *after == ':') {
            after++;
            while (after < end && isspace((unsigned char)*after)) after++;
            return after;
        }
        p = hit + 1;
    }
    return NULL;
}

static bool extract_string(const char *start, const char *end, const char *key,
                           char *out, size_t out_sz) {
    const char *v = find_key_in_span(start, end, key);
    if (!v || v >= end || *v != '"') return false;
    v++;
    size_t i = 0;
    while (v < end && *v != '"' && i + 1 < out_sz) {
        if (*v == '\\' && v + 1 < end) v++;
        out[i++] = *v++;
    }
    out[i] = '\0';
    return true;
}

static bool extract_int(const char *start, const char *end, const char *key, int *out) {
    const char *v = find_key_in_span(start, end, key);
    if (!v || v >= end) return false;
    char *ep = NULL;
    long val = strtol(v, &ep, 10);
    if (ep == v) return false;
    *out = (int)val;
    return true;
}

static bool find_object_span(const char *start, const char *end, const char *key,
                             const char **obj_start, const char **obj_end) {
    const char *v = find_key_in_span(start, end, key);
    if (!v || v >= end || *v != '{') return false;
    int depth = 0;
    const char *p = v;
    while (p < end) {
        if (*p == '{') depth++;
        else if (*p == '}') {
            depth--;
            if (depth == 0) {
                *obj_start = v;
                *obj_end = p + 1;
                return true;
            }
        }
        p++;
    }
    return false;
}

static void parse_force_block(const char *s, const char *e, ForceConfig *fc) {
    extract_string(s, e, "country", fc->country, sizeof(fc->country));
    extract_int(s, e, "manpower", &fc->manpower);
    extract_int(s, e, "organisation", &fc->organisation);
    extract_int(s, e, "equipment", &fc->equipment);
    extract_int(s, e, "experience", &fc->experience);
    extract_int(s, e, "supply", &fc->supply);
    fc->manpower     = fl_clampi(fc->manpower, 10, 1000);
    fc->organisation = fl_clampi(fc->organisation, 10, 100);
    fc->equipment    = fl_clampi(fc->equipment, 10, 100);
    fc->experience   = fl_clampi(fc->experience, 0, 100);
    fc->supply       = fl_clampi(fc->supply, 10, 100);
}

bool config_load_json(BattleConfig *cfg, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz <= 0 || sz > 1024 * 1024) { fclose(f); return false; }
    fseek(f, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return false; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[rd] = '\0';

    const char *end = buf + rd;
    extract_string(buf, end, "battle_id", cfg->battle_id, sizeof(cfg->battle_id));
    if (extract_string(buf, end, "map", cfg->map, sizeof(cfg->map))) {
        if (strcmp(cfg->map, "metropolis") == 0 || strcmp(cfg->map, "kaunas") == 0) cfg->map_id = MAP_METROPOLIS;
        else if (strcmp(cfg->map, "ardennes") == 0 || strcmp(cfg->map, "forest") == 0) cfg->map_id = MAP_ARDENNES;
        else if (strcmp(cfg->map, "sunscorch") == 0 || strcmp(cfg->map, "desert") == 0) cfg->map_id = MAP_SUNSCORCH;
        else cfg->map_id = MAP_CITADEL;
    }

    int seed_i = 0;
    if (extract_int(buf, end, "seed", &seed_i)) cfg->seed = (uint32_t)seed_i;

    char tmp[32];
    if (extract_string(buf, end, "player_side", tmp, sizeof(tmp))) {
        cfg->player_side = (strcmp(tmp, "defender") == 0) ? SIDE_DEFENDER : SIDE_ATTACKER;
    }
    if (extract_string(buf, end, "weather", tmp, sizeof(tmp))) {
        if (strcmp(tmp, "overcast") == 0) cfg->weather = WEATHER_OVERCAST;
        else if (strcmp(tmp, "smoke") == 0) cfg->weather = WEATHER_SMOKE;
        else cfg->weather = WEATHER_CLEAR;
    }
    if (extract_string(buf, end, "time_of_day", tmp, sizeof(tmp))) {
        if (strcmp(tmp, "dawn") == 0) cfg->time_of_day = TIME_DAWN;
        else if (strcmp(tmp, "afternoon") == 0) cfg->time_of_day = TIME_AFTERNOON;
        else if (strcmp(tmp, "dusk") == 0) cfg->time_of_day = TIME_DUSK;
        else cfg->time_of_day = TIME_MORNING;
    }
    extract_int(buf, end, "fortification", &cfg->fortification);
    cfg->fortification = fl_clampi(cfg->fortification, 0, 5);

    const char *os = NULL, *oe = NULL;
    if (find_object_span(buf, end, "attacker", &os, &oe)) parse_force_block(os, oe, &cfg->attacker);
    if (find_object_span(buf, end, "defender", &os, &oe)) parse_force_block(os, oe, &cfg->defender);

    free(buf);
    return true;
}

bool config_save_result_json(const BattleResult *res, const char *path) {
    if (!path || !path[0]) return false;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f,
        "{\n"
        "  \"battle_id\": \"%s\",\n"
        "  \"winner\": \"%s\",\n"
        "  \"duration_seconds\": %d,\n"
        "  \"objectives_captured\": %d,\n"
        "  \"attacker_casualties\": %d,\n"
        "  \"defender_casualties\": %d,\n"
        "  \"attacker_equipment_losses\": %d,\n"
        "  \"defender_equipment_losses\": %d,\n"
        "  \"attacker_organisation_remaining\": %d,\n"
        "  \"defender_organisation_remaining\": %d,\n"
        "  \"player_survived\": %s,\n"
        "  \"player_kills\": %d,\n"
        "  \"player_shots_fired\": %d,\n"
        "  \"player_shots_hit\": %d\n"
        "}\n",
        res->battle_id,
        res->winner == SIDE_ATTACKER ? "attacker" : "defender",
        res->duration_seconds,
        res->objectives_captured,
        res->attacker_casualties,
        res->defender_casualties,
        res->attacker_equipment_losses,
        res->defender_equipment_losses,
        res->attacker_organisation_remaining,
        res->defender_organisation_remaining,
        res->player_survived ? "true" : "false",
        res->player_kills,
        res->player_shots_fired,
        res->player_shots_hit
    );
    fclose(f);
    return true;
}

bool config_parse_cli(BattleConfig *cfg, int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--config") == 0 && i + 1 < argc) {
            snprintf(cfg->config_path, sizeof(cfg->config_path), "%s", argv[++i]);
            config_load_json(cfg, cfg->config_path);
        } else if (strcmp(a, "--result") == 0 && i + 1 < argc) {
            snprintf(cfg->result_path, sizeof(cfg->result_path), "%s", argv[++i]);
        } else if (strcmp(a, "--map") == 0 && i + 1 < argc) {
            const char *m = argv[++i];
            if (strcmp(m, "metropolis") == 0 || strcmp(m, "kaunas") == 0 || strcmp(m, "city") == 0) cfg->map_id = MAP_METROPOLIS;
            else if (strcmp(m, "ardennes") == 0 || strcmp(m, "forest") == 0) cfg->map_id = MAP_ARDENNES;
            else if (strcmp(m, "sunscorch") == 0 || strcmp(m, "desert") == 0) cfg->map_id = MAP_SUNSCORCH;
            else cfg->map_id = MAP_CITADEL;
        } else if (strcmp(a, "--seed") == 0 && i + 1 < argc) {
            cfg->seed = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(a, "--side") == 0 && i + 1 < argc) {
            const char *s = argv[++i];
            cfg->player_side = (strcmp(s, "defender") == 0) ? SIDE_DEFENDER : SIDE_ATTACKER;
        } else if (strcmp(a, "--npc-count") == 0 && i + 1 < argc) {
            cfg->npc_override = fl_clampi(atoi(argv[++i]), 2, MAX_NPCS);
        } else if (strcmp(a, "--benchmark") == 0) {
            cfg->benchmark_mode = true;
            cfg->headless_mode = true;
        } else if (strcmp(a, "--duration") == 0 && i + 1 < argc) {
            cfg->benchmark_duration = fl_clampf((float)atof(argv[++i]), 1.0f, 600.0f);
        } else if (strcmp(a, "--headless") == 0) {
            cfg->headless_mode = true;
        } else if (strcmp(a, "--screenshot") == 0 && i + 1 < argc) {
            snprintf(cfg->screenshot_path, sizeof(cfg->screenshot_path), "%s", argv[++i]);
            cfg->headless_mode = true;
        } else if (strcmp(a, "--frames") == 0 && i + 1 < argc) {
            cfg->screenshot_frames = atoi(argv[++i]);
        } else if (strcmp(a, "--res") == 0 && i + 1 < argc) {
            const char *r = argv[++i];
            if (strcmp(r, "320") == 0 || strcmp(r, "low") == 0) cfg->res_preset = 0;
            else if (strcmp(r, "640") == 0 || strcmp(r, "high") == 0) cfg->res_preset = 2;
            else cfg->res_preset = 1;
        } else if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
            printf("PROJECT FRONTLINE — Ultra-Compact WWII Tactical FPS\n"
                   "Usage: frontline [options]\n"
                   "  --map citadel|metropolis|ardennes|sunscorch\n"
                   "  --config <path.json>     Load HOI4-compatible battle config\n"
                   "  --result <path.json>     Output battle result JSON path\n"
                   "  --seed <uint>            Deterministic random seed\n"
                   "  --side attacker|defender Choose player side\n"
                   "  --npc-count <N>          Override active NPC count (2..512)\n"
                   "  --res low|med|high       Internal resolution (640|800|960)\n"
                   "  --benchmark              Run deterministic headless benchmark\n"
                   "  --duration <sec>         Benchmark duration in seconds\n"
                   "  --screenshot <dir>       Render showcase screenshots (PPM)\n");
            return false;
        }
    }
    return true;
}
