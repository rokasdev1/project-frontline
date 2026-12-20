#include "audio.h"
#include "bgm_data.h"
#include <stdlib.h>
#include <string.h>

static const int16_t IMA_STEP[89] = {
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,
    50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,
    337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,
    2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,
    15289,16818,18500,20350,22385,24623,27086,29794,32767
};
static const int8_t IMA_INDEX[16] = {-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8};

static float bgm_decode_next(AudioEngine *ae) {
    if (ae->bgm_sample_idx >= (uint32_t)BGM_NUM_SAMPLES) {
        ae->bgm_sample_idx = 0;
        ae->bgm_pred = 0;
        ae->bgm_step_idx = 0;
    }
    uint32_t si = ae->bgm_sample_idx++;
    uint8_t byte = BGM_ADPCM_DATA[si >> 1];
    uint8_t nib = (si & 1u) ? (byte >> 4) : (byte & 0x0Fu);
    int32_t step = IMA_STEP[ae->bgm_step_idx];
    int32_t diff = step >> 3;
    if (nib & 4) diff += step;
    if (nib & 2) diff += step >> 1;
    if (nib & 1) diff += step >> 2;
    if (nib & 8) ae->bgm_pred -= diff;
    else         ae->bgm_pred += diff;
    if (ae->bgm_pred > 32767) ae->bgm_pred = 32767;
    else if (ae->bgm_pred < -32768) ae->bgm_pred = -32768;
    ae->bgm_step_idx += IMA_INDEX[nib];
    if (ae->bgm_step_idx < 0) ae->bgm_step_idx = 0;
    else if (ae->bgm_step_idx > 88) ae->bgm_step_idx = 88;
    return (float)ae->bgm_pred * (1.0f / 32768.0f);
}

static float synth_noise(Rng *r) { return rng_f01(r) * 2.0f - 1.0f; }

static int16_t f_to_s16(float v) {
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    return (int16_t)(v * 32000.0f);
}

/* Rich multi-layered cinematic WWII gunshot DSP synthesizer:
   transient breech snap + sub-bass chest thump + mechanical bolt clack + multi-tap canyon echo! */
static void gen_gunshot_pro(int16_t *dst, int len, Rng *r, float punch_hz, float sub_hz,
                            float crack_decay, float tail_decay, float lp_alpha, float clack_gain) {
    float lp1 = 0.0f, lp2 = 0.0f, hp = 0.0f, prev_n = 0.0f;
    float ph1 = 0.0f, ph2 = 0.0f;
    for (int i = 0; i < len; i++) {
        float t = (float)i / (float)AUDIO_SAMPLE_RATE;
        float n = synth_noise(r);
        /* Crisp high-pass supersonic muzzle blast transient */
        hp = 0.72f * (hp + n - prev_n);
        prev_n = n;

        float env_snap  = expf(-t * (crack_decay * 1.65f));
        float env_crack = expf(-t * crack_decay);
        float env_tail  = expf(-t * tail_decay);
        float env_punch = expf(-t * 32.0f);
        float env_sub   = expf(-t * 16.0f);

        float f1 = punch_hz * (0.38f + 0.62f * expf(-t * 34.0f));
        float f2 = sub_hz   * (0.48f + 0.52f * expf(-t * 18.0f));
        ph1 += FL_TAU * f1 / (float)AUDIO_SAMPLE_RATE;
        ph2 += FL_TAU * f2 / (float)AUDIO_SAMPLE_RATE;

        float punch = sinf(ph1) * env_punch * 0.78f + sinf(ph2) * env_sub * 0.52f;
        float mech  = (sinf(FL_TAU * 1950.0f * t) * 0.5f + sinf(FL_TAU * 3120.0f * t) * 0.3f) * expf(-t * 95.0f) * clack_gain;

        lp1 += (n - lp1) * lp_alpha;
        lp2 += (lp1 - lp2) * 0.13f;

        /* Dual-tap street / valley reverberation tail (72ms + 165ms) */
        float echo = 0.0f;
        if (i > 1580) echo += ((float)dst[i - 1580] / 32000.0f) * 0.24f;
        if (i > 3640) echo += ((float)dst[i - 3640] / 32000.0f) * 0.15f;

        float s = hp * env_snap * 0.95f + n * env_crack * 0.72f + lp1 * env_tail * 0.58f +
                  lp2 * env_tail * 0.45f + punch + mech + echo;
        /* Warm analog-style saturation */
        s = tanhf(s * 1.25f);
        dst[i] = f_to_s16(s * 0.96f);
    }
}

