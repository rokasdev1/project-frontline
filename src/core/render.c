#include "render.h"
#include "mesh3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_RAY_DIST 44.0f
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
    if (dist <= 11.0f) return lit;
    float f = (dist - 11.0f) * (1.0f / (MAX_RAY_DIST - 11.0f));
    if (f >= 1.0f) return fog_col;
    return fl_lerp_rgb(lit, fog_col, (uint32_t)(f * 256.0f));
}

/* ============================================================================
   2D UI DRAWING PRIMITIVES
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
    uint32_t a_byte = (alpha256 >= 255u) ? 255u : alpha256;
    uint32_t col_a  = (a_byte << 24) | (col & 0x00FFFFFFu);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &r->fb[yy * r->width];
        for (int xx = x0; xx < x1; xx++) {
            uint32_t dst = row[xx];
            if ((dst >> 24) == 0u) row[xx] = col_a;
            else                   row[xx] = fl_lerp_rgb(dst, col, alpha256);
        }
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

/* Zero-extra-framebuffer Paeth 3-shear in-place rotation for cinematic death fall roll! */
static void apply_camera_roll_inplace(Renderer *r, float angle_rad) {
    if (fabsf(angle_rad) < 0.004f) return;
    int W = r->width, H = r->height;
    float s_x = -tanf(angle_rad * 0.5f);
    float s_y = sinf(angle_rad);
    int cx = W / 2, cy = H / 2;
    uint32_t line[MAX_FB_W > MAX_FB_H ? MAX_FB_W : MAX_FB_H];

    /* Pass 1: horizontal shear */
    for (int y = 0; y < H; y++) {
        int sh = (int)((float)(y - cy) * s_x);
        uint32_t *row = &r->fb[y * W];
        for (int x = 0; x < W; x++) {
            int sx = fl_clampi(x - sh, 0, W - 1);
            line[x] = row[sx];
        }
        memcpy(row, line, (size_t)W * sizeof(uint32_t));
    }
    /* Pass 2: vertical shear */
    for (int x = 0; x < W; x++) {
        int sh = (int)((float)(x - cx) * s_y);
        for (int y = 0; y < H; y++) {
            int sy = fl_clampi(y - sh, 0, H - 1);
            line[y] = r->fb[sy * W + x];
        }
        for (int y = 0; y < H; y++) r->fb[y * W + x] = line[y];
    }
    /* Pass 3: horizontal shear */
    for (int y = 0; y < H; y++) {
        int sh = (int)((float)(y - cy) * s_x);
        uint32_t *row = &r->fb[y * W];
        for (int x = 0; x < W; x++) {
            int sx = fl_clampi(x - sh, 0, W - 1);
            line[x] = row[sx];
        }
        memcpy(row, line, (size_t)W * sizeof(uint32_t));
    }
}

/* ============================================================================
   1. SKYBOX, FLOOR & INDOOR CEILING PASS
   ============================================================================ */
static void get_atmosphere(const GameState *g, uint32_t *sky_top, uint32_t *sky_hor, uint32_t *fog_col) {
    const BattleConfig *cfg = &g->cfg;
    uint32_t st, sh, fc;
    if (g->map.id == MAP_SUNSCORCH) {
        st = fl_rgb(44, 118, 198); sh = fl_rgb(232, 212, 164); fc = fl_rgb(208, 186, 144);
    } else if (g->map.id == MAP_ARDENNES) {
        st = fl_rgb(76, 102, 124); sh = fl_rgb(168, 178, 168); fc = fl_rgb(138, 148, 138);
    } else if (g->map.id == MAP_METROPOLIS) {
        /* Golden-Hour Kaunas Laisves Aleja Sky! */
        st = fl_rgb(48, 86, 142); sh = fl_rgb(228, 196, 154); fc = fl_rgb(176, 162, 142);
    } else if (cfg->time_of_day == TIME_DAWN) {
        st = fl_rgb(76, 86, 108); sh = fl_rgb(184, 152, 128); fc = fl_rgb(156, 138, 124);
    } else if (cfg->time_of_day == TIME_DUSK) {
        st = fl_rgb(54, 58, 76); sh = fl_rgb(162, 114, 88); fc = fl_rgb(124, 98, 84);
    } else {
        st = fl_rgb(86, 118, 152); sh = fl_rgb(192, 184, 162); fc = fl_rgb(162, 156, 142);
    }

    /* #6 Live Weather & Burning Night Cycle (Thunderstorm + Lightning + Burning Night!) */
    if (g->rain_intensity > 0.02f) {
        uint32_t a = (uint32_t)(g->rain_intensity * 210.0f);
        st = fl_lerp_rgb(st, fl_rgb(38, 44, 54), a);
        sh = fl_lerp_rgb(sh, fl_rgb(92, 98, 106), a);
        fc = fl_lerp_rgb(fc, fl_rgb(76, 82, 90), a);
    }
    if (g->night_factor > 0.02f) {
        uint32_t a = (uint32_t)(g->night_factor * 242.0f);
        st = fl_lerp_rgb(st, fl_rgb(10, 14, 28), a);
        sh = fl_lerp_rgb(sh, fl_rgb(56, 30, 22), a); /* Warm burning-city horizon glow! */
        fc = fl_lerp_rgb(fc, fl_rgb(24, 20, 22), a);
    }
    if (g->lightning_t > 0.02f) {
        uint32_t la = (uint32_t)(fl_clampf(g->lightning_t, 0.0f, 1.0f) * 210.0f);
        st = fl_lerp_rgb(st, fl_rgb(236, 244, 255), la);
        sh = fl_lerp_rgb(sh, fl_rgb(242, 248, 255), la);
    }
    *sky_top = st; *sky_hor = sh; *fog_col = fc;
}

