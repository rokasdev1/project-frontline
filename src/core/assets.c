#include "assets.h"
#include <stdlib.h>
#include <string.h>

/* Deterministic unsigned integer hash for seamless procedural detail */
static inline uint32_t hash2d(int x, int y, uint32_t s) {
    uint32_t h = ((uint32_t)x * 374761393u + (uint32_t)y * 668265263u) ^ (s * 1442695041u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline int noise_i(int x, int y, uint32_t s, int amp) {
    int v = (int)(hash2d(x, y, s) & 255u) - 128;
    return (v * amp) >> 7;
}

static inline uint32_t rgb_mod(int r, int g, int b, int d) {
    return fl_rgb((uint8_t)fl_clampi(r + d, 0, 255),
                  (uint8_t)fl_clampi(g + d, 0, 255),
                  (uint8_t)fl_clampi(b + d, 0, 255));
}

static void draw_rect_rgba(uint32_t *buf, int bw, int bh, int x0, int y0, int x1, int y1, uint32_t col) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= bw) x1 = bw - 1;
    if (y1 >= bh) y1 = bh - 1;
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            buf[y * bw + x] = col;
        }
    }
}

/* ============================================================================
   1. HIGH-DETAIL PROCEDURAL 128x128 WARSAW ARCHITECTURAL & TERRAIN TEXTURES
      (4x texel resolution over 64x64 with 0 extra binary bytes!)
   ============================================================================ */
static void gen_brick_tex(uint32_t *dst, uint32_t seed, int base_r, int base_g, int base_b, bool damaged) {
    for (int y = 0; y < TEX_SIZE; y++) {
        int row = y / 12;
        int ly = y % 12;
        int shift = (row & 1) ? 16 : 0;
        int grime = (y > 92) ? -(y - 92) : 0;
        for (int x = 0; x < TEX_SIZE; x++) {
            int bx = (x + shift) & TEX_MASK;
            int col = bx / 32;
            int lx = bx & 31;
            bool mortar = (ly == 0 || ly == 1 || lx == 0 || lx == 1);
            uint32_t bh = hash2d(col, row, seed);
            int grain = noise_i(x, y, seed + 7, 10) + noise_i(x / 2, y / 2, seed + 31, 6);

            if (damaged) {
                int crack = (int)(hash2d(x / 8, y / 8, seed + 99) & 31u);
                if (crack < 5 && y < 88) {
                    dst[y * TEX_SIZE + x] = rgb_mod(48, 42, 38, grain);
                    continue;
                }
            }
            if (mortar) {
                int md = (ly == 0 || lx == 0) ? -10 : 4;
                dst[y * TEX_SIZE + x] = rgb_mod(106 + md, 100 + md, 90 + md, grain / 2 + grime);
            } else {
                int bv = (int)(bh % 30u) - 15;
                int bevel = (ly == 2 || lx == 2) ? 12 : ((ly == 11 || lx == 31) ? -14 : 0);
                dst[y * TEX_SIZE + x] = rgb_mod(base_r + bv + bevel,
                                                base_g + bv / 2 + bevel,
                                                base_b + bv / 3 + bevel,
                                                grain + grime);
            }
        }
    }
}

static void gen_plaster_tex(uint32_t *dst, uint32_t seed, int r, int g, int b, bool cornice) {
    for (int y = 0; y < TEX_SIZE; y++) {
        int grime = (y > 96) ? -(y - 96) * 3 / 2 : 0;
        int band = 0;
        if (cornice) {
            if (y <= 10) band = (y == 4 || y == 5) ? 26 : ((y == 9 || y == 10) ? -22 : 8);
            else if (y >= 112 && y <= 119) band = (y == 113 || y == 114) ? 20 : -18;
        }
        for (int x = 0; x < TEX_SIZE; x++) {
            int n1 = noise_i(x / 4, y / 4, seed, 10);
            int n2 = noise_i(x / 2, y / 2, seed + 13, 6);
            int n3 = noise_i(x, y, seed + 29, 4);
            int streak = noise_i(x / 5, 0, seed + 41, 8);
            bool chip = ((hash2d(x / 16, y / 16, seed + 55) & 63u) == 3) && ((x & 15) > 2) && ((y & 15) > 2);
            if (chip) {
                int br = ((y & 7) == 0) ? -18 : 0;
                dst[y * TEX_SIZE + x] = rgb_mod(138 + br, 74 + br, 58 + br, n2 + n3);
            } else {
                dst[y * TEX_SIZE + x] = rgb_mod(r + band, g + band, b + band, n1 + n2 + n3 + streak / 2 + grime);
            }
        }
    }
}