void audio_init(AudioEngine *ae, uint32_t seed) {
    memset(ae, 0, sizeof(*ae));
    ae->master_volume = 0.50f;
    ae->music_volume = 0.50f;
    ae->ambient_enabled = true;
    ae->amb_rng = seed ^ 0xA0D10u;

    static const int LENS[SFX_COUNT] = {
        [SFX_RIFLE]          = 13230, /* 0.60s authoritative rifle boom + valley tail */
        [SFX_SMG]            = 6615,  /* 0.30s punchy SMG bark + bolt clack */
        [SFX_PISTOL]         = 7717,  /* 0.35s snappy sidearm crack */
        [SFX_MINIGUN]        = 4850,  /* 0.22s throaty rotary cannon + motor whine */
        [SFX_RELOAD]         = 9922,  /* 0.45s crisp steel mag release & slam */
        [SFX_FOOTSTEP]       = 2800,  /* 0.13s */
        [SFX_IMPACT]         = 4850,  /* 0.22s stone chip + ricochet */
        [SFX_DISTANT_GUN]    = 13230, /* 0.60s */
        [SFX_DISTANT_ARTY]   = 30870, /* 1.40s deep rolling artillery thunder */
        [SFX_HIT_CONFIRM]    = 2205,  /* 0.10s */
        [SFX_PLAYER_HURT]    = 6615,  /* 0.30s visceral hit thud + sting */
        [SFX_OBJ_CAPTURE]    = 17640, /* 0.80s */
        [SFX_UI_CLICK]       = 1400,  /* 0.06s */
        [SFX_EXPLOSION]      = 33075, /* 1.50s seismic detonation + shockwave + debris */
        [SFX_SHELL_WHISTLE]  = 19845, /* 0.90s */
        [SFX_GRENADE_BOUNCE] = 2400,  /* 0.11s */
        [SFX_BOLT_CYCLE]     = 8158,  /* 0.37s */
        [SFX_KILL_CHIME]     = 3307,  /* 0.15s */
        [SFX_MELEE_SWIPE]    = 4410,  /* 0.20s */
        [SFX_BULLET_WHIZ]    = 3600,  /* 0.16s */
        [SFX_HELMET_PING]    = 5292,  /* 0.24s resonant hollow steel DING! */
        [SFX_LOOT_OPEN]      = 12127, /* 0.55s */
        [SFX_LOOT_LEGENDARY] = 19845, /* 0.90s */
        [SFX_VEHICLE_HORN]   = 11025, /* 0.50s vintage WWII dual-tone Jeep horn! */
        [SFX_VEHICLE_IMPACT] = 8820,  /* 0.40s heavy metallic crunch & thud */
        [SFX_ROCKET_FIRE]    = 15435, /* 0.70s Panzerfaust propellant WHOOSH + tube blast */
        [SFX_WALL_CRUMBLE]   = 19845, /* 0.90s heavy falling brick & masonry collapse */
        [SFX_SPOT_PING]      = 3528,  /* 0.16s crisp Battlefield tactical spot blip */
        [SFX_RADIO_CALLIN]   = 13230, /* 0.60s WWII field radio static squelch + confirm */
        [SFX_GADGET_DROP]    = 5512,  /* 0.25s heavy medkit/ammo crate thump + latch */
        [SFX_TANK_CANNON]    = 28665, /* 1.30s thunderous 88mm HE tank cannon boom + breech ring */
        [SFX_STUKA_SIREN]    = 39690, /* 1.80s iconic screaming Stuka Jericho dive-bomber siren! */
        [SFX_THUNDER]        = 44100  /* 2.00s deep rolling lightning crack & thunderstorm rumble */
    };

    size_t total_samples = 0;
    for (int i = 0; i < SFX_COUNT; i++) total_samples += (size_t)LENS[i];
    ae->arena_bytes = total_samples * sizeof(int16_t);
    ae->sample_arena = (int16_t *)calloc(total_samples, sizeof(int16_t));
    if (!ae->sample_arena) return;

    int16_t *cur = ae->sample_arena;
    for (int i = 0; i < SFX_COUNT; i++) {
        ae->sfx[i].samples = cur;
        ae->sfx[i].length  = LENS[i];
        cur += LENS[i];
    }

    Rng r;
    rng_seed(&r, seed ^ 0x5F5F1939u);

    /* Upgraded High-Impact Pro Weapon Sounds */
    gen_gunshot_pro(ae->sfx[SFX_RIFLE].samples,       LENS[SFX_RIFLE],       &r, 150.0f, 68.0f, 34.0f, 6.2f, 0.34f, 0.45f);
    gen_gunshot_pro(ae->sfx[SFX_SMG].samples,         LENS[SFX_SMG],         &r, 215.0f, 92.0f, 54.0f, 14.5f, 0.44f, 0.65f);
    gen_gunshot_pro(ae->sfx[SFX_PISTOL].samples,      LENS[SFX_PISTOL],      &r, 265.0f, 108.0f, 48.0f, 11.5f, 0.38f, 0.50f);
    gen_gunshot_pro(ae->sfx[SFX_DISTANT_GUN].samples, LENS[SFX_DISTANT_GUN], &r, 105.0f, 56.0f, 14.0f, 4.8f, 0.09f, 0.0f);

    /* Minigun: deep rotary cannon bark + twin electric motor whine */
    {
        int16_t *d = ae->sfx[SFX_MINIGUN].samples;
        int n = LENS[SFX_MINIGUN];
        gen_gunshot_pro(d, n, &r, 172.0f, 76.0f, 62.0f, 18.0f, 0.42f, 0.55f);
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float base = (float)d[i] / 32000.0f;
            float whir = (sinf(FL_TAU * 315.0f * t) * 0.24f + sinf(FL_TAU * 630.0f * t) * 0.14f) * expf(-t * 9.0f);
            d[i] = f_to_s16(tanhf((base * 0.95f + whir) * 1.1f));
        }
    }

    /* Reload: crisp steel magazine click + lock slam */
    {
        int16_t *d = ae->sfx[SFX_RELOAD].samples;
        int n = LENS[SFX_RELOAD];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float s = 0.0f;
            if (t < 0.14f) {
                float e = expf(-t * 46.0f);
                s += (sinf(t * FL_TAU * 1180.0f) * 0.48f + synth_noise(&r) * 0.55f) * e;
            }
            if (t > 0.22f) {
                float dt = t - 0.22f;
                float e = expf(-dt * 38.0f);
                s += (sinf(dt * FL_TAU * 780.0f) * 0.55f + sinf(dt * FL_TAU * 2240.0f) * 0.35f + synth_noise(&r) * 0.42f) * e;
            }
            d[i] = f_to_s16(s * 0.80f);
        }
    }

    /* Footstep: weighty boot impact + grit scuff */
    {
        int16_t *d = ae->sfx[SFX_FOOTSTEP].samples;
        int n = LENS[SFX_FOOTSTEP];
        float lp = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float env = sinf(FL_PI * fl_clampf(t / 0.11f, 0.0f, 1.0f)) * expf(-t * 17.0f);
            float wn = synth_noise(&r);
            lp += (wn - lp) * 0.24f;
            float thud = sinf(t * FL_TAU * 88.0f) * expf(-t * 30.0f) * 0.60f;
            d[i] = f_to_s16((lp * 0.78f + thud) * env * 0.82f);
        }
    }

    /* Bullet impact + metallic ricochet zing */
    {
        int16_t *d = ae->sfx[SFX_IMPACT].samples;
        int n = LENS[SFX_IMPACT];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float chip = synth_noise(&r) * expf(-t * 44.0f) * 0.85f;
            float ping = sinf(FL_TAU * (2150.0f - t * 3800.0f) * t) * expf(-t * 20.0f) * 0.38f;
            d[i] = f_to_s16((chip + ping) * 0.88f);
        }
    }

    /* Distant rolling artillery thunder */
    {
        int16_t *d = ae->sfx[SFX_DISTANT_ARTY].samples;
        int n = LENS[SFX_DISTANT_ARTY];
        float lp1 = 0.0f, lp2 = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp1 += (wn - lp1) * 0.032f;
            lp2 += (lp1 - lp2) * 0.042f;
            float boom = sinf(FL_TAU * (52.0f - t * 18.0f) * t) * expf(-t * 2.4f) * 0.65f;
            float env = (t < 0.025f ? t / 0.025f : 1.0f) * expf(-t * 1.85f);
            d[i] = f_to_s16(tanhf((lp2 * 4.5f + boom) * env * 1.15f));
        }
    }

    /* Hit confirm */
    {
        int16_t *d = ae->sfx[SFX_HIT_CONFIRM].samples;
        int n = LENS[SFX_HIT_CONFIRM];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float s = (sinf(FL_TAU * 420.0f * t) * 0.62f + synth_noise(&r) * 0.35f) * expf(-t * 48.0f);
            d[i] = f_to_s16(s * 0.72f);
        }
    }

    /* Player hurt: punchy supersonic impact snap + heavy chest thump */
    {
        int16_t *d = ae->sfx[SFX_PLAYER_HURT].samples;
        int n = LENS[SFX_PLAYER_HURT];
        float lp = 0.0f, ph = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp += (wn - lp) * 0.24f;
            float snap = wn * expf(-t * 95.0f) * 1.2f;
            float thud_f = 52.0f + 140.0f * expf(-t * 25.0f);
            ph += FL_TAU * thud_f / (float)AUDIO_SAMPLE_RATE;
            float thud = sinf(ph) * expf(-t * 13.0f) * 1.1f;
            float crunch = lp * expf(-t * 19.0f) * 0.90f;
            float sting = sinf(FL_TAU * 940.0f * t) * expf(-t * 32.0f) * 0.28f;
            d[i] = f_to_s16(tanhf((snap + thud + crunch + sting) * 0.95f));
        }
    }

    /* Objective captured: brass WWII radio fanfare */
    {
        int16_t *d = ae->sfx[SFX_OBJ_CAPTURE].samples;
        int n = LENS[SFX_OBJ_CAPTURE];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float f = (t < 0.22f) ? 392.0f : ((t < 0.44f) ? 493.88f : 587.33f);
            float lt = (t < 0.22f) ? t : ((t < 0.44f) ? t - 0.22f : t - 0.44f);
            float env = (lt < 0.015f ? lt / 0.015f : 1.0f) * expf(-lt * 4.2f);
            float brass = sinf(FL_TAU * f * t) * 0.55f + sinf(FL_TAU * f * 2.0f * t) * 0.28f + sinf(FL_TAU * f * 3.0f * t) * 0.14f;
            d[i] = f_to_s16(brass * env * 0.72f);
        }
    }

    /* UI click */
    {
        int16_t *d = ae->sfx[SFX_UI_CLICK].samples;
        int n = LENS[SFX_UI_CLICK];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float s = (sinf(FL_TAU * 980.0f * t) * 0.5f + synth_noise(&r) * 0.4f) * expf(-t * 85.0f);
            d[i] = f_to_s16(s * 0.55f);
        }
    }

    /* CINEMA-GRADE EXPLOSION: huge sub-bass drop + shockwave transient + roaring fire + falling debris! */
    {
        int16_t *d = ae->sfx[SFX_EXPLOSION].samples;
        int n = LENS[SFX_EXPLOSION];
        float lp1 = 0.0f, lp2 = 0.0f, ph = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp1 += (wn - lp1) * 0.10f;
            lp2 += (lp1 - lp2) * 0.055f;
            float sub_f = 104.0f * expf(-t * 5.8f) + 22.0f;
            ph += FL_TAU * sub_f / (float)AUDIO_SAMPLE_RATE;
            float sub = sinf(ph) * expf(-t * 2.8f) * 1.15f;
            float crack = wn * expf(-t * 26.0f) * 1.35f;
            float roar  = (lp1 * 0.95f + lp2 * 2.8f) * expf(-t * 1.95f);
            float debris = (t > 0.24f && (rng_u32(&r) & 11u) == 0) ? wn * expf(-(t - 0.24f) * 2.8f) * 0.65f : 0.0f;
            float echo = (i > 4200) ? ((float)d[i - 4200] / 32000.0f) * 0.22f : 0.0f;
            d[i] = f_to_s16(tanhf((crack + sub + roar + debris + echo) * 1.05f));
        }
    }

    /* Shell whistle */
    {
        int16_t *d = ae->sfx[SFX_SHELL_WHISTLE].samples;
        int n = LENS[SFX_SHELL_WHISTLE];
        float ph = 0.0f, lp = 0.0f;
        for (int i = 0; i < n; i++) {
            float u = (float)i / (float)n;
            float freq = 1520.0f - u * 1020.0f;
            ph += FL_TAU * freq / (float)AUDIO_SAMPLE_RATE;
            lp += (synth_noise(&r) - lp) * 0.18f;
            float env = sinf(u * FL_PI) * (0.35f + 0.65f * u);
            d[i] = f_to_s16((sinf(ph) * 0.54f + sinf(ph * 2.01f) * 0.15f + lp * 0.38f) * env * 0.76f);
        }
    }

    /* Grenade bounce */
    {
        int16_t *d = ae->sfx[SFX_GRENADE_BOUNCE].samples;
        int n = LENS[SFX_GRENADE_BOUNCE];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float ring = (sinf(FL_TAU * 1680.0f * t) * 0.48f + sinf(FL_TAU * 2940.0f * t) * 0.32f) * expf(-t * 44.0f);
            float tap  = synth_noise(&r) * expf(-t * 90.0f) * 0.58f;
            d[i] = f_to_s16((ring + tap) * 0.80f);
        }
    }

    /* Bolt cycle */
    {
        int16_t *d = ae->sfx[SFX_BOLT_CYCLE].samples;
        int n = LENS[SFX_BOLT_CYCLE];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float s = 0.0f;
            if (t < 0.12f) s += (sinf(FL_TAU * 1450.0f * t) * 0.45f + synth_noise(&r) * 0.52f) * expf(-t * 52.0f);
            if (t > 0.17f) {
                float dt = t - 0.17f;
                s += (sinf(FL_TAU * 1100.0f * dt) * 0.48f + sinf(FL_TAU * 2420.0f * dt) * 0.28f + synth_noise(&r) * 0.45f) * expf(-dt * 45.0f);
            }
            d[i] = f_to_s16(s * 0.64f);
        }
    }

    /* Kill chime */
    {
        int16_t *d = ae->sfx[SFX_KILL_CHIME].samples;
        int n = LENS[SFX_KILL_CHIME];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float ding = (sinf(FL_TAU * 1320.0f * t) * 0.48f + sinf(FL_TAU * 1980.0f * t) * 0.38f) * expf(-t * 26.0f);
            float thmp = sinf(FL_TAU * 240.0f * t) * expf(-t * 42.0f) * 0.45f;
            d[i] = f_to_s16((ding + thmp) * 0.78f);
        }
    }

    /* Melee swipe */
    {
        int16_t *d = ae->sfx[SFX_MELEE_SWIPE].samples;
        int n = LENS[SFX_MELEE_SWIPE];
        float lp = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float u = (float)i / (float)n;
            lp += (synth_noise(&r) - lp) * (0.12f + 0.35f * sinf(u * FL_PI));
            float steel_s = sinf(FL_TAU * (1650.0f - u * 950.0f) * t) * 0.28f;
            d[i] = f_to_s16((lp * 0.92f + steel_s) * sinf(u * FL_PI) * 0.88f);
        }
    }

    /* Supersonic bullet whip-crack & Doppler whiz */
    {
        int16_t *d = ae->sfx[SFX_BULLET_WHIZ].samples;
        int n = LENS[SFX_BULLET_WHIZ];
        float lp = 0.0f, ph = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float u = (float)i / (float)n;
            float wn = synth_noise(&r);
            lp += (wn - lp) * 0.28f;
            float crack = wn * expf(-t * 145.0f) * 1.25f;
            float wf = 2600.0f - u * 1850.0f;
            ph += FL_TAU * wf / (float)AUDIO_SAMPLE_RATE;
            float whiz = (sinf(ph) * 0.38f + (wn - lp) * 0.68f) * sinf(u * FL_PI) * 0.70f;
            d[i] = f_to_s16(tanhf((crack + whiz) * 0.95f));
        }
    }

    /* Headshot hollow steel helmet DING! */
    {
        int16_t *d = ae->sfx[SFX_HELMET_PING].samples;
        int n = LENS[SFX_HELMET_PING];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float ring = sinf(FL_TAU * 1860.0f * t) * 0.58f +
                         sinf(FL_TAU * 2820.0f * t) * 0.38f +
                         sinf(FL_TAU * 4240.0f * t) * 0.24f;
            float hit  = synth_noise(&r) * expf(-t * 95.0f) * 0.80f;
            d[i] = f_to_s16(tanhf((ring * expf(-t * 12.5f) + hit) * 1.05f));
        }
    }

    /* Loot Open */
    {
        int16_t *d = ae->sfx[SFX_LOOT_OPEN].samples;
        int n = LENS[SFX_LOOT_OPEN];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float pop = synth_noise(&r) * expf(-t * 60.0f) * 0.55f;
            float f1 = (t < 0.14f) ? 523.25f : ((t < 0.28f) ? 659.25f : 783.99f);
            float sh = (sinf(FL_TAU * f1 * t) * 0.52f + sinf(FL_TAU * f1 * 2.0f * t) * 0.30f) * expf(-t * 3.5f);
            d[i] = f_to_s16((pop + sh) * 0.88f);
        }
    }

    /* Epic / Legendary Fanfare */
    {
        int16_t *d = ae->sfx[SFX_LOOT_LEGENDARY].samples;
        int n = LENS[SFX_LOOT_LEGENDARY];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float env = (t < 0.025f ? t / 0.025f : 1.0f) * expf(-t * 2.4f);
            float chord = sinf(FL_TAU * 523.25f * t) * 0.32f +
                          sinf(FL_TAU * 659.25f * t) * 0.28f +
                          sinf(FL_TAU * 783.99f * t) * 0.28f +
                          sinf(FL_TAU * 1046.5f * t) * 0.24f +
                          sinf(FL_TAU * 1174.6f * t) * 0.18f * (t > 0.10f ? 1.0f : 0.0f);
            d[i] = f_to_s16(chord * env * 0.94f);
        }
    }

    /* Vintage Dual-Tone WWII Jeep Horn (340Hz + 425Hz brass reed honk!) */
    {
        int16_t *d = ae->sfx[SFX_VEHICLE_HORN].samples;
        int n = LENS[SFX_VEHICLE_HORN];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float u = (float)i / (float)n;
            float env = (u < 0.06f ? u / 0.06f : (u > 0.85f ? (1.0f - u) / 0.15f : 1.0f));
            float h1 = tanhf(sinf(FL_TAU * 340.0f * t) * 2.4f) * 0.45f;
            float h2 = tanhf(sinf(FL_TAU * 425.0f * t) * 2.4f) * 0.42f;
            d[i] = f_to_s16((h1 + h2) * env * 0.62f);
        }
    }

    /* Heavy Vehicle Impact / Roadkill Crunch */
    {
        int16_t *d = ae->sfx[SFX_VEHICLE_IMPACT].samples;
        int n = LENS[SFX_VEHICLE_IMPACT];
        float lp = 0.0f, ph = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp += (wn - lp) * 0.18f;
            float f = 140.0f * expf(-t * 14.0f) + 42.0f;
            ph += FL_TAU * f / (float)AUDIO_SAMPLE_RATE;
            float s = sinf(ph) * expf(-t * 10.0f) * 0.95f + lp * expf(-t * 14.0f) * 0.85f +
                      sinf(FL_TAU * 680.0f * t) * expf(-t * 28.0f) * 0.35f;
            d[i] = f_to_s16(tanhf(s * 1.15f));
        }
    }

    /* Panzerfaust Rocket Launch: tube ignition thump + roaring pressurized rocket whoosh! */
    {
        int16_t *d = ae->sfx[SFX_ROCKET_FIRE].samples;
        int n = LENS[SFX_ROCKET_FIRE];
        float lp = 0.0f, hp = 0.0f, prev = 0.0f, ph = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp += (wn - lp) * 0.22f;
            hp = 0.78f * (hp + wn - prev); prev = wn;
            float f = 185.0f * expf(-t * 16.0f) + 54.0f;
            ph += FL_TAU * f / (float)AUDIO_SAMPLE_RATE;
            float thump = sinf(ph) * expf(-t * 14.0f) * 0.95f;
            float whoosh_env = (t < 0.04f ? t / 0.04f : 1.0f) * expf(-t * 4.2f);
            float whoosh = (lp * 1.15f + hp * 0.55f) * whoosh_env;
            d[i] = f_to_s16(tanhf((thump + whoosh) * 1.15f));
        }
    }

    /* Destructible Building Wall Collapse: deep rubble rumble + cascading falling bricks! */
    {
        int16_t *d = ae->sfx[SFX_WALL_CRUMBLE].samples;
        int n = LENS[SFX_WALL_CRUMBLE];
        float lp1 = 0.0f, lp2 = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp1 += (wn - lp1) * 0.14f;
            lp2 += (lp1 - lp2) * 0.07f;
            float rumble = lp2 * 3.4f * expf(-t * 2.2f);
            float clatter = ((rng_u32(&r) & 7u) == 0) ? wn * expf(-t * 2.0f) * 0.85f : 0.0f;
            float env = (t < 0.03f ? t / 0.03f : 1.0f);
            d[i] = f_to_s16(tanhf((rumble + clatter) * env * 0.95f));
        }
    }

    /* Battlefield 3D Enemy Spot Ping */
    {
        int16_t *d = ae->sfx[SFX_SPOT_PING].samples;
        int n = LENS[SFX_SPOT_PING];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float f = (t < 0.06f) ? 880.0f : 1320.0f;
            float s = sinf(FL_TAU * f * t) * expf(-t * 26.0f);
            d[i] = f_to_s16(s * 0.72f);
        }
    }

    /* WWII Field Radio Squelch + Call-In Confirmation */
    {
        int16_t *d = ae->sfx[SFX_RADIO_CALLIN].samples;
        int n = LENS[SFX_RADIO_CALLIN];
        float bp = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            bp += (wn - bp) * 0.35f;
            float sq = (t < 0.12f || t > 0.48f) ? bp * 0.65f : bp * 0.18f;
            float tone = (t > 0.12f && t < 0.45f)
                         ? sinf(FL_TAU * ((t < 0.28f) ? 620.0f : 840.0f) * t) * 0.48f : 0.0f;
            d[i] = f_to_s16(tanhf((sq + tone) * 0.9f));
        }
    }

    /* Deployable Medkit / Ammo Crate Thump + Steel Latch */
    {
        int16_t *d = ae->sfx[SFX_GADGET_DROP].samples;
        int n = LENS[SFX_GADGET_DROP];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float thud = sinf(FL_TAU * (120.0f - t * 240.0f) * t) * expf(-t * 24.0f) * 0.8f;
            float latch = (t > 0.09f) ? sinf(FL_TAU * 1650.0f * t) * expf(-(t - 0.09f) * 55.0f) * 0.45f : 0.0f;
            d[i] = f_to_s16((thud + latch) * 0.85f);
        }
    }

    /* 88mm Heavy Tank Cannon: seismic sub-bass blast + steel breech clang + rolling city echo */
    {
        int16_t *d = ae->sfx[SFX_TANK_CANNON].samples;
        int n = LENS[SFX_TANK_CANNON];
        float lp1 = 0.0f, lp2 = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp1 += (wn - lp1) * 0.08f;
            lp2 += (lp1 - lp2) * 0.05f;
            float crack = wn * expf(-t * 36.0f) * 0.95f;
            float sub   = sinf(FL_TAU * (58.0f - t * 22.0f) * t) * expf(-t * 4.5f) * 1.10f;
            float clang = (t > 0.28f) ? sinf(FL_TAU * 940.0f * (t - 0.28f)) * expf(-(t - 0.28f) * 24.0f) * 0.35f : 0.0f;
            float echo  = lp2 * 3.8f * expf(-t * 2.2f);
            d[i] = f_to_s16(tanhf((crack + sub + echo + clang) * 1.25f));
        }
    }

    /* Iconic WWII Stuka Ju-87 Jericho Trumpet Dive-Bomber Siren! */
    {
        int16_t *d = ae->sfx[SFX_STUKA_SIREN].samples;
        int n = LENS[SFX_STUKA_SIREN];
        float ph = 0.0f, ph2 = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float u = t / 1.80f;
            float freq = 860.0f - 480.0f * u * u;
            ph  += FL_TAU * freq / (float)AUDIO_SAMPLE_RATE;
            ph2 += FL_TAU * (freq * 1.505f) / (float)AUDIO_SAMPLE_RATE;
            float env = sinf(FL_PI * fl_clampf(u, 0.0f, 1.0f));
            float engine = sinf(FL_TAU * (118.0f - 30.0f * u) * t) * 0.25f;
            float wail = (sinf(ph) * 0.65f + sinf(ph2) * 0.28f + synth_noise(&r) * 0.08f);
            d[i] = f_to_s16(tanhf((wail + engine) * env * 0.95f));
        }
    }

    /* Rolling Storm Thunder Crack & Sub-Bass Rumble */
    {
        int16_t *d = ae->sfx[SFX_THUNDER].samples;
        int n = LENS[SFX_THUNDER];
        float lp1 = 0.0f, lp2 = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp1 += (wn - lp1) * 0.045f;
            lp2 += (lp1 - lp2) * 0.025f;
            float snap = wn * expf(-t * 14.0f) * 0.85f;
            float roll = lp2 * 5.2f * (0.65f + 0.35f * sinf(t * 7.5f)) * expf(-t * 1.15f);
            d[i] = f_to_s16(tanhf((snap + roll) * 1.1f));
        }
    }
}

