#ifndef FRONTLINE_RENDER_H
#define FRONTLINE_RENDER_H

#include "types.h"
#include "game.h"

typedef struct {
    int width;
    int height;
    uint32_t fb[MAX_FB_W * MAX_FB_H];
    uint16_t zbuf[MAX_FB_W * MAX_FB_H];
} Renderer;

void renderer_init(Renderer *r, int w, int h);
void renderer_resize(Renderer *r, int w, int h);
void renderer_draw_frame(Renderer *r, const GameState *g);
void renderer_draw_hud_only(Renderer *r, const GameState *g);

/* Write current framebuffer to a standard binary PPM image (for visual inspection & screenshots) */
bool renderer_save_ppm(const Renderer *r, const char *path);

#endif /* FRONTLINE_RENDER_H */