static void gen_tenement_window_tex(uint32_t *dst, uint32_t seed, int pr, int pg, int pb, bool limestone) {
    gen_plaster_tex(dst, seed, pr, pg, pb, true);
    /* Two detailed neoclassical Warsaw apartment windows with pediments, sills & reflections */
    for (int w = 0; w < 2; w++) {
        int wx0 = 12 + w * 60;
        int wx1 = wx0 + 40;
        int wy0 = 20;
        int wy1 = 96;
        /* Molded stone pediment & sill */
        draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, wx0 - 5, wy0 - 7, wx1 + 5, wy0 - 3, rgb_mod(pr + 28, pg + 26, pb + 22, 0));
        draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, wx0 - 3, wy0 - 3, wx1 + 3, wy0 - 1, rgb_mod(pr - 16, pg - 16, pb - 16, 0));
        draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, wx0 - 5, wy1 + 1, wx1 + 5, wy1 + 7, rgb_mod(pr + 14, pg + 12, pb + 10, 0));
        draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, wx0 - 5, wy1 + 7, wx1 + 5, wy1 + 10, rgb_mod(pr - 28, pg - 28, pb - 28, 0));
        /* Recessed timber frame */
        draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, wx0, wy0, wx1, wy1, fl_rgb(44, 36, 30));
        bool broken = ((hash2d(w, 1, seed + 7) & 3u) == 0);
        for (int y = wy0 + 3; y <= wy1 - 3; y++) {
            for (int x = wx0 + 3; x <= wx1 - 3; x++) {
                int gx = x - wx0;
                int gy = y - wy0;
                if (gx == 19 || gx == 20 || gy == 26 || gy == 27 || gy == 51 || gy == 52) {
                    dst[y * TEX_SIZE + x] = fl_rgb(192, 184, 170); /* crisp painted mullions */
                } else if (broken && gy > 28 && gx > 20) {
                    dst[y * TEX_SIZE + x] = fl_rgb(14, 14, 16);    /* shattered dark interior */
                } else {
                    /* Subtle curtain drape at upper corners + diagonal sky reflection */
                    bool curtain = (gy < 24 && (gx < 9 || gx > 31));
                    int refl = ((gx + gy) % 34 < 5) ? 22 : (((gx + gy) % 34 == 6) ? 10 : 0);
                    int base = limestone ? 38 : 30;
                    if (curtain) {
                        int fold = ((gx & 3) == 0) ? -12 : 8;
                        dst[y * TEX_SIZE + x] = rgb_mod(128 + fold, 122 + fold, 108 + fold, noise_i(x, y, seed, 5));
                    } else {
                        dst[y * TEX_SIZE + x] = rgb_mod(base + refl, base + 9 + refl, base + 16 + refl, noise_i(x, y, seed, 5));
                    }
                }
            }
        }
    }
}