static void draw_sky_and_planes(Renderer *r, const GameState *g,
                                float cam_x, float cam_y, float cam_z, float cam_yaw,
                                float dir_x, float dir_y, float plane_x, float plane_y,
                                int horizon_y, float proj_scale, uint32_t fog_col) {
    int W = r->width, H = r->height;
    uint32_t sky_top, sky_hor, dummy;
    get_atmosphere(g, &sky_top, &sky_hor, &dummy);

    memset(r->zbuf, 0xFF, (size_t)(W * H) * sizeof(uint16_t));

    int roof_h_col[MAX_FB_W];
    float cloud_col[MAX_FB_W];
    float yaw_norm = cam_yaw * (1.0f / FL_TAU);
    float inv_w = 1.0f / (float)W;
    float sun_rel = fl_wrap_angle(-0.95f - cam_yaw);
    int sun_sx = (int)((float)W * (0.5f + sun_rel * 0.65f));
    int sun_sy = horizon_y - (int)((float)H * 0.24f);
    uint32_t skyline_col = fl_lerp_rgb(fl_rgb(78, 84, 92), fog_col, 138);
    if (g->map.id == MAP_ARDENNES) {
        skyline_col = fl_lerp_rgb(fl_rgb(36, 56, 42), fog_col, 118);
        for (int x = 0; x < W; x++) {
            float u = yaw_norm + ((float)x * inv_w) * 0.25f;
            float ridge = 14.0f + 9.0f * sinf(u * 26.0f) + 6.0f * cosf(u * 54.0f);
            float pines = 3.5f * fabsf(sinf(u * 380.0f));
            roof_h_col[x] = (int)(ridge + pines);
            cloud_col[x]  = sinf(u * 38.0f) * cosf(u * 17.0f) + 0.35f * sinf(u * 71.0f);
        }
    } else if (g->map.id == MAP_SUNSCORCH) {
        skyline_col = fl_lerp_rgb(fl_rgb(148, 96, 64), fog_col, 108);
        for (int x = 0; x < W; x++) {
            float u = yaw_norm + ((float)x * inv_w) * 0.25f;
            float mesa = 8.0f + 11.0f * fl_clampf(sinf(u * 30.0f) * 1.8f, 0.0f, 1.0f)
                              + 7.0f  * fl_clampf(cosf(u * 66.0f) * 1.9f, 0.0f, 1.0f);
            roof_h_col[x] = (int)mesa;
            cloud_col[x]  = sinf(u * 28.0f) * cosf(u * 13.0f);
        }
    } else {
        for (int x = 0; x < W; x++) {
            float u = yaw_norm + ((float)x * inv_w) * 0.25f;
            int rh = (int)(9.0f + 8.0f * sinf(floorf(u * 42.0f) * 2.3f) + 5.0f * cosf(floorf(u * 96.0f) * 1.7f));
            if (((int)floorf(u * 64.0f) & 15) == 7) rh += 11;
            roof_h_col[x] = rh;
            cloud_col[x]  = sinf(u * 38.0f) * cosf(u * 17.0f) + 0.35f * sinf(u * 71.0f);
        }
    }
    uint32_t cloud_col_rgb = fl_rgb(224, 218, 206);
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

    float ray_lx = dir_x - plane_x;
    float ray_ly = dir_y - plane_y;
    float ray_rx = dir_x + plane_x;
    float ray_ry = dir_y + plane_y;

    /* Ground floor plane (z = 0) */
    int y_start = fl_clampi(horizon_y + 1, 0, H);
    for (int y = y_start; y < H; y++) {
        int p = y - horizon_y;
        float row_dist = (cam_z * proj_scale) / (float)p;
        if (row_dist > MAX_RAY_DIST) continue;

        uint32_t fog_t = 0;
        if (row_dist > 11.0f) {
            float ff = (row_dist - 11.0f) * (256.0f / (MAX_RAY_DIST - 11.0f));
            fog_t = (ff >= 256.0f) ? 256u : (uint32_t)ff;
        }

        int32_t step_x = (int32_t)(row_dist * (ray_rx - ray_lx) * inv_w * 65536.0f);
        int32_t step_y = (int32_t)(row_dist * (ray_ry - ray_ly) * inv_w * 65536.0f);
        int32_t fx = (int32_t)((cam_x + row_dist * ray_lx) * 65536.0f);
        int32_t fy = (int32_t)((cam_y + row_dist * ray_ly) * 65536.0f);

        uint16_t zq = encode_z(row_dist);
        uint32_t *row = &r->fb[y * W];
        uint16_t *zrow = &r->zbuf[y * W];
        bool smooth = g->settings.smooth_textures && (row_dist < 16.5f);

        int water_shift = (int)(g->battle_time * 14.0f) & TEX_MASK;
        for (int x = 0; x < W; x++) {
            int cx = fx >> 16;
            int cy = fy >> 16;
            int tx = (fx >> 9) & TEX_MASK;
            int ty = (fy >> 9) & TEX_MASK;

            uint32_t col;
            uint32_t light = 220;
            if ((unsigned)cx < (unsigned)g->map.width && (unsigned)cy < (unsigned)g->map.height) {
                const MapCell *mc = &g->map.cells[cy * MAP_W + cx];
                if (mc->flags & CELL_FLAG_WATER) {
                    int wtx = (tx + water_shift) & TEX_MASK;
                    int wty = (ty + (water_shift >> 1)) & TEX_MASK;
                    col = g->assets.textures[mc->floor_tex][wty * TEX_SIZE + wtx];
                    light = 248;
                } else if (smooth) {
                    col = sample_tex_bilinear(g->assets.textures[mc->floor_tex],
                                              (fx & 0xFFFF) << 7, (fy & 0xFFFF) << 7);
                    light = mc->light;
                } else {
                    col = g->assets.textures[mc->floor_tex][ty * TEX_SIZE + tx];
                    light = mc->light;
                }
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
            if ((unsigned)cx < (unsigned)g->map.width && (unsigned)cy < (unsigned)g->map.height) {
                uint8_t sc_trk = g->map.cells[cy * MAP_W + cx].scorch;
                if (sc_trk > 0) light = (light * (uint32_t)(256 - (sc_trk >> 1))) >> 8;
            }
            if (g->night_factor > 0.02f) {
                uint32_t nm = (uint32_t)(256.0f - g->night_factor * 158.0f + g->lightning_t * 140.0f);
                if (nm > 256u) nm = 256u;
                light = (light * nm) >> 8;
            }
            uint32_t lit = fl_shade(col, light);
            row[x] = fog_t ? fl_lerp_rgb(lit, fog_col, fog_t) : lit;
            zrow[x] = zq;
            fx += step_x;
            fy += step_y;
        }
    }

    /* Indoor ceiling pass */
    float ceil_dz = 1.65f - cam_z;
    if (ceil_dz > 0.05f) {
        int y_end = fl_clampi(horizon_y, 0, H);
        const uint32_t *ceil_tex = g->assets.textures[TEX_PLASTER_CEIL];
        for (int y = 0; y < y_end; y++) {
            int p = horizon_y - y;
            float row_dist = (ceil_dz * proj_scale) / (float)p;
            if (row_dist > 24.0f) continue;

            uint32_t fog_t = 0;
            if (row_dist > 11.0f) {
                float ff = (row_dist - 11.0f) * (256.0f / (MAX_RAY_DIST - 11.0f));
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
                        uint32_t lit = fl_shade(ceil_tex[ty * TEX_SIZE + tx], 156);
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
   2. MULTI-HEIGHT & MULTI-ELEVATION Z-BUFFERED DDA WALL & PLATFORM PASS
   ============================================================================ */
typedef struct {
    float x, y;
    float r2;
    float inv_r2;
    float intensity;
} DynLight;

static int gather_dyn_lights(const GameState *g, DynLight *out, int max_n) {
    int n = 0;
    for (int i = 0; i < g->dyn_light_count && n < max_n; i++) {
        const DynamicLight *dl = &g->dyn_lights[i];
        float r2 = dl->radius * dl->radius;
        if (r2 < 0.25f) continue;
        out[n++] = (DynLight){dl->x, dl->y, r2, 1.0f / r2, dl->intensity * 155.0f};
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
    bool smooth = g->settings.smooth_textures && (dist < 20.0f);

    uint32_t fog_t = 0;
    if (dist > 11.0f) {
        float ff = (dist - 11.0f) * (256.0f / (MAX_RAY_DIST - 11.0f));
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
            uint32_t s = shade;
            if (world_z < z_lo + 0.28f) s = (s * (uint32_t)(176 + (int)((world_z - z_lo) * 285.0f))) >> 8;
            else if (world_z > z_hi - 0.10f && z_hi > 0.85f) s = (s < 236u) ? s + 20u : 256u;
            uint32_t lit = fl_shade(col, s);
            if (warm_boost) lit = add_warm_light(lit, warm_boost);
            r->fb[idx] = fog_t ? fl_lerp_rgb(lit, fog_col, fog_t) : lit;
            r->zbuf[idx] = zq;
        }
        world_z -= dz_per_px;
    }
}

/* Perspective-correct textured horizontal top cap for walkable elevated platforms, ramps & bridges! */
static void draw_elevated_cap(Renderer *r, const GameState *g, int x, int horizon_y, float proj_scale,
                              float cam_x, float cam_y, float cam_z, float rdx, float rdy,
                              float d_near, float d_far, float cap_z,
                              uint8_t tex_id, uint32_t light, uint32_t warm_boost, uint32_t fog_col) {
    if (cam_z <= cap_z + 0.015f) return;
    int W = r->width, H = r->height;
    float dz = cam_z - cap_z;
    int y_far  = horizon_y + (int)(dz * proj_scale / d_far);
    int y_near = horizon_y + (int)(dz * proj_scale / d_near);
    int cy0 = fl_clampi(y_far, 0, H - 1);
    int cy1 = fl_clampi(y_near, 0, H - 1);
    if (cy0 > cy1) return;

    const uint32_t *tex = g->assets.textures[tex_id];
    for (int y = cy0; y <= cy1; y++) {
        int p = y - horizon_y;
        if (p <= 0) continue;
        float dist = (dz * proj_scale) / (float)p;
        if (dist > MAX_RAY_DIST) continue;
        uint16_t zq = encode_z(dist);
        int idx = y * W + x;
        if (zq < r->zbuf[idx]) {
            float wx = cam_x + rdx * dist;
            float wy = cam_y + rdy * dist;
            int tx = ((int)(wx * (float)TEX_SIZE)) & TEX_MASK;
            int ty = ((int)(wy * (float)TEX_SIZE)) & TEX_MASK;
            uint32_t col = tex[ty * TEX_SIZE + tx];
            uint32_t lit = apply_fog_shade(col, light, dist, fog_col);
            if (warm_boost) lit = add_warm_light(lit, warm_boost);
            r->fb[idx] = lit;
            r->zbuf[idx] = zq;
        }
    }
}

static void draw_walls(Renderer *r, const GameState *g,
                       float cam_x, float cam_y, float cam_z,
                       float dir_x, float dir_y, float plane_x, float plane_y,
                       int horizon_y, float proj_scale, uint32_t fog_col,
                       const DynLight *dlights, int dlight_count) {
    int W = r->width, H = r->height;
    int start_mx = (int)floorf(cam_x);
    int start_my = (int)floorf(cam_y);
    const MapCell *start_mc = map_at(&g->map, start_mx, start_my);
    float start_fh = map_floor_height(start_mc);

    for (int x = 0; x < W; x++) {
        float cam_u = 2.0f * (float)x / (float)W - 1.0f;
        float rdx = dir_x + plane_x * cam_u;
        float rdy = dir_y + plane_y * cam_u;

        int mx = start_mx;
        int my = start_my;
        float ddx = (fabsf(rdx) < 1e-7f) ? 1e30f : fabsf(1.0f / rdx);
        float ddy = (fabsf(rdy) < 1e-7f) ? 1e30f : fabsf(1.0f / rdy);

        int stepx, stepy;
        float sdx, sdy;
        if (rdx < 0.0f) { stepx = -1; sdx = (cam_x - (float)mx) * ddx; }
        else            { stepx =  1; sdx = ((float)mx + 1.0f - cam_x) * ddx; }
        if (rdy < 0.0f) { stepy = -1; sdy = (cam_y - (float)my) * ddy; }
        else            { stepy =  1; sdy = ((float)my + 1.0f - cam_y) * ddy; }

        /* If camera is standing on an elevated platform/bridge, paint our own tile's deck! */
        if (start_fh > 0.01f) {
            float first_exit = (sdx < sdy) ? sdx : sdy;
            if (first_exit > 0.08f) {
                draw_elevated_cap(r, g, x, horizon_y, proj_scale, cam_x, cam_y, cam_z, rdx, rdy,
                                  0.08f, fminf(first_exit, MAX_RAY_DIST), start_fh,
                                  start_mc->floor_tex, start_mc->light, 0, fog_col);
            }
        }

        int highest_solid_top = H;
        float prev_fh = start_fh;

        for (int step = 0; step < 64; step++) {
            int side;
            float dist;
            if (sdx < sdy) { dist = sdx; sdx += ddx; mx += stepx; side = 0; }
            else           { dist = sdy; sdy += ddy; my += stepy; side = 1; }

            if (dist > MAX_RAY_DIST) break;
            if (!map_in_world(&g->map, mx, my)) break;

            const MapCell *mc = &g->map.cells[my * MAP_W + mx];
            float fh = map_floor_height(mc);

            if (mc->kind == CELL_OPEN && fh <= 0.001f) {
                prev_fh = 0.0f;
                continue;
            }

            if (dist < 0.08f) dist = 0.08f;
            float wall_x = (side == 0) ? (cam_y + dist * rdy) : (cam_x + dist * rdx);
            wall_x -= floorf(wall_x);

            uint32_t shade = (side == 1) ? 190 : 256;
            if (mc->flags & CELL_FLAG_INDOOR) shade = (shade * 192) >> 8;
            if (g->night_factor > 0.02f) {
                uint32_t nm = (uint32_t)(256.0f - g->night_factor * 165.0f + g->lightning_t * 155.0f);
                if (nm > 256u) nm = 256u;
                shade = (shade * nm) >> 8;
            }

            if (mc->kind == CELL_PILLAR) {
                float flt = sinf(wall_x * FL_TAU * 3.0f);
                if (flt > 0.25f) shade = (uint32_t)fl_clampi((int)shade + 24, 0, 256);
                else if (flt < -0.25f) shade = (uint32_t)fl_clampi((int)shade - 32, 60, 256);
            }

            float h = map_cell_height(mc);
            if (mc->flags & CELL_FLAG_DAMAGED) {
                float notch = sinf((float)mx * 3.1f + (float)my * 1.9f + wall_x * 5.0f) * 0.28f;
                if (h > 1.2f) h += notch;
            }
            uint16_t zq = encode_z(dist);

            uint32_t warm_boost = (side == 0 && !(mc->flags & CELL_FLAG_INDOOR)) ? 10u : 0u;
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
                if (acc > 1.0f) warm_boost += (uint32_t)(acc > 190.0f ? 190.0f : acc);
            }

            /* Render walkable elevated platform riser + perspective-correct top deck! (#10) */
            if (fh > 0.001f && mc->kind != CELL_SOLID && mc->kind != CELL_PILLAR) {
                if (fh > prev_fh + 0.005f) {
                    draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                                   prev_fh, fh, wall_x, mc->wall_tex, mc->wall_tex, shade, warm_boost, fog_col);
                }
                float exit_d = (sdx < sdy) ? sdx : sdy;
                if (exit_d > MAX_RAY_DIST) exit_d = MAX_RAY_DIST;
                draw_elevated_cap(r, g, x, horizon_y, proj_scale, cam_x, cam_y, cam_z, rdx, rdy,
                                  dist, exit_d, fh, mc->floor_tex, mc->light, warm_boost, fog_col);
            }

            if (mc->kind == CELL_SOLID || mc->kind == CELL_PILLAR) {
                draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                               0.0f, h, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                int y_top = horizon_y - (int)((h - cam_z) * proj_scale / dist);
                if (mc->kind == CELL_SOLID && y_top < highest_solid_top) {
                    highest_solid_top = y_top;
                    if (highest_solid_top <= 0) break;
                }
            } else if (mc->kind == CELL_DOORWAY) {
                if (h > fh + 0.82f) {
                    draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                                   fh + 0.82f, h, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                }
            } else if (mc->kind == CELL_WINDOW) {
                if (wall_x < 0.14f || wall_x > 0.86f) {
                    draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                                   0.0f, h, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                } else {
                    draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                                   0.0f, fh + 0.34f, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                    draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                                   fh + 0.78f, h, wall_x, mc->wall_tex, mc->upper_tex, shade, warm_boost, fog_col);
                }
            } else if (mc->kind == CELL_LOW_COVER) {
                float cov_top = fh + h;
                draw_wall_span(r, g, x, horizon_y, proj_scale, cam_z, dist, zq,
                               fh, cov_top, wall_x, mc->wall_tex, mc->wall_tex, shade, warm_boost, fog_col);
                if (cam_z > cov_top + 0.02f) {
                    float exit_d = (sdx < sdy) ? sdx : sdy;
                    if (exit_d > MAX_RAY_DIST) exit_d = MAX_RAY_DIST;
                    draw_elevated_cap(r, g, x, horizon_y, proj_scale, cam_x, cam_y, cam_z, rdx, rdy,
                                      dist, exit_d, cov_top, mc->wall_tex, 232, warm_boost, fog_col);
                }
            }
            prev_fh = fh;
        }
    }
}

/* Glowing Translucent 3D Battle Royale Crimson Storm Wall! (1 quadratic intersection per screen column!) */
static void draw_storm_wall(Renderer *r, const GameState *g,
                            float cam_x, float cam_y, float cam_z,
                            float dir_x, float dir_y, float plane_x, float plane_y,
                            int horizon_y, float proj_scale) {
    if (g->cfg.mode != MODE_BATTLE_ROYALE) return;
    int W = r->width, H = r->height;
    float ocx = cam_x - g->storm_cx;
    float ocy = cam_y - g->storm_cy;
    float c = ocx * ocx + ocy * ocy - g->storm_r * g->storm_r;
    uint32_t storm_col = fl_rgb(224, 34, 68);
    uint32_t storm_hi  = fl_rgb(255, 114, 148);

    for (int x = 0; x < W; x++) {
        float cam_u = 2.0f * (float)x / (float)W - 1.0f;
        float rdx = dir_x + plane_x * cam_u;
        float rdy = dir_y + plane_y * cam_u;
        float a = rdx * rdx + rdy * rdy;
        float b = 2.0f * (ocx * rdx + ocy * rdy);
        float disc = b * b - 4.0f * a * c;
        if (disc < 0.0f) continue;

        float sq = sqrtf(disc);
        float t1 = (-b - sq) / (2.0f * a);
        float t2 = (-b + sq) / (2.0f * a);
        float t = (t1 > 0.25f) ? t1 : t2;
        if (t <= 0.25f || t > MAX_RAY_DIST) continue;

        /* Perpendicular depth matches our Z-buffer convention! */
        float inv_len = 1.0f / sqrtf(a);
        float perp_t = t / sqrtf(1.0f + cam_u * cam_u * (plane_x * plane_x + plane_y * plane_y));
        (void)inv_len;
        uint16_t zq = encode_z(perp_t);

        int y_bot = horizon_y - (int)((0.0f - cam_z) * proj_scale / perp_t);
        int y_top = horizon_y - (int)((7.5f - cam_z) * proj_scale / perp_t);
        int cy0 = fl_clampi(y_top, 0, H - 1);
        int cy1 = fl_clampi(y_bot, 0, H - 1);
        float shimmer = 0.5f + 0.5f * sinf((float)x * 0.14f + g->battle_time * 5.0f);
        uint32_t col = fl_lerp_rgb(storm_col, storm_hi, (uint32_t)(shimmer * 96.0f));
        uint32_t alpha = (uint32_t)(72 + shimmer * 38.0f);

        for (int y = cy0; y <= cy1; y++) {
            int idx = y * W + x;
            if (zq < r->zbuf[idx]) {
                r->fb[idx] = fl_lerp_rgb(r->fb[idx], col, alpha);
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
            if (zq < r->zbuf[py * W + px]) r->fb[py * W + px] = tr->color;
        }
    }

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
                    if (pt->kind == PARTICLE_SMOKE) r->fb[yy * W + xx] = fl_lerp_rgb(r->fb[yy * W + xx], col, 96);
                    else r->fb[yy * W + xx] = col;
                }
            }
        }
    }
}

