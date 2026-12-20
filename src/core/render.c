#include "render.h"
#include "mesh3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_RAY_DIST 36.0f
#define Z_SCALE      512.0f

void renderer_init(Renderer *r, int w, int h) {
    memset(r, 0, sizeof(*r));
    renderer_resize(r, w, h);
}

void renderer_resize(Renderer *r, int w, int h) {
    r->width  = fl_clampi(w, 160, MAX_FB_W);
    r->height = fl_clampi(h, 90,  MAX_FB_H);
}

static inline uint16_t encode_z(float dist) {
    int z = (int)(dist * Z_SCALE);
    if (z < 1) z = 1;
    if (z > 65534) z = 65534;
    return (uint16_t)z;
}

/* Ultra-fast 2x2 bilinear texture sampler (GTA 3 smooth non-pixelated filtering!)
   u_fp and v_fp are 16.16 fixed-point texel coordinates in [0..128) */
static inline uint32_t sample_tex_bilinear(const uint32_t *tex, int32_t u_fp, int32_t v_fp) {
    int x0 = (u_fp >> 16) & TEX_MASK;
    int y0 = (v_fp >> 16) & TEX_MASK;
    int x1 = (x0 + 1) & TEX_MASK;
    int y1 = (y0 + 1) & TEX_MASK;
    uint32_t fx = (uint32_t)((u_fp >> 8) & 255);
    uint32_t fy = (uint32_t)((v_fp >> 8) & 255);
    uint32_t c00 = tex[y0 * TEX_SIZE + x0];
    uint32_t c10 = tex[y0 * TEX_SIZE + x1];
    uint32_t c01 = tex[y1 * TEX_SIZE + x0];
    uint32_t c11 = tex[y1 * TEX_SIZE + x1];
    uint32_t top = fl_lerp_rgb(c00, c10, fx);
    uint32_t bot = fl_lerp_rgb(c01, c11, fx);
    return fl_lerp_rgb(top, bot, fy);
}

static inline uint32_t apply_fog_shade(uint32_t col, uint32_t shade, float dist, uint32_t fog_col) {
    uint32_t lit = fl_shade(col, shade);
    if (dist <= 9.0f) return lit;
    float f = (dist - 9.0f) * (1.0f / (MAX_RAY_DIST - 9.0f));
    if (f >= 1.0f) return fog_col;
    return fl_lerp_rgb(lit, fog_col, (uint32_t)(f * 256.0f));
}

/* ============================================================================
   2D UI DRAWING PRIMITIVES (CRISP RETRO PIXEL UI)
   ============================================================================ */
static void ui_rect(Renderer *r, int x, int y, int w, int h, uint32_t col) {
    int x0 = fl_clampi(x, 0, r->width);
    int y0 = fl_clampi(y, 0, r->height);
    int x1 = fl_clampi(x + w, 0, r->width);
    int y1 = fl_clampi(y + h, 0, r->height);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &r->fb[yy * r->width];
        for (int xx = x0; xx < x1; xx++) row[xx] = col;
    }
}

static void ui_rect_alpha(Renderer *r, int x, int y, int w, int h, uint32_t col, uint32_t alpha256) {
    int x0 = fl_clampi(x, 0, r->width);
    int y0 = fl_clampi(y, 0, r->height);
    int x1 = fl_clampi(x + w, 0, r->width);
    int y1 = fl_clampi(y + h, 0, r->height);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &r->fb[yy * r->width];
        for (int xx = x0; xx < x1; xx++) row[xx] = fl_lerp_rgb(row[xx], col, alpha256);
    }
}

static void ui_box_border(Renderer *r, int x, int y, int w, int h, uint32_t col) {
    ui_rect(r, x, y, w, 1, col);
    ui_rect(r, x, y + h - 1, w, 1, col);
    ui_rect(r, x, y, 1, h, col);
    ui_rect(r, x + w - 1, y, 1, h, col);
}

static void ui_text(Renderer *r, int x, int y, int scale, uint32_t col, const char *str) {
    if (!str) return;
    int cx = x;
    while (*str) {
        char ch = *str++;
        for (int row = 0; row < 7; row++) {
            uint8_t bits = font_glyph_row(ch, row);
            if (!bits) continue;
            for (int col_i = 0; col_i < 5; col_i++) {
                if (bits & (1u << (4 - col_i))) {
                    ui_rect(r, cx + col_i * scale, y + row * scale, scale, scale, col);
                }
            }
        }
        cx += 6 * scale;
    }
}

static void ui_text_shadow(Renderer *r, int x, int y, int scale, uint32_t col, const char *str) {
    ui_text(r, x + scale, y + scale, scale, fl_rgb(14, 14, 12), str);
    ui_text(r, x, y, scale, col, str);
}

static void ui_text_centered(Renderer *r, int y, int scale, uint32_t col, const char *str) {
    int len = (int)strlen(str);
    int px_w = len * 6 * scale - scale;
    ui_text_shadow(r, (r->width - px_w) / 2, y, scale, col, str);
}

/* ============================================================================
   1. SKYBOX, FLOOR & INDOOR CEILING PASS
   ============================================================================ */
static void get_atmosphere(const BattleConfig *cfg, uint32_t *sky_top, uint32_t *sky_hor, uint32_t *fog_col) {
    if (cfg->time_of_day == TIME_DAWN) {
        *sky_top = fl_rgb(76, 86, 108);
        *sky_hor = fl_rgb(184, 152, 128);
        *fog_col = fl_rgb(156, 138, 124);
    } else if (cfg->time_of_day == TIME_DUSK) {
        *sky_top = fl_rgb(54, 58, 76);
        *sky_hor = fl_rgb(162, 114, 88);
        *fog_col = fl_rgb(124, 98, 84);
    } else if (cfg->weather == WEATHER_OVERCAST || cfg->weather == WEATHER_SMOKE) {
        *sky_top = fl_rgb(92, 96, 100);
        *sky_hor = fl_rgb(154, 150, 140);
        *fog_col = fl_rgb(136, 132, 124);
    } else {
        /* Warsaw September 1939 hazy autumn morning */
        *sky_top = fl_rgb(94, 114, 136);
        *sky_hor = fl_rgb(186, 178, 158);
        *fog_col = fl_rgb(158, 152, 138);
    }
}

