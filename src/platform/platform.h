#ifndef FRONTLINE_PLATFORM_H
#define FRONTLINE_PLATFORM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    KEY_W = 0,
    KEY_A,
    KEY_S,
    KEY_D,
    KEY_R,
    KEY_E,
    KEY_F,
    KEY_G,
    KEY_Q,
    KEY_V,
    KEY_X,
    KEY_T,
    KEY_SHIFT,
    KEY_CTRL,
    KEY_C,
    KEY_SPACE,
    KEY_1,
    KEY_2,
    KEY_3,
    KEY_4,
    KEY_5,
    KEY_6,
    KEY_7,
    KEY_I,
    KEY_N,
    KEY_ESC,
    KEY_ENTER,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_TAB,
    KEY_M,
    KEY_F11,
    KEY_F12,
    KEY_COUNT
} KeyCode;

typedef struct {
    bool keys[KEY_COUNT];
    bool keys_pressed[KEY_COUNT];
    bool mouse_left;
    bool mouse_right;
    bool mouse_left_pressed;
    bool mouse_right_pressed;
    float mouse_dx;
    float mouse_dy;
    int mouse_x;      /* window-relative coords for menu clicks */
    int mouse_y;
    int win_w;
    int win_h;
    bool quit_requested;
    bool focus_lost;
} PlatformInput;

typedef void (*PlatformAudioCallback)(int16_t *out_stereo, int num_frames, void *userdata);

typedef struct Platform Platform;

Platform *platform_create(const char *title, int win_w, int win_h,
                          PlatformAudioCallback audio_cb, void *audio_user);
void      platform_destroy(Platform *p);
void      platform_poll_events(Platform *p, PlatformInput *in);
void      platform_present(Platform *p, const uint32_t *pixels, int fb_w, int fb_h);
void      platform_set_mouse_capture(Platform *p, bool capture);
void      platform_toggle_fullscreen(Platform *p);
double    platform_time_sec(void);
size_t    platform_rss_bytes(void);
const char *platform_os_name(void);

#endif /* FRONTLINE_PLATFORM_H */