/* ============================================================================
   5. TACTICAL MINIMAP & ZERO-CLUTTER MILITARY HUD
   ============================================================================ */
static void draw_minimap(Renderer *r, const GameState *g) {
    int size = (r->width >= 480) ? 90 : 64;
    int ox = r->width - size - 6;
    int oy = 24;
    int mw = g->map.width, mh = g->map.height;
    ui_rect_alpha(r, ox - 2, oy - 2, size + 4, size + 4, fl_rgb(16, 18, 16), 210);
    ui_box_border(r, ox - 2, oy - 2, size + 4, size + 4, fl_rgb(132, 126, 102));

    for (int py = 0; py < size; py++) {
        int my = (py * mh) / size;
        for (int px = 0; px < size; px++) {
            int mx = (px * mw) / size;
            const MapCell *mc = &g->map.cells[my * MAP_W + mx];
            uint32_t col;
            if (mc->flags & CELL_FLAG_WATER) col = fl_rgb(38, 108, 148);
            else if (mc->kind == CELL_SOLID || mc->kind == CELL_WINDOW) col = fl_rgb(66, 62, 56);
            else if (mc->kind == CELL_LOW_COVER) col = fl_rgb(122, 110, 84);
            else if (mc->floor_h_q > 0) col = fl_rgb(88, 92, 74);
            else if (mc->flags & CELL_FLAG_INDOOR) col = fl_rgb(44, 42, 38);
            else col = (g->map.id == MAP_SUNSCORCH) ? fl_rgb(68, 56, 36) :
                       ((g->map.id == MAP_ARDENNES) ? fl_rgb(26, 38, 26) : fl_rgb(28, 30, 28));

            if (g->cfg.mode == MODE_BATTLE_ROYALE) {
                float dx = (float)mx - g->storm_cx, dy = (float)my - g->storm_cy;
                float d = sqrtf(dx * dx + dy * dy);
                if (fabsf(d - g->storm_r) < 2.2f) col = fl_rgb(255, 68, 92);
                else if (d > g->storm_r) col = fl_lerp_rgb(col, fl_rgb(156, 20, 44), 115);
            }
            r->fb[(oy + py) * r->width + (ox + px)] = col;
        }
    }

    /* Unopened Golden Loot Chests on minimap */
    for (int i = 0; i < MAX_CRATES; i++) {
        if (!g->crates[i].active || g->crates[i].opened) continue;
        int mx = ox + (int)(g->crates[i].x * (float)size / (float)mw);
        int my = oy + (int)(g->crates[i].y * (float)size / (float)mh);
        if (mx > ox && mx < ox + size - 1 && my > oy && my < oy + size - 1) {
            r->fb[my * r->width + mx] = fl_rgb(255, 214, 62);
        }
    }

    /* Bright Cyan Motorized Scout Jeeps on minimap! */
    for (int i = 0; i < g->vehicle_count; i++) {
        if (!g->vehicles[i].active) continue;
        int mx = ox + (int)(g->vehicles[i].x * (float)size / (float)mw);
        int my = oy + (int)(g->vehicles[i].y * (float)size / (float)mh);
        if (mx > ox + 1 && mx < ox + size - 2 && my > oy + 1 && my < oy + size - 2) {
            ui_rect(r, mx - 1, my - 1, 3, 3, fl_rgb(76, 224, 255));
        }
    }

    /* Objectives */
    if (g->cfg.mode == MODE_CONQUEST) {
        for (int i = 0; i < g->map.obj_count; i++) {
            int mx = ox + (int)(g->map.objectives[i].x * (float)size / (float)mw);
            int my = oy + (int)(g->map.objectives[i].y * (float)size / (float)mh);
            uint32_t oc = (g->map.objectives[i].owner == g->cfg.player_side)
                              ? fl_rgb(142, 212, 134) : fl_rgb(224, 96, 82);
            ui_rect(r, mx - 2, my - 2, 5, 5, oc);
        }
    }

    /* Deployable Medkits (green) & Ammo Boxes (gold) on minimap */
    for (int i = 0; i < MAX_GADGETS; i++) {
        if (!g->gadgets[i].active) continue;
        int mx = ox + (int)(g->gadgets[i].x * (float)size / (float)mw);
        int my = oy + (int)(g->gadgets[i].y * (float)size / (float)mh);
        if (mx > ox && mx < ox + size - 1 && my > oy && my < oy + size - 1) {
            ui_rect(r, mx - 1, my - 1, 3, 3, (g->gadgets[i].kind == 0) ? fl_rgb(86, 246, 128) : fl_rgb(248, 212, 76));
        }
    }

    /* NPCs (Spotted Enemies pulse bright 3x3 red!) */
    for (int i = 0; i < g->npcs.count; i++) {
        if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
        int mx = ox + (int)(g->npcs.x[i] * (float)size / (float)mw);
        int my = oy + (int)(g->npcs.y[i] * (float)size / (float)mh);
        if (mx < ox || mx >= ox + size || my < oy || my >= oy + size) continue;
        bool friendly = (g->cfg.mode != MODE_BATTLE_ROYALE) && (g->npcs.side[i] == (uint8_t)g->cfg.player_side);
        if (!friendly && g->npcs.spotted_t[i] > 0.0f && mx > ox && mx < ox + size - 1 && my > oy && my < oy + size - 1) {
            ui_rect(r, mx - 1, my - 1, 3, 3, fl_rgb(255, 62, 52));
        } else {
            r->fb[my * r->width + mx] = friendly ? fl_rgb(134, 206, 134) : fl_rgb(226, 86, 76);
        }
    }

    int px = ox + (int)(g->player.x * (float)size / (float)mw);
    int py = oy + (int)(g->player.y * (float)size / (float)mh);
    ui_rect(r, px - 1, py - 1, 3, 3, fl_rgb(252, 232, 124));
    int lx = px + (int)(cosf(g->player.yaw) * 4.5f);
    int ly = py + (int)(sinf(g->player.yaw) * 4.5f);
    if (lx >= ox && lx < ox + size && ly >= oy && ly < oy + size) {
        r->fb[ly * r->width + lx] = fl_rgb(255, 255, 220);
    }
}

/* ============================================================================
   AUTHENTIC DOOM-STYLE CHISELED BRUSHED-STEEL HUD & LIVE WWII SOLDIER PORTRAIT
   ============================================================================ */
static void ui_doom_plate(Renderer *r, const GameState *g, int x, int y, int w, int h) {
    int x0 = fl_clampi(x, 0, r->width), y0 = fl_clampi(y, 0, r->height);
    int x1 = fl_clampi(x + w, 0, r->width), y1 = fl_clampi(y + h, 0, r->height);
    const uint32_t *tex = g->assets.textures[TEX_HUD_METAL];
    for (int py = y0; py < y1; py++) {
        uint32_t *row = &r->fb[py * r->width];
        int ty = ((py - y) & 127) * TEX_SIZE;
        for (int px = x0; px < x1; px++) {
            row[px] = tex[ty + ((px - x) & 127)];
        }
    }
    /* Crisp 3D chiseled steel bevels (bright top/left, deep recessed bottom/right!) */
    uint32_t hi  = fl_rgb(174, 178, 170);
    uint32_t hi2 = fl_rgb(130, 134, 128);
    uint32_t dk  = fl_rgb(24, 26, 24);
    uint32_t dk2 = fl_rgb(44, 46, 44);
    ui_rect(r, x, y, w, 2, hi);
    ui_rect(r, x, y, 2, h, hi);
    ui_rect(r, x + 2, y + 2, w - 4, 1, hi2);
    ui_rect(r, x, y + h - 2, w, 2, dk);
    ui_rect(r, x + w - 2, y, 2, h, dk);
    ui_rect(r, x + 2, y + h - 3, w - 4, 1, dk2);
    /* Corner rivets */
    if (w >= 28 && h >= 16) {
        ui_rect(r, x + 4, y + 4, 2, 2, dk); ui_rect(r, x + 4, y + 4, 1, 1, hi);
        ui_rect(r, x + w - 6, y + 4, 2, 2, dk); ui_rect(r, x + w - 6, y + 4, 1, 1, hi);
        ui_rect(r, x + 4, y + h - 6, 2, 2, dk); ui_rect(r, x + 4, y + h - 6, 1, 1, hi);
        ui_rect(r, x + w - 6, y + h - 6, 2, 2, dk); ui_rect(r, x + w - 6, y + h - 6, 1, 1, hi);
    }
}

static void ui_doom_inset(Renderer *r, int x, int y, int w, int h) {
    ui_rect(r, x, y, w, h, fl_rgb(30, 32, 30));
    ui_rect(r, x, y, w, 1, fl_rgb(14, 16, 14));
    ui_rect(r, x, y, 1, h, fl_rgb(14, 16, 14));
    ui_rect(r, x, y + h - 1, w, 1, fl_rgb(122, 126, 118));
    ui_rect(r, x + w - 1, y, 1, h, fl_rgb(122, 126, 118));
}

static void ui_doom_big_num(Renderer *r, int x, int y, int sc, uint32_t col, const char *txt) {
    /* Bold classic DOOM chiseled numeral with 2px black drop shadow + bright inner sheen */
    ui_text(r, x + 2, y + 2, sc, fl_rgb(12, 10, 10), txt);
    ui_text(r, x + 1, y + 1, sc, fl_rgb(24, 14, 14), txt);
    ui_text(r, x,     y,     sc, col, txt);
}

static void ui_doom_portrait(Renderer *r, const GameState *g, int x, int y, int sz) {
    const Player *pl = &g->player;
    TexId fid = TEX_FACE_OK;
    if (pl->hp < 50.0f || pl->hurt_flash > 0.08f) fid = TEX_FACE_HURT;
    else if (pl->kill_marker_t > 0.0f || pl->loot_anim_t > 0.0f) fid = TEX_FACE_GRIN;
    bool flip_x = (((int)(g->battle_time * 0.45f)) % 5) == 2;
    ui_doom_inset(r, x - 2, y - 2, sz + 4, sz + 4);
    const uint32_t *tex = g->assets.textures[fid];
    for (int py = 0; py < sz; py++) {
        int dy = y + py;
        if (dy < 0 || dy >= r->height) continue;
        int ty = (py * TEX_SIZE) / sz;
        uint32_t *row = &r->fb[dy * r->width];
        for (int px = 0; px < sz; px++) {
            int dx = x + px;
            if (dx < 0 || dx >= r->width) continue;
            int tx = (px * TEX_SIZE) / sz;
            if (flip_x) tx = (TEX_SIZE - 1) - tx;
            row[dx] = tex[ty * TEX_SIZE + tx];
        }
    }
}

