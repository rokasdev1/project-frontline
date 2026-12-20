#ifdef __APPLE__

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <AudioToolbox/AudioToolbox.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <string.h>
#include <stdlib.h>

#include "platform.h"
#include "../core/types.h"

#define AUDIO_NUM_BUFFERS 3
#define AUDIO_FRAMES_PER_BUF 512

struct Platform {
    NSWindow *window;
    NSView   *view;
    CALayer  *layer;
    CGColorSpaceRef colorspace;

    bool keys[KEY_COUNT];
    bool keys_pressed[KEY_COUNT];
    bool mouse_left;
    bool mouse_right;
    bool mouse_left_pressed;
    bool mouse_right_pressed;
    float mouse_dx;
    float mouse_dy;
    int mouse_x;
    int mouse_y;
    bool quit_requested;
    bool focus_lost;
    bool mouse_captured;

    AudioQueueRef audio_queue;
    AudioQueueBufferRef audio_bufs[AUDIO_NUM_BUFFERS];
    PlatformAudioCallback audio_cb;
    void *audio_user;
    bool audio_running;
};

static KeyCode map_mac_keycode(unsigned short kc) {
    switch (kc) {
        case 13: return KEY_W;
        case 0:  return KEY_A;
        case 1:  return KEY_S;
        case 2:  return KEY_D;
        case 15: return KEY_R;
        case 14: return KEY_E;
        case 3:  return KEY_F;
        case 5:  return KEY_G;
        case 12: return KEY_Q;
        case 9:  return KEY_V;
        case 7:  return KEY_X;
        case 17: return KEY_T;
        case 8:  return KEY_C;
        case 49: return KEY_SPACE;
        case 18: return KEY_1;
        case 19: return KEY_2;
        case 20: return KEY_3;
        case 21: return KEY_4;
        case 23: return KEY_5;
        case 22: return KEY_6;
        case 26: return KEY_7;
        case 34: return KEY_I;
        case 45: return KEY_N;
        case 53: return KEY_ESC;
        case 36: return KEY_ENTER;
        case 76: return KEY_ENTER;
        case 126: return KEY_UP;
        case 125: return KEY_DOWN;
        case 123: return KEY_LEFT;
        case 124: return KEY_RIGHT;
        case 48: return KEY_TAB;
        case 46: return KEY_M;
        case 103: return KEY_F11;
        case 111: return KEY_F12;
        default: return KEY_COUNT;
    }
}

@interface FrontlineWindowDelegate : NSObject <NSWindowDelegate> {
    @public struct Platform *plat;
}
@end

@implementation FrontlineWindowDelegate
- (BOOL)windowShouldClose:(NSWindow *)sender {
    (void)sender;
    if (plat) plat->quit_requested = true;
    return NO;
}
- (void)windowDidResignKey:(NSNotification *)notification {
    (void)notification;
    if (plat) {
        plat->focus_lost = true;
        memset(plat->keys, 0, sizeof(plat->keys));
        plat->mouse_left = false;
        plat->mouse_right = false;
        if (plat->mouse_captured) {
            platform_set_mouse_capture(plat, false);
        }
    }
}
@end

static void audio_queue_cb(void *userdata, AudioQueueRef aq, AudioQueueBufferRef buf) {
    Platform *p = (Platform *)userdata;
    int16_t *samples = (int16_t *)buf->mAudioData;
    int frames = AUDIO_FRAMES_PER_BUF;
    if (p->audio_cb) {
        p->audio_cb(samples, frames, p->audio_user);
    } else {
        memset(samples, 0, (size_t)frames * 2 * sizeof(int16_t));
    }
    buf->mAudioDataByteSize = (UInt32)(frames * 2 * sizeof(int16_t));
    AudioQueueEnqueueBuffer(aq, buf, 0, NULL);
}

static void init_audio(Platform *p) {
    AudioStreamBasicDescription fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.mSampleRate       = (Float64)AUDIO_SAMPLE_RATE;
    fmt.mFormatID         = kAudioFormatLinearPCM;
    fmt.mFormatFlags      = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    fmt.mFramesPerPacket  = 1;
    fmt.mChannelsPerFrame = 2;
    fmt.mBitsPerChannel   = 16;
    fmt.mBytesPerPacket   = 4;
    fmt.mBytesPerFrame    = 4;

    if (AudioQueueNewOutput(&fmt, audio_queue_cb, p, NULL, NULL, 0, &p->audio_queue) != noErr) {
        p->audio_queue = NULL;
        return;
    }
    UInt32 buf_bytes = AUDIO_FRAMES_PER_BUF * 4;
    for (int i = 0; i < AUDIO_NUM_BUFFERS; i++) {
        if (AudioQueueAllocateBuffer(p->audio_queue, buf_bytes, &p->audio_bufs[i]) == noErr) {
            memset(p->audio_bufs[i]->mAudioData, 0, buf_bytes);
            p->audio_bufs[i]->mAudioDataByteSize = buf_bytes;
            AudioQueueEnqueueBuffer(p->audio_queue, p->audio_bufs[i], 0, NULL);
        }
    }
    if (AudioQueueStart(p->audio_queue, NULL) == noErr) {
        p->audio_running = true;
    }
}