static void gen_shopfront_tex(uint32_t *dst, uint32_t seed) {
    gen_plaster_tex(dst, seed, 168, 150, 124, true);
    /* Dark timber shop fascia & Polish signage strip */
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 4, 10, 123, 32, fl_rgb(38, 46, 40));
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 8, 13, 119, 29, fl_rgb(52, 64, 54));
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 8, 13, 119, 14, fl_rgb(188, 168, 104)); /* gold trim */
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 8, 28, 119, 29, fl_rgb(188, 168, 104));
    /* Crisp painted Polish lettering ("SKLEP / KAWIARNIA") */
    const char *sign = "SKLEP WARSZAWA";
    int sx = 16;
    for (int i = 0; sign[i] && sx < 112; i++) {
        for (int row = 0; row < 7; row++) {
            uint8_t bits = font_glyph_row(sign[i], row);
            for (int col = 0; col < 5; col++) {
                if (bits & (1u << (4 - col))) {
                    dst[(17 + row) * TEX_SIZE + (sx + col)] = fl_rgb(232, 218, 178);
                }
            }
        }
        sx += 7;
    }
    /* Display window (left) + wooden paneled shop door (right) */
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 10, 40, 76, 108, fl_rgb(50, 38, 28));
    for (int y = 44; y <= 104; y++) {
        for (int x = 14; x <= 72; x++) {
            int n = noise_i(x, y, seed + 5, 5);
            int d = ((x + y) % 28 < 4) ? 22 : 0;
            dst[y * TEX_SIZE + x] = rgb_mod(30 + d, 38 + d, 44 + d, n);
        }
    }
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 42, 42, 44, 106, fl_rgb(68, 52, 38));
    /* Door */
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 86, 40, 118, 127, fl_rgb(68, 46, 30));
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 91, 46, 113, 80, fl_rgb(36, 42, 46));
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 91, 88, 113, 120, fl_rgb(54, 36, 22));
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 88, 82, 90, 88, fl_rgb(206, 184, 102)); /* brass handle */
    /* Stone plinth */
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 0, 112, 84, 127, fl_rgb(96, 92, 86));
}

static void gen_limestone_tex(uint32_t *dst, uint32_t seed) {
    for (int y = 0; y < TEX_SIZE; y++) {
        int row = y / 32;
        int ly = y & 31;
        int shift = (row & 1) ? 32 : 0;
        for (int x = 0; x < TEX_SIZE; x++) {
            int bx = (x + shift) & TEX_MASK;
            int lx = bx & 63;
            int n = noise_i(x, y, seed, 7) + noise_i(x / 6, y / 6, seed + 3, 6);
            int seam = (ly <= 1 || lx <= 1) ? -30 : ((ly == 2 || lx == 2) ? 14 : ((ly == 31) ? -12 : 0));
            int grime = (y > 100) ? -(y - 100) : 0;
            dst[y * TEX_SIZE + x] = rgb_mod(188 + seam, 182 + seam, 168 + seam, n + grime);
        }
    }
}

static void gen_rail_depot_tex(uint32_t *dst, uint32_t seed) {
    gen_brick_tex(dst, seed, 136, 68, 54, false);
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 20, 20, 107, 84, fl_rgb(42, 44, 46));
    for (int y = 24; y <= 80; y++) {
        for (int x = 24; x <= 103; x++) {
            bool bar = ((x - 24) % 16 <= 1) || ((y - 24) % 14 <= 1);
            if (bar) dst[y * TEX_SIZE + x] = fl_rgb(56, 58, 60);
            else {
                int refl = ((x + y) % 30 < 4) ? 18 : 0;
                dst[y * TEX_SIZE + x] = rgb_mod(42 + refl, 50 + refl, 56 + refl, noise_i(x, y, seed, 6));
            }
        }
    }
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 0, 86, 127, 93, fl_rgb(142, 136, 126));
    draw_rect_rgba(dst, TEX_SIZE, TEX_SIZE, 0, 93, 127, 95, fl_rgb(92, 86, 78));
}

static void gen_sandbag_tex(uint32_t *dst, uint32_t seed) {
    for (int y = 0; y < TEX_SIZE; y++) {
        int row = y / 22;
        int ly = y % 22;
        int shift = (row & 1) ? 28 : 0;
        for (int x = 0; x < TEX_SIZE; x++) {
            int bx = (x + shift) & TEX_MASK;
            int lx = bx % 56;
            float ny = ((float)ly - 10.5f) / 11.0f;
            float nx = ((float)lx - 27.5f) / 28.0f;
            float bulge = 1.0f - 0.55f * ny * ny - 0.32f * nx * nx;
            if (ly <= 1 || lx <= 1) bulge *= 0.45f;
            int weave = ((((x >> 1) ^ (y >> 1)) & 1) ? 6 : -6) + noise_i(x, y, seed, 7);
            int r = (int)(168.0f * bulge) + weave;
            int g = (int)(148.0f * bulge) + weave;
            int b = (int)(108.0f * bulge) + weave;
            dst[y * TEX_SIZE + x] = rgb_mod(r, g, b, 0);
        }
    }
}