static void draw_hud(Renderer *r, const GameState *g) {
    int W = r->width, H = r->height;
    const Player *pl = &g->player;
    int sc = (W >= 560) ? 2 : 1;

    uint32_t bg_col   = fl_rgb(20, 22, 18);
    uint32_t bdr_col  = fl_rgb(134, 126, 102);
    uint32_t txt_col  = fl_rgb(224, 218, 196);
    uint32_t gold_col = fl_rgb(232, 200, 108);
    uint32_t fr_col   = fl_rgb(138, 198, 128);
    uint32_t en_col   = fl_rgb(226, 82, 74);

    if (pl->suppression > 0.08f) {
        uint32_t sa = (uint32_t)(pl->suppression * 125.0f);
        ui_rect_alpha(r, 0, 0, W, 14, fl_rgb(12, 12, 14), sa);
        ui_rect_alpha(r, 0, H - 14, W, 14, fl_rgb(12, 12, 14), sa);
        ui_rect_alpha(r, 0, 0, 14, H, fl_rgb(12, 12, 14), sa);
        ui_rect_alpha(r, W - 14, 0, 14, H, fl_rgb(12, 12, 14), sa);
    }

    if (pl->hurt_flash > 0.0f) {
        uint32_t a = (uint32_t)(fl_clampf(pl->hurt_flash, 0.0f, 0.6f) * 200.0f);
        ui_rect_alpha(r, 0, 0, W, 6, fl_rgb(168, 22, 18), a);
        ui_rect_alpha(r, 0, H - 6, W, 6, fl_rgb(168, 22, 18), a);
        ui_rect_alpha(r, 0, 0, 6, H, fl_rgb(168, 22, 18), a);
        ui_rect_alpha(r, W - 6, 0, 6, H, fl_rgb(168, 22, 18), a);

        if (pl->alive) {
            float rel = fl_wrap_angle(pl->hurt_dir - pl->yaw);
            int cx = W / 2, cy = H / 2;
            int ix = cx + (int)(sinf(rel) * 38.0f);
            int iy = cy - (int)(cosf(rel) * 38.0f);
            ui_rect(r, ix - 4, iy - 4, 9, 9, fl_rgb(242, 46, 38));
        }
    }

    /* Crosshair & Proximity Loot Chest Prompt */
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
        if (pl->kill_popup_t > 0.0f) ui_text_centered(r, cy + 16, 1, fl_rgb(255, 198, 92), pl->kill_popup);
        if (pl->score_popup_t > 0.0f) ui_text_centered(r, cy + 28, 1, fl_rgb(168, 232, 152), pl->score_popup);

        /* Aimable Precision Grenade Throw Power Gauge (HOLD G -> RELEASE!) */
        if (pl->grenade_cooking) {
            int gw = 152, gh = 20;
            int gx = cx - gw / 2, gy = cy + 22;
            ui_rect_alpha(r, gx, gy, gw, gh, fl_rgb(16, 18, 14), 220);
            ui_box_border(r, gx, gy, gw, gh, gold_col);
            int fill_w = (int)(fl_clampf(pl->grenade_charge, 0.0f, 1.0f) * (float)(gw - 8));
            uint32_t gc = (pl->grenade_charge > 0.78f) ? fl_rgb(255, 92, 54) :
                          ((pl->grenade_charge > 0.48f) ? fl_rgb(255, 206, 62) : fl_rgb(122, 224, 118));
            if (fill_w > 0) ui_rect(r, gx + 4, gy + 12, fill_w, 5, gc);
            ui_text_centered(r, gy + 3, 1, txt_col, "THROW POWER (RELEASE G)");
        }
        if (pl->grenade_warn && (((int)(g->battle_time * 10.0f)) & 1)) {
            ui_rect_alpha(r, cx - 50, cy + 40, 100, 14, fl_rgb(138, 22, 18), 215);
            ui_box_border(r, cx - 50, cy + 40, 100, 14, fl_rgb(255, 206, 82));
            ui_text_centered(r, cy + 44, 1, fl_rgb(255, 236, 148), "! GRENADE !");
        }

        /* Show crisp [E] OPEN LOOT CHEST or [E] DRIVE HEAVY TANK / SCOUT JEEP prompt */
        if (pl->vehicle_idx < 0) {
            bool near_chest = false;
            int near_veh = -1;
            for (int i = 0; i < MAX_CRATES; i++) {
                if (!g->crates[i].active || g->crates[i].opened) continue;
                float dx = g->crates[i].x - pl->x, dy = g->crates[i].y - pl->y;
                if (dx * dx + dy * dy < 3.2f * 3.2f) { near_chest = true; break; }
            }
            if (!near_chest) {
                for (int i = 0; i < g->vehicle_count; i++) {
                    if (!g->vehicles[i].active || g->vehicles[i].occupied) continue;
                    float dx = g->vehicles[i].x - pl->x, dy = g->vehicles[i].y - pl->y;
                    if (dx * dx + dy * dy < 3.8f * 3.8f) { near_veh = i; break; }
                }
            }
            if (near_chest) {
                ui_rect_alpha(r, cx - 76, cy + 56, 152, 16, fl_rgb(26, 22, 12), 215);
                ui_box_border(r, cx - 76, cy + 56, 152, 16, fl_rgb(255, 206, 62));
                ui_text_centered(r, cy + 60, 1, fl_rgb(255, 232, 128), "[E] OPEN LOOT CHEST");
            } else if (near_veh >= 0) {
                bool is_tk = (g->vehicles[near_veh].kind == VEH_TANK);
                ui_rect_alpha(r, cx - 86, cy + 56, 172, 16, fl_rgb(14, 24, 28), 215);
                ui_box_border(r, cx - 86, cy + 56, 172, 16, is_tk ? gold_col : fl_rgb(76, 224, 255));
                ui_text_centered(r, cy + 60, 1, is_tk ? fl_rgb(255, 232, 138) : fl_rgb(172, 242, 255),
                                 is_tk ? "[E] DRIVE HEAVY TANK" : "[E] DRIVE SCOUT JEEP");
            }
        }
    }

    /* Animated Fortnite Loot Roll Reveal Card! */
    if (pl->loot_anim_t > 0.0f) {
        float t_in = fl_clampf((3.4f - pl->loot_anim_t) * 5.0f, 0.0f, 1.0f);
        float t_out = fl_clampf(pl->loot_anim_t * 2.5f, 0.0f, 1.0f);
        float slide = t_in * t_out;
        int cw = 264, ch = 40;
        int cx = (W - cw) / 2;
        int cy = (int)fl_lerpf(12.0f, 46.0f, slide);
        uint32_t rc = game_rarity_color(pl->loot_rarity);
        ui_rect_alpha(r, cx, cy, cw, ch, fl_rgb(14, 16, 20), 232);
        ui_rect(r, cx, cy, cw, 3, rc);
        ui_rect(r, cx, cy + ch - 2, cw, 2, rc);
        ui_box_border(r, cx, cy, cw, ch, rc);
        ui_text_centered(r, cy + 8,  1, rc,      pl->loot_title);
        ui_text_centered(r, cy + 23, 1, txt_col, pl->loot_sub);
    }

    /* Tactical Compass Tape */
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
        if (g->cfg.mode == MODE_CONQUEST) {
            for (int o = 0; o < g->map.obj_count; o++) {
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
    }

    /* Mode-Specific Top Tactical Strip (DOOM Chiseled Riveted-Steel Bar!) */
    char buf[96];
    ui_doom_plate(r, g, 0, 0, W, 22);

    if (g->cfg.mode == MODE_BATTLE_ROYALE) {
        float sd = sqrtf((pl->x - g->storm_cx) * (pl->x - g->storm_cx) + (pl->y - g->storm_cy) * (pl->y - g->storm_cy));
        bool outside = sd > g->storm_r;
        snprintf(buf, sizeof(buf), "BATTLE ROYALE   ALIVE: %d / %d   KILLS: %d",
                 g->br_alive_count, g->br_total_players, pl->kills);
        ui_text_shadow(r, W / 2 - (int)strlen(buf) * 3, 7, 1, gold_col, buf);
        snprintf(buf, sizeof(buf), outside ? "! IN STORM !" : "SAFE ZONE: %.0fM", (g->storm_r - sd) * 3.5f);
        ui_text_shadow(r, 8, 7, 1, outside ? en_col : fr_col, buf);
    } else if (g->cfg.mode == MODE_TDM) {
        snprintf(buf, sizeof(buf), "TEAM DEATHMATCH (50)    %s %d  -  %d %s",
                 g->cfg.attacker.country, g->tdm_atk_kills, g->tdm_def_kills, g->cfg.defender.country);
        ui_text_shadow(r, W / 2 - (int)strlen(buf) * 3, 7, 1, gold_col, buf);
    } else if (g->cfg.mode == MODE_LAST_STAND) {
        Side eside = (g->cfg.player_side == SIDE_ATTACKER) ? SIDE_DEFENDER : SIDE_ATTACKER;
        int e_rem = (eside == SIDE_ATTACKER) ? g->attacker_alive : g->defender_alive;
        int f_rem = (g->cfg.player_side == SIDE_ATTACKER) ? g->attacker_alive : g->defender_alive;
        snprintf(buf, sizeof(buf), "WAVE SURVIVAL   WAVE %d / 5   HOSTILES: %d   SQUAD: %d",
                 g->wave_num, e_rem, f_rem);
        ui_text_shadow(r, W / 2 - (int)strlen(buf) * 3, 7, 1, gold_col, buf);
    } else {
        int oc = g->map.obj_count;
        int obj_w = (W >= 640) ? 74 : ((oc >= 5) ? 58 : 64);
        int obj_start_x = (W - (obj_w * oc + (oc - 1) * 5)) / 2;
        for (int i = 0; i < oc; i++) {
            const Objective *ob = &g->map.objectives[i];
            int bx = obj_start_x + i * (obj_w + 5);
            bool fr = (ob->owner == g->cfg.player_side);
            ui_doom_inset(r, bx, 4, obj_w, 14);
            float norm = (ob->capture + 1.0f) * 0.5f;
            if (g->cfg.player_side == SIDE_DEFENDER) norm = 1.0f - norm;
            int fw = (int)(norm * (float)(obj_w - 4));
            ui_rect(r, bx + 2, 14, fw, 2, fr ? fr_col : en_col);
            char lbl[16];
            snprintf(lbl, sizeof(lbl), (W >= 640) ? "%d %.8s" : "%d %.6s", i + 1, ob->name);
            ui_text_shadow(r, bx + 4, 6, 1, fr ? fl_rgb(176, 236, 168) : fl_rgb(246, 212, 198), lbl);
        }
        snprintf(buf, sizeof(buf), "%s:%d+%d", g->cfg.attacker.country, g->attacker_alive, g->attacker_manpower_rem);
        ui_doom_inset(r, 6, 4, 78, 14);
        ui_text_shadow(r, 10, 7, 1, (g->cfg.player_side == SIDE_ATTACKER) ? fr_col : en_col, buf);
        snprintf(buf, sizeof(buf), "%s:%d+%d", g->cfg.defender.country, g->defender_alive, g->defender_manpower_rem);
        ui_doom_inset(r, W - 84, 4, 78, 14);
        ui_text_shadow(r, W - 80, 7, 1, (g->cfg.player_side == SIDE_DEFENDER) ? fr_col : en_col, buf);
    }

    if (g->settings.show_minimap) draw_minimap(r, g);

    if (g->settings.show_fps) {
        snprintf(buf, sizeof(buf), "FPS:%d SIM:%.1fMS RND:%.1fMS NPC:%d",
                 (int)g->fps_smooth, g->last_sim_ms, g->last_render_ms,
                 g->attacker_alive + g->defender_alive);
        ui_text_shadow(r, 6, 24, 1, gold_col, buf);
    }

    int fy = g->settings.show_fps ? 36 : 26;
    for (int i = 0; i < MAX_FEED; i++) {
        if (g->feed[i].timer <= 0.0f) continue;
        ui_text_shadow(r, 6, fy, 1, g->feed[i].color, g->feed[i].text);
        fy += 10;
    }

    if (g->banner_timer > 0.0f && pl->loot_anim_t <= 0.0f) {
        ui_rect_alpha(r, W / 2 - 140, 36, 280, 18, bg_col, 196);
        ui_box_border(r, W / 2 - 140, 36, 280, 18, gold_col);
        ui_text_centered(r, 42, 1, gold_col, g->banner_text);
    }

    /* DOOM-Style Chiseled Brushed-Steel Bottom Status Panels (EXACT Same Layout Positions!) */
    if (pl->alive) {
        uint32_t doom_red = fl_rgb(218, 34, 24);
        uint32_t doom_wht = fl_rgb(236, 236, 228);
        uint32_t doom_lbl = fl_rgb(198, 198, 188);
        int bar_h = (sc == 2) ? 62 : 48;
        int by = H - bar_h - 4;
        int nsc = (sc == 2) ? 3 : 2;

        /* 1. BOTTOM-LEFT PLATE: DOOM HEALTH % + ARMOR % + CLASS / STAMINA */
        int bl_w = (sc == 2) ? 236 : 164;
        ui_doom_plate(r, g, 6, by, bl_w, bar_h);
        /* Health numeral block */
        snprintf(buf, sizeof(buf), "%3d%%", (int)pl->hp);
        ui_doom_big_num(r, 14, by + 10, nsc, (pl->hp > 35.0f) ? doom_red : fl_rgb(255, 76, 54), buf);
        ui_text_shadow(r, 26, by + bar_h - 21, 1, doom_lbl, "HEALTH");
        /* Armor/Shield numeral block */
        snprintf(buf, sizeof(buf), "%3d%%", (int)pl->shield);
        ui_doom_big_num(r, (sc == 2) ? 126 : 90, by + 10, nsc, (pl->shield > 0.0f) ? doom_wht : fl_rgb(136, 140, 134), buf);
        ui_text_shadow(r, (sc == 2) ? 142 : 98, by + bar_h - 21, 1, doom_lbl, "ARMOR");
        /* Compact class + stamina strip cleanly tucked at bottom of left plate */
        const char *g_lbl = (pl->pclass == CLASS_ASSAULT) ? "RPG[5]" :
                            (pl->pclass == CLASS_MEDIC)   ? "MED[F]" :
                            (pl->pclass == CLASS_SUPPORT) ? "AMO[F]" : "FLR[F]";
        snprintf(buf, sizeof(buf), "%s %s", game_class_name(pl->pclass), g_lbl);
        ui_text_shadow(r, 14, by + bar_h - 11, 1, gold_col, buf);
        int st_x = (sc == 2) ? 126 : 92, st_max = bl_w - st_x - 6;
        int st_w = (int)(fl_clampf(pl->stamina * 0.01f, 0.0f, 1.0f) * (float)st_max);
        ui_doom_inset(r, st_x, by + bar_h - 11, st_max, 6);
        if (st_w > 2) ui_rect(r, st_x + 1, by + bar_h - 10, st_w - 2, 4, gold_col);

        /* 2. BOTTOM-CENTER PLATE: DOOM ARMS [1-7] + LIVE WWII SOLDIER FACE PORTRAIT + SCORE/PTS */
        int bc_w = (sc == 2) ? 248 : 168;
        int bc_x = (W - bc_w) / 2;
        ui_doom_plate(r, g, bc_x, by, bc_w, bar_h);
        /* Left side of center plate: Classic DOOM ARMS 1..7 grid */
        int ax = bc_x + 8;
        ui_doom_inset(r, ax, by + 6, (sc == 2) ? 74 : 52, bar_h - 20);
        for (int w = 0; w < 7; w++) {
            int col_i = w % 4, row_i = w / 4;
            int wx = ax + 6 + col_i * ((sc == 2) ? 17 : 12);
            int wy = by + 11 + row_i * ((sc == 2) ? 16 : 12);
            bool unlocked = pl->weapon_unlocked[w];
            bool active = (pl->weapon == (WeaponId)w);
            uint32_t wc = active ? fl_rgb(255, 224, 68) : (unlocked ? fl_rgb(192, 166, 98) : fl_rgb(76, 78, 74));
            char num[2] = {(char)('1' + w), '\0'};
            if (active) ui_rect(r, wx - 2, wy - 2, (sc == 2) ? 12 : 9, (sc == 2) ? 13 : 10, fl_rgb(72, 54, 24));
            ui_text_shadow(r, wx, wy, 1, wc, num);
        }
        ui_text_shadow(r, ax + ((sc == 2) ? 22 : 12), by + bar_h - 11, 1, doom_lbl, "ARMS");

        /* Dead center: LIVE ANIMATED DOOM WWII SOLDIER FACE PORTRAIT! */
        int p_sz = bar_h - 10;
        int px = bc_x + (bc_w - p_sz) / 2;
        ui_doom_portrait(r, g, px, by + 5, p_sz);

        /* Right side of center plate: Squad Points, Kills & Score */
        int rx = px + p_sz + 8;
        int rw = (bc_x + bc_w - 6) - rx;
        if (rw >= 46) {
            ui_doom_inset(r, rx, by + 6, rw, bar_h - 12);
            snprintf(buf, sizeof(buf), "KILLS:%-3d", pl->kills);
            ui_text_shadow(r, rx + 4, by + 11, 1, fl_rgb(255, 212, 82), buf);
            snprintf(buf, sizeof(buf), "PTS :%-4d", pl->squad_points);
            ui_text_shadow(r, rx + 4, by + 23, 1, (pl->squad_points >= 350) ? fl_rgb(112, 234, 255) : doom_wht, buf);
            snprintf(buf, sizeof(buf), "SCR :%-4d", pl->score);
            ui_text_shadow(r, rx + 4, by + 35, 1, fl_rgb(168, 228, 148), buf);
            if (sc == 2) ui_text_shadow(r, rx + 4, by + 46, 1, fl_rgb(154, 158, 148), "X:ART C:DRP");
        }

        /* 3. BOTTOM-RIGHT PLATE: DOOM BIG AMMO / RESERVE / WEAPON (OR TANK 88MM READOUT!) */
        int br_w = (sc == 2) ? 236 : 168;
        int br_x = W - br_w - 6;
        ui_doom_plate(r, g, br_x, by, br_w, bar_h);
        if (pl->vehicle_idx >= 0 && pl->vehicle_idx < g->vehicle_count) {
            const Vehicle *veh = &g->vehicles[pl->vehicle_idx];
            bool is_tk = (veh->kind == VEH_TANK);
            int kmh = (int)(fabsf(veh->speed) * 7.0f + 0.5f);
            snprintf(buf, sizeof(buf), "%3d", kmh);
            ui_doom_big_num(r, br_x + 12, by + 10, nsc, gold_col, buf);
            ui_text_shadow(r, br_x + 22, by + bar_h - 21, 1, doom_lbl, "KM/H");
            ui_doom_inset(r, br_x + ((sc == 2) ? 98 : 74), by + 8, br_w - ((sc == 2) ? 106 : 82), bar_h - 22);
            ui_text_shadow(r, br_x + ((sc == 2) ? 104 : 78), by + 14, 1, is_tk ? gold_col : fl_rgb(118, 232, 255),
                           is_tk ? "HEAVY TANK" : "SCOUT JEEP");
            ui_text_shadow(r, br_x + ((sc == 2) ? 104 : 78), by + 26, 1, (veh->cannon_cd <= 0.0f) ? fr_col : en_col,
                           is_tk ? ((veh->cannon_cd <= 0.0f) ? "88MM READY" : "LOADING...") : ".30 MG READY");
            ui_text_shadow(r, br_x + 10, by + bar_h - 11, 1, doom_lbl,
                           is_tk ? "LMB:88MM RMB:MG E:EXIT" : "WASD:DRV LMB:MG E:EXIT");
        } else {
            uint8_t wrar = pl->weapon_rarity[pl->weapon];
            uint32_t rar_col = game_rarity_color(wrar);
            if (pl->reload_t > 0.0f) {
                ui_doom_big_num(r, br_x + 12, by + 14, 2, gold_col, "RLD");
            } else {
                snprintf(buf, sizeof(buf), "%3d", pl->ammo_mag[pl->weapon]);
                ui_doom_big_num(r, br_x + 12, by + 10, nsc, doom_red, buf);
            }
            ui_text_shadow(r, br_x + 22, by + bar_h - 21, 1, doom_lbl, "AMMO");

            /* Right-side DOOM dark inset table: Reserve, Grenades & Weapon Name */
            int tx = br_x + ((sc == 2) ? 96 : 70);
            int tw = (br_x + br_w - 8) - tx;
            ui_doom_inset(r, tx, by + 6, tw, bar_h - 20);
            snprintf(buf, sizeof(buf), "RES %3d", pl->ammo_res[pl->weapon]);
            ui_text_shadow(r, tx + 6, by + 11, 1, fl_rgb(255, 224, 92), buf);
            snprintf(buf, sizeof(buf), "GRN %3d", pl->grenades);
            ui_text_shadow(r, tx + 6, by + 23, 1, fl_rgb(162, 232, 148), buf);
            if (wrar > 0) {
                ui_text_shadow(r, tx + 6, by + 34, 1, rar_col, game_rarity_name(wrar));
            } else {
                ui_text_shadow(r, tx + 6, by + 34, 1, fl_rgb(162, 166, 158), "Q:INSPECT");
            }
            const char *wname = weapon_name_for_side(pl->weapon, g->cfg.player_side);
            ui_text_shadow(r, br_x + 12, by + bar_h - 11, 1, (wrar > 0) ? rar_col : gold_col, wname);
        }
    }

    /* TAB Scoreboard */
    if (g->show_scoreboard) {
        int sw = 330, sh = 178;
        int sx = (W - sw) / 2, sy = (H - sh) / 2;
        ui_rect_alpha(r, sx, sy, sw, sh, fl_rgb(14, 16, 13), 232);
        ui_box_border(r, sx, sy, sw, sh, gold_col);
        ui_rect(r, sx + 1, sy + 20, sw - 2, 1, bdr_col);

        int mins = (int)g->battle_time / 60;
        int secs = (int)g->battle_time % 60;
        snprintf(buf, sizeof(buf), "OPERATION CITADEL -- %s (%02d:%02d)", game_mode_name(g->cfg.mode), mins, secs);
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
        ui_text(r, sx + 14, y, 1, gold_col, "BATTLEFIELD SECTORS"); y += 12;
        for (int i = 0; i < g->map.obj_count; i++) {
            const Objective *ob = &g->map.objectives[i];
            const char *own = (ob->owner == SIDE_ATTACKER) ? g->cfg.attacker.country : g->cfg.defender.country;
            snprintf(buf, sizeof(buf), "%d. %-22s  [%s]", i + 1, ob->name, own);
            ui_text(r, sx + 14, y, 1, (ob->owner == g->cfg.player_side) ? fr_col : en_col, buf);
            y += 10;
        }
    }

    /* Dramatic Cinematic Death Screen Overlay */
    if (!pl->alive) {
        /* Subtle bottom crimson letterbox bar while kill-cam tilts & pans toward killer */
        ui_rect_alpha(r, 0, H - 24, W, 24, fl_rgb(18, 6, 6), 210);

        int kw = 340, kh = 166;
        int kx = (W - kw) / 2, ky = (H - kh) / 2;
        ui_rect_alpha(r, kx, ky, kw, kh, fl_rgb(20, 10, 10), 232);
        ui_rect(r, kx, ky, kw, 3, en_col);
        ui_box_border(r, kx, ky, kw, kh, en_col);

        ui_text_centered(r, ky + 10, sc, en_col,
                         (g->cfg.mode == MODE_BATTLE_ROYALE) ? "ELIMINATED" : "KILLED IN ACTION");

        snprintf(buf, sizeof(buf), "BY %s  (%.0fM AWAY)", pl->killer_name, pl->killer_dist);
        ui_text_centered(r, ky + 32, 1, gold_col, buf);

        if (g->cfg.mode == MODE_BATTLE_ROYALE) {
            snprintf(buf, sizeof(buf), "PLACEMENT: #%d / %d", pl->br_placement, g->br_total_players);
            ui_text_centered(r, ky + 56, sc, fl_rgb(255, 214, 78), buf);
            snprintf(buf, sizeof(buf), "ELIMINATIONS: %d   HEADSHOTS: %d   SCORE: %d",
                     pl->kills, pl->headshots, pl->score);
            ui_text_centered(r, ky + 84, 1, txt_col, buf);
            ui_text_centered(r, ky + kh - 24, 1, fr_col, "PRESS [R] OR [SPACE] TO DROP AGAIN  /  [ESC] MENU");
        } else if (g->cfg.mode == MODE_LAST_STAND) {
            snprintf(buf, sizeof(buf), "SURVIVED TO WAVE %d / 5", g->wave_num);
            ui_text_centered(r, ky + 56, sc, gold_col, buf);
            snprintf(buf, sizeof(buf), "KILLS: %d   HEADSHOTS: %d   SCORE: %d",
                     pl->kills, pl->headshots, pl->score);
            ui_text_centered(r, ky + 84, 1, txt_col, buf);
            ui_text_centered(r, ky + kh - 24, 1, fr_col, "PRESS [R] OR [SPACE] TO RETRY  /  [ESC] MENU");
        } else {
            int mp_rem = (g->cfg.player_side == SIDE_ATTACKER) ? g->attacker_manpower_rem : g->defender_manpower_rem;
            if (g->cfg.mode == MODE_TDM || mp_rem > 0) {
                ui_text_centered(r, ky + 48, 1, txt_col, "SELECT DEPLOY POINT [1-5] OR [V] TACTICAL MAP:");
                for (int sp = 0; sp < 4; sp++) {
                    float dx, dy, dyaw;
                    bool avail = game_spawn_point_available(g, sp, &dx, &dy, &dyaw);
                    int sy = ky + 62 + sp * 15;
                    bool sel = (pl->selected_spawn == sp);
                    if (sel) ui_rect(r, kx + 18, sy - 2, kw - 36, 12, fl_rgb(64, 48, 34));
                    char sp_lbl[32];
                    if (sp == 0) snprintf(sp_lbl, sizeof(sp_lbl), "[1] FORWARD HQ");
                    else if (sp <= g->map.obj_count) snprintf(sp_lbl, sizeof(sp_lbl), "[%d] %.18s", sp + 1, g->map.objectives[sp - 1].name);
                    else snprintf(sp_lbl, sizeof(sp_lbl), "[%d] SQUAD", sp + 1);
                    snprintf(buf, sizeof(buf), "%-26s %s", sp_lbl, avail ? "[READY]" : "[LOCKED]");
                    ui_text(r, kx + 24, sy, 1, avail ? (sel ? gold_col : fr_col) : fl_rgb(112, 106, 98), buf);
                }
                ui_text_centered(r, ky + kh - 18, 1, fr_col, "[SPACE/R] DEPLOY  |  [V] CHANGE CLASS & MAP");
            } else {
                ui_text_centered(r, ky + 72, 1, txt_col, "NO REINFORCEMENTS REMAINING...");
            }
        }
    }
}