void audio_shutdown(AudioEngine *ae) {
    free(ae->sample_arena);
    memset(ae, 0, sizeof(*ae));
}

void audio_set_listener(AudioEngine *ae, float x, float y, float yaw) {
    ae->listener_x = x;
    ae->listener_y = y;
    ae->listener_yaw = yaw;
}

void audio_set_volume(AudioEngine *ae, float vol) {
    ae->master_volume = fl_clampf(vol, 0.0f, 1.0f);
}

void audio_set_music_volume(AudioEngine *ae, float vol) {
    ae->music_volume = fl_clampf(vol, 0.0f, 1.0f);
}

void audio_set_engine(AudioEngine *ae, bool active, float rpm_norm) {
    ae->engine_active = active;
    ae->engine_rpm = fl_clampf(rpm_norm, 0.0f, 1.0f);
}

static void push_cmd(AudioEngine *ae, SfxId id, float gl, float gr, float rate, uint8_t prio) {
    if (!ae->sample_arena) return;
    uint32_t w = ae->cmd_write;
    uint32_t next = (w + 1) & (AUDIO_CMD_RING - 1);
    if (next == ae->cmd_read) return;
    ae->cmd_ring[w].sfx_id = (uint8_t)id;
    ae->cmd_ring[w].priority = prio;
    ae->cmd_ring[w].gain_l = gl;
    ae->cmd_ring[w].gain_r = gr;
    ae->cmd_ring[w].rate = rate;
    ae->cmd_write = next;
}