static void draw_sky_and_planes(Renderer *r, const GameState *g,
                                float cam_x, float cam_y, float cam_z, float cam_yaw,
                                float dir_x, float dir_y, float plane_x, float plane_y,
                                int horizon_y, float proj_scale, uint32_t fog_col) {
    int W = r->width, H = r->height;
    uint32_t sky_top, sky_hor, dummy;
    get_atmosphere(&g->cfg, &sky_top, &sky_hor, &dummy);

    /* Clear Z-buffer to far */
    memset(r->zbuf, 0xFF, (size_t)(W * H) * sizeof(uint16_t));

    /* Precompute per-column sky skyline height, spire accents & cloud wave */
    int roof_h_col[MAX_FB_W];
    float cloud_col[MAX_FB_W];
    float yaw_norm = cam_yaw * (1.0f / FL_TAU);
    float inv_w = 1.0f / (float)W;
    /* Sun bearing in SE sky (Warsaw September morning) */
    float sun_rel = fl_wrap_angle(-0.95f - cam_yaw);
    int sun_sx = (int)((float)W * (0.5f + sun_rel * 0.65f));
    int sun_sy = horizon_y - (int)((float)H * 0.24f);
    for (int x = 0; x < W; x++) {
        float u = yaw_norm + ((float)x * inv_w) * 0.25f;
        int rh = (int)(9.0f + 8.0f * sinf(floorf(u * 42.0f) * 2.3f) + 5.0f * cosf(floorf(u * 96.0f) * 1.7f));
        /* Occasional distant Warsaw church spire silhouette */
        if (((int)floorf(u * 64.0f) & 15) == 7) rh += 10;
        roof_h_col[x] = rh;
        cloud_col[x]  = sinf(u * 38.0f) * cosf(u * 17.0f) + 0.35f * sinf(u * 71.0f);
    }

    uint32_t skyline_col = fl_lerp_rgb(fl_rgb(84, 86, 92), fog_col, 138);
    uint32_t cloud_col_rgb = fl_rgb(220, 214, 200);
    uint32_t sun_halo_col  = fl_rgb(255, 232, 178);
    uint32_t sun_core_col  = fl_rgb(255, 248, 224);

    for (int y = 0; y < H; y++) {
        uint32_t *row = &r->fb[y * W];
        if (y < horizon_y) {
            float t = (horizon_y > 0) ? (float)y / (float)horizon_y : 1.0f;
            if (t > 1.0f) t = 1.0f;
            uint32_t base = fl_lerp_rgb(sky_top, sky_hor, (uint32_t)(t * t * 256.0f));
            float cy_wave = cosf((float)y * 0.032f);
            bool allow_cloud = (t < 0.86f);
            int sdy = y - sun_sy;
            int sdy2 = sdy * sdy;
            for (int x = 0; x < W; x++) {
                if (y >= horizon_y - roof_h_col[x]) {
                    row[x] = skyline_col;
                } else {
                    uint32_t col = base;
                    if (allow_cloud) {
                        float wv = cloud_col[x] * cy_wave;
                        if (wv > 0.24f) {
                            uint32_t ca = (uint32_t)fl_clampi((int)((wv - 0.24f) * 95.0f), 0, 128);
                            col = fl_lerp_rgb(base, cloud_col_rgb, ca);
                        }
                    }
                    int sdx = x - sun_sx;
                    int sd2 = sdx * sdx + sdy2;
                    if (sd2 < 5200) {
                        if (sd2 < 110) col = sun_core_col;
                        else {
                            uint32_t ga = (uint32_t)(((5200 - sd2) * 120) / 5200);
                            col = fl_lerp_rgb(col, sun_halo_col, ga);
                        }
                    }
                    row[x] = col;
                }
            }
        } else {
            for (int x = 0; x < W; x++) row[x] = fog_col;
        }
    }

    /* Textured floor & indoor ceiling scanline casting (16.16 fixed-point inner loop + hoisted fog!) */
    float ray_lx = dir_x - plane_x;
    float ray_ly = dir_y - plane_y;
    float ray_rx = dir_x + plane_x;
    float ray_ry = dir_y + plane_y;

    /* Floor pass (y = horizon_y + 1 .. H - 1) */
    int y_start = fl_clampi(horizon_y + 1, 0, H);
    for (int y = y_start; y < H; y++) {
        int p = y - horizon_y;
        float row_dist = (cam_z * proj_scale) / (float)p;
        if (row_dist > MAX_RAY_DIST) continue;

        /* Hoist fog factor once per scanline */
        uint32_t fog_t = 0;
        if (row_dist > 9.0f) {
            float ff = (row_dist - 9.0f) * (256.0f / (MAX_RAY_DIST - 9.0f));
            fog_t = (ff >= 256.0f) ? 256u : (uint32_t)ff;
        }

        int32_t step_x = (int32_t)(row_dist * (ray_rx - ray_lx) * inv_w * 65536.0f);
        int32_t step_y = (int32_t)(row_dist * (ray_ry - ray_ly) * inv_w * 65536.0f);
        int32_t fx = (int32_t)((cam_x + row_dist * ray_lx) * 65536.0f);
        int32_t fy = (int32_t)((cam_y + row_dist * ray_ly) * 65536.0f);

        uint16_t zq = encode_z(row_dist);
        uint32_t *row = &r->fb[y * W];
        uint16_t *zrow = &r->zbuf[y * W];
        bool smooth = g->settings.smooth_textures && (row_dist < 14.0f);

        for (int x = 0; x < W; x++) {
            int cx = fx >> 16;
            int cy = fy >> 16;
            int tx = (fx >> 9) & TEX_MASK;
            int ty = (fy >> 9) & TEX_MASK;

            uint32_t col;
            uint32_t light = 220;
            if ((unsigned)cx < MAP_W && (unsigned)cy < MAP_H) {
                const MapCell *mc = &g->map.cells[cy * MAP_W + cx];
                if (smooth) {
                    col = sample_tex_bilinear(g->assets.textures[mc->floor_tex],
                                              (fx & 0xFFFF) << 7, (fy & 0xFFFF) << 7);
                } else {
                    col = g->assets.textures[mc->floor_tex][ty * TEX_SIZE + tx];
                }
                light = mc->light;
                if (mc->flags & CELL_FLAG_RAIL_NS) {
                    if ((tx >= 28 && tx <= 31) || (tx >= 96 && tx <= 99)) col = fl_rgb(154, 158, 166);
                    else if (tx == 27 || tx == 100) col = fl_rgb(54, 52, 50);
                }
                if (mc->flags & CELL_FLAG_RAIL_EW) {
                    if ((ty >= 28 && ty <= 31) || (ty >= 96 && ty <= 99)) col = fl_rgb(154, 158, 166);
                    else if ((tx & 31) < 8 && ty > 20 && ty < 108 && mc->floor_tex == TEX_RAIL_GRAVEL) {
                        col = fl_rgb(66, 52, 38);
                    }
                }
            } else {
                col = g->assets.textures[TEX_COBBLE][ty * TEX_SIZE + tx];
            }
            uint32_t lit = fl_shade(col, light);
            row[x] = fog_t ? fl_lerp_rgb(lit, fog_col, fog_t) : lit;
            zrow[x] = zq;
            fx += step_x;
            fy += step_y;
        }
    }

    /* Indoor ceiling pass (y = 0 .. horizon_y - 1), only drawn on CELL_FLAG_INDOOR tiles */
    float ceil_dz = 1.0f - cam_z;
    if (ceil_dz > 0.05f) {
        int y_end = fl_clampi(horizon_y, 0, H);
        const uint32_t *ceil_tex = g->assets.textures[TEX_PLASTER_CEIL];
        for (int y = 0; y < y_end; y++) {
            int p = horizon_y - y;
            float row_dist = (ceil_dz * proj_scale) / (float)p;
            if (row_dist > 22.0f) continue;

            uint32_t fog_t = 0;
            if (row_dist > 9.0f) {
                float ff = (row_dist - 9.0f) * (256.0f / (MAX_RAY_DIST - 9.0f));
                fog_t = (ff >= 256.0f) ? 256u : (uint32_t)ff;
            }

            int32_t step_x = (int32_t)(row_dist * (ray_rx - ray_lx) * inv_w * 65536.0f);
            int32_t step_y = (int32_t)(row_dist * (ray_ry - ray_ly) * inv_w * 65536.0f);
            int32_t fx = (int32_t)((cam_x + row_dist * ray_lx) * 65536.0f);
            int32_t fy = (int32_t)((cam_y + row_dist * ray_ly) * 65536.0f);
            uint16_t zq = encode_z(row_dist);
            uint32_t *row = &r->fb[y * W];
            uint16_t *zrow = &r->zbuf[y * W];

            for (int x = 0; x < W; x++) {
                int cx = fx >> 16;
                int cy = fy >> 16;
                if ((unsigned)cx < MAP_W && (unsigned)cy < MAP_H) {
                    const MapCell *mc = &g->map.cells[cy * MAP_W + cx];
                    if ((mc->flags & CELL_FLAG_INDOOR) && mc->kind != CELL_SOLID) {
                        int tx = (fx >> 9) & TEX_MASK;
                        int ty = (fy >> 9) & TEX_MASK;
                        uint32_t lit = fl_shade(ceil_tex[ty * TEX_SIZE + tx], 152);
                        row[x] = fog_t ? fl_lerp_rgb(lit, fog_col, fog_t) : lit;
                        zrow[x] = zq;
                    }
                }
                fx += step_x;
                fy += step_y;
            }
        }
    }
}

/* ============================================================================
   2. MULTI-HEIGHT Z-BUFFERED DDA WALL, WINDOW, DOORWAY & LOW-COVER PASS
   ============================================================================ */
typedef struct {
    float x, y;
    float r2;
    float inv_r2;
    float intensity;
} DynLight;

static int gather_dyn_lights(const GameState *g, DynLight *out, int max_n) {
    int n = 0;
    if (g->player.flash_t > 0.0f && n < max_n) {
        out[n++] = (DynLight){g->player.x + cosf(g->player.yaw) * 0.6f,
                              g->player.y + sinf(g->player.yaw) * 0.6f,
                              36.0f, 1.0f / 36.0f, 115.0f};
    }
    for (int i = 0; i < MAX_EXPLOSIONS && n < max_n; i++) {
        const Explosion *ex = &g->explosions[i];
        if (!ex->active) continue;
        float u = ex->age / ex->max_age;
        if (u > 0.7f) continue;
        float rad = ex->radius * 2.4f;
        out[n++] = (DynLight){ex->x, ex->y, rad * rad, 1.0f / (rad * rad), (1.0f - u / 0.7f) * 180.0f};
    }
    return n;
}