/* ============================================================================
   6. MENUS (MAIN WITH 4-MODE SELECTOR, PAUSE, SETTINGS, VICTORY / DEFEAT)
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

    ui_rect_alpha(r, 0, 0, W, H, bg, (g->screen == SCREEN_MAIN_MENU) ? 142 : 196);

    if (g->screen == SCREEN_DEPLOY) {
        /* FULL BATTLEFIELD TACTICAL OVERHEAD DEPLOY MAP & 4-CLASS LOADOUT SELECTOR! */
        int pw = (W >= 720) ? 580 : 480;
        int ph = (H >= 400) ? 310 : 260;
        int px = (W - pw) / 2, py = (H - ph) / 2;
        ui_rect_alpha(r, px, py, pw, ph, fl_rgb(14, 18, 15), 242);
        ui_box_border(r, px, py, pw, ph, gold);
        ui_rect(r, px, py, pw, 22, fl_rgb(26, 30, 24));
        ui_text_centered(r, py + 7, 1, gold, "BATTLEFIELD TACTICAL DEPLOY -- CHOOSE CLASS & SPAWN SECTOR");

        /* Left Side: Live High-Detail Overhead Tactical City/Terrain Map */
        int msz = ph - 58;
        int mx0 = px + 14, my0 = py + 30;
        ui_rect(r, mx0, my0, msz, msz, fl_rgb(20, 24, 20));
        int mw = g->map.width, mh = g->map.height;
        for (int my = 0; my < msz; my++) {
            int wy = (my * mh) / msz;
            uint32_t *row = &r->fb[(my0 + my) * W + mx0];
            for (int mx = 0; mx < msz; mx++) {
                int wx = (mx * mw) / msz;
                const MapCell *mc = &g->map.cells[wy * MAP_W + wx];
                if (mc->flags & CELL_FLAG_WATER)      row[mx] = fl_rgb(38, 108, 152);
                else if (mc->kind == CELL_SOLID)      row[mx] = (mc->flags & CELL_FLAG_DESTRUCTIBLE) ? fl_rgb(96, 86, 76) : fl_rgb(66, 68, 70);
                else if (mc->kind == CELL_LOW_COVER)  row[mx] = fl_rgb(112, 102, 78);
                else if (mc->floor_h_q > 0)           row[mx] = fl_rgb(76, 80, 68);
                else                                  row[mx] = fl_rgb(34, 40, 34);
            }
        }
        ui_box_border(r, mx0, my0, msz, msz, bdr);
        for (int i = 0; i < g->npcs.count; i++) {
            if (!g->npcs.active[i] || g->npcs.state[i] == AI_DEAD) continue;
            int ux = mx0 + (int)(g->npcs.x[i] * (float)msz / (float)mw);
            int uy = my0 + (int)(g->npcs.y[i] * (float)msz / (float)mh);
            if (ux > mx0 && ux < mx0 + msz - 1 && uy > my0 && uy < my0 + msz - 1) {
                bool fr = (g->npcs.side[i] == (uint8_t)g->cfg.player_side);
                ui_rect(r, ux, uy, 2, 2, fr ? fl_rgb(118, 224, 128) : fl_rgb(232, 76, 68));
            }
        }
        for (int i = 0; i < g->vehicle_count; i++) {
            if (!g->vehicles[i].active) continue;
            int vx = mx0 + (int)(g->vehicles[i].x * (float)msz / (float)mw);
            int vy = my0 + (int)(g->vehicles[i].y * (float)msz / (float)mh);
            ui_rect(r, vx - 2, vy - 2, 4, 4, fl_rgb(76, 224, 255));
        }
        /* Draw Spawn Flags + pulsing gold ring around selected spawn */
        int max_slots = g->map.obj_count + 2;
        for (int s = 0; s < max_slots; s++) {
            float sx, sy, syaw;
            bool avail = game_spawn_point_available(g, s, &sx, &sy, &syaw);
            if (!avail && s >= 1 && s <= g->map.obj_count) {
                sx = g->map.objectives[s - 1].x; sy = g->map.objectives[s - 1].y;
            } else if (!avail) continue;
            int ux = mx0 + (int)(sx * (float)msz / (float)mw);
            int uy = my0 + (int)(sy * (float)msz / (float)mh);
            ui_rect(r, ux - 4, uy - 4, 9, 9, avail ? fl_rgb(92, 206, 112) : fl_rgb(196, 68, 62));
            if (g->player.selected_spawn == s) {
                ui_box_border(r, ux - 8, uy - 8, 17, 17, hi);
                ui_box_border(r, ux - 7, uy - 7, 15, 15, gold);
            }
        }

        /* Right Side: 4 Battlefield Classes */
        int rx = mx0 + msz + 14;
        int rw = px + pw - rx - 14;
        ui_text(r, rx, my0 + 2, 1, gold, "SELECT CLASS [1-4 / UP-DOWN]:");
        for (int c = 0; c < CLASS_COUNT; c++) {
            int cy = my0 + 18 + c * 46;
            bool sel = ((int)g->player.pclass == c);
            ui_rect(r, rx, cy, rw, 40, sel ? fl_rgb(48, 56, 40) : fl_rgb(24, 26, 22));
            ui_box_border(r, rx, cy, rw, 40, sel ? gold : fl_rgb(76, 76, 66));
            char hdr[48];
            snprintf(hdr, sizeof(hdr), "[%d] %s%s", c + 1, game_class_name((PlayerClass)c), sel ? "  <SELECTED>" : "");
            ui_text(r, rx + 8, cy + 6, 1, sel ? hi : txt, hdr);
            ui_text(r, rx + 8, cy + 20, 1, sel ? fl_rgb(172, 228, 166) : dim, game_class_desc((PlayerClass)c));
        }

        /* Selected Spawn Summary + Deploy CTA */
        char sp_info[72];
        float sx, sy, syaw;
        bool sp_ok = game_spawn_point_available(g, g->player.selected_spawn, &sx, &sy, &syaw);
        const char *sp_nm = (g->player.selected_spawn == 0) ? "FORWARD HQ" :
                            (g->player.selected_spawn <= g->map.obj_count ? g->map.objectives[g->player.selected_spawn - 1].name : "FORWARD SQUAD");
        snprintf(sp_info, sizeof(sp_info), "SPAWN [LEFT/RIGHT]: %s (%s)", sp_nm, sp_ok ? "READY" : "FALLBACK HQ");
        ui_text(r, rx, my0 + msz - 34, 1, sp_ok ? fl_rgb(138, 224, 148) : gold, sp_info);

        ui_rect(r, rx, my0 + msz - 20, rw, 20, fl_rgb(66, 86, 48));
        ui_box_border(r, rx, my0 + msz - 20, rw, 20, gold);
        ui_text(r, rx + 14, my0 + msz - 14, 1, hi, "[ENTER / SPACE / CLICK] DEPLOY NOW");
        return;
    }

    if (g->screen == SCREEN_MAIN_MENU) {
        ui_text_centered(r, H / 10, sc + 1, gold, "PROJECT FRONTLINE");
        ui_text_centered(r, H / 10 + (sc + 1) * 9 + 4, 1, txt,
                         "BATTLEFIELD EDITION -- DENSE CITIES -- DESTRUCTIBLE WALLS -- 4 CLASSES");

        int pw = 324, ph = 166;
        int px = (W - pw) / 2, py = H / 2 - 46;
        ui_rect_alpha(r, px, py, pw, ph, bg, 232);
        ui_box_border(r, px, py, pw, ph, bdr);

        char map_line[56], mode_line[48], cls_line[48];
        snprintf(map_line,  sizeof(map_line),  "< MAP: %s >", config_map_name(g->cfg.map_id));
        snprintf(mode_line, sizeof(mode_line), "< MODE: %s >", game_mode_name(g->cfg.mode));
        snprintf(cls_line,  sizeof(cls_line),  "< CLASS: %s >", game_class_name(g->player.pclass));
        const char *items[6] = {"BEGIN BATTLE", map_line, mode_line, cls_line, "SETTINGS", "QUIT"};
        for (int i = 0; i < 6; i++) {
            int iy = py + 12 + i * 24;
            if (g->menu_sel == i) {
                ui_rect(r, px + 10, iy - 4, pw - 20, 16, fl_rgb(56, 62, 48));
                ui_box_border(r, px + 10, iy - 4, pw - 20, 16, gold);
            }
            uint32_t col = (g->menu_sel == i) ? hi : ((i >= 1 && i <= 3) ? gold : txt);
            ui_text_centered(r, iy, 1, col, items[i]);
        }
        ui_text_centered(r, py + ph + 8, 1, fl_rgb(168, 224, 162), game_class_desc(g->player.pclass));
        ui_text_centered(r, H - 16, 1, dim,
                         "DOUBLE-W SPRINT  Q INSPECT  HOLD G THROW  E TANK/CHEST  1-7 GUNS  V DEPLOY");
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
        snprintf(lines[6], sizeof(lines[6]), "SMOOTH TEXTURES   : %s", g->settings.smooth_textures ? "ON (SMOOTH)" : "OFF (RETRO)");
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

        int pw = 290, ph = 172;
        int px = (W - pw) / 2, py = (H - ph) / 2;
        ui_rect(r, px, py, pw, ph, bg);
        bool win = (g->screen == SCREEN_VICTORY);
        ui_box_border(r, px, py, pw, ph, win ? fl_rgb(142, 206, 132) : fl_rgb(218, 86, 74));

        const char *title = win
            ? (g->cfg.mode == MODE_BATTLE_ROYALE ? "VICTORY ROYALE (#1)" : "VICTORY AT CITADEL")
            : "DEFEAT AT CITADEL";
        ui_text_centered(r, py + 10, sc, win ? fl_rgb(154, 224, 142) : fl_rgb(232, 92, 82), title);

        char line[64];
        int ly = py + 34;
        snprintf(line, sizeof(line), "MODE               : %s", game_mode_name(g->cfg.mode));
        ui_text(r, px + 16, ly, 1, gold, line); ly += 13;
        snprintf(line, sizeof(line), "BATTLE DURATION    : %dM %02dS", res.duration_seconds / 60, res.duration_seconds % 60);
        ui_text(r, px + 16, ly, 1, txt, line); ly += 13;
        snprintf(line, sizeof(line), "ATTACKER LOSSES    : %d  (ORG %d%%)", res.attacker_casualties, res.attacker_organisation_remaining);
        ui_text(r, px + 16, ly, 1, txt, line); ly += 13;
        snprintf(line, sizeof(line), "DEFENDER LOSSES    : %d  (ORG %d%%)", res.defender_casualties, res.defender_organisation_remaining);
        ui_text(r, px + 16, ly, 1, txt, line); ly += 13;
        int acc = (res.player_shots_fired > 0) ? (res.player_shots_hit * 100 / res.player_shots_fired) : 0;
        snprintf(line, sizeof(line), "YOUR PERFORMANCE   : %d KILLS  (%d%% ACC)", res.player_kills, acc);
        ui_text(r, px + 16, ly, 1, gold, line); ly += 14;
        snprintf(line, sizeof(line), "SCORE              : %d   HEADSHOTS: %d", g->player.score, g->player.headshots);
        ui_text(r, px + 16, ly, 1, dim, line);

        const char *opts[2] = {"PLAY AGAIN", "RETURN TO MAIN MENU"};
        for (int i = 0; i < 2; i++) {
            int iy = py + ph - 38 + i * 16;
            if (g->menu_sel == i) ui_rect(r, px + 40, iy - 3, pw - 80, 13, fl_rgb(56, 62, 48));
            ui_text_centered(r, iy, 1, (g->menu_sel == i) ? hi : txt, opts[i]);
        }
    }
}