Platform *platform_create(const char *title, int win_w, int win_h,
                          PlatformAudioCallback audio_cb, void *audio_user) {
    Platform *p = (Platform *)calloc(1, sizeof(Platform));
    if (!p) return NULL;
    p->audio_cb = audio_cb;
    p->audio_user = audio_user;

    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp finishLaunching];

        NSRect frame = NSMakeRect(0, 0, win_w, win_h);
        NSWindowStyleMask style = NSWindowStyleMaskTitled |
                                  NSWindowStyleMaskClosable |
                                  NSWindowStyleMaskMiniaturizable |
                                  NSWindowStyleMaskResizable;
        p->window = [[NSWindow alloc] initWithContentRect:frame
                                                styleMask:style
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
        [p->window setTitle:[NSString stringWithUTF8String:title]];
        [p->window setAcceptsMouseMovedEvents:YES];
        [p->window center];

        FrontlineWindowDelegate *del = [[FrontlineWindowDelegate alloc] init];
        del->plat = p;
        [p->window setDelegate:del];

        p->view = [p->window contentView];
        [p->view setWantsLayer:YES];
        p->layer = [p->view layer];
        p->layer.magnificationFilter = kCAFilterNearest;
        p->layer.minificationFilter = kCAFilterNearest;
        p->layer.contentsGravity = kCAGravityResize;

        p->colorspace = CGColorSpaceCreateDeviceRGB();

        [p->window makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
    }

    init_audio(p);
    return p;
}

void platform_destroy(Platform *p) {
    if (!p) return;
    platform_set_mouse_capture(p, false);
    if (p->audio_queue) {
        AudioQueueStop(p->audio_queue, true);
        AudioQueueDispose(p->audio_queue, true);
        p->audio_queue = NULL;
    }
    @autoreleasepool {
        if (p->colorspace) CGColorSpaceRelease(p->colorspace);
        if (p->window) [p->window close];
    }
    free(p);
}

void platform_set_mouse_capture(Platform *p, bool capture) {
    if (!p || p->mouse_captured == capture) return;
    p->mouse_captured = capture;
    if (capture) {
        /* 1. Warp cursor to window center BEFORE dissociating mouse position */
        NSRect wf = [p->window frame];
        NSArray *screens = [NSScreen screens];
        CGFloat primary_h = screens.count > 0 ? [screens[0] frame].size.height : [[NSScreen mainScreen] frame].size.height;
        CGPoint center = CGPointMake(wf.origin.x + wf.size.width * 0.5,
                                     primary_h - (wf.origin.y + wf.size.height * 0.5));
        CGWarpMouseCursorPosition(center);
        /* 2. Dissociate cursor movement and hide cursor for true raw FPS delta */
        CGAssociateMouseAndMouseCursorPosition(false);
        [NSCursor hide];
        /* 3. Flush warp delta so camera does not snap */
        int32_t ddx = 0, ddy = 0;
        CGGetLastMouseDelta(&ddx, &ddy);
        p->mouse_dx = 0.0f;
        p->mouse_dy = 0.0f;
    } else {
        CGAssociateMouseAndMouseCursorPosition(true);
        [NSCursor unhide];
    }
}

void platform_toggle_fullscreen(Platform *p) {
    if (!p || !p->window) return;
    @autoreleasepool {
        [p->window toggleFullScreen:nil];
    }
}