static inline uint32_t add_warm_light(uint32_t col, uint32_t boost) {
    if (boost == 0) return col;
    uint32_t r = ((col >> 16) & 0xFFu) + boost;
    uint32_t g = ((col >> 8)  & 0xFFu) + (boost * 3u) / 5u;
    uint32_t b = (col & 0xFFu) + (boost / 5u);
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static void draw_wall_span(Renderer *r, const GameState *g, int x, int horizon_y, float proj_scale,
                           float cam_z, float dist, uint16_t zq, float z_lo, float z_hi,
                           float wall_x, uint8_t low_tex, uint8_t up_tex, uint32_t shade,
                           uint32_t warm_boost, uint32_t fog_col) {
    int W = r->width, H = r->height;
    float inv_d = proj_scale / dist;
    int y_top = horizon_y - (int)((z_hi - cam_z) * inv_d);
    int y_bot = horizon_y - (int)((z_lo - cam_z) * inv_d);
    if (y_bot < 0 || y_top >= H || y_bot <= y_top) return;

    int cy0 = fl_clampi(y_top, 0, H - 1);
    int cy1 = fl_clampi(y_bot, 0, H - 1);

    float dz_per_px = (z_hi - z_lo) / (float)(y_bot - y_top);
    float world_z = z_hi - (float)(cy0 - y_top) * dz_per_px;

    const uint32_t *t_low = g->assets.textures[low_tex];
    const uint32_t *t_up  = g->assets.textures[up_tex];
    int tex_x = ((int)(wall_x * (float)TEX_SIZE)) & TEX_MASK;
    int32_t u_fp = (int32_t)(wall_x * (float)TEX_SIZE * 65536.0f);
    bool smooth = g->settings.smooth_textures && (dist < 16.0f);

    /* Hoist distance fog factor once per column span */
    uint32_t fog_t = 0;
    if (dist > 9.0f) {
        float ff = (dist - 9.0f) * (256.0f / (MAX_RAY_DIST - 9.0f));
        fog_t = (ff >= 256.0f) ? 256u : (uint32_t)ff;
    }

    for (int y = cy0; y <= cy1; y++) {
        int idx = y * W + x;
        if (zq < r->zbuf[idx]) {
            float story_f = world_z - floorf(world_z);
            const uint32_t *tex = (world_z < 1.0f) ? t_low : t_up;
            uint32_t col;
            if (smooth) {
                int32_t v_fp = (int32_t)((1.0f - story_f) * ((float)TEX_MASK + 0.99f) * 65536.0f);
                col = sample_tex_bilinear(tex, u_fp, v_fp);
            } else {
                int ty = TEX_MASK - ((int)(story_f * (float)TEX_SIZE) & TEX_MASK);
                col = tex[ty * TEX_SIZE + tex_x];
            }
            /* Ground contact AO & rooftop sunlit cornice highlight for GTA 3 urban depth */
            uint32_t s = shade;
            if (world_z < 0.22f) s = (s * (uint32_t)(192 + (int)(world_z * 280.0f))) >> 8;
            else if (world_z > z_hi - 0.08f && z_hi > 0.9f) s = (s < 236u) ? s + 20u : 256u;
            uint32_t lit = fl_shade(col, s);
            if (warm_boost) lit = add_warm_light(lit, warm_boost);
            r->fb[idx] = fog_t ? fl_lerp_rgb(lit, fog_col, fog_t) : lit;
            r->zbuf[idx] = zq;
        }
        world_z -= dz_per_px;
    }
}

static void draw_walls(Renderer *r, const GameState *g,
                       float cam_x, float cam_y, float cam_z,
                       float dir_x, float dir_y, float plane_x, float plane_y,
                       int horizon_y, float proj_scale, uint32_t fog_col,
                       const DynLight *dlights, int dlight_count) {
    int W = r->width, H = r->height;

    for (int x = 0; x < W; x++) {
        float cam_u = 2.0f * (float)x / (float)W - 1.0f;
        float rdx = dir_x + plane_x * cam_u;
        float rdy = dir_y + plane_y * cam_u;

        int mx = (int)floorf(cam_x);
        int my = (int)floorf(cam_y);
        float ddx = (fabsf(rdx) < 1e-7f) ? 1e30f : fabsf(1.0f / rdx);
        float ddy = (fabsf(rdy) < 1e-7f) ? 1e30f : fabsf(1.0f / rdy);

        int stepx, stepy;
        float sdx, sdy;
        if (rdx < 0.0f) { stepx = -1; sdx = (cam_x - (float)mx) * ddx; }
        else            { stepx =  1; sdx = ((float)mx + 1.0f - cam_x) * ddx; }
        if (rdy < 0.0f) { stepy = -1; sdy = (cam_y - (float)my) * ddy; }
        else            { stepy =  1; sdy = ((float)my + 1.0f - cam_y) * ddy; }

        int highest_solid_top = H;

        for (int step = 0; step < 52; step++) {
            int side;
            float dist;
            if (sdx < sdy) { dist = sdx; sdx += ddx; mx += stepx; side = 0; }
            else           { dist = sdy; sdy += ddy; my += stepy; side = 1; }

            if (dist > MAX_RAY_DIST) break;
            if ((unsigned)mx >= MAP_W || (unsigned)my >= MAP_H) break;

            const MapCell *mc = &g->map.cells[my * MAP_W + mx];
            if (mc->kind == CELL_OPEN) continue;

            if (dist < 0.08f) dist = 0.08f;
            float wall_x = (side == 0) ? (cam_y + dist * rdy) : (cam_x + dist * rdx);
            wall_x -= floorf(wall_x);

            int tex_x = ((int)(wall_x * (float)TEX_SIZE)) & TEX_MASK;
            uint32_t shade = (side == 1) ? 206 : 254;
            if (mc->flags & CELL_FLAG_INDOOR) shade = (shade * 196) >> 8;

            /* Solid classical colonnade pillars with fluted shading */
            if (mc->kind == CELL_PILLAR) {
                float flt = sinf(wall_x * FL_TAU * 3.0f);
                if (flt > 0.25f) shade = (uint32_t)fl_clampi((int)shade + 24, 0, 256);
                else if (flt < -0.25f) shade = (uint32_t)fl_clampi((int)shade - 32, 60, 256);
            }

            float h = map_cell_height(mc);
            /* Battle-damaged irregular skyline notch */
            if (mc->flags & CELL_FLAG_DAMAGED) {
                float notch = sinf((float)mx * 3.1f + (float)my * 1.9f + wall_x * 5.0f) * 0.28f;
                if (h > 1.2f) h += notch;
            }
            uint16_t zq = encode_z(dist);

            /* Evaluate dynamic explosion / muzzle point lighting at hit world pos */
            uint32_t warm_boost = 0;
            if (dlight_count > 0) {
                float hx = cam_x + dist * rdx;
                float hy = cam_y + dist * rdy;
                float acc = 0.0f;
                for (int li = 0; li < dlight_count; li++) {
                    float ldx = hx - dlights[li].x;
                    float ldy = hy - dlights[li].y;
                    float ld2 = ldx * ldx + ldy * ldy;
                    if (ld2 < dlights[li].r2) {
                        acc += (1.0f - ld2 * dlights[li].inv_r2) * dlights[li].intensity;
                    }
                }
                if (acc > 1.0f) warm_boost = (uint32_t)(acc > 190.0f ? 190.0f : acc);
            }

            if (mc->kind == CELL_SOLID || mc->kind == CELL_PILLAR) {
                draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                               0.0f, h, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                int y_top = horizon_y - (int)((h - cam_z) * proj_scale / dist);
                if (mc->kind == CELL_SOLID && y_top < highest_solid_top) {
                    highest_solid_top = y_top;
                    if (highest_solid_top <= 0) break; /* fully occluded to top of screen! */
                }
            } else if (mc->kind == CELL_DOORWAY) {
                /* Open passage [0..0.82], solid upper wall & lintel [0.82..h] */
                if (h > 0.82f) {
                    draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                                   0.82f, h, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                }
            } else if (mc->kind == CELL_WINDOW) {
                /* Lower sill [0..0.34] + upper wall [0.78..h] + wooden side mullions */
                if (wall_x < 0.14f || wall_x > 0.86f) {
                    draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                                   0.0f, h, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                } else {
                    draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                                   0.0f, 0.34f, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                    draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                                   0.78f, h, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                }
            } else if (mc->kind == CELL_LOW_COVER) {
                /* Front vertical face of sandbag/barricade/tram/vehicle */
                draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                               0.0f, h, wall_x, mc->wall_tex, mc->wall_tex, shade, warm_boost, fog_col);
                /* 3D horizontal top cap when player eyes are above cover height! */
                if (cam_z > h + 0.02f) {
                    float exit_d = (sdx < sdy) ? sdx : sdy;
                    if (exit_d > MAX_RAY_DIST) exit_d = MAX_RAY_DIST;
                    int y_far  = horizon_y - (int)((h - cam_z) * proj_scale / exit_d);
                    int y_near = horizon_y - (int)((h - cam_z) * proj_scale / dist);
                    int cy0 = fl_clampi(y_far, 0, H - 1);
                    int cy1 = fl_clampi(y_near, 0, H - 1);
                    uint32_t top_col = g->assets.textures[mc->wall_tex][16 * TEX_SIZE + tex_x];
                    uint32_t top_lit = apply_fog_shade(top_col, 232, dist, fog_col);
                    if (warm_boost) top_lit = add_warm_light(top_lit, warm_boost);
                    for (int y = cy0; y <= cy1; y++) {
                        int idx = y * W + x;
                        if (zq < r->zbuf[idx]) {
                            r->fb[idx] = top_lit;
                            r->zbuf[idx] = zq;
                        }
                    }
                }
            }
        }
    }
}