/* Authentic Hand-Drawn 128x128 DOOM First-Person Weapon Sprite Renderer (with Bob, Recoil, Firing Blaze, Reload & [Q] Inspect!) */
static void draw_doom_weapon_sprite(Renderer *r, const GameState *g, uint32_t ambient_shade) {
    const Player *pl = &g->player;
    if (!pl->alive) return;

    TexId tid = TEX_WP_RIFLE;
    bool firing = (pl->flash_t > 0.0f);
    bool in_tank = (pl->vehicle_idx >= 0 && pl->vehicle_idx < g->vehicle_count &&
                    g->vehicles[pl->vehicle_idx].kind == VEH_TANK);
    if (in_tank) {
        firing = (g->vehicles[pl->vehicle_idx].mg_flash_t > 0.0f);
        tid = firing ? TEX_WP_TANK88_F : TEX_WP_TANK88;
    } else {
        switch (pl->weapon) {
            case WEAP_RIFLE:   tid = firing ? TEX_WP_RIFLE_F   : TEX_WP_RIFLE;   break;
            case WEAP_SMG:     tid = firing ? TEX_WP_SMG_F     : TEX_WP_SMG;     break;
            case WEAP_PISTOL:  tid = firing ? TEX_WP_PISTOL_F  : TEX_WP_PISTOL;  break;
            case WEAP_MINIGUN: tid = firing ? TEX_WP_MINIGUN_F : TEX_WP_MINIGUN; break;
            case WEAP_ROCKET:  tid = firing ? TEX_WP_RPG_F     : TEX_WP_RPG;     break;
            case WEAP_SHOTGUN: tid = firing ? TEX_WP_SHOTGUN_F : TEX_WP_SHOTGUN; break;
            case WEAP_STG44:   tid = firing ? TEX_WP_STG44_F   : TEX_WP_STG44;   break;
            default:           tid = firing ? TEX_WP_SMG_F     : TEX_WP_SMG;     break;
        }
    }

    int W = r->width, H = r->height;
    int sc_hud = (W >= 560) ? 2 : 1;
    int bar_h = (sc_hud == 2) ? 62 : 48;
    float base_sz = (float)H * (in_tank ? 0.62f : 0.56f);

    /* Classic DOOM Figure-8 Walk Bob + Recoil + Reload Drop + Weapon Switch + ADS + [Q] Inspect! */
    float bob_x = sinf(pl->bob_phase) * 14.0f * pl->bob_amp;
    float bob_y = fabsf(cosf(pl->bob_phase)) * 10.0f * pl->bob_amp;
    float recoil_y = fabsf(pl->recoil_pitch) * 140.0f + (firing ? 12.0f : 0.0f);
    float drop_y = 0.0f;
    if (pl->reload_t > 0.0f) {
        float rt = sinf(fl_clampf(pl->reload_t * 2.2f, 0.0f, FL_PI));
        drop_y += rt * (base_sz * 0.48f);
    }
    if (pl->switch_t > 0.0f) {
        drop_y += (pl->switch_t / 0.26f) * (base_sz * 0.65f);
    }
    if (pl->melee_t > 0.0f) {
        float mt = sinf((pl->melee_t / 0.24f) * FL_PI);
        bob_x -= mt * 55.0f;
        drop_y -= mt * 28.0f;
    }

    float rot = 0.0f;
    float scale = 1.0f;
    float off_x = bob_x;
    float off_y = bob_y + recoil_y + drop_y;

    if (pl->aiming && !in_tank) {
        scale = 1.12f;
        off_x *= 0.25f;
        off_y = off_y * 0.35f - 14.0f;
    }
    if (pl->inspect_t > 0.0f && !in_tank) {
        float u = 1.0f - fl_clampf(pl->inspect_t / 2.60f, 0.0f, 1.0f);
        float env = sinf(u * FL_PI);
        rot = sinf(u * FL_TAU) * 0.28f * env + 0.16f * env;
        off_x += sinf(u * FL_PI) * 28.0f;
        off_y -= env * 22.0f;
        scale = 1.0f + env * 0.12f;
    }

    float sz = base_sz * scale;
    float cx = (float)W * 0.5f + off_x;
    float cy = (float)(H - bar_h) - sz * 0.45f + off_y;

    const uint32_t *tex = g->assets.textures[tid];
    /* Dynamic lighting: blazing bright when firing, rich moody shade at night */
    uint32_t sh = firing ? 256u : (uint32_t)fl_clampi((int)((float)ambient_shade * (1.0f - g->night_factor * 0.22f)), 135, 256);
    float cr = cosf(-rot), sr = sinf(-rot);
    float inv_sz = (float)TEX_SIZE / sz;

    int x0 = fl_clampi((int)(cx - sz * 0.72f), 0, W - 1);
    int x1 = fl_clampi((int)(cx + sz * 0.72f), 0, W - 1);
    int y0 = fl_clampi((int)(cy - sz * 0.72f), 0, H - 1);
    int y1 = fl_clampi((int)(cy + sz * 0.72f), 0, H - 1);
    int hud_cut = H - bar_h - 4;
    if (y1 > hud_cut) y1 = hud_cut;

    for (int py = y0; py <= y1; py++) {
        float dy = (float)py - cy;
        uint32_t *row = &r->fb[py * W];
        for (int px = x0; px <= x1; px++) {
            float dx = (float)px - cx;
            float rx = dx * cr - dy * sr;
            float ry = dx * sr + dy * cr;
            int tx = (int)((rx * inv_sz) + (float)(TEX_SIZE / 2));
            int ty = (int)((ry * inv_sz) + (float)(TEX_SIZE / 2));
            if ((unsigned)tx >= (unsigned)TEX_SIZE || (unsigned)ty >= (unsigned)TEX_SIZE) continue;
            uint32_t c = tex[ty * TEX_SIZE + tx];
            if ((c >> 24) < 128u) continue;
            uint32_t rr = (c >> 16) & 255u, gg = (c >> 8) & 255u, bb = c & 255u;
            /* Extra safety magenta fringe rejection */
            uint32_t mn = (rr < bb) ? rr : bb;
            if (mn > gg + 32u) continue;
            /* Keep bright yellow/orange muzzle flash pixels 100% fullbright! */
            bool is_flash = (firing && rr > 200u && gg > 110u && bb < 150u);
            row[px] = is_flash ? c : fl_shade(c, sh);
        }
    }
}

