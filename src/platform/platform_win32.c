#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <psapi.h>
#include <string.h>
#include <stdlib.h>

#include "platform.h"
#include "../core/types.h"

#define AUDIO_NUM_BUFFERS 3
#define AUDIO_FRAMES_PER_BUF 512

struct Platform {
    HWND hwnd;
    HDC  hdc;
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
    int win_w;
    int win_h;
    bool quit_requested;
    bool focus_lost;
    bool mouse_captured;
    bool fullscreen;
    WINDOWPLACEMENT saved_wp;

    HWAVEOUT wave_out;
    WAVEHDR  wave_hdrs[AUDIO_NUM_BUFFERS];
    int16_t *wave_bufs[AUDIO_NUM_BUFFERS];
    HANDLE   audio_thread;
    HANDLE   audio_event;
    volatile bool audio_stop;
    PlatformAudioCallback audio_cb;
    void *audio_user;
};

static KeyCode map_vk(WPARAM vk) {
    switch (vk) {
        case 'W': return KEY_W;
        case 'A': return KEY_A;
        case 'S': return KEY_S;
        case 'D': return KEY_D;
        case 'R': return KEY_R;
        case 'E': return KEY_E;
        case 'F': return KEY_F;
        case 'G': return KEY_G;
        case 'Q': return KEY_Q;
        case 'V': return KEY_V;
        case 'X': return KEY_X;
        case 'T': return KEY_T;
        case 'C': return KEY_C;
        case VK_SHIFT: return KEY_SHIFT;
        case VK_CONTROL: return KEY_CTRL;
        case VK_SPACE: return KEY_SPACE;
        case '1': return KEY_1;
        case '2': return KEY_2;
        case '3': return KEY_3;
        case '4': return KEY_4;
        case '5': return KEY_5;
        case VK_ESCAPE: return KEY_ESC;
        case VK_RETURN: return KEY_ENTER;
        case VK_UP: return KEY_UP;
        case VK_DOWN: return KEY_DOWN;
        case VK_LEFT: return KEY_LEFT;
        case VK_RIGHT: return KEY_RIGHT;
        case VK_TAB: return KEY_TAB;
        case 'M': return KEY_M;
        case VK_F11: return KEY_F11;
        case VK_F12: return KEY_F12;
        default: return KEY_COUNT;
    }
}

static DWORD WINAPI audio_thread_proc(LPVOID param) {
    Platform *p = (Platform *)param;
    while (!p->audio_stop) {
        WaitForSingleObject(p->audio_event, 20);
        for (int i = 0; i < AUDIO_NUM_BUFFERS; i++) {
            if (p->wave_hdrs[i].dwFlags & WHDR_DONE) {
                if (p->audio_cb) {
                    p->audio_cb(p->wave_bufs[i], AUDIO_FRAMES_PER_BUF, p->audio_user);
                } else {
                    memset(p->wave_bufs[i], 0, AUDIO_FRAMES_PER_BUF * 4);
                }
                waveOutWrite(p->wave_out, &p->wave_hdrs[i], sizeof(WAVEHDR));
            }
        }
    }
    return 0;
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Platform *p = (Platform *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    if (!p) return DefWindowProcA(hwnd, msg, wp, lp);

    switch (msg) {
        case WM_CLOSE:
            p->quit_requested = true;
            return 0;
        case WM_SIZE:
            p->win_w = LOWORD(lp);
            p->win_h = HIWORD(lp);
            return 0;
        case WM_KILLFOCUS:
            p->focus_lost = true;
            memset(p->keys, 0, sizeof(p->keys));
            p->mouse_left = false;
            p->mouse_right = false;
            if (p->mouse_captured) platform_set_mouse_capture(p, false);
            return 0;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            KeyCode k = map_vk(wp);
            if (k < KEY_COUNT) {
                if (!p->keys[k]) p->keys_pressed[k] = true;
                p->keys[k] = true;
            }
            return 0;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            KeyCode k = map_vk(wp);
            if (k < KEY_COUNT) p->keys[k] = false;
            return 0;
        }
        case WM_LBUTTONDOWN:
            if (!p->mouse_left) p->mouse_left_pressed = true;
            p->mouse_left = true;
            return 0;
        case WM_LBUTTONUP:
            p->mouse_left = false;
            return 0;
        case WM_RBUTTONDOWN:
            if (!p->mouse_right) p->mouse_right_pressed = true;
            p->mouse_right = true;
            return 0;
        case WM_RBUTTONUP:
            p->mouse_right = false;
            return 0;
        case WM_MOUSEMOVE:
            p->mouse_x = (int)(short)LOWORD(lp);
            p->mouse_y = (int)(short)HIWORD(lp);
            return 0;
        case WM_INPUT: {
            UINT sz = 0;
            GetRawInputData((HRAWINPUT)lp, RID_INPUT, NULL, &sz, sizeof(RAWINPUTHEADER));
            if (sz > 0 && sz <= 128) {
                BYTE buf[128];
                if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, buf, &sz, sizeof(RAWINPUTHEADER)) == sz) {
                    RAWINPUT *raw = (RAWINPUT *)buf;
                    if (raw->header.dwType == RIM_TYPEMOUSE) {
                        p->mouse_dx += (float)raw->data.mouse.lLastX;
                        p->mouse_dy += (float)raw->data.mouse.lLastY;
                    }
                }
            }
            return 0;
        }
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