/* ============================================================================
   3. 3D TRACERS & PARTICLES
   ============================================================================ */
static void draw_tracers_and_particles(Renderer *r, const GameState *g,
                                       float cam_x, float cam_y, float cam_z,
                                       float dir_x, float dir_y, float plane_x, float plane_y,
                                       float inv_det, int horizon_y, float proj_scale, uint32_t fog_col) {
    int W = r->width, H = r->height;

    /* 3D bullet tracers */
    for (int i = 0; i < MAX_TRACERS; i++) {
        const Tracer *tr = &g->tracers[i];
        if (!tr->active) continue;

        float sx0 = tr->x0 - cam_x, sy0 = tr->y0 - cam_y;
        float sx1 = tr->x1 - cam_x, sy1 = tr->y1 - cam_y;
        float tz0 = inv_det * (-plane_y * sx0 + plane_x * sy0);
        float tz1 = inv_det * (-plane_y * sx1 + plane_x * sy1);
        if (tz0 <= 0.15f && tz1 <= 0.15f) continue;

        float tx0 = inv_det * (dir_y * sx0 - dir_x * sy0);
        float tx1 = inv_det * (dir_y * sx1 - dir_x * sy1);
        float z0 = tr->z0, z1 = tr->z1;

        /* Near-plane clip */
        if (tz0 < 0.2f) {
            float t = (0.2f - tz0) / (tz1 - tz0);
            tx0 = fl_lerpf(tx0, tx1, t); tz0 = 0.2f; z0 = fl_lerpf(z0, z1, t);
        } else if (tz1 < 0.2f) {
            float t = (0.2f - tz1) / (tz0 - tz1);
            tx1 = fl_lerpf(tx1, tx0, t); tz1 = 0.2f; z1 = fl_lerpf(z1, z0, t);
        }

        int px0 = (int)((float)W * 0.5f * (1.0f + tx0 / tz0));
        int py0 = horizon_y - (int)((z0 - cam_z) * proj_scale / tz0);
        int px1 = (int)((float)W * 0.5f * (1.0f + tx1 / tz1));
        int py1 = horizon_y - (int)((z1 - cam_z) * proj_scale / tz1);

        int steps = abs(px1 - px0);
        if (abs(py1 - py0) > steps) steps = abs(py1 - py0);
        if (steps > W) steps = W;
        if (steps < 1) steps = 1;

        for (int s = 0; s <= steps; s++) {
            float f = (float)s / (float)steps;
            int px = px0 + (int)((float)(px1 - px0) * f);
            int py = py0 + (int)((float)(py1 - py0) * f);
            if ((unsigned)px >= (unsigned)W || (unsigned)py >= (unsigned)H) continue;
            float z = fl_lerpf(tz0, tz1, f);
            uint16_t zq = encode_z(z);
            if (zq < r->zbuf[py * W + px]) {
                r->fb[py * W + px] = tr->color;
            }
        }
    }

    /* Particles (sparks, brick dust, smoke, blood) */
    for (int i = 0; i < MAX_PARTICLES; i++) {
        const Particle *pt = &g->particles[i];
        if (!pt->active) continue;
        float sx = pt->x - cam_x, sy = pt->y - cam_y;
        float tz = inv_det * (-plane_y * sx + plane_x * sy);
        if (tz <= 0.2f || tz > MAX_RAY_DIST) continue;
        float tx = inv_det * (dir_y * sx - dir_x * sy);
        int px = (int)((float)W * 0.5f * (1.0f + tx / tz));
        int py = horizon_y - (int)((pt->z - cam_z) * proj_scale / tz);
        int sz = (pt->kind == PARTICLE_SMOKE) ? (int)(0.42f * proj_scale / tz) : (int)(0.07f * proj_scale / tz);
        sz = fl_clampi(sz, 1, (pt->kind == PARTICLE_SMOKE) ? 14 : 4);
        uint16_t zq = encode_z(tz);
        uint32_t col = apply_fog_shade(pt->color, 240, tz, fog_col);
        for (int dy = -sz; dy <= sz; dy++) {
            int yy = py + dy;
            if ((unsigned)yy >= (unsigned)H) continue;
            for (int dx = -sz; dx <= sz; dx++) {
                int xx = px + dx;
                if ((unsigned)xx >= (unsigned)W) continue;
                if (zq < r->zbuf[yy * W + xx]) {
                    if (pt->kind == PARTICLE_SMOKE) {
                        r->fb[yy * W + xx] = fl_lerp_rgb(r->fb[yy * W + xx], col, 96);
                    } else {
                        r->fb[yy * W + xx] = col;
                    }
                }
            }
        }
    }
}

/* ============================================================================
   5. TACTICAL MINIMAP & PERIOD-INSPIRED MILITARY HUD
   ============================================================================ */
static void draw_minimap(Renderer *r, const GameState *g) {
    int size = (r->width >= 480) ? 76 : 58;
    int ox = r->width - size - 6;
    int oy = 24;
    ui_rect_alpha(r, ox - 2, oy - 2, size + 4, size + 4, fl_rgb(16, 18, 16), 210);
    ui_box_border(r, ox - 2, oy - 2, size + 4, size + 4, fl_rgb(132, 126, 102));

    for (int py = 0; py < size; py++) {
        int my = (py * MAP_H) / size;
        for (int px = 0; px < size; px++) {
            int mx = (px * MAP_W) / size;
            const MapCell *mc = &g->map.cells[my * MAP_W + mx];
            uint32_t col;
            if (mc->kind == CELL_SOLID || mc->kind == CELL_WINDOW) col = fl_rgb(64, 60, 54);
            else if (mc->kind == CELL_LOW_COVER) col = fl_rgb(122, 110, 84);
            else if (mc->flags & CELL_FLAG_INDOOR) col = fl_rgb(44, 42, 38);
            else col = fl_rgb(28, 30, 28);
            r->fb[(oy + py) * r->width + (ox + px)] = col;
        }
    }

    /* Objectives */
    for (int i = 0; i < MAX_OBJECTIVES; i++) {
        int mx = ox + (int)(g->map.objectives[i].x * (float)size / (float)MAP_W);
        int my = oy + (int)(g->map.objectives[i].y * (float)size / (float)MAP_H);
        uint32_t oc = (g->map.objectives[i].owner == g->cfg.player_side)
                          ? fl_rgb(142, 212, 134) : fl_rgb(224, 96, 82);
        ui_rect(r, mx - 2, my - 2, 5, 5, oc);
    }

    /* NPCs */
    for (int i = 0; i < g->npcs.count; i++) {
        if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
        int mx = ox + (int)(g->npcs.x[i] * (float)size / (float)MAP_W);
        int my = oy + (int)(g->npcs.y[i] * (float)size / (float)MAP_H);
        if (mx < ox || mx >= ox + size || my < oy || my >= oy + size) continue;
        bool friendly = (g->npcs.side[i] == (uint8_t)g->cfg.player_side);
        r->fb[my * r->width + mx] = friendly ? fl_rgb(134, 206, 134) : fl_rgb(226, 86, 76);
    }

    /* Player arrow */
    int px = ox + (int)(g->player.x * (float)size / (float)MAP_W);
    int py = oy + (int)(g->player.y * (float)size / (float)MAP_H);
    ui_rect(r, px - 1, py - 1, 3, 3, fl_rgb(252, 232, 124));
    int lx = px + (int)(cosf(g->player.yaw) * 4.5f);
    int ly = py + (int)(sinf(g->player.yaw) * 4.5f);
    if (lx >= ox && lx < ox + size && ly >= oy && ly < oy + size) {
        r->fb[ly * r->width + lx] = fl_rgb(255, 255, 220);
    }
}

