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

static float synth_noise(Rng *r) {
    return rng_f01(r) * 2.0f - 1.0f;
}

static int16_t f_to_s16(float v) {
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    return (int16_t)(v * 32000.0f);
}

static void gen_gunshot(int16_t *dst, int len, Rng *r, float punch_hz, float crack_decay,
                        float tail_decay, float lp_alpha) {
    float lp = 0.0f, lp2 = 0.0f;
    float phase = 0.0f;
    for (int i = 0; i < len; i++) {
        float t = (float)i / (float)AUDIO_SAMPLE_RATE;
        float n = synth_noise(r);
        /* Sharp muzzle crack + low-mid chest punch + urban canyon tail */
        float env_crack = expf(-t * crack_decay);
        float env_tail  = expf(-t * tail_decay);
        float env_punch = expf(-t * 36.0f);
        float f_now = punch_hz * (0.45f + 0.55f * expf(-t * 28.0f));
        phase += FL_TAU * f_now / (float)AUDIO_SAMPLE_RATE;
        float punch = sinf(phase) * env_punch * 0.65f;

        lp += (n - lp) * lp_alpha;
        lp2 += (lp - lp2) * 0.14f;
        /* Street echo slapback around 95ms */
        float echo = 0.0f;
        if (i > 2100) echo = ((float)dst[i - 2100] / 32000.0f) * 0.24f;

        float s = n * env_crack * 0.85f + lp * env_tail * 0.55f + lp2 * env_tail * 0.35f + punch + echo;
        /* Soft saturation for punchy retro presence */
        s = s / (1.0f + fabsf(s) * 0.55f);
        dst[i] = f_to_s16(s * 1.15f);
    }
}