void audio_play_2d(AudioEngine *ae, SfxId id, float gain, float pitch, uint8_t priority) {
    push_cmd(ae, id, gain, gain, pitch, priority);
}

void audio_play_3d(AudioEngine *ae, SfxId id, float wx, float wy, float gain, uint8_t priority) {
    float dx = wx - ae->listener_x;
    float dy = wy - ae->listener_y;
    float d2 = dx * dx + dy * dy;
    if (d2 > 54.0f * 54.0f) return;

    float d = sqrtf(d2);
    if ((id == SFX_RIFLE || id == SFX_SMG || id == SFX_PISTOL) && d > 20.0f) {
        id = SFX_DISTANT_GUN;
        gain *= 0.65f;
    }

    float atten = 1.0f / (1.0f + d * 0.13f + d2 * 0.0035f);
    float eff = gain * atten;
    if (eff < 0.025f) return;

    float rx = -sinf(ae->listener_yaw);
    float ry =  cosf(ae->listener_yaw);
    float pan = (d > 0.2f) ? fl_clampf((dx * rx + dy * ry) / d, -1.0f, 1.0f) : 0.0f;
    float gl = eff * (0.72f - 0.35f * pan);
    float gr = eff * (0.72f + 0.35f * pan);

    ae->amb_rng ^= ae->amb_rng << 13;
    ae->amb_rng ^= ae->amb_rng >> 17;
    ae->amb_rng ^= ae->amb_rng << 5;
    float pitch = 0.93f + (float)(ae->amb_rng & 255u) * (0.14f / 255.0f);
    push_cmd(ae, id, gl, gr, pitch, priority);
}