static void draw_hud(Renderer *r, const GameState *g) {
    int W = r->width, H = r->height;
    const Player *pl = &g->player;
    int sc = (W >= 560) ? 2 : 1;

    uint32_t bg_col   = fl_rgb(20, 22, 18);
    uint32_t bdr_col  = fl_rgb(134, 126, 102);
    uint32_t txt_col  = fl_rgb(224, 218, 196);
    uint32_t gold_col = fl_rgb(226, 196, 114);
    uint32_t fr_col   = fl_rgb(138, 198, 128);
    uint32_t en_col   = fl_rgb(218, 88, 76);

    /* Battlefield suppression edge tension */
    if (pl->suppression > 0.08f) {
        uint32_t sa = (uint32_t)(pl->suppression * 125.0f);
        ui_rect_alpha(r, 0, 0, W, 14, fl_rgb(12, 12, 14), sa);
        ui_rect_alpha(r, 0, H - 14, W, 14, fl_rgb(12, 12, 14), sa);
        ui_rect_alpha(r, 0, 0, 14, H, fl_rgb(12, 12, 14), sa);
        ui_rect_alpha(r, W - 14, 0, 14, H, fl_rgb(12, 12, 14), sa);
    }

    /* Damage red vignette & Directional Hit Indicator Arc pointing toward shooter! */
    if (pl->hurt_flash > 0.0f) {
        uint32_t a = (uint32_t)(fl_clampf(pl->hurt_flash, 0.0f, 0.6f) * 200.0f);
        ui_rect_alpha(r, 0, 0, W, 6, fl_rgb(168, 22, 18), a);
        ui_rect_alpha(r, 0, H - 6, W, 6, fl_rgb(168, 22, 18), a);
        ui_rect_alpha(r, 0, 0, 6, H, fl_rgb(168, 22, 18), a);
        ui_rect_alpha(r, W - 6, 0, 6, H, fl_rgb(168, 22, 18), a);

        float rel = fl_wrap_angle(pl->hurt_dir - pl->yaw);
        int cx = W / 2, cy = H / 2;
        int ix = cx + (int)(sinf(rel) * 38.0f);
        int iy = cy - (int)(cosf(rel) * 38.0f);
        ui_rect(r, ix - 4, iy - 4, 9, 9, fl_rgb(242, 46, 38));
    }

    /* Crosshair (shrinks on ADS/crouch; crisp military reticle) */
    if (pl->alive) {
        int cx = W / 2, cy = H / 2;
        int gap = pl->aiming ? 2 : (pl->crouching ? 4 : 6);
        int arm = pl->aiming ? 3 : 5;
        uint32_t cc = fl_rgb(232, 226, 196);
        ui_rect(r, cx - gap - arm, cy, arm, 1, cc);
        ui_rect(r, cx + gap + 1,   cy, arm, 1, cc);
        ui_rect(r, cx, cy - gap - arm, 1, arm, cc);
        ui_rect(r, cx, cy + gap + 1,   1, arm, cc);
        if (pl->kill_marker_t > 0.0f) {
            /* Bright crimson thick X confirms an enemy kill immediately */
            uint32_t kc = fl_rgb(248, 66, 56);
            for (int k = 3; k <= 8; k++) {
                ui_rect(r, cx - k, cy - k, 2, 2, kc);
                ui_rect(r, cx + k - 1, cy - k, 2, 2, kc);
                ui_rect(r, cx - k, cy + k - 1, 2, 2, kc);
                ui_rect(r, cx + k - 1, cy + k - 1, 2, 2, kc);
            }
        } else if (pl->hit_marker_t > 0.0f) {
            uint32_t hc = fl_rgb(255, 212, 86);
            for (int k = 2; k <= 5; k++) {
                ui_rect(r, cx - k, cy - k, 1, 1, hc);
                ui_rect(r, cx + k, cy - k, 1, 1, hc);
                ui_rect(r, cx - k, cy + k, 1, 1, hc);
                ui_rect(r, cx + k, cy + k, 1, 1, hc);
            }
        }
        /* Crisp kill confirmation & Battlefield XP/Score popup below crosshair */
        if (pl->kill_popup_t > 0.0f) {
            ui_text_centered(r, cy + 16, 1, fl_rgb(255, 198, 92), pl->kill_popup);
        }
        if (pl->score_popup_t > 0.0f) {
            ui_text_centered(r, cy + 28, 1, fl_rgb(168, 232, 152), pl->score_popup);
        }
        /* Flashing danger warning if a live grenade is nearby! */
        if (pl->grenade_warn && (((int)(g->battle_time * 10.0f)) & 1)) {
            ui_rect_alpha(r, cx - 50, cy + 40, 100, 14, fl_rgb(138, 22, 18), 215);
            ui_box_border(r, cx - 50, cy + 40, 100, 14, fl_rgb(255, 206, 82));
            ui_text_centered(r, cy + 44, 1, fl_rgb(255, 236, 148), "! GRENADE !");
        }
    }

    /* Tactical Compass Tape with Objective Heading Pips (below top bar) */
    {
        int comp_w = 180;
        int comp_x = (W - comp_w) / 2;
        int comp_y = 23;
        ui_rect_alpha(r, comp_x, comp_y, comp_w, 11, bg_col, 165);
        ui_rect(r, W / 2, comp_y, 1, 11, gold_col);

        static const char *DIRS[8] = {"E", "SE", "S", "SW", "W", "NW", "N", "NE"};
        for (int d = 0; d < 8; d++) {
            float dang = (float)d * (FL_PI * 0.25f);
            float rel = fl_wrap_angle(dang - pl->yaw);
            if (fabsf(rel) < 1.15f) {
                int sx = W / 2 + (int)(rel * ((float)comp_w * 0.42f));
                ui_text(r, sx - 3, comp_y + 2, 1, txt_col, DIRS[d]);
            }
        }
        for (int o = 0; o < MAX_OBJECTIVES; o++) {
            float oang = atan2f(g->map.objectives[o].y - pl->y, g->map.objectives[o].x - pl->x);
            float rel = fl_wrap_angle(oang - pl->yaw);
            if (fabsf(rel) < 1.15f) {
                int sx = W / 2 + (int)(rel * ((float)comp_w * 0.42f));
                uint32_t oc = (g->map.objectives[o].owner == g->cfg.player_side) ? fr_col : en_col;
                char tag[2] = {(char)('1' + o), '\0'};
                ui_rect(r, sx - 4, comp_y + 1, 9, 9, oc);
                ui_text(r, sx - 2, comp_y + 2, 1, fl_rgb(16, 16, 14), tag);
            }
        }
    }

    /* Top tactical strip: 3 Objectives + Force Manpower + Timer */
    ui_rect_alpha(r, 0, 0, W, 20, bg_col, 204);
    ui_rect(r, 0, 20, W, 1, bdr_col);

    int obj_w = 56;
    int obj_start_x = (W - (obj_w * 3 + 12)) / 2;
    const char *obj_labels[3] = {"I RAIL", "II SQ", "III GOV"};
    for (int i = 0; i < MAX_OBJECTIVES; i++) {
        const Objective *ob = &g->map.objectives[i];
        int bx = obj_start_x + i * (obj_w + 6);
        bool fr = (ob->owner == g->cfg.player_side);
        ui_rect(r, bx, 3, obj_w, 14, fl_rgb(32, 34, 30));
        /* Capture fill bar */
        float norm = (ob->capture + 1.0f) * 0.5f; /* 0=DEF, 1=ATK */
        if (g->cfg.player_side == SIDE_DEFENDER) norm = 1.0f - norm;
        int fw = (int)(norm * (float)(obj_w - 2));
        ui_rect(r, bx + 1, 13, fw, 3, fr ? fr_col : gold_col);
        ui_box_border(r, bx, 3, obj_w, 14, fr ? fr_col : en_col);
        ui_text(r, bx + 4, 5, 1, txt_col, obj_labels[i]);
    }

    /* Left top: Attacker vs Defender forces */
    char buf[80];
    snprintf(buf, sizeof(buf), "%s:%d+%d", g->cfg.attacker.country, g->attacker_alive, g->attacker_manpower_rem);
    ui_text(r, 6, 6, 1, (g->cfg.player_side == SIDE_ATTACKER) ? fr_col : en_col, buf);
    snprintf(buf, sizeof(buf), "%s:%d+%d", g->cfg.defender.country, g->defender_alive, g->defender_manpower_rem);
    ui_text(r, W - 78, 6, 1, (g->cfg.player_side == SIDE_DEFENDER) ? fr_col : en_col, buf);

    /* Minimap */
    if (g->settings.show_minimap) draw_minimap(r, g);

    /* FPS / telemetry (if enabled) */
    if (g->settings.show_fps) {
        snprintf(buf, sizeof(buf), "FPS:%d SIM:%.1fMS RND:%.1fMS NPC:%d",
                 (int)g->fps_smooth, g->last_sim_ms, g->last_render_ms,
                 g->attacker_alive + g->defender_alive);
        ui_text_shadow(r, 6, 24, 1, gold_col, buf);
    }

    /* Combat feed (top-left below strip) */
    int fy = g->settings.show_fps ? 36 : 26;
    for (int i = 0; i < MAX_FEED; i++) {
        if (g->feed[i].timer <= 0.0f) continue;
        ui_text_shadow(r, 6, fy, 1, g->feed[i].color, g->feed[i].text);
        fy += 10;
    }

    /* Center objective/status banner */
    if (g->banner_timer > 0.0f) {
        ui_rect_alpha(r, W / 2 - 120, 32, 240, 18, bg_col, 192);
        ui_box_border(r, W / 2 - 120, 32, 240, 18, gold_col);
        ui_text_centered(r, 38, 1, gold_col, g->banner_text);
    }

    /* Bottom-left: Health & Stamina */
    int bl_w = 114, bl_h = 34;
    int bl_y = H - bl_h - 6;
    ui_rect_alpha(r, 6, bl_y, bl_w, bl_h, bg_col, 210);
    ui_box_border(r, 6, bl_y, bl_w, bl_h, bdr_col);

    snprintf(buf, sizeof(buf), "HP %3d  %s", (int)pl->hp,
             !pl->grounded ? "AIR" : (pl->crouching ? "CROUCH" : (pl->sprinting ? "SPRINT" : "STAND")));
    ui_text(r, 11, bl_y + 5, 1, txt_col, buf);
    int hp_w = (int)(fl_clampf(pl->hp / pl->max_hp, 0.0f, 1.0f) * (float)(bl_w - 10));
    ui_rect(r, 11, bl_y + 15, bl_w - 10, 6, fl_rgb(42, 34, 32));
    ui_rect(r, 11, bl_y + 15, hp_w, 6, (pl->hp > 35.0f) ? fr_col : en_col);

    int st_w = (int)(fl_clampf(pl->stamina * 0.01f, 0.0f, 1.0f) * (float)(bl_w - 10));
    ui_rect(r, 11, bl_y + 24, bl_w - 10, 4, fl_rgb(38, 38, 34));
    ui_rect(r, 11, bl_y + 24, st_w, 4, gold_col);

    /* Compact Score & Kills badge next to HP box */
    snprintf(buf, sizeof(buf), "SCORE:%d  KILLS:%d  [TAB]", pl->score, pl->kills);
    ui_text_shadow(r, 128, H - 24, 1, gold_col, buf);

    /* Bottom-right: Weapon, Ammunition, Grenades & Controls */
    int br_w = (sc == 2) ? 168 : 148;
    int br_h = (sc == 2) ? 52  : 42;
    int br_x = W - br_w - 6;
    int br_y = H - br_h - 6;
    ui_rect_alpha(r, br_x, br_y, br_w, br_h, bg_col, 214);
    ui_box_border(r, br_x, br_y, br_w, br_h, bdr_col);

    const char *wname = weapon_name_for_side(pl->weapon, g->cfg.player_side);
    ui_text(r, br_x + 6, br_y + 4, 1, gold_col, wname);
    snprintf(buf, sizeof(buf), "G:%d", pl->grenades);
    ui_text(r, br_x + br_w - 28, br_y + 4, 1, fl_rgb(162, 224, 144), buf);
    if (pl->reload_t > 0.0f) {
        ui_text(r, br_x + 6, br_y + 16, 1, fl_rgb(246, 206, 98), "RELOADING...");
    } else {
        snprintf(buf, sizeof(buf), "%3d / %-3d", pl->ammo_mag[pl->weapon], pl->ammo_res[pl->weapon]);
        ui_text(r, br_x + 6, br_y + 15, sc, txt_col, buf);
    }
    ui_text(r, br_x + 6, br_y + br_h - 10, 1, fl_rgb(154, 150, 134), "1:RFL 2:SMG 3:PST 4:MINI");

    /* Hold TAB: Military Tactical Scoreboard & Battle Overview */
    if (g->show_scoreboard) {
        int sw = 320, sh = 176;
        int sx = (W - sw) / 2, sy = (H - sh) / 2;
        ui_rect_alpha(r, sx, sy, sw, sh, fl_rgb(14, 16, 13), 232);
        ui_box_border(r, sx, sy, sw, sh, gold_col);
        ui_rect(r, sx + 1, sy + 20, sw - 2, 1, bdr_col);

        int mins = (int)g->battle_time / 60;
        int secs = (int)g->battle_time % 60;
        snprintf(buf, sizeof(buf), "WARSAW 1939 -- BATTLE REPORT (%02d:%02d)", mins, secs);
        ui_text_centered(r, sy + 7, 1, gold_col, buf);

        int y = sy + 28;
        int acc = (pl->shots_fired > 0) ? (pl->shots_hit * 100 / pl->shots_fired) : 0;
        snprintf(buf, sizeof(buf), "YOUR COMBAT RECORD   SCORE: %d", pl->score);
        ui_text(r, sx + 14, y, 1, gold_col, buf); y += 12;
        snprintf(buf, sizeof(buf), "KILLS:%-3d  HEADSHOTS:%-2d  DEATHS:%-2d",
                 pl->kills, pl->headshots, pl->deaths);
        ui_text(r, sx + 14, y, 1, txt_col, buf); y += 12;
        snprintf(buf, sizeof(buf), "SHOTS:%-3d  HITS:%-3d  ACCURACY:%d%%",
                 pl->shots_fired, pl->shots_hit, acc);
        ui_text(r, sx + 14, y, 1, txt_col, buf); y += 18;

        ui_rect(r, sx + 10, y - 5, sw - 20, 1, fl_rgb(76, 74, 62));
        ui_text(r, sx + 14, y, 1, gold_col, "FORCE STRENGTH       ALIVE  RESERVE  LOSSES  ORG"); y += 12;
        snprintf(buf, sizeof(buf), "ATTACKER (%-3s)       %-4d   %-5d    %-5d   %d%%",
                 g->cfg.attacker.country, g->attacker_alive, g->attacker_manpower_rem,
                 g->attacker_casualties, (int)g->attacker_org);
        ui_text(r, sx + 14, y, 1, (g->cfg.player_side == SIDE_ATTACKER) ? fr_col : en_col, buf); y += 12;
        snprintf(buf, sizeof(buf), "DEFENDER (%-3s)       %-4d   %-5d    %-5d   %d%%",
                 g->cfg.defender.country, g->defender_alive, g->defender_manpower_rem,
                 g->defender_casualties, (int)g->defender_org);
        ui_text(r, sx + 14, y, 1, (g->cfg.player_side == SIDE_DEFENDER) ? fr_col : en_col, buf); y += 18;

        ui_rect(r, sx + 10, y - 5, sw - 20, 1, fl_rgb(76, 74, 62));
        ui_text(r, sx + 14, y, 1, gold_col, "DISTRICT OBJECTIVES"); y += 12;
        for (int i = 0; i < MAX_OBJECTIVES; i++) {
            const Objective *ob = &g->map.objectives[i];
            const char *own = (ob->owner == SIDE_ATTACKER) ? g->cfg.attacker.country : g->cfg.defender.country;
            snprintf(buf, sizeof(buf), "%d. %-22s  [%s]", i + 1, ob->name, own);
            ui_text(r, sx + 14, y, 1, (ob->owner == g->cfg.player_side) ? fr_col : en_col, buf);
            y += 11;
        }
    }

    /* Killed In Action + Interactive 4-Slot Tactical Spawn Selector Overlay */
    if (!pl->alive) {
        int kw = 320, kh = 132;
        int kx = (W - kw) / 2, ky = (H - kh) / 2;
        ui_rect_alpha(r, kx, ky, kw, kh, fl_rgb(24, 12, 12), 232);
        ui_box_border(r, kx, ky, kw, kh, en_col);
        ui_text_centered(r, ky + 8, sc, en_col, "KILLED IN ACTION");
        int mp_rem = (g->cfg.player_side == SIDE_ATTACKER) ? g->attacker_manpower_rem : g->defender_manpower_rem;
        if (mp_rem > 0) {
            ui_text_centered(r, ky + 30, 1, gold_col, "SELECT DEPLOYMENT POINT [1-4]:");
            const char *sp_names[4] = {
                "[1] FORWARD HQ",
                "[2] TRANSPORT DEPOT",
                "[3] CENTRAL MARKET SQUARE",
                "[4] FORWARD COMBAT SQUAD"
            };
            for (int sp = 0; sp < 4; sp++) {
                float dx, dy, dyaw;
                bool avail = game_spawn_point_available(g, sp, &dx, &dy, &dyaw);
                int sy = ky + 44 + sp * 15;
                bool sel = (pl->selected_spawn == sp);
                if (sel) ui_rect(r, kx + 18, sy - 2, kw - 36, 12, fl_rgb(64, 48, 34));
                snprintf(buf, sizeof(buf), "%-26s %s", sp_names[sp], avail ? "[READY]" : "[LOCKED]");
                ui_text(r, kx + 24, sy, 1, avail ? (sel ? gold_col : fr_col) : fl_rgb(112, 106, 98), buf);
            }
            snprintf(buf, sizeof(buf), "PRESS [SPACE] OR [R] TO DEPLOY (%d REINFORCEMENTS)", mp_rem);
            ui_text_centered(r, ky + kh - 16, 1, txt_col, buf);
        } else {
            ui_text_centered(r, ky + 58, 1, txt_col, "NO REINFORCEMENTS REMAINING...");
        }
    }
}