void platform_poll_events(Platform *p, PlatformInput *in) {
    memset(p->keys_pressed, 0, sizeof(p->keys_pressed));
    p->mouse_left_pressed = false;
    p->mouse_right_pressed = false;
    p->mouse_dx = 0.0f;
    p->mouse_dy = 0.0f;
    p->focus_lost = false;

    @autoreleasepool {
        NSEvent *ev;
        while ((ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                        untilDate:[NSDate distantPast]
                                           inMode:NSDefaultRunLoopMode
                                          dequeue:YES])) {
            NSEventType t = [ev type];
            switch (t) {
                case NSEventTypeKeyDown: {
                    KeyCode k = map_mac_keycode([ev keyCode]);
                    if (k < KEY_COUNT) {
                        if (!p->keys[k]) p->keys_pressed[k] = true;
                        p->keys[k] = true;
                    }
                    if (([ev modifierFlags] & NSEventModifierFlagCommand) &&
                        [[ev charactersIgnoringModifiers] isEqualToString:@"q"]) {
                        p->quit_requested = true;
                    }
                    break;
                }
                case NSEventTypeKeyUp: {
                    KeyCode k = map_mac_keycode([ev keyCode]);
                    if (k < KEY_COUNT) p->keys[k] = false;
                    break;
                }
                case NSEventTypeFlagsChanged: {
                    NSEventModifierFlags f = [ev modifierFlags];
                    bool sh = (f & NSEventModifierFlagShift) != 0;
                    bool ct = (f & NSEventModifierFlagControl) != 0;
                    if (sh && !p->keys[KEY_SHIFT]) p->keys_pressed[KEY_SHIFT] = true;
                    if (ct && !p->keys[KEY_CTRL]) p->keys_pressed[KEY_CTRL] = true;
                    p->keys[KEY_SHIFT] = sh;
                    p->keys[KEY_CTRL] = ct;
                    break;
                }
                case NSEventTypeLeftMouseDown:
                    if (!p->mouse_left) p->mouse_left_pressed = true;
                    p->mouse_left = true;
                    if (!p->mouse_captured) [NSApp sendEvent:ev];
                    break;
                case NSEventTypeLeftMouseUp:
                    p->mouse_left = false;
                    if (!p->mouse_captured) [NSApp sendEvent:ev];
                    break;
                case NSEventTypeRightMouseDown:
                    if (!p->mouse_right) p->mouse_right_pressed = true;
                    p->mouse_right = true;
                    break;
                case NSEventTypeRightMouseUp:
                    p->mouse_right = false;
                    break;
                case NSEventTypeMouseMoved:
                case NSEventTypeLeftMouseDragged:
                case NSEventTypeRightMouseDragged: {
                    float dx = (float)[ev deltaX];
                    float dy = (float)[ev deltaY];
                    if (fabsf(dx) < 300.0f && fabsf(dy) < 300.0f) {
                        p->mouse_dx += dx;
                        p->mouse_dy += dy;
                    }
                    break;
                }
                default:
                    [NSApp sendEvent:ev];
                    break;
            }
        }

        NSRect bounds = [p->view bounds];
        in->win_w = (int)bounds.size.width;
        in->win_h = (int)bounds.size.height;
        NSPoint mp = [p->window mouseLocationOutsideOfEventStream];
        p->mouse_x = (int)mp.x;
        p->mouse_y = (int)(bounds.size.height - mp.y);
    }

    memcpy(in->keys, p->keys, sizeof(p->keys));
    memcpy(in->keys_pressed, p->keys_pressed, sizeof(p->keys_pressed));
    in->mouse_left = p->mouse_left;
    in->mouse_right = p->mouse_right;
    in->mouse_left_pressed = p->mouse_left_pressed;
    in->mouse_right_pressed = p->mouse_right_pressed;
    in->mouse_dx = p->mouse_dx;
    in->mouse_dy = p->mouse_dy;
    in->mouse_x = p->mouse_x;
    in->mouse_y = p->mouse_y;
    in->quit_requested = p->quit_requested;
    in->focus_lost = p->focus_lost;
}

void platform_present(Platform *p, const uint32_t *pixels, int fb_w, int fb_h) {
    if (!p || !p->layer) return;
    @autoreleasepool {
        CGDataProviderRef prov = CGDataProviderCreateWithData(
            NULL, pixels, (size_t)fb_w * (size_t)fb_h * 4, NULL);
        if (!prov) return;
        CGImageRef img = CGImageCreate(
            (size_t)fb_w, (size_t)fb_h, 8, 32, (size_t)fb_w * 4,
            p->colorspace,
            kCGBitmapByteOrder32Little | kCGImageAlphaNoneSkipFirst,
            prov, NULL, false, kCGRenderingIntentDefault);
        if (img) {
            [CATransaction begin];
            [CATransaction setDisableActions:YES];
            p->layer.contents = (__bridge id)img;
            [CATransaction commit];
            CGImageRelease(img);
        }
        CGDataProviderRelease(prov);
    }
}

double platform_time_sec(void) {
    static mach_timebase_info_data_t tb = {0, 0};
    if (tb.denom == 0) mach_timebase_info(&tb);
    uint64_t t = mach_absolute_time();
    return (double)t * (double)tb.numer / ((double)tb.denom * 1e9);
}

size_t platform_rss_bytes(void) {
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                  (task_info_t)&info, &count) == KERN_SUCCESS) {
        return (size_t)info.resident_size;
    }
    return 0;
}

const char *platform_os_name(void) {
    return "macOS ARM64 (Apple Silicon)";
}

#endif /* __APPLE__ */