static void gen_barricade_tex(uint32_t *dst, uint32_t seed) {
    for (int y = 0; y < TEX_SIZE; y++) {
        int plank = y / 20;
        int ly = y % 20;
        for (int x = 0; x < TEX_SIZE; x++) {
            int grain = noise_i(x / 8, y, seed + (uint32_t)plank * 19u, 14) + noise_i(x, y, seed + 3, 5);
            int seam = (ly <= 1) ? -36 : ((ly == 2) ? 12 : 0);
            bool brace = abs(x - y) < 7 || abs(127 - x - y) < 7;
            if (y > 96) {
                int c = noise_i(x / 6, y / 6, seed + 7, 16);
                dst[y * TEX_SIZE + x] = rgb_mod(98, 92, 84, c);
            } else if (brace) {
                bool bolt = ((x & 15) == 7 && (y & 15) == 7);
                dst[y * TEX_SIZE + x] = rgb_mod(bolt ? 110 : 62, bolt ? 108 : 60, bolt ? 102 : 58, noise_i(x, y, seed, 7));
            } else {
                dst[y * TEX_SIZE + x] = rgb_mod(114 + seam, 84 + seam, 54 + seam, grain);
            }
        }
    }
}

static void gen_rubble_tex(uint32_t *dst, uint32_t seed) {
    for (int y = 0; y < TEX_SIZE; y++) {
        for (int x = 0; x < TEX_SIZE; x++) {
            uint32_t h = hash2d(x / 10, y / 8, seed);
            int n = noise_i(x, y, seed + 11, 14) + noise_i(x / 3, y / 3, seed + 23, 8);
            int kind = (int)(h % 4u);
            if (kind == 0) dst[y * TEX_SIZE + x] = rgb_mod(138, 76, 62, n);
            else if (kind == 1) dst[y * TEX_SIZE + x] = rgb_mod(136, 130, 120, n);
            else if (kind == 2) dst[y * TEX_SIZE + x] = rgb_mod(72, 68, 64, n);
            else dst[y * TEX_SIZE + x] = rgb_mod(98, 74, 54, n);
        }
    }
}

static void gen_vehicle_tex(uint32_t *dst, uint32_t seed, bool tram) {
    for (int y = 0; y < TEX_SIZE; y++) {
        for (int x = 0; x < TEX_SIZE; x++) {
            int n = noise_i(x, y, seed, 6) + noise_i(x / 6, y / 6, seed + 5, 8);
            if (tram) {
                if (y >= 16 && y <= 60 && ((x % 32) >= 4 && (x % 32) <= 27)) {
                    int refl = ((x + y) % 24 < 3) ? 20 : 0;
                    dst[y * TEX_SIZE + x] = rgb_mod(32 + refl, 40 + refl, 46 + refl, n);
                } else if (y < 72) {
                    dst[y * TEX_SIZE + x] = rgb_mod(202, 186, 148, n);
                } else if (y < 116) {
                    int stripe = (y >= 72 && y <= 75) ? 38 : 0;
                    dst[y * TEX_SIZE + x] = rgb_mod(150 + stripe, 44 + stripe / 2, 42 + stripe / 2, n);
                } else {
                    dst[y * TEX_SIZE + x] = rgb_mod(46, 44, 42, n);
                }
            } else {
                bool rivet = ((x % 32 == 4 || x % 32 == 5) && (y % 32 == 4 || y % 32 == 5));
                bool rib = (x % 32 <= 1);
                int mod = rivet ? 28 : (rib ? -22 : 0);
                int soot = (y < 38) ? -(38 - y) / 2 : 0;
                dst[y * TEX_SIZE + x] = rgb_mod(76 + mod + soot, 82 + mod + soot, 74 + mod + soot, n);
            }
        }
    }
}

