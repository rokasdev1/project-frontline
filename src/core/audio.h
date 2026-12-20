#ifndef FRONTLINE_AUDIO_H
#define FRONTLINE_AUDIO_H

#include "types.h"

typedef enum {
    SFX_RIFLE = 0,
    SFX_SMG,
    SFX_PISTOL,
    SFX_MINIGUN,
    SFX_RELOAD,
    SFX_FOOTSTEP,
    SFX_IMPACT,
    SFX_DISTANT_GUN,
    SFX_DISTANT_ARTY,
    SFX_HIT_CONFIRM,
    SFX_PLAYER_HURT,
    SFX_OBJ_CAPTURE,
    SFX_UI_CLICK,
    SFX_EXPLOSION,
    SFX_SHELL_WHISTLE,
    SFX_GRENADE_BOUNCE,
    SFX_BOLT_CYCLE,
    SFX_KILL_CHIME,
    SFX_MELEE_SWIPE,
    SFX_BULLET_WHIZ,
    SFX_HELMET_PING,
    SFX_LOOT_OPEN,
    SFX_LOOT_LEGENDARY,
    SFX_VEHICLE_HORN,
    SFX_VEHICLE_IMPACT,
    SFX_ROCKET_FIRE,
    SFX_WALL_CRUMBLE,
    SFX_SPOT_PING,
    SFX_RADIO_CALLIN,
    SFX_GADGET_DROP,
    SFX_TANK_CANNON,
    SFX_STUKA_SIREN,
    SFX_THUNDER,
    SFX_COUNT
} SfxId;

#define AUDIO_MAX_VOICES 28
#define AUDIO_CMD_RING   64

typedef struct {
    int16_t *samples;
    int      length;
} SfxBuffer;

typedef struct {
    bool   active;
    uint8_t sfx_id;
    uint8_t priority;
    float  pos;
    float  rate;
    float  gain_l;
    float  gain_r;
} AudioVoice;

typedef struct {
    uint8_t sfx_id;
    uint8_t priority;
    float   gain_l;
    float   gain_r;
    float   rate;
} AudioCmd;

typedef struct {
    SfxBuffer  sfx[SFX_COUNT];
    int16_t   *sample_arena;
    size_t     arena_bytes;

    AudioVoice voices[AUDIO_MAX_VOICES];
    AudioCmd   cmd_ring[AUDIO_CMD_RING];
    volatile uint32_t cmd_write;
    volatile uint32_t cmd_read;

    float      master_volume;
    float      music_volume;
    bool       ambient_enabled;
    uint32_t   amb_rng;
    float      amb_lp;

    /* Real-time zero-RAM WWII 4-cylinder Jeep engine synthesizer */
    bool       engine_active;
    float      engine_rpm;      /* 0.0 (idle) .. 1.0 (full throttle) */
    float      engine_phase;
    float      engine_lp;

    /* Streaming IMA-ADPCM music decoder */
    uint32_t   bgm_sample_idx;
    int32_t    bgm_pred;
    int32_t    bgm_step_idx;
    float      bgm_prev_s;
    float      bgm_curr_s;
    float      bgm_frac;
    float      bgm_lp;

    float      listener_x;
    float      listener_y;
    float      listener_yaw;
} AudioEngine;

void audio_init(AudioEngine *ae, uint32_t seed);
void audio_shutdown(AudioEngine *ae);
void audio_set_listener(AudioEngine *ae, float x, float y, float yaw);
void audio_set_volume(AudioEngine *ae, float vol);
void audio_set_music_volume(AudioEngine *ae, float vol);
void audio_set_engine(AudioEngine *ae, bool active, float rpm_norm);

void audio_play_2d(AudioEngine *ae, SfxId id, float gain, float pitch, uint8_t priority);
void audio_play_3d(AudioEngine *ae, SfxId id, float wx, float wy, float gain, uint8_t priority);

void audio_mix(AudioEngine *ae, int16_t *out_stereo, int num_frames);

#endif /* FRONTLINE_AUDIO_H */