Platform *platform_create(const char *title, int win_w, int win_h,
                          PlatformAudioCallback audio_cb, void *audio_user) {
    Platform *p = (Platform *)calloc(1, sizeof(Platform));
    if (!p) return NULL;
    p->audio_cb = audio_cb;
    p->audio_user = audio_user;
    p->win_w = win_w;
    p->win_h = win_h;

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "FrontlineWndClass";
    RegisterClassA(&wc);

    RECT r = {0, 0, win_w, win_h};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    p->hwnd = CreateWindowExA(0, "FrontlineWndClass", title,
                              WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                              CW_USEDEFAULT, CW_USEDEFAULT,
                              r.right - r.left, r.bottom - r.top,
                              NULL, NULL, wc.hInstance, NULL);
    SetWindowLongPtrA(p->hwnd, GWLP_USERDATA, (LONG_PTR)p);
    p->hdc = GetDC(p->hwnd);

    RAWINPUTDEVICE rid = {0x01, 0x02, 0, p->hwnd};
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    WAVEFORMATEX wf = {0};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = AUDIO_SAMPLE_RATE;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = AUDIO_SAMPLE_RATE * 4;

    p->audio_event = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (waveOutOpen(&p->wave_out, WAVE_MAPPER, &wf, (DWORD_PTR)p->audio_event, 0, CALLBACK_EVENT) == MMSYSERR_NOERROR) {
        for (int i = 0; i < AUDIO_NUM_BUFFERS; i++) {
            p->wave_bufs[i] = (int16_t *)calloc(AUDIO_FRAMES_PER_BUF * 2, sizeof(int16_t));
            p->wave_hdrs[i].lpData = (LPSTR)p->wave_bufs[i];
            p->wave_hdrs[i].dwBufferLength = AUDIO_FRAMES_PER_BUF * 4;
            waveOutPrepareHeader(p->wave_out, &p->wave_hdrs[i], sizeof(WAVEHDR));
            waveOutWrite(p->wave_out, &p->wave_hdrs[i], sizeof(WAVEHDR));
        }
        p->audio_thread = CreateThread(NULL, 0, audio_thread_proc, p, 0, NULL);
    }
    return p;
}

void platform_destroy(Platform *p) {
    if (!p) return;
    platform_set_mouse_capture(p, false);
    if (p->wave_out) {
        p->audio_stop = true;
        SetEvent(p->audio_event);
        WaitForSingleObject(p->audio_thread, 500);
        CloseHandle(p->audio_thread);
        waveOutReset(p->wave_out);
        for (int i = 0; i < AUDIO_NUM_BUFFERS; i++) {
            waveOutUnprepareHeader(p->wave_out, &p->wave_hdrs[i], sizeof(WAVEHDR));
            free(p->wave_bufs[i]);
        }
        waveOutClose(p->wave_out);
        CloseHandle(p->audio_event);
    }
    if (p->hdc) ReleaseDC(p->hwnd, p->hdc);
    if (p->hwnd) DestroyWindow(p->hwnd);
    free(p);
}

void platform_set_mouse_capture(Platform *p, bool capture) {
    if (!p || p->mouse_captured == capture) return;
    p->mouse_captured = capture;
    if (capture) {
        RECT r;
        GetClientRect(p->hwnd, &r);
        POINT tl = {r.left, r.top}, br = {r.right, r.bottom};
        ClientToScreen(p->hwnd, &tl);
        ClientToScreen(p->hwnd, &br);
        RECT clip = {tl.x, tl.y, br.x, br.y};
        ClipCursor(&clip);
        ShowCursor(FALSE);
    } else {
        ClipCursor(NULL);
        ShowCursor(TRUE);
    }
}

void platform_toggle_fullscreen(Platform *p) {
    if (!p || !p->hwnd) return;
    DWORD style = GetWindowLong(p->hwnd, GWL_STYLE);
    if (!p->fullscreen) {
        MONITORINFO mi = { sizeof(mi) };
        p->saved_wp.length = sizeof(p->saved_wp);
        if (GetWindowPlacement(p->hwnd, &p->saved_wp) &&
            GetMonitorInfo(MonitorFromWindow(p->hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLong(p->hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(p->hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            p->fullscreen = true;
        }
    } else {
        SetWindowLong(p->hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(p->hwnd, &p->saved_wp);
        SetWindowPos(p->hwnd, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        p->fullscreen = false;
    }
}

void platform_poll_events(Platform *p, PlatformInput *in) {
    memset(p->keys_pressed, 0, sizeof(p->keys_pressed));
    p->mouse_left_pressed = false;
    p->mouse_right_pressed = false;
    p->mouse_dx = 0.0f;
    p->mouse_dy = 0.0f;
    p->focus_lost = false;

    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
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
    in->win_w = p->win_w;
    in->win_h = p->win_h;
    in->quit_requested = p->quit_requested;
    in->focus_lost = p->focus_lost;
}

void platform_present(Platform *p, const uint32_t *pixels, int fb_w, int fb_h) {
    if (!p || !p->hdc) return;
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = fb_w;
    bmi.bmiHeader.biHeight = -fb_h; /* top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(p->hdc, COLORONCOLOR);
    StretchDIBits(p->hdc, 0, 0, p->win_w, p->win_h,
                  0, 0, fb_w, fb_h, pixels, &bmi, DIB_RGB_COLORS, SRCCOPY);
}

double platform_time_sec(void) {
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)freq.QuadPart;
}

size_t platform_rss_bytes(void) {
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return (size_t)pmc.WorkingSetSize;
    }
    return 0;
}

const char *platform_os_name(void) {
    return "Windows x64";
}

#endif /* _WIN32 */