static void gen_cobble_tex(uint32_t *dst, uint32_t seed) {
    for (int y = 0; y < TEX_SIZE; y++) {
        int row = y / 16;
        int ly = y & 15;
        int shift = (row & 1) ? 8 : 0;
        for (int x = 0; x < TEX_SIZE; x++) {
            int bx = (x + shift) & TEX_MASK;
            int col = bx / 16;
            int lx = bx & 15;
            bool gap = (ly <= 1 || lx <= 1);
            int sv = (int)(hash2d(col, row, seed) % 26u) - 13;
            int n = noise_i(x, y, seed + 3, 7);
            if (gap) {
                dst[y * TEX_SIZE + x] = rgb_mod(50, 48, 44, n / 2);
            } else {
                int dome = (lx == 2 || ly == 2) ? 12 : ((lx == 15 || ly == 15) ? -12 : 0);
                dst[y * TEX_SIZE + x] = rgb_mod(106 + sv + dome, 102 + sv + dome, 96 + sv + dome, n);
            }
        }
    }
}

static void gen_flat_surface(uint32_t *dst, uint32_t seed, int r, int g, int b, int grid, int amp) {
    for (int y = 0; y < TEX_SIZE; y++) {
        for (int x = 0; x < TEX_SIZE; x++) {
            int n = noise_i(x, y, seed, amp) + noise_i(x / 6, y / 6, seed + 9, amp / 2);
            int seam = 0;
            if (grid > 0 && ((x % grid <= 1) || (y % grid <= 1))) seam = -20;
            dst[y * TEX_SIZE + x] = rgb_mod(r + seam, g + seam, b + seam, n);
        }
    }
}

static void gen_wood_floor(uint32_t *dst, uint32_t seed) {
    for (int y = 0; y < TEX_SIZE; y++) {
        int plank = y / 16;
        int ly = y & 15;
        int pv = (int)(hash2d(plank, 3, seed) % 22u) - 11;
        for (int x = 0; x < TEX_SIZE; x++) {
            int grain = noise_i(x / 10, y, seed + (uint32_t)plank * 7u, 11) + noise_i(x, y, seed + 5, 4);
            int seam = (ly <= 1 || ((x + plank * 37) & 63) <= 1) ? -26 : ((ly == 2) ? 8 : 0);
            dst[y * TEX_SIZE + x] = rgb_mod(118 + pv + seam, 88 + pv + seam, 62 + pv + seam, grain);
        }
    }
}

void assets_generate(AssetPack *a, uint32_t seed) {
    /* High-detail 128x128 architectural & terrain textures (0 extra binary bytes!) */
    gen_brick_tex(a->textures[TEX_BRICK_RED],       seed + 1, 148, 72, 56, false);
    gen_plaster_tex(a->textures[TEX_PLASTER_OCHRE], seed + 2, 186, 154, 108, true);
    gen_plaster_tex(a->textures[TEX_PLASTER_CREAM], seed + 3, 194, 184, 160, true);
    gen_brick_tex(a->textures[TEX_BRICK_DAMAGED],   seed + 4, 130, 66, 54, true);
    gen_shopfront_tex(a->textures[TEX_SHOPFRONT],   seed + 5);
    gen_tenement_window_tex(a->textures[TEX_TENEMENT_WIN], seed + 6, 180, 160, 128, false);
    gen_limestone_tex(a->textures[TEX_LIMESTONE],   seed + 7);
    gen_tenement_window_tex(a->textures[TEX_LIMESTONE_WIN], seed + 8, 188, 182, 168, true);
    gen_rail_depot_tex(a->textures[TEX_RAIL_DEPOT], seed + 9);
    gen_wood_floor(a->textures[TEX_WOOD_DOOR],      seed + 10);
    gen_sandbag_tex(a->textures[TEX_SANDBAG],       seed + 11);
    gen_barricade_tex(a->textures[TEX_BARRICADE],   seed + 12);
    gen_rubble_tex(a->textures[TEX_RUBBLE],         seed + 13);
    gen_vehicle_tex(a->textures[TEX_VEHICLE_STEEL], seed + 14, false);
    gen_vehicle_tex(a->textures[TEX_TRAM_SIDE],     seed + 15, true);
    gen_cobble_tex(a->textures[TEX_COBBLE],         seed + 16);
    gen_flat_surface(a->textures[TEX_SIDEWALK],     seed + 17, 134, 130, 122, 32, 8);
    gen_flat_surface(a->textures[TEX_RAIL_GRAVEL],  seed + 18, 86, 80, 74, 0, 22);
    gen_wood_floor(a->textures[TEX_WOOD_FLOOR],     seed + 19);
    gen_flat_surface(a->textures[TEX_MARBLE_FLOOR], seed + 20, 158, 154, 146, 64, 6);
    gen_flat_surface(a->textures[TEX_PLASTER_CEIL], seed + 21, 144, 138, 128, 64, 7);
    gen_flat_surface(a->textures[TEX_DIRT_CRATER],  seed + 22, 66, 58, 50, 0, 24);
}