void audio_init(AudioEngine *ae, uint32_t seed) {
    memset(ae, 0, sizeof(*ae));
    ae->master_volume = 0.50f;
    ae->music_volume = 0.50f;
    ae->ambient_enabled = true;
    ae->amb_rng = seed ^ 0xA0D10u;

    /* Fixed sample lengths at 22050 Hz -> ultra-compact ~330 KB total for ALL 19 sounds! */
    static const int LENS[SFX_COUNT] = {
        [SFX_RIFLE]          = 11025, /* 0.50s */
        [SFX_SMG]            = 5512,  /* 0.25s */
        [SFX_PISTOL]         = 6615,  /* 0.30s */
        [SFX_MINIGUN]        = 4410,  /* 0.20s rapid rotary cannon bark + electric whir */
        [SFX_RELOAD]         = 8820,  /* 0.40s */
        [SFX_FOOTSTEP]       = 2800,  /* 0.13s */
        [SFX_IMPACT]         = 4410,  /* 0.20s */
        [SFX_DISTANT_GUN]    = 11025, /* 0.50s */
        [SFX_DISTANT_ARTY]   = 28000, /* 1.27s */
        [SFX_HIT_CONFIRM]    = 2205,  /* 0.10s */
        [SFX_PLAYER_HURT]    = 6615,  /* 0.30s visceral bullet-hit flesh/vest thud + crack */
        [SFX_OBJ_CAPTURE]    = 15435, /* 0.70s */
        [SFX_UI_CLICK]       = 1400,  /* 0.06s */
        [SFX_EXPLOSION]      = 26460, /* 1.20s */
        [SFX_SHELL_WHISTLE]  = 19845, /* 0.90s */
        [SFX_GRENADE_BOUNCE] = 2205,  /* 0.10s */
        [SFX_BOLT_CYCLE]     = 7717,  /* 0.35s */
        [SFX_KILL_CHIME]     = 3307,  /* 0.15s */
        [SFX_MELEE_SWIPE]    = 4410,  /* 0.20s bayonet slash */
        [SFX_BULLET_WHIZ]    = 3307,  /* 0.15s stereo supersonic bullet snap/whiz */
        [SFX_HELMET_PING]    = 4410,  /* 0.20s crisp hollow steel helmet headshot DING! */
        [SFX_LOOT_OPEN]      = 11025, /* 0.50s loot chest creak + shimmering chime */
        [SFX_LOOT_LEGENDARY] = 17640  /* 0.80s epic/legendary golden fanfare chord! */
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

    /* Rifle (Kar98k/wz.29): authoritative sharp crack & urban tail */
    gen_gunshot(ae->sfx[SFX_RIFLE].samples, LENS[SFX_RIFLE], &r, 155.0f, 38.0f, 7.5f, 0.35f);
    /* SMG (MP38/Mors): tight staccato mechanical bark */
    gen_gunshot(ae->sfx[SFX_SMG].samples, LENS[SFX_SMG], &r, 210.0f, 58.0f, 16.0f, 0.45f);
    /* Pistol: crisp snappy crack */
    gen_gunshot(ae->sfx[SFX_PISTOL].samples, LENS[SFX_PISTOL], &r, 260.0f, 52.0f, 13.0f, 0.40f);
    /* Minigun: tight heavy rotary cannon bark + electric motor harmonic whir! */
    {
        int16_t *d = ae->sfx[SFX_MINIGUN].samples;
        int n = LENS[SFX_MINIGUN];
        gen_gunshot(d, n, &r, 175.0f, 68.0f, 20.0f, 0.42f);
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float base = (float)d[i] / 32000.0f;
            float whir = (sinf(FL_TAU * 310.0f * t) * 0.22f + sinf(FL_TAU * 620.0f * t) * 0.14f) * expf(-t * 9.5f);
            float s = base * 0.92f + whir;
            d[i] = f_to_s16(s / (1.0f + fabsf(s) * 0.35f));
        }
    }
    /* Distant gunfire: muffled low-pass echo */
    gen_gunshot(ae->sfx[SFX_DISTANT_GUN].samples, LENS[SFX_DISTANT_GUN], &r, 110.0f, 16.0f, 5.5f, 0.10f);

    /* Reload: two metallic clicks (bolt/mag out + slam in) */
    {
        int16_t *d = ae->sfx[SFX_RELOAD].samples;
        int n = LENS[SFX_RELOAD];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float s = 0.0f;
            if (t < 0.12f) {
                float e = expf(-t * 48.0f);
                s += (sinf(t * FL_TAU * 1120.0f) * 0.45f + synth_noise(&r) * 0.55f) * e;
            }
            if (t > 0.20f) {
                float dt = t - 0.20f;
                float e = expf(-dt * 42.0f);
                s += (sinf(dt * FL_TAU * 840.0f) * 0.5f + sinf(dt * FL_TAU * 2150.0f) * 0.3f + synth_noise(&r) * 0.4f) * e;
            }
            d[i] = f_to_s16(s * 0.72f);
        }
    }

    /* Footstep: gritty stone boot scuff */
    {
        int16_t *d = ae->sfx[SFX_FOOTSTEP].samples;
        int n = LENS[SFX_FOOTSTEP];
        float lp = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float env = sinf(FL_PI * fl_clampf(t / 0.11f, 0.0f, 1.0f)) * expf(-t * 18.0f);
            float wn = synth_noise(&r);
            lp += (wn - lp) * 0.22f;
            float thud = sinf(t * FL_TAU * 92.0f) * expf(-t * 32.0f) * 0.5f;
            d[i] = f_to_s16((lp * 0.75f + thud) * env * 0.75f);
        }
    }

    /* Bullet impact on brick/stone + slight ricochet whine */
    {
        int16_t *d = ae->sfx[SFX_IMPACT].samples;
        int n = LENS[SFX_IMPACT];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float chip = synth_noise(&r) * expf(-t * 45.0f) * 0.8f;
            float ping = sinf(FL_TAU * (1850.0f - t * 3200.0f) * t) * expf(-t * 24.0f) * 0.32f;
            d[i] = f_to_s16((chip + ping) * 0.85f);
        }
    }

    /* Distant artillery boom */
    {
        int16_t *d = ae->sfx[SFX_DISTANT_ARTY].samples;
        int n = LENS[SFX_DISTANT_ARTY];
        float lp1 = 0.0f, lp2 = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp1 += (wn - lp1) * 0.035f;
            lp2 += (lp1 - lp2) * 0.045f;
            float boom = sinf(FL_TAU * (54.0f - t * 18.0f) * t) * expf(-t * 2.8f) * 0.55f;
            float env = (t < 0.03f ? t / 0.03f : 1.0f) * expf(-t * 2.1f);
            d[i] = f_to_s16((lp2 * 4.2f + boom) * env * 0.95f);
        }
    }

    /* Hit confirm: crisp subtle muffled thump */
    {
        int16_t *d = ae->sfx[SFX_HIT_CONFIRM].samples;
        int n = LENS[SFX_HIT_CONFIRM];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float s = (sinf(FL_TAU * 380.0f * t) * 0.6f + synth_noise(&r) * 0.35f) * expf(-t * 48.0f);
            d[i] = f_to_s16(s * 0.65f);
        }
    }

    /* Player hurt (getting shot): sharp supersonic bullet snap + heavy body/vest thud + brief sting! */
    {
        int16_t *d = ae->sfx[SFX_PLAYER_HURT].samples;
        int n = LENS[SFX_PLAYER_HURT];
        float lp = 0.0f, ph = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp += (wn - lp) * 0.24f;
            /* Instant sharp bullet-impact snap in first 18ms */
            float snap = wn * expf(-t * 95.0f) * 1.15f;
            /* Heavy chest/vest impact punch sweeping 190Hz -> 55Hz */
            float thud_f = 55.0f + 135.0f * expf(-t * 26.0f);
            ph += FL_TAU * thud_f / (float)AUDIO_SAMPLE_RATE;
            float thud = sinf(ph) * expf(-t * 14.0f) * 1.05f;
            /* Wet cloth/armor rip mid-band crunch */
            float crunch = lp * expf(-t * 20.0f) * 0.85f;
            /* Subtle high impact sting so it cuts cleanly through gunfire & rock BGM */
            float sting = sinf(FL_TAU * 920.0f * t) * expf(-t * 34.0f) * 0.26f;
            float s = snap + thud + crunch + sting;
            s = s / (1.0f + fabsf(s) * 0.38f);
            d[i] = f_to_s16(s * 1.15f);
        }
    }

    /* Objective captured: restrained WWII brass/radio two-note signal */
    {
        int16_t *d = ae->sfx[SFX_OBJ_CAPTURE].samples;
        int n = LENS[SFX_OBJ_CAPTURE];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float f = (t < 0.24f) ? 392.0f : 523.25f; /* G4 -> C5 */
            float lt = (t < 0.24f) ? t : (t - 0.24f);
            float env = (lt < 0.015f ? lt / 0.015f : 1.0f) * expf(-lt * 4.5f);
            float brass = sinf(FL_TAU * f * t) * 0.55f +
                          sinf(FL_TAU * f * 2.0f * t) * 0.28f +
                          sinf(FL_TAU * f * 3.0f * t) * 0.12f;
            d[i] = f_to_s16(brass * env * 0.65f);
        }
    }

    /* UI click */
    {
        int16_t *d = ae->sfx[SFX_UI_CLICK].samples;
        int n = LENS[SFX_UI_CLICK];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float s = (sinf(FL_TAU * 920.0f * t) * 0.5f + synth_noise(&r) * 0.4f) * expf(-t * 85.0f);
            d[i] = f_to_s16(s * 0.5f);
        }
    }

    /* Explosion: sharp detonation crack + deep sub-bass punch + cascading brick rubble */
    {
        int16_t *d = ae->sfx[SFX_EXPLOSION].samples;
        int n = LENS[SFX_EXPLOSION];
        float lp1 = 0.0f, lp2 = 0.0f, ph = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float wn = synth_noise(&r);
            lp1 += (wn - lp1) * 0.11f;
            lp2 += (lp1 - lp2) * 0.06f;
            float sub_f = 92.0f * expf(-t * 5.2f) + 28.0f;
            ph += FL_TAU * sub_f / (float)AUDIO_SAMPLE_RATE;
            float sub = sinf(ph) * expf(-t * 3.4f) * 0.95f;
            float crack = wn * expf(-t * 28.0f) * 1.15f;
            float roar  = (lp1 * 0.85f + lp2 * 2.4f) * expf(-t * 2.4f);
            /* Secondary falling masonry debris crackles after 0.25s */
            float debris = (t > 0.22f && (rng_u32(&r) & 15u) == 0) ? wn * expf(-(t - 0.22f) * 3.5f) * 0.55f : 0.0f;
            float s = crack + sub + roar + debris;
            s = s / (1.0f + fabsf(s) * 0.42f);
            d[i] = f_to_s16(s * 1.18f);
        }
    }

    /* Incoming artillery/mortar shell whistle (descending pitch + air rush) */
    {
        int16_t *d = ae->sfx[SFX_SHELL_WHISTLE].samples;
        int n = LENS[SFX_SHELL_WHISTLE];
        float ph = 0.0f, lp = 0.0f;
        for (int i = 0; i < n; i++) {
            float u = (float)i / (float)n;
            float freq = 1480.0f - u * 960.0f;
            ph += FL_TAU * freq / (float)AUDIO_SAMPLE_RATE;
            lp += (synth_noise(&r) - lp) * 0.18f;
            float env = sinf(u * FL_PI) * (0.35f + 0.65f * u);
            float s = (sinf(ph) * 0.52f + sinf(ph * 2.01f) * 0.14f + lp * 0.38f) * env;
            d[i] = f_to_s16(s * 0.72f);
        }
    }

    /* Grenade metallic bounce on cobblestones */
    {
        int16_t *d = ae->sfx[SFX_GRENADE_BOUNCE].samples;
        int n = LENS[SFX_GRENADE_BOUNCE];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float ring = (sinf(FL_TAU * 1680.0f * t) * 0.45f + sinf(FL_TAU * 2940.0f * t) * 0.30f) * expf(-t * 48.0f);
            float tap  = synth_noise(&r) * expf(-t * 95.0f) * 0.55f;
            d[i] = f_to_s16((ring + tap) * 0.75f);
        }
    }

    /* Bolt-action rifle cycle (pull back + push forward lock) */
    {
        int16_t *d = ae->sfx[SFX_BOLT_CYCLE].samples;
        int n = LENS[SFX_BOLT_CYCLE];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float s = 0.0f;
            if (t < 0.11f) {
                s += (sinf(FL_TAU * 1420.0f * t) * 0.4f + synth_noise(&r) * 0.5f) * expf(-t * 55.0f);
            }
            if (t > 0.16f) {
                float dt = t - 0.16f;
                s += (sinf(FL_TAU * 1080.0f * dt) * 0.45f + sinf(FL_TAU * 2380.0f * dt) * 0.25f + synth_noise(&r) * 0.45f) * expf(-dt * 48.0f);
            }
            d[i] = f_to_s16(s * 0.58f);
        }
    }

    /* Crisp kill confirmation ping (subtle metallic helmet ding + thump) */
    {
        int16_t *d = ae->sfx[SFX_KILL_CHIME].samples;
        int n = LENS[SFX_KILL_CHIME];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float ding = (sinf(FL_TAU * 1320.0f * t) * 0.45f + sinf(FL_TAU * 1980.0f * t) * 0.35f) * expf(-t * 28.0f);
            float thmp = sinf(FL_TAU * 240.0f * t) * expf(-t * 42.0f) * 0.45f;
            d[i] = f_to_s16((ding + thmp) * 0.72f);
        }
    }

    /* Melee bayonet swipe */
    {
        int16_t *d = ae->sfx[SFX_MELEE_SWIPE].samples;
        int n = LENS[SFX_MELEE_SWIPE];
        float lp = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float u = (float)i / (float)n;
            lp += (synth_noise(&r) - lp) * (0.12f + 0.35f * sinf(u * FL_PI));
            float steel_s = sinf(FL_TAU * (1600.0f - u * 900.0f) * t) * 0.25f;
            d[i] = f_to_s16((lp * 0.9f + steel_s) * sinf(u * FL_PI) * 0.85f);
        }
    }

    /* Supersonic bullet snap + Doppler air whiz past ear! */
    {
        int16_t *d = ae->sfx[SFX_BULLET_WHIZ].samples;
        int n = LENS[SFX_BULLET_WHIZ];
        float lp = 0.0f, ph = 0.0f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float u = (float)i / (float)n;
            float wn = synth_noise(&r);
            lp += (wn - lp) * 0.30f;
            float crack = wn * expf(-t * 140.0f) * 1.15f;
            float wf = 2400.0f - u * 1650.0f;
            ph += FL_TAU * wf / (float)AUDIO_SAMPLE_RATE;
            float whiz = (sinf(ph) * 0.35f + (wn - lp) * 0.65f) * sinf(u * FL_PI) * 0.65f;
            d[i] = f_to_s16((crack + whiz) * 0.92f);
        }
    }

    /* Headshot steel helmet POP/DING! (hollow ringing M35/wz.31 steel impact) */
    {
        int16_t *d = ae->sfx[SFX_HELMET_PING].samples;
        int n = LENS[SFX_HELMET_PING];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float ring = sinf(FL_TAU * 1840.0f * t) * 0.55f +
                         sinf(FL_TAU * 2790.0f * t) * 0.35f +
                         sinf(FL_TAU * 4120.0f * t) * 0.22f;
            float hit  = synth_noise(&r) * expf(-t * 95.0f) * 0.75f;
            d[i] = f_to_s16((ring * expf(-t * 14.5f) + hit) * 0.95f);
        }
    }

    /* Fortnite-style Loot Chest Open: wooden latch pop + ascending crystal shimmer */
    {
        int16_t *d = ae->sfx[SFX_LOOT_OPEN].samples;
        int n = LENS[SFX_LOOT_OPEN];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float pop = synth_noise(&r) * expf(-t * 60.0f) * 0.5f;
            float f1 = (t < 0.14f) ? 523.25f : ((t < 0.28f) ? 659.25f : 783.99f);
            float sh = (sinf(FL_TAU * f1 * t) * 0.5f + sinf(FL_TAU * f1 * 2.0f * t) * 0.28f) * expf(-t * 3.8f);
            d[i] = f_to_s16((pop + sh) * 0.85f);
        }
    }

    /* Epic / Legendary Loot Fanfare: triumphant shimmering golden major-9th chord! */
    {
        int16_t *d = ae->sfx[SFX_LOOT_LEGENDARY].samples;
        int n = LENS[SFX_LOOT_LEGENDARY];
        for (int i = 0; i < n; i++) {
            float t = (float)i / (float)AUDIO_SAMPLE_RATE;
            float env = (t < 0.025f ? t / 0.025f : 1.0f) * expf(-t * 2.6f);
            float chord = sinf(FL_TAU * 523.25f * t) * 0.30f +
                          sinf(FL_TAU * 659.25f * t) * 0.26f +
                          sinf(FL_TAU * 783.99f * t) * 0.26f +
                          sinf(FL_TAU * 1046.5f * t) * 0.22f +
                          sinf(FL_TAU * 1174.6f * t) * 0.16f * (t > 0.12f ? 1.0f : 0.0f);
            d[i] = f_to_s16(chord * env * 0.92f);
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

static void push_cmd(AudioEngine *ae, SfxId id, float gl, float gr, float rate, uint8_t prio) {
    if (!ae->sample_arena) return;
    uint32_t w = ae->cmd_write;
    uint32_t next = (w + 1) & (AUDIO_CMD_RING - 1);
    if (next == ae->cmd_read) return; /* full: drop gracefully */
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
    if (d2 > 44.0f * 44.0f) return; /* out of earshot */

    float d = sqrtf(d2);
    /* If gunfire is far away, automatically substitute low-passed distant gunfire for atmosphere */
    if ((id == SFX_RIFLE || id == SFX_SMG || id == SFX_PISTOL) && d > 18.0f) {
        id = SFX_DISTANT_GUN;
        gain *= 0.65f;
    }

    float atten = 1.0f / (1.0f + d * 0.14f + d2 * 0.0045f);
    float eff = gain * atten;
    if (eff < 0.025f) return;

    /* Stereo pan using listener right vector (-sin(yaw), cos(yaw)) */
    float rx = -sinf(ae->listener_yaw);
    float ry =  cosf(ae->listener_yaw);
    float pan = (d > 0.2f) ? fl_clampf((dx * rx + dy * ry) / d, -1.0f, 1.0f) : 0.0f;
    float gl = eff * (0.72f - 0.35f * pan);
    float gr = eff * (0.72f + 0.35f * pan);

    /* Slight deterministic pitch jitter so firefights sound rich */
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
        if (slot < 0 && lowest_i >= 0 && c.priority >= lowest_p) {
            slot = lowest_i;
        }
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

        /* Streaming 4-bit IMA-ADPCM background battle rock music (independent volume!) */
        if (mvol > 0.001f) {
            ae->bgm_frac += bgm_step;
            while (ae->bgm_frac >= 1.0f) {
                ae->bgm_frac -= 1.0f;
                ae->bgm_prev_s = ae->bgm_curr_s;
                ae->bgm_curr_s = bgm_decode_next(ae);
            }
            float raw_bgm = ae->bgm_prev_s + (ae->bgm_curr_s - ae->bgm_prev_s) * ae->bgm_frac;
            ae->bgm_lp += (raw_bgm - ae->bgm_lp) * 0.68f; /* smooth anti-aliasing warmth */
            float bm = ae->bgm_lp * mvol * 0.62f;
            mix_l += bm;
            mix_r += bm;
        }

        /* Subtle urban wind / distant siege hum */
        if (ae->ambient_enabled && master > 0.001f) {
            uint32_t x = ae->amb_rng;
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            ae->amb_rng = x;
            float wn = ((float)(int32_t)x * (1.0f / 2147483648.0f));
            ae->amb_lp += (wn - ae->amb_lp) * 0.008f;
            float amb = ae->amb_lp * 0.09f * master;
            mix_l += amb;
            mix_r += amb;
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

        /* Soft rational limiter: never clips even with loud guitar BGM + 24 SFX + explosions */
        mix_l = mix_l / (1.0f + fabsf(mix_l) * 0.45f);
        mix_r = mix_r / (1.0f + fabsf(mix_r) * 0.45f);

        out_stereo[f * 2 + 0] = f_to_s16(mix_l);
        out_stereo[f * 2 + 1] = f_to_s16(mix_r);
    }
}