/* ============================================================================
   6. MENUS (MAIN, PAUSE, SETTINGS, VICTORY / DEFEAT)
   ============================================================================ */
static void draw_menu_overlay(Renderer *r, const GameState *g) {
    int W = r->width, H = r->height;
    int sc = (W >= 560) ? 2 : 1;
    uint32_t bg   = fl_rgb(16, 18, 15);
    uint32_t bdr  = fl_rgb(146, 138, 108);
    uint32_t txt  = fl_rgb(222, 216, 194);
    uint32_t gold = fl_rgb(232, 198, 108);
    uint32_t hi   = fl_rgb(252, 240, 174);
    uint32_t dim  = fl_rgb(148, 144, 128);

    ui_rect_alpha(r, 0, 0, W, H, bg, (g->screen == SCREEN_MAIN_MENU) ? 148 : 196);

    if (g->screen == SCREEN_MAIN_MENU) {
        ui_text_centered(r, H / 6, sc + 1, gold, "PROJECT FRONTLINE");
        ui_text_centered(r, H / 6 + (sc + 1) * 9 + 4, 1, txt, "WARSAW - SEPTEMBER 1939  --  TACTICAL INFANTRY ENGINE");

        int pw = 180, ph = 84;
        int px = (W - pw) / 2, py = H / 2 - 14;
        ui_rect_alpha(r, px, py, pw, ph, bg, 224);
        ui_box_border(r, px, py, pw, ph, bdr);

        const char *items[3] = {"BEGIN BATTLE", "SETTINGS", "QUIT"};
        for (int i = 0; i < 3; i++) {
            int iy = py + 14 + i * 22;
            if (g->menu_sel == i) {
                ui_rect(r, px + 10, iy - 3, pw - 20, 15, fl_rgb(56, 62, 48));
                ui_box_border(r, px + 10, iy - 3, pw - 20, 15, gold);
            }
            ui_text_centered(r, iy, 1, (g->menu_sel == i) ? hi : txt, items[i]);
        }
        ui_text_centered(r, H - 18, 1, dim, "WASD MOVE  SHIFT CROUCH  SPACE JUMP  1-4 WEAPONS (4 MINIGUN)  G GRENADE  T KNIFE  TAB SCORES");
    } else if (g->screen == SCREEN_PAUSED) {
        int pw = 180, ph = 112;
        int px = (W - pw) / 2, py = (H - ph) / 2;
        ui_rect(r, px, py, pw, ph, bg);
        ui_box_border(r, px, py, pw, ph, bdr);
        ui_text_centered(r, py + 10, 1, gold, "BATTLE PAUSED");
        const char *items[4] = {"RESUME", "RESTART BATTLE", "SETTINGS", "EXIT TO MENU"};
        for (int i = 0; i < 4; i++) {
            int iy = py + 30 + i * 19;
            if (g->menu_sel == i) ui_rect(r, px + 12, iy - 3, pw - 24, 14, fl_rgb(56, 62, 48));
            ui_text_centered(r, iy, 1, (g->menu_sel == i) ? hi : txt, items[i]);
        }
    } else if (g->screen == SCREEN_SETTINGS) {
        int pw = 276, ph = 202;
        int px = (W - pw) / 2, py = (H - ph) / 2;
        ui_rect(r, px, py, pw, ph, bg);
        ui_box_border(r, px, py, pw, ph, bdr);
        ui_text_centered(r, py + 10, 1, gold, "SETTINGS (LEFT/RIGHT TO ADJUST)");

        char lines[9][48];
        const char *res_names[3] = {"640X360", "800X450", "960X540"};
        snprintf(lines[0], sizeof(lines[0]), "MOUSE SENSITIVITY : %.2f", g->settings.mouse_sensitivity);
        snprintf(lines[1], sizeof(lines[1]), "INVERT MOUSE Y    : %s", g->settings.invert_y ? "ON" : "OFF");
        snprintf(lines[2], sizeof(lines[2]), "SFX VOLUME        : %d%%", (int)(g->settings.audio_volume * 100.0f + 0.5f));
        snprintf(lines[3], sizeof(lines[3]), "BG MUSIC VOLUME   : %d%%", (int)(g->settings.music_volume * 100.0f + 0.5f));
        snprintf(lines[4], sizeof(lines[4]), "FIELD OF VIEW     : %d DEG", (int)(g->settings.fov_deg + 0.5f));
        snprintf(lines[5], sizeof(lines[5]), "INTERNAL RES      : %s", res_names[g->settings.res_preset]);
        snprintf(lines[6], sizeof(lines[6]), "SMOOTH TEXTURES   : %s", g->settings.smooth_textures ? "ON (GTA3)" : "OFF (RETRO)");
        snprintf(lines[7], sizeof(lines[7]), "SHOW FPS COUNTER  : %s", g->settings.show_fps ? "ON" : "OFF");
        snprintf(lines[8], sizeof(lines[8]), "BACK");

        for (int i = 0; i < 9; i++) {
            int iy = py + 28 + i * 18;
            if (g->menu_sel == i) ui_rect(r, px + 10, iy - 3, pw - 20, 14, fl_rgb(56, 62, 48));
            ui_text(r, px + 18, iy, 1, (g->menu_sel == i) ? hi : txt, lines[i]);
        }
    } else if (g->screen == SCREEN_VICTORY || g->screen == SCREEN_DEFEAT) {
        BattleResult res;
        game_build_result(g, &res);

        int pw = 270, ph = 166;
        int px = (W - pw) / 2, py = (H - ph) / 2;
        ui_rect(r, px, py, pw, ph, bg);
        bool win = (g->screen == SCREEN_VICTORY);
        ui_box_border(r, px, py, pw, ph, win ? fl_rgb(142, 206, 132) : fl_rgb(218, 86, 74));

        ui_text_centered(r, py + 10, sc, win ? fl_rgb(154, 224, 142) : fl_rgb(232, 92, 82),
                         win ? "VICTORY IN WARSAW" : "DEFEAT IN WARSAW");

        char line[64];
        int ly = py + 32;
        snprintf(line, sizeof(line), "BATTLE DURATION    : %dM %02dS", res.duration_seconds / 60, res.duration_seconds % 60);
        ui_text(r, px + 16, ly, 1, txt, line); ly += 13;
        snprintf(line, sizeof(line), "OBJECTIVES HELD    : %d / 3", res.objectives_captured);
        ui_text(r, px + 16, ly, 1, txt, line); ly += 13;
        snprintf(line, sizeof(line), "ATTACKER LOSSES    : %d  (ORG %d%%)", res.attacker_casualties, res.attacker_organisation_remaining);
        ui_text(r, px + 16, ly, 1, txt, line); ly += 13;
        snprintf(line, sizeof(line), "DEFENDER LOSSES    : %d  (ORG %d%%)", res.defender_casualties, res.defender_organisation_remaining);
        ui_text(r, px + 16, ly, 1, txt, line); ly += 13;
        int acc = (res.player_shots_fired > 0) ? (res.player_shots_hit * 100 / res.player_shots_fired) : 0;
        snprintf(line, sizeof(line), "YOUR PERFORMANCE   : %d KILLS  (%d%% ACC)", res.player_kills, acc);
        ui_text(r, px + 16, ly, 1, gold, line); ly += 14;
        snprintf(line, sizeof(line), "REPORT EXPORTED    : %s", g->result_exported ? g->cfg.result_path : "PENDING");
        ui_text(r, px + 16, ly, 1, dim, line);

        const char *opts[2] = {"RESTART BATTLE", "RETURN TO MAIN MENU"};
        for (int i = 0; i < 2; i++) {
            int iy = py + ph - 38 + i * 16;
            if (g->menu_sel == i) ui_rect(r, px + 40, iy - 3, pw - 80, 13, fl_rgb(56, 62, 48));
            ui_text_centered(r, iy, 1, (g->menu_sel == i) ? hi : txt, opts[i]);
        }
    }
}