static void drain_cmds(AudioEngine *ae) {
    while (ae->cmd_read != ae->cmd_write) {
        AudioCmd c = ae->cmd_ring[ae->cmd_read];
        ae->cmd_read = (ae->cmd_read + 1) & (AUDIO_CMD_RING - 1);

        int slot = -1;
        uint8_t lowest_p = 255;
        int lowest_i = -1;
        for (int i = 0; i < AUDIO_MAX_VOICES; i++) {
            if (!ae->voices[i].active) { slot = i; break; }
            if (ae->voices[i].priority < lowest_p) {
                lowest_p = ae->voices[i].priority;
                lowest_i = i;
            }
        }
        if (slot < 0 && lowest_i >= 0 && c.priority >= lowest_p) slot = lowest_i;
        if (slot >= 0) {
            ae->voices[slot].active = true;
            ae->voices[slot].sfx_id = c.sfx_id;
            ae->voices[slot].priority = c.priority;
            ae->voices[slot].pos = 0.0f;
            ae->voices[slot].rate = c.rate;
            ae->voices[slot].gain_l = c.gain_l;
            ae->voices[slot].gain_r = c.gain_r;
        }
    }
}

void audio_mix(AudioEngine *ae, int16_t *out_stereo, int num_frames) {
    drain_cmds(ae);
    float master = ae->master_volume;
    float mvol   = ae->music_volume;
    if (!ae->sample_arena || (master <= 0.001f && mvol <= 0.001f)) {
        memset(out_stereo, 0, (size_t)num_frames * 2 * sizeof(int16_t));
        return;
    }

    const float bgm_step = (float)BGM_SAMPLE_RATE / (float)AUDIO_SAMPLE_RATE;

    for (int f = 0; f < num_frames; f++) {
        float mix_l = 0.0f;
        float mix_r = 0.0f;

        if (mvol > 0.001f) {
            ae->bgm_frac += bgm_step;
            while (ae->bgm_frac >= 1.0f) {
                ae->bgm_frac -= 1.0f;
                ae->bgm_prev_s = ae->bgm_curr_s;
                ae->bgm_curr_s = bgm_decode_next(ae);
            }
            float raw_bgm = ae->bgm_prev_s + (ae->bgm_curr_s - ae->bgm_prev_s) * ae->bgm_frac;
            ae->bgm_lp += (raw_bgm - ae->bgm_lp) * 0.68f;
            float bm = ae->bgm_lp * mvol * 0.60f;
            mix_l += bm;
            mix_r += bm;
        }

        if (ae->ambient_enabled && master > 0.001f) {
            uint32_t x = ae->amb_rng;
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            ae->amb_rng = x;
            float wn = ((float)(int32_t)x * (1.0f / 2147483648.0f));
            ae->amb_lp += (wn - ae->amb_lp) * 0.008f;
            float amb = ae->amb_lp * 0.08f * master;
            mix_l += amb;
            mix_r += amb;
        }

        /* Live throaty 4-cylinder WWII Jeep Engine synth (idle chug -> full-throttle roar!) */
        if (ae->engine_active && master > 0.001f) {
            float hz = 34.0f + ae->engine_rpm * 76.0f;
            ae->engine_phase += FL_TAU * hz / (float)AUDIO_SAMPLE_RATE;
            if (ae->engine_phase > FL_TAU) ae->engine_phase -= FL_TAU;
            float p = ae->engine_phase;
            float raw_e = sinf(p) * 0.55f + sinf(p * 2.0f) * 0.32f + sinf(p * 3.0f) * 0.18f +
                          tanhf(sinf(p * 0.5f) * 2.2f) * 0.25f;
            ae->engine_lp += (raw_e - ae->engine_lp) * (0.14f + ae->engine_rpm * 0.22f);
            float egain = (0.16f + ae->engine_rpm * 0.22f) * master;
            mix_l += ae->engine_lp * egain;
            mix_r += ae->engine_lp * egain;
        }

        for (int v = 0; v < AUDIO_MAX_VOICES; v++) {
            AudioVoice *vc = &ae->voices[v];
            if (!vc->active) continue;
            const SfxBuffer *buf = &ae->sfx[vc->sfx_id];
            int idx = (int)vc->pos;
            if (idx >= buf->length - 1) {
                vc->active = false;
                continue;
            }
            float frac = vc->pos - (float)idx;
            float s0 = (float)buf->samples[idx];
            float s1 = (float)buf->samples[idx + 1];
            float smp = (s0 + (s1 - s0) * frac) * (1.0f / 32768.0f) * master;
            mix_l += smp * vc->gain_l;
            mix_r += smp * vc->gain_r;
            vc->pos += vc->rate;
        }

        /* Warm bus saturation prevents harsh digital clipping during massive firefights */
        mix_l = tanhf(mix_l * 0.92f);
        mix_r = tanhf(mix_r * 0.92f);

        out_stereo[f * 2 + 0] = f_to_s16(mix_l);
        out_stereo[f * 2 + 1] = f_to_s16(mix_r);
    }
}