/* ============================================================================
   2. COMPACT 5x7 BITMAP FONT (ASCII 32..95, ~320 BYTES)
   ============================================================================ */
static const uint8_t FONT_5X7[64][7] = {
    /* ' ' */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* '!' */ {0x04,0x04,0x04,0x04,0x04,0x00,0x04},
    /* '"' */ {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00},
    /* '#' */ {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00},
    /* '$' */ {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04},
    /* '%' */ {0x18,0x19,0x02,0x04,0x08,0x13,0x03},
    /* '&' */ {0x08,0x14,0x14,0x08,0x15,0x12,0x0D},
    /* ''' */ {0x04,0x04,0x00,0x00,0x00,0x00,0x00},
    /* '(' */ {0x02,0x04,0x08,0x08,0x08,0x04,0x02},
    /* ')' */ {0x08,0x04,0x02,0x02,0x02,0x04,0x08},
    /* '*' */ {0x00,0x04,0x15,0x0E,0x15,0x04,0x00},
    /* '+' */ {0x00,0x04,0x04,0x1F,0x04,0x04,0x00},
    /* ',' */ {0x00,0x00,0x00,0x00,0x04,0x04,0x08},
    /* '-' */ {0x00,0x00,0x00,0x1F,0x00,0x00,0x00},
    /* '.' */ {0x00,0x00,0x00,0x00,0x00,0x04,0x04},
    /* '/' */ {0x01,0x01,0x02,0x04,0x08,0x10,0x10},
    /* '0' */ {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},
    /* '1' */ {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    /* '2' */ {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F},
    /* '3' */ {0x0E,0x11,0x01,0x06,0x01,0x11,0x0E},
    /* '4' */ {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},
    /* '5' */ {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    /* '6' */ {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},
    /* '7' */ {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    /* '8' */ {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
    /* '9' */ {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    /* ':' */ {0x00,0x04,0x04,0x00,0x04,0x04,0x00},
    /* ';' */ {0x00,0x04,0x04,0x00,0x04,0x04,0x08},
    /* '<' */ {0x02,0x04,0x08,0x10,0x08,0x04,0x02},
    /* '=' */ {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00},
    /* '>' */ {0x08,0x04,0x02,0x01,0x02,0x04,0x08},
    /* '?' */ {0x0E,0x11,0x01,0x02,0x04,0x00,0x04},
    /* '@' */ {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E},
    /* 'A' */ {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},
    /* 'B' */ {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
    /* 'C' */ {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
    /* 'D' */ {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
    /* 'E' */ {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},
    /* 'F' */ {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    /* 'G' */ {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},
    /* 'H' */ {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
    /* 'I' */ {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
    /* 'J' */ {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
    /* 'K' */ {0x11,0x12,0x14,0x18,0x14,0x12,0x11},
    /* 'L' */ {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    /* 'M' */ {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},
    /* 'N' */ {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
    /* 'O' */ {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
    /* 'P' */ {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
    /* 'Q' */ {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},
    /* 'R' */ {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    /* 'S' */ {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},
    /* 'T' */ {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
    /* 'U' */ {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
    /* 'V' */ {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
    /* 'W' */ {0x11,0x11,0x11,0x15,0x15,0x1B,0x11},
    /* 'X' */ {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    /* 'Y' */ {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},
    /* 'Z' */ {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
    /* '[' */ {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E},
    /* '\' */ {0x10,0x10,0x08,0x04,0x02,0x01,0x01},
    /* ']' */ {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E},
    /* '^' */ {0x04,0x0A,0x11,0x00,0x00,0x00,0x00},
    /* '_' */ {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}
};

uint8_t font_glyph_row(char ch, int row) {
    if (row < 0 || row >= 7) return 0;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    int idx = (int)ch - 32;
    if (idx < 0 || idx >= 64) return 0;
    return FONT_5X7[idx][row];
}