void renderer_draw_frame(Renderer *r, const GameState *g) {
    /* Camera setup: live player camera or slow cinematic vista on main menu */
    float cam_x = g->player.x;
    float cam_y = g->player.y;
    float cam_z = g->player.eye_z + sinf(g->player.bob_phase) * 0.015f * g->player.bob_amp;
    float cam_yaw = g->player.yaw;
    float cam_pitch = g->player.pitch + g->player.recoil_pitch;
    if (g->player.cam_shake > 0.001f && g->screen == SCREEN_PLAYING) {
        cam_yaw   += sinf(g->battle_time * 74.0f) * g->player.cam_shake;
        cam_pitch += cosf(g->battle_time * 61.0f) * g->player.cam_shake * 0.75f;
    }

    if (g->screen == SCREEN_MAIN_MENU) {
        /* Cinematic vista looking north up the Warsaw boulevard toward Central Square */
        cam_x = 47.5f;
        cam_y = 75.0f;
        cam_z = 0.72f;
        cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.25f) * 0.22f;
        cam_pitch = 0.04f;
    }

    /* Adjustable horizontal FOV (60..105 deg) with exact aspect-preserving projection scale! */
    float half_fov_rad = fl_clampf(g->settings.fov_deg, 60.0f, 105.0f) * (FL_PI / 360.0f);
    float fov = tanf(half_fov_rad) * (g->player.aiming ? 0.72f : 1.0f);
    float dir_x = cosf(cam_yaw);
    float dir_y = sinf(cam_yaw);
    float plane_x = -dir_y * fov;
    float plane_y =  dir_x * fov;
    float inv_det = 1.0f / (plane_x * dir_y - dir_x * plane_y);

    int horizon_y = (int)((float)r->height * (0.5f + cam_pitch * 0.72f));
    float proj_scale = ((float)r->width * 0.45f) / fov;

    uint32_t sky_t, sky_h, fog_col;
    get_atmosphere(&g->cfg, &sky_t, &sky_h, &fog_col);

    /* Gather dynamic point lights (muzzle flash + active explosions) */
    DynLight dlights[8];
    int dlight_count = gather_dyn_lights(g, dlights, 8);

    /* 1. Skybox, floor & indoor ceilings */
    draw_sky_and_planes(r, g, cam_x, cam_y, cam_z, cam_yaw,
                        dir_x, dir_y, plane_x, plane_y, horizon_y, proj_scale, fog_col);

    /* 2. Multi-height buildings, windows, doorways, low cover (with AO & dynamic lights!) */
    draw_walls(r, g, cam_x, cam_y, cam_z, dir_x, dir_y, plane_x, plane_y,
               horizon_y, proj_scale, fog_col, dlights, dlight_count);

    /* 3. True 3D Low-Poly Environmental Props (GTA 3 / Blocky-Faceted 3D) */
    View3D v3d = {
        .w = r->width, .h = r->height, .fb = r->fb, .zbuf = r->zbuf,
        .cam_x = cam_x, .cam_y = cam_y, .cam_z = cam_z,
        .dir_x = dir_x, .dir_y = dir_y, .plane_x = plane_x, .plane_y = plane_y,
        .inv_det = inv_det, .horizon_y = horizon_y, .proj_scale = proj_scale,
        .fog_col = fog_col, .time = g->battle_time
    };

    for (int i = 0; i < g->map.prop_count; i++) {
        const MapProp *pr = &g->map.props[i];
        const MapCell *mc = map_at(&g->map, (int)pr->x, (int)pr->y);
        mesh3d_draw_prop(&v3d, pr, mc->light);
    }

    /* 4. True 3D Articulated WWII Soldiers (all active combatants + fallen casualties) */
    const NpcPool *np = &g->npcs;
    for (int i = 0; i < np->count; i++) {
        if (!np->active[i]) continue;

        SoldierPose pose = POSE_IDLE;
        if (np->state[i] == AI_DEAD) {
            pose = POSE_DEAD;
        } else if (np->flash_t[i] > 0.0f) {
            pose = POSE_FIRE;
        } else if (np->crouching[i]) {
            pose = POSE_CROUCH;
        } else {
            float spd2 = np->vx[i] * np->vx[i] + np->vy[i] * np->vy[i];
            if (spd2 > 0.12f) {
                pose = (((int)np->anim_t[i]) & 1) ? POSE_WALK_A : POSE_WALK_B;
            }
        }

        const MapCell *mc = map_at(&g->map, (int)np->x[i], (int)np->y[i]);
        uint32_t shade = (np->flash_t[i] > 0.0f) ? 256u : (uint32_t)fl_clampi(mc->light + 22, 130, 256);
        uint32_t tint  = (np->hurt_t[i] > 0.0f) ? fl_rgb(232, 48, 42) : 0u;
        bool is_friendly = (np->side[i] == (uint8_t)g->cfg.player_side) && (np->state[i] != AI_DEAD);

        mesh3d_draw_soldier(&v3d, np->x[i], np->y[i], np->yaw[i],
                            (Side)np->side[i], pose, np->anim_t[i],
                            shade, tint, is_friendly && g->screen == SCREEN_PLAYING,
                            np->weapon[i] == WEAP_SMG);
    }

    /* 4B. 3D Grenades & Volumetric Fireball Explosions */
    for (int i = 0; i < MAX_GRENADES; i++) {
        if (g->grenades[i].active) mesh3d_draw_grenade(&v3d, &g->grenades[i]);
    }
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        if (g->explosions[i].active) mesh3d_draw_explosion(&v3d, &g->explosions[i]);
    }

    /* 5. Tracers & Particles */
    draw_tracers_and_particles(r, g, cam_x, cam_y, cam_z, dir_x, dir_y, plane_x, plane_y,
                               inv_det, horizon_y, proj_scale, fog_col);

    /* 6. True 3D Weapon Viewmodel & HUD or Menus */
    const MapCell *pmc = map_at(&g->map, (int)g->player.x, (int)g->player.y);
    uint32_t vm_shade = (g->player.flash_t > 0.0f) ? 256u : (uint32_t)fl_clampi(pmc->light + 24, 150, 256);
    if (g->screen == SCREEN_PLAYING) {
        mesh3d_draw_viewmodel(&v3d, g, vm_shade);
        draw_hud(r, g);
    } else {
        if (g->screen == SCREEN_PAUSED) mesh3d_draw_viewmodel(&v3d, g, vm_shade);
        draw_menu_overlay(r, g);
    }
}

bool renderer_save_ppm(const Renderer *r, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%d %d\n255\n", r->width, r->height);
    uint8_t row[MAX_FB_W * 3];
    for (int y = 0; y < r->height; y++) {
        const uint32_t *src = &r->fb[y * r->width];
        for (int x = 0; x < r->width; x++) {
            uint32_t c = src[x];
            row[x * 3 + 0] = (uint8_t)((c >> 16) & 0xFFu);
            row[x * 3 + 1] = (uint8_t)((c >> 8)  & 0xFFu);
            row[x * 3 + 2] = (uint8_t)(c & 0xFFu);
        }
        fwrite(row, 1, (size_t)r->width * 3, f);
    }
    fclose(f);
    return true;
}