void renderer_draw_frame(Renderer *r, const GameState *g) {
    float cam_x = g->player.x;
    float cam_y = g->player.y;
    float cam_z = g->player.eye_z + sinf(g->player.bob_phase) * 0.015f * g->player.bob_amp;
    float cam_yaw = g->player.alive ? g->player.yaw : g->player.death_cam_yaw;
    float cam_pitch = g->player.alive ? (g->player.pitch + g->player.recoil_pitch) : g->player.death_cam_pitch;
    if (g->player.cam_shake > 0.001f && g->screen == SCREEN_PLAYING && g->player.alive) {
        cam_yaw   += sinf(g->battle_time * 74.0f) * g->player.cam_shake;
        cam_pitch += cosf(g->battle_time * 61.0f) * g->player.cam_shake * 0.75f;
    }

    if (g->screen == SCREEN_MAIN_MENU) {
        /* Bespoke sweeping live-preview vista camera! */
        if (g->map.id == MAP_FORTRESS) {
            cam_x = 56.5f; cam_y = 95.5f; cam_z = 0.85f; /* Looking straight North down the red-lit concrete bunker corridor! */
            cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.20f) * 0.12f;
        } else if (g->map.id == MAP_METROPOLIS) {
            cam_x = 64.5f; cam_y = 80.5f; cam_z = 1.35f; /* Looking straight East down Laisves Aleja -> Fountain -> Soboras! */
            cam_yaw = 0.0f + sinf(g->battle_time * 0.22f) * 0.16f;
        } else if (g->map.id == MAP_ARDENNES) {
            cam_x = 80.5f; cam_y = 112.0f; cam_z = 1.20f;
            cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.25f) * 0.22f;
        } else if (g->map.id == MAP_SUNSCORCH) {
            cam_x = 80.5f; cam_y = 102.0f; cam_z = 1.35f;
            cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.25f) * 0.22f;
        } else {
            cam_x = 63.5f; cam_y = 82.0f;  cam_z = 1.15f;
            cam_yaw = -FL_HALF_PI + sinf(g->battle_time * 0.25f) * 0.22f;
        }
        cam_pitch = 0.04f;
    }

    bool recon_scope = (g->screen == SCREEN_PLAYING && g->player.alive && g->player.vehicle_idx < 0 &&
                        g->player.pclass == CLASS_RECON && g->player.weapon == WEAP_RIFLE && g->player.aiming);
    float half_fov_rad = fl_clampf(g->settings.fov_deg, 60.0f, 105.0f) * (FL_PI / 360.0f);
    float fov_zoom = recon_scope ? 0.30f : ((g->player.aiming && g->player.alive) ? 0.72f :
                     ((g->player.sprinting && g->player.alive) ? (g->player.speed_boost_t > 0.0f ? 1.10f : 1.07f) : 1.0f));
    float fov = tanf(half_fov_rad) * fov_zoom;
    float dir_x = cosf(cam_yaw);
    float dir_y = sinf(cam_yaw);
    float plane_x = -dir_y * fov;
    float plane_y =  dir_x * fov;
    float inv_det = 1.0f / (plane_x * dir_y - dir_x * plane_y);

    int horizon_y = (int)((float)r->height * (0.5f + cam_pitch * 0.72f));
    float proj_scale = ((float)r->width * 0.45f) / fov;

    uint32_t sky_t, sky_h, fog_col;
    get_atmosphere(g, &sky_t, &sky_h, &fog_col);

    DynLight dlights[8];
    int dlight_count = gather_dyn_lights(g, dlights, 8);

    /* 1. Skybox, floor & indoor ceilings */
    draw_sky_and_planes(r, g, cam_x, cam_y, cam_z, cam_yaw,
                        dir_x, dir_y, plane_x, plane_y, horizon_y, proj_scale, fog_col);

    /* 2. Multi-height buildings, windows, doorways, low cover & multi-elevation bridges/ramps */
    draw_walls(r, g, cam_x, cam_y, cam_z, dir_x, dir_y, plane_x, plane_y,
               horizon_y, proj_scale, fog_col, dlights, dlight_count);

    View3D v3d = {
        .w = r->width, .h = r->height, .fb = r->fb, .zbuf = r->zbuf,
        .assets = &g->assets,
        .cam_x = cam_x, .cam_y = cam_y, .cam_z = cam_z,
        .dir_x = dir_x, .dir_y = dir_y, .plane_x = plane_x, .plane_y = plane_y,
        .inv_det = inv_det, .horizon_y = horizon_y, .proj_scale = proj_scale,
        .fog_col = fog_col, .time = g->battle_time
    };

    /* 2B. Persistent Wall Bullet-Hole Decals (#6) */
    for (int i = 0; i < MAX_DECALS; i++) {
        if (g->decals[i].active) mesh3d_draw_decal(&v3d, &g->decals[i]);
    }

    /* 3. True 3D Environmental Props at exact platform elevation */
    for (int i = 0; i < g->map.prop_count; i++) {
        const MapProp *pr = &g->map.props[i];
        const MapCell *mc = map_at(&g->map, (int)pr->x, (int)pr->y);
        mesh3d_draw_prop(&v3d, pr, map_floor_height(mc), mc->light);
    }

    /* 3B. Fortnite-Style Glowing 3D Loot Chests + Rarity Pillars! */
    for (int i = 0; i < MAX_CRATES; i++) {
        if (!g->crates[i].active) continue;
        const MapCell *mc = map_at(&g->map, (int)g->crates[i].x, (int)g->crates[i].y);
        mesh3d_draw_loot_crate(&v3d, &g->crates[i], mc->light);
    }

    /* 3C. Parked 3D Motorized WWII Scout Jeeps in world space */
    for (int i = 0; i < g->vehicle_count; i++) {
        const Vehicle *veh = &g->vehicles[i];
        if (!veh->active) continue;
        if (g->screen == SCREEN_PLAYING && g->player.vehicle_idx == i) continue; /* drawn as 1P cockpit! */
        const MapCell *mc = map_at(&g->map, (int)veh->x, (int)veh->y);
        mesh3d_draw_vehicle(&v3d, veh, mc->light);
    }

    /* 4. Sculpted 3D Humanoid WWII Soldiers (elevation-aware + pop-off helmets!) */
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
        bool is_friendly = (g->cfg.mode != MODE_BATTLE_ROYALE) &&
                           (np->side[i] == (uint8_t)g->cfg.player_side) &&
                           (np->state[i] != AI_DEAD);

        bool bomber = (np->is_bomber[i] != 0);
        float hp_ratio = fl_clampf(np->hp[i] / (bomber ? 320.0f : 100.0f), 0.0f, 1.0f);

        mesh3d_draw_soldier(&v3d, np->x[i], np->y[i], np->z[i], np->yaw[i],
                            (Side)np->side[i], pose, np->anim_t[i],
                            shade, tint, is_friendly && g->screen == SCREEN_PLAYING,
                            np->weapon[i] == WEAP_SMG, np->helmet_off[i] != 0,
                            bomber, hp_ratio);
    }

    /* 4B. Popped-Off Flying Steel Helmets, 3D Grenades, Rockets, Gadgets, Parachutes, Planes & Explosions */
    for (int i = 0; i < MAX_HELMETS; i++) {
        if (g->helmets[i].active) mesh3d_draw_flying_helmet(&v3d, &g->helmets[i], 240);
    }
    for (int i = 0; i < MAX_GRENADES; i++) {
        if (g->grenades[i].active) mesh3d_draw_grenade(&v3d, &g->grenades[i]);
    }
    for (int i = 0; i < MAX_ROCKETS; i++) {
        if (g->rockets[i].active) mesh3d_draw_rocket(&v3d, &g->rockets[i]);
    }
    for (int i = 0; i < MAX_GADGETS; i++) {
        if (g->gadgets[i].active) {
            const MapCell *mc = map_at(&g->map, (int)g->gadgets[i].x, (int)g->gadgets[i].y);
            mesh3d_draw_gadget(&v3d, &g->gadgets[i], mc->light);
        }
    }
    for (int i = 0; i < MAX_DROPS; i++) {
        if (g->drops[i].active) mesh3d_draw_supply_drop(&v3d, &g->drops[i], 246);
    }
    for (int i = 0; i < MAX_PLANES; i++) {
        if (g->planes[i].active) mesh3d_draw_sky_plane(&v3d, &g->planes[i]);
    }
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        if (g->explosions[i].active) mesh3d_draw_explosion(&v3d, &g->explosions[i]);
    }
    /* V6 Entities: Verlet Ragdolls, Bouncing Textured Brick Debris, Volumetric Smoke, Stuka, Convoy & P2P Friends! */
    for (int i = 0; i < MAX_RAGDOLLS; i++) {
        if (g->ragdolls[i].active) mesh3d_draw_ragdoll(&v3d, &g->ragdolls[i], 230);
    }
    for (int i = 0; i < MAX_DEBRIS; i++) {
        if (g->debris[i].active) mesh3d_draw_debris(&v3d, &g->debris[i], 235);
    }
    for (int i = 0; i < MAX_SMOKES; i++) {
        if (g->smokes[i].active) mesh3d_draw_smoke(&v3d, &g->smokes[i]);
    }
    if (g->stuka.active)  mesh3d_draw_stuka(&v3d, &g->stuka);
    if (g->convoy.active) mesh3d_draw_convoy(&v3d, &g->convoy, 232);
    for (int i = 0; i < MAX_REMOTE; i++) {
        const RemotePlayer *rp = &g->remote_players[i];
        if (!rp->active) continue;
        mesh3d_draw_soldier(&v3d, rp->x, rp->y, rp->z, rp->yaw, (Side)rp->side,
                            rp->firing ? POSE_FIRE : POSE_IDLE, g->battle_time * 4.0f,
                            245, 0, true, rp->weapon == WEAP_SMG, false, false, 1.0f);
    }

    /* 4C. Battle Royale Glowing 3D Shrinking Storm Curtain! */
    draw_storm_wall(r, g, cam_x, cam_y, cam_z, dir_x, dir_y, plane_x, plane_y, horizon_y, proj_scale);

    /* 5. Tracers & Particles */
    draw_tracers_and_particles(r, g, cam_x, cam_y, cam_z, dir_x, dir_y, plane_x, plane_y,
                               inv_det, horizon_y, proj_scale, fog_col);

    /* 5A-0. #6 Slanted 3D Storm Rain Streaks + #9 Enemy Ace Sniper Scope Glint! */
    if (g->rain_intensity > 0.12f) {
        int drops = (int)(g->rain_intensity * 140.0f);
        uint32_t rcol = fl_rgb(176, 194, 214);
        uint32_t seed_r = (uint32_t)(g->battle_time * 60.0f) * 2654435761u;
        for (int k = 0; k < drops; k++) {
            seed_r = seed_r * 1664525u + 1013904223u;
            int rx = (int)(seed_r % (uint32_t)r->width);
            int ry = (int)((seed_r >> 12) % (uint32_t)r->height);
            for (int s = 0; s < 7; s++) {
                int xx = rx - (s >> 1), yy = ry + s;
                if ((unsigned)xx < (unsigned)r->width && (unsigned)yy < (unsigned)r->height) {
                    r->fb[yy * r->width + xx] = fl_lerp_rgb(r->fb[yy * r->width + xx], rcol, 88);
                }
            }
        }
    }
    if (g->screen == SCREEN_PLAYING && g->player.alive) {
        for (int i = 0; i < np->count; i++) {
            if (!np->active[i] || np->state[i] == AI_DEAD || !np->is_sniper[i]) continue;
            float dx = np->x[i] - cam_x, dy = np->y[i] - cam_y;
            float tz = inv_det * (-plane_y * dx + plane_x * dy);
            if (tz <= 1.0f || tz > 75.0f) continue;
            float tx = inv_det * (dir_y * dx - dir_x * dy);
            int sx = (int)((float)r->width * 0.5f * (1.0f + tx / tz));
            int sy = horizon_y - (int)((np->z[i] + 0.78f - cam_z) * proj_scale / tz);
            if (sx < 12 || sx >= r->width - 12 || sy < 24 || sy >= r->height - 24) continue;
            int gl = 4 + (int)(fabsf(sinf(g->battle_time * 6.0f)) * 5.0f);
            ui_rect(r, sx - gl, sy, gl * 2 + 1, 1, fl_rgb(255, 255, 240));
            ui_rect(r, sx, sy - gl, 1, gl * 2 + 1, fl_rgb(255, 255, 240));
            ui_rect(r, sx - 2, sy - 2, 5, 5, fl_rgb(255, 246, 200));
        }
    }

    /* 5A. Battlefield 3D [Q] Spotted Enemy Overhead Red Diamond Markers! */
    if (g->screen == SCREEN_PLAYING && g->player.alive) {
        for (int i = 0; i < np->count; i++) {
            if (!np->active[i] || np->state[i] == AI_DEAD || np->spotted_t[i] <= 0.0f) continue;
            float dx = np->x[i] - cam_x, dy = np->y[i] - cam_y;
            float tz = inv_det * (-plane_y * dx + plane_x * dy);
            if (tz <= 0.5f || tz > 56.0f) continue;
            float tx = inv_det * (dir_y * dx - dir_x * dy);
            int sx = (int)((float)r->width * 0.5f * (1.0f + tx / tz));
            int sy = horizon_y - (int)((np->z[i] + 1.18f - cam_z) * proj_scale / tz);
            if (sx < 8 || sx >= r->width - 8 || sy < 24 || sy >= r->height - 24) continue;
            uint32_t sc_red = fl_rgb(255, 58, 48);
            uint32_t sc_hi  = fl_rgb(255, 224, 186);
            ui_rect(r, sx - 3, sy - 1, 7, 3, sc_red);
            ui_rect(r, sx - 1, sy - 3, 3, 7, sc_red);
            ui_rect(r, sx - 1, sy - 1, 3, 3, sc_hi);
        }
    }

    /* 5B. Cinematic Death Camera Roll OR Tactical Sprint-Slide Tilt! */
    if (g->screen == SCREEN_PLAYING && !g->player.alive && g->player.death_roll > 0.01f) {
        apply_camera_roll_inplace(r, g->player.death_roll);
    } else if (g->screen == SCREEN_PLAYING && g->player.alive && g->player.slide_roll > 0.005f) {
        apply_camera_roll_inplace(r, g->player.slide_roll);
    }

    /* 5C. #7 Fast Quarter-Res Software HDR Bloom Glow (Fireballs, Bonfires, Muzzle Flash, Lightning!) */
    {
        int W = r->width, H = r->height;
        int bw = W >> 2, bh = H >> 2;
        static uint16_t br_r[MAX_FB_W / 4 * MAX_FB_H / 4];
        static uint16_t br_g[MAX_FB_W / 4 * MAX_FB_H / 4];
        static uint16_t br_b[MAX_FB_W / 4 * MAX_FB_H / 4];
        for (int by = 0; by < bh; by++) {
            const uint32_t *src = &r->fb[(by << 2) * W];
            int ro = by * bw;
            for (int bx = 0; bx < bw; bx++) {
                uint32_t c = src[bx << 2];
                int rr = (int)((c >> 16) & 255u), gg = (int)((c >> 8) & 255u), bb = (int)(c & 255u);
                int lum = (rr * 3 + gg * 4 + bb) >> 3;
                if (lum > 205) {
                    int k = (lum - 205) * 3;
                    br_r[ro + bx] = (uint16_t)((rr * k) >> 8);
                    br_g[ro + bx] = (uint16_t)((gg * k) >> 8);
                    br_b[ro + bx] = (uint16_t)((bb * k) >> 8);
                } else {
                    br_r[ro + bx] = 0; br_g[ro + bx] = 0; br_b[ro + bx] = 0;
                }
            }
        }
        for (int y = 0; y < H; y++) {
            int by = fl_clampi(y >> 2, 1, bh - 2);
            uint32_t *row = &r->fb[y * W];
            for (int x = 0; x < W; x++) {
                int bx = fl_clampi(x >> 2, 1, bw - 2);
                int idx = by * bw + bx;
                uint32_t ar = (uint32_t)(br_r[idx] + br_r[idx - 1] + br_r[idx + 1] + br_r[idx - bw] + br_r[idx + bw]) / 9u;
                if (ar < 2u) continue;
                uint32_t ag = (uint32_t)(br_g[idx] + br_g[idx - 1] + br_g[idx + 1] + br_g[idx - bw] + br_g[idx + bw]) / 9u;
                uint32_t ab = (uint32_t)(br_b[idx] + br_b[idx - 1] + br_b[idx + 1] + br_b[idx - bw] + br_b[idx + bw]) / 9u;
                uint32_t c = row[x];
                uint32_t nr = ((c >> 16) & 255u) + ar; if (nr > 255u) nr = 255u;
                uint32_t ng = ((c >> 8)  & 255u) + ag; if (ng > 255u) ng = 255u;
                uint32_t nb = (c & 255u) + ab;         if (nb > 255u) nb = 255u;
                row[x] = 0xFF000000u | (nr << 16) | (ng << 8) | nb;
            }
        }
    }

    /* 6. True 3D Weapon Viewmodel / Recon Optical Sniper Scope / Vehicle Cockpit + HUD */
    const MapCell *pmc = map_at(&g->map, (int)g->player.x, (int)g->player.y);
    uint32_t vm_shade = (g->player.flash_t > 0.0f) ? 256u : (uint32_t)fl_clampi(pmc->light + 24, 150, 256);
    if (g->screen == SCREEN_PLAYING) {
        if (g->player.vehicle_idx >= 0 && g->player.vehicle_idx < g->vehicle_count &&
            g->vehicles[g->player.vehicle_idx].kind != VEH_TANK) {
            mesh3d_draw_vehicle_cockpit(&v3d, g, &g->vehicles[g->player.vehicle_idx], vm_shade);
        } else if (recon_scope) {
            /* Crisp 3.5x WWII Optical Sniper Scope Vignette + Fine Mil-Dot Crosshair! */
            int cx = r->width / 2, cy = r->height / 2;
            int rad = (r->height * 43) / 100;
            int r2 = rad * rad;
            int r2_rim = (rad + 4) * (rad + 4);
            for (int y = 0; y < r->height; y++) {
                int dy = y - cy, dy2 = dy * dy;
                uint32_t *row = &r->fb[y * r->width];
                for (int x = 0; x < r->width; x++) {
                    int dx = x - cx, d2 = dx * dx + dy2;
                    if (d2 > r2_rim) row[x] = fl_rgb(8, 10, 8);
                    else if (d2 > r2) row[x] = fl_rgb(42, 46, 40);
                }
            }
            ui_rect(r, cx - rad, cy, rad * 2, 1, fl_rgb(16, 18, 16));
            ui_rect(r, cx, cy - rad, 1, rad * 2, fl_rgb(16, 18, 16));
            for (int k = 1; k <= 4; k++) {
                ui_rect(r, cx + k * 24, cy - 3, 1, 7, fl_rgb(16, 18, 16));
                ui_rect(r, cx - k * 24, cy - 3, 1, 7, fl_rgb(16, 18, 16));
                ui_rect(r, cx - 3, cy + k * 20, 7, 1, fl_rgb(16, 18, 16));
            }
            ui_text_centered(r, cy + rad - 14, 1, fl_rgb(232, 206, 118), "ZF-39 3.5X OPTICS");
        } else {
            draw_doom_weapon_sprite(r, g, vm_shade);
        }
        draw_hud(r, g);
    } else {
        if (g->screen == SCREEN_PAUSED) {
            if (g->player.vehicle_idx >= 0 && g->player.vehicle_idx < g->vehicle_count &&
                g->vehicles[g->player.vehicle_idx].kind != VEH_TANK) {
                mesh3d_draw_vehicle_cockpit(&v3d, g, &g->vehicles[g->player.vehicle_idx], vm_shade);
            } else {
                draw_doom_weapon_sprite(r, g, vm_shade);
            }
        }
        draw_menu_overlay(r, g);
    }
}

/* Transparent HUD/Menu-Only pass for compositing over our Native 4K WebGL2 3D Engine! */
void renderer_draw_hud_only(Renderer *r, const GameState *g) {
    memset(r->fb, 0, (size_t)(r->width * r->height) * sizeof(uint32_t));
    memset(r->zbuf, 0xFF, (size_t)(r->width * r->height) * sizeof(uint16_t));
    if (g->screen == SCREEN_PLAYING) {
        bool recon_scope = (g->player.alive && g->player.vehicle_idx < 0 &&
                            g->player.pclass == CLASS_RECON && g->player.weapon == WEAP_RIFLE && g->player.aiming);
        if (recon_scope) {
            int cx = r->width / 2, cy = r->height / 2;
            int rad = (r->height * 43) / 100;
            int r2 = rad * rad, r2_rim = (rad + 4) * (rad + 4);
            for (int y = 0; y < r->height; y++) {
                int dy = y - cy, dy2 = dy * dy;
                uint32_t *row = &r->fb[y * r->width];
                for (int x = 0; x < r->width; x++) {
                    int dx = x - cx, d2 = dx * dx + dy2;
                    if (d2 > r2_rim) row[x] = fl_rgb(8, 10, 8);
                    else if (d2 > r2) row[x] = fl_rgb(42, 46, 40);
                }
            }
            ui_rect(r, cx - rad, cy, rad * 2, 1, fl_rgb(16, 18, 16));
            ui_rect(r, cx, cy - rad, 1, rad * 2, fl_rgb(16, 18, 16));
            ui_text_centered(r, cy + rad - 14, 1, fl_rgb(232, 206, 118), "ZF-39 3.5X OPTICS");
        } else {
            const MapCell *pmc = map_at(&g->map, (int)g->player.x, (int)g->player.y);
            uint32_t vm_shade = (g->player.flash_t > 0.0f) ? 256u : (uint32_t)fl_clampi(pmc->light + 24, 150, 256);
            if (g->player.vehicle_idx >= 0 && g->player.vehicle_idx < g->vehicle_count &&
                g->vehicles[g->player.vehicle_idx].kind != VEH_TANK) {
                View3D v3d = {
                    .w = r->width, .h = r->height, .fb = r->fb, .zbuf = r->zbuf,
                    .assets = &g->assets, .fog_col = 0, .time = g->battle_time
                };
                mesh3d_draw_vehicle_cockpit(&v3d, g, &g->vehicles[g->player.vehicle_idx], vm_shade);
            } else {
                draw_doom_weapon_sprite(r, g, vm_shade);
            }
        }
        draw_hud(r, g);
    } else {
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
