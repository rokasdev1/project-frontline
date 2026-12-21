#include "mesh3d.h"
#include <math.h>
#include <string.h>

#define M3D_MAX_DIST 44.0f
#define M3D_Z_SCALE  512.0f

typedef struct {
    float x, y, z;
} V3;

typedef struct {
    float sx, sy, tz;
} ProjV;

static inline uint16_t m3d_encode_z(float dist) {
    int z = (int)(dist * M3D_Z_SCALE);
    if (z < 1) z = 1;
    if (z > 65534) z = 65534;
    return (uint16_t)z;
}

static inline uint32_t m3d_fog_shade(uint32_t col, uint32_t shade, float dist, uint32_t fog_col) {
    uint32_t lit = fl_shade(col, shade);
    if (dist <= 11.0f) return lit;
    float f = (dist - 11.0f) * (1.0f / (M3D_MAX_DIST - 11.0f));
    if (f >= 1.0f) return fog_col;
    return fl_lerp_rgb(lit, fog_col, (uint32_t)(f * 256.0f));
}

static inline uint32_t add_spec(uint32_t col, uint32_t boost) {
    if (!boost) return col;
    uint32_t r = ((col >> 16) & 0xFFu) + boost;
    uint32_t g = ((col >> 8)  & 0xFFu) + boost;
    uint32_t b = (col & 0xFFu) + boost;
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static inline float edge_fn(float ax, float ay, float bx, float by, float cx, float cy) {
    return (cx - ax) * (by - ay) - (cy - ay) * (bx - ax);
}

/* Fast flat-shaded Z-buffered triangle rasterizer */
static void rast_tri(const View3D *v, ProjV p0, ProjV p1, ProjV p2,
                     uint32_t col, bool test_world_z, uint16_t z_override) {
    float area = edge_fn(p0.sx, p0.sy, p1.sx, p1.sy, p2.sx, p2.sy);
    if (fabsf(area) < 0.20f) return;
    if (area < 0.0f) {
        ProjV tmp = p1; p1 = p2; p2 = tmp;
        area = -area;
    }

    int W = v->w, H = v->h;
    int minx = fl_clampi((int)floorf(fminf(p0.sx, fminf(p1.sx, p2.sx))), 0, W - 1);
    int maxx = fl_clampi((int)ceilf(fmaxf(p0.sx, fmaxf(p1.sx, p2.sx))),  0, W - 1);
    int miny = fl_clampi((int)floorf(fminf(p0.sy, fminf(p1.sy, p2.sy))), 0, H - 1);
    int maxy = fl_clampi((int)ceilf(fmaxf(p0.sy, fmaxf(p1.sy, p2.sy))),  0, H - 1);
    if (minx > maxx || miny > maxy) return;

    float inv_area = 1.0f / area;
    float dx01 = p1.sx - p0.sx, dy01 = p1.sy - p0.sy;
    float dx12 = p2.sx - p1.sx, dy12 = p2.sy - p1.sy;
    float dx20 = p0.sx - p2.sx, dy20 = p0.sy - p2.sy;

    for (int y = miny; y <= maxy; y++) {
        float py = (float)y + 0.5f;
        float px0 = (float)minx + 0.5f;
        float w0 = (px0 - p1.sx) * dy12 - (py - p1.sy) * dx12;
        float w1 = (px0 - p2.sx) * dy20 - (py - p2.sy) * dx20;
        float w2 = (px0 - p0.sx) * dy01 - (py - p0.sy) * dx01;

        uint32_t *fb_row = &v->fb[y * W];
        uint16_t *zb_row = &v->zbuf[y * W];

        for (int x = minx; x <= maxx; x++) {
            if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                uint16_t zq;
                if (z_override) {
                    zq = z_override;
                } else {
                    float tz = (w0 * p0.tz + w1 * p1.tz + w2 * p2.tz) * inv_area;
                    zq = m3d_encode_z(tz);
                }
                if (!test_world_z || zq < zb_row[x]) {
                    fb_row[x] = col;
                    zb_row[x] = zq;
                }
            }
            w0 += dy12;
            w1 += dy20;
            w2 += dy01;
        }
    }
}

/* Fast UV-textured Z-buffered triangle rasterizer sampling 128x128 Nano Banana 3 textures! */
static void rast_tri_tex(const View3D *v, ProjV p0, float u0, float v0,
                         ProjV p1, float u1, float v1,
                         ProjV p2, float u2, float v2,
                         const uint32_t *tex, uint32_t shade, uint32_t spec_boost,
                         uint32_t tint, float dist_hint, bool apply_fog) {
    float area = edge_fn(p0.sx, p0.sy, p1.sx, p1.sy, p2.sx, p2.sy);
    if (fabsf(area) < 0.20f) return;
    if (area < 0.0f) {
        ProjV tp = p1; p1 = p2; p2 = tp;
        float tu = u1; u1 = u2; u2 = tu;
        float tv = v1; v1 = v2; v2 = tv;
        area = -area;
    }

    int W = v->w, H = v->h;
    int minx = fl_clampi((int)floorf(fminf(p0.sx, fminf(p1.sx, p2.sx))), 0, W - 1);
    int maxx = fl_clampi((int)ceilf(fmaxf(p0.sx, fmaxf(p1.sx, p2.sx))),  0, W - 1);
    int miny = fl_clampi((int)floorf(fminf(p0.sy, fminf(p1.sy, p2.sy))), 0, H - 1);
    int maxy = fl_clampi((int)ceilf(fmaxf(p0.sy, fmaxf(p1.sy, p2.sy))),  0, H - 1);
    if (minx > maxx || miny > maxy) return;

    float inv_area = 1.0f / area;
    float dx01 = p1.sx - p0.sx, dy01 = p1.sy - p0.sy;
    float dx12 = p2.sx - p1.sx, dy12 = p2.sy - p1.sy;
    float dx20 = p0.sx - p2.sx, dy20 = p0.sy - p2.sy;

    uint32_t fog_t = 0;
    if (apply_fog && dist_hint > 11.0f) {
        float f = (dist_hint - 11.0f) * (256.0f / (M3D_MAX_DIST - 11.0f));
        fog_t = (f >= 256.0f) ? 256u : (uint32_t)f;
    }
    uint32_t fog_col = v->fog_col;

    for (int y = miny; y <= maxy; y++) {
        float py = (float)y + 0.5f;
        float px0 = (float)minx + 0.5f;
        float w0 = (px0 - p1.sx) * dy12 - (py - p1.sy) * dx12;
        float w1 = (px0 - p2.sx) * dy20 - (py - p2.sy) * dx20;
        float w2 = (px0 - p0.sx) * dy01 - (py - p0.sy) * dx01;

        uint32_t *fb_row = &v->fb[y * W];
        uint16_t *zb_row = &v->zbuf[y * W];

        for (int x = minx; x <= maxx; x++) {
            if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                float b0 = w0 * inv_area, b1 = w1 * inv_area, b2 = w2 * inv_area;
                uint16_t zq = m3d_encode_z(b0 * p0.tz + b1 * p1.tz + b2 * p2.tz);
                if (zq < zb_row[x]) {
                    int tu = ((int)((b0 * u0 + b1 * u1 + b2 * u2) * (float)TEX_SIZE)) & TEX_MASK;
                    int tv = ((int)((b0 * v0 + b1 * v1 + b2 * v2) * (float)TEX_SIZE)) & TEX_MASK;
                    uint32_t tc = tex[tv * TEX_SIZE + tu];
                    if (tint) tc = fl_lerp_rgb(tc, tint, 118);
                    tc = fl_shade(tc, shade);
                    if (spec_boost) tc = add_spec(tc, spec_boost);
                    if (fog_t) tc = fl_lerp_rgb(tc, fog_col, fog_t);
                    fb_row[x] = tc;
                    zb_row[x] = zq;
                }
            }
            w0 += dy12; w1 += dy20; w2 += dy01;
        }
    }
}

/* Additive translucent glowing triangle (for Fortnite Loot Chest light pillars!) */
static void rast_tri_glow(const View3D *v, ProjV p0, ProjV p1, ProjV p2, uint32_t col, uint32_t alpha256) {
    float area = edge_fn(p0.sx, p0.sy, p1.sx, p1.sy, p2.sx, p2.sy);
    if (fabsf(area) < 0.20f) return;
    if (area < 0.0f) { ProjV tmp = p1; p1 = p2; p2 = tmp; area = -area; }

    int W = v->w, H = v->h;
    int minx = fl_clampi((int)floorf(fminf(p0.sx, fminf(p1.sx, p2.sx))), 0, W - 1);
    int maxx = fl_clampi((int)ceilf(fmaxf(p0.sx, fmaxf(p1.sx, p2.sx))),  0, W - 1);
    int miny = fl_clampi((int)floorf(fminf(p0.sy, fminf(p1.sy, p2.sy))), 0, H - 1);
    int maxy = fl_clampi((int)ceilf(fmaxf(p0.sy, fmaxf(p1.sy, p2.sy))),  0, H - 1);
    if (minx > maxx || miny > maxy) return;

    float inv_area = 1.0f / area;
    float dx01 = p1.sx - p0.sx, dy01 = p1.sy - p0.sy;
    float dx12 = p2.sx - p1.sx, dy12 = p2.sy - p1.sy;
    float dx20 = p0.sx - p2.sx, dy20 = p0.sy - p2.sy;

    for (int y = miny; y <= maxy; y++) {
        float py = (float)y + 0.5f;
        float px0 = (float)minx + 0.5f;
        float w0 = (px0 - p1.sx) * dy12 - (py - p1.sy) * dx12;
        float w1 = (px0 - p2.sx) * dy20 - (py - p2.sy) * dx20;
        float w2 = (px0 - p0.sx) * dy01 - (py - p0.sy) * dx01;
        uint32_t *fb_row = &v->fb[y * W];
        uint16_t *zb_row = &v->zbuf[y * W];
        for (int x = minx; x <= maxx; x++) {
            if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                float tz = (w0 * p0.tz + w1 * p1.tz + w2 * p2.tz) * inv_area;
                if (m3d_encode_z(tz) < zb_row[x]) {
                    fb_row[x] = fl_lerp_rgb(fb_row[x], col, alpha256);
                }
            }
            w0 += dy12; w1 += dy20; w2 += dy01;
        }
    }
}

static inline bool project_world(const View3D *v, V3 w, ProjV *out) {
    float sx = w.x - v->cam_x;
    float sy = w.y - v->cam_y;
    float tz = v->inv_det * (-v->plane_y * sx + v->plane_x * sy);
    if (tz <= 0.14f) return false;
    float tx = v->inv_det * (v->dir_y * sx - v->dir_x * sy);
    out->sx = (float)v->w * 0.5f * (1.0f + tx / tz);
    out->sy = (float)v->horizon_y - (w.z - v->cam_z) * v->proj_scale / tz;
    out->tz = tz;
    return true;
}

static const int BOX_QUADS[6][4] = {
    {0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7},
    {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 5, 1, 0}
};

static const V3 BOX_NORMALS[6] = {
    { 0.0f, -1.0f,  0.0f}, { 0.0f,  1.0f,  0.0f},
    {-1.0f,  0.0f,  0.0f}, { 1.0f,  0.0f,  0.0f},
    { 0.0f,  0.0f,  1.0f}, { 0.0f,  0.0f, -1.0f}
};

static void draw_entity_box(const View3D *v, float ex, float ey, float ez, float eyaw,
                            float lx, float ly, float lz,
                            float hx, float hy, float hz,
                            float pitch_rad,
                            uint32_t col, uint32_t ambient_shade, uint32_t tint, float dist_hint) {
    float cy = cosf(eyaw), sy = sinf(eyaw);
    float cp = cosf(pitch_rad), sp = sinf(pitch_rad);

    V3 wc[8];
    ProjV pc[8];
    const float sx_tbl[8] = {-1, 1, 1, -1, -1, 1, 1, -1};
    const float sy_tbl[8] = {-1,-1,-1, -1,  1, 1, 1,  1};
    const float sz_tbl[8] = {-1,-1, 1,  1, -1,-1, 1,  1};

    for (int i = 0; i < 8; i++) {
        float px = sx_tbl[i] * hx;
        float py = sy_tbl[i] * hy;
        float pz = sz_tbl[i] * hz;
        float rx = px * cp + pz * sp + lx;
        float ry = py + ly;
        float rz = -px * sp + pz * cp + lz;
        wc[i].x = ex + rx * cy - ry * sy;
        wc[i].y = ey + rx * sy + ry * cy;
        wc[i].z = ez + rz;
        if (!project_world(v, wc[i], &pc[i])) return;
    }

    const float sun_x = 0.42f, sun_y = 0.36f, sun_z = 0.83f;
    uint32_t base_c = tint ? fl_lerp_rgb(col, tint, 130) : col;

    for (int f = 0; f < 6; f++) {
        int i0 = BOX_QUADS[f][0], i1 = BOX_QUADS[f][1], i2 = BOX_QUADS[f][2], i3 = BOX_QUADS[f][3];
        V3 ln = BOX_NORMALS[f];
        float rnx = ln.x * cp + ln.z * sp;
        float rny = ln.y;
        float rnz = -ln.x * sp + ln.z * cp;
        float wnx = rnx * cy - rny * sy;
        float wny = rnx * sy + rny * cy;
        float wnz = rnz;

        float fcx = (wc[i0].x + wc[i2].x) * 0.5f;
        float fcy = (wc[i0].y + wc[i2].y) * 0.5f;
        float fcz = (wc[i0].z + wc[i2].z) * 0.5f;
        if (wnx * (v->cam_x - fcx) + wny * (v->cam_y - fcy) + wnz * (v->cam_z - fcz) <= 0.0f) continue;

        float ndotl = wnx * sun_x + wny * sun_y + wnz * sun_z;
        float lit_f = 0.60f + 0.40f * fl_clampf(ndotl, -0.35f, 1.0f);
        if (wnz > 0.7f) lit_f += 0.10f;
        uint32_t shade = (uint32_t)fl_clampi((int)((float)ambient_shade * lit_f), 68, 256);
        uint32_t fcol = m3d_fog_shade(base_c, shade, dist_hint, v->fog_col);

        rast_tri(v, pc[i0], pc[i1], pc[i2], fcol, true, 0);
        rast_tri(v, pc[i0], pc[i2], pc[i3], fcol, true, 0);
    }
}

/* Nano Banana 3 UV-Textured 3D Box with distinct Front (+X), Top (+Z), and Side textures! */
static void draw_entity_box_tex(const View3D *v, float ex, float ey, float ez, float eyaw,
                                float lx, float ly, float lz,
                                float hx, float hy, float hz,
                                float pitch_rad,
                                TexId tex_side, TexId tex_front, TexId tex_top,
                                uint32_t ambient_shade, uint32_t tint, float dist_hint, bool sheen) {
    if (!v->assets) {
        draw_entity_box(v, ex, ey, ez, eyaw, lx, ly, lz, hx, hy, hz, pitch_rad,
                        fl_rgb(120, 120, 110), ambient_shade, tint, dist_hint);
        return;
    }
    float cy = cosf(eyaw), sy = sinf(eyaw);
    float cp = cosf(pitch_rad), sp = sinf(pitch_rad);

    V3 wc[8];
    ProjV pc[8];
    const float sx_tbl[8] = {-1, 1, 1, -1, -1, 1, 1, -1};
    const float sy_tbl[8] = {-1,-1,-1, -1,  1, 1, 1,  1};
    const float sz_tbl[8] = {-1,-1, 1,  1, -1,-1, 1,  1};

    for (int i = 0; i < 8; i++) {
        float px = sx_tbl[i] * hx, py = sy_tbl[i] * hy, pz = sz_tbl[i] * hz;
        float rx = px * cp + pz * sp + lx;
        float ry = py + ly;
        float rz = -px * sp + pz * cp + lz;
        wc[i].x = ex + rx * cy - ry * sy;
        wc[i].y = ey + rx * sy + ry * cy;
        wc[i].z = ez + rz;
        if (!project_world(v, wc[i], &pc[i])) return;
    }

    const float sun_x = 0.42f, sun_y = 0.36f, sun_z = 0.83f;
    for (int f = 0; f < 6; f++) {
        int i0 = BOX_QUADS[f][0], i1 = BOX_QUADS[f][1], i2 = BOX_QUADS[f][2], i3 = BOX_QUADS[f][3];
        V3 ln = BOX_NORMALS[f];
        float rnx = ln.x * cp + ln.z * sp, rny = ln.y, rnz = -ln.x * sp + ln.z * cp;
        float wnx = rnx * cy - rny * sy, wny = rnx * sy + rny * cy, wnz = rnz;

        float fcx = (wc[i0].x + wc[i2].x) * 0.5f;
        float fcy = (wc[i0].y + wc[i2].y) * 0.5f;
        float fcz = (wc[i0].z + wc[i2].z) * 0.5f;
        if (wnx * (v->cam_x - fcx) + wny * (v->cam_y - fcy) + wnz * (v->cam_z - fcz) <= 0.0f) continue;

        float ndotl = wnx * sun_x + wny * sun_y + wnz * sun_z;
        float lit_f = 0.68f + 0.36f * fl_clampf(ndotl, -0.35f, 1.0f);
        if (wnz > 0.7f) lit_f += 0.10f;
        uint32_t shade = (uint32_t)fl_clampi((int)((float)ambient_shade * lit_f), 84, 256);
        uint32_t spec = (sheen && ndotl > 0.58f) ? (uint32_t)((ndotl - 0.58f) * 80.0f) : 0u;

        TexId tid = (f == 3) ? tex_front : ((f == 4) ? tex_top : tex_side);
        const uint32_t *tex = v->assets->textures[tid];
        rast_tri_tex(v, pc[i0], 0.02f, 0.98f, pc[i1], 0.98f, 0.98f, pc[i2], 0.98f, 0.02f,
                     tex, shade, spec, tint, dist_hint, true);
        rast_tri_tex(v, pc[i0], 0.02f, 0.98f, pc[i2], 0.98f, 0.02f, pc[i3], 0.02f, 0.02f,
                     tex, shade, spec, tint, dist_hint, true);
    }
}

/* 8-sided vertical cylinder / tapered cone in world space (helmets, fuel barrels, trunks, torsos!) */
static void draw_entity_cyl(const View3D *v, float ex, float ey, float z0, float z1,
                            float r0, float r1, float yaw,
                            uint32_t col, uint32_t ambient_shade, uint32_t tint, float dist_hint, bool sheen) {
    V3 bot[8], top[8];
    ProjV pb[8], pt[8];
    V3 top_c = {ex, ey, z1};
    ProjV ptc;
    if (!project_world(v, top_c, &ptc)) return;

    for (int i = 0; i < 8; i++) {
        float a = yaw + (float)i * (FL_TAU * 0.125f);
        float ca = cosf(a), sa = sinf(a);
        bot[i] = (V3){ex + ca * r0, ey + sa * r0, z0};
        top[i] = (V3){ex + ca * r1, ey + sa * r1, z1};
        if (!project_world(v, bot[i], &pb[i]) || !project_world(v, top[i], &pt[i])) return;
    }

    const float sun_x = 0.42f, sun_y = 0.36f, sun_z = 0.83f;
    uint32_t base_c = tint ? fl_lerp_rgb(col, tint, 130) : col;

    for (int i = 0; i < 8; i++) {
        int j = (i + 1) & 7;
        float a = yaw + ((float)i + 0.5f) * (FL_TAU * 0.125f);
        float wnx = cosf(a), wny = sinf(a), wnz = (r0 - r1) * 0.65f;
        float fcx = (bot[i].x + top[j].x) * 0.5f;
        float fcy = (bot[i].y + top[j].y) * 0.5f;
        float fcz = (z0 + z1) * 0.5f;
        if (wnx * (v->cam_x - fcx) + wny * (v->cam_y - fcy) + wnz * (v->cam_z - fcz) > 0.0f) {
            float ndotl = wnx * sun_x + wny * sun_y + wnz * sun_z;
            float lit_f = 0.58f + 0.42f * fl_clampf(ndotl, -0.35f, 1.0f);
            uint32_t shade = (uint32_t)fl_clampi((int)((float)ambient_shade * lit_f), 68, 256);
            uint32_t fcol = m3d_fog_shade(base_c, shade, dist_hint, v->fog_col);
            if (sheen && ndotl > 0.65f) fcol = add_spec(fcol, (uint32_t)((ndotl - 0.65f) * 95.0f));
            rast_tri(v, pb[i], pb[j], pt[j], fcol, true, 0);
            rast_tri(v, pb[i], pt[j], pt[i], fcol, true, 0);
        }
    }
    if (v->cam_z > z1) {
        uint32_t tcol = m3d_fog_shade(base_c, (uint32_t)fl_clampi((int)(ambient_shade * 1.08f), 80, 256), dist_hint, v->fog_col);
        if (sheen) tcol = add_spec(tcol, 16);
        for (int i = 0; i < 8; i++) {
            int j = (i + 1) & 7;
            rast_tri(v, ptc, pt[i], pt[j], tcol, true, 0);
        }
    }
}

/* Sculpted 6-sided tapered limb tube between two entity-local 3D points A and B!
   Replaces boxy arms/legs/rifle barrels with organic rounded low-poly humanoid shapes! */
static void draw_entity_limb(const View3D *v, float ex, float ey, float ez, float yaw,
                             float ax, float ay, float az, float r0,
                             float bx, float by, float bz, float r1,
                             uint32_t col, uint32_t ambient_shade, uint32_t tint, float dist_hint, bool sheen) {
    float cy = cosf(yaw), sy = sinf(yaw);
    V3 wa = {ex + ax * cy - ay * sy, ey + ax * sy + ay * cy, ez + az};
    V3 wb = {ex + bx * cy - by * sy, ey + bx * sy + by * cy, ez + bz};

    V3 dir = {wb.x - wa.x, wb.y - wa.y, wb.z - wa.z};
    float len = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len < 1e-4f) return;
    dir.x /= len; dir.y /= len; dir.z /= len;

    V3 up = (fabsf(dir.z) < 0.90f) ? (V3){0.0f, 0.0f, 1.0f} : (V3){1.0f, 0.0f, 0.0f};
    V3 u = {up.y * dir.z - up.z * dir.y, up.z * dir.x - up.x * dir.z, up.x * dir.y - up.y * dir.x};
    float ulen = sqrtf(u.x * u.x + u.y * u.y + u.z * u.z);
    u.x /= ulen; u.y /= ulen; u.z /= ulen;
    V3 w = {dir.y * u.z - dir.z * u.y, dir.z * u.x - dir.x * u.z, dir.x * u.y - dir.y * u.x};

    V3 v0[6], v1[6];
    ProjV p0[6], p1[6];
    for (int i = 0; i < 6; i++) {
        float ang = (float)i * (FL_TAU / 6.0f);
        float cs = cosf(ang), sn = sinf(ang);
        float ox = u.x * cs + w.x * sn;
        float oy = u.y * cs + w.y * sn;
        float oz = u.z * cs + w.z * sn;
        v0[i] = (V3){wa.x + ox * r0, wa.y + oy * r0, wa.z + oz * r0};
        v1[i] = (V3){wb.x + ox * r1, wb.y + oy * r1, wb.z + oz * r1};
        if (!project_world(v, v0[i], &p0[i]) || !project_world(v, v1[i], &p1[i])) return;
    }

    const float sun_x = 0.42f, sun_y = 0.36f, sun_z = 0.83f;
    uint32_t base_c = tint ? fl_lerp_rgb(col, tint, 130) : col;

    for (int i = 0; i < 6; i++) {
        int j = (i + 1) % 6;
        float ang = ((float)i + 0.5f) * (FL_TAU / 6.0f);
        float cs = cosf(ang), sn = sinf(ang);
        float wnx = u.x * cs + w.x * sn;
        float wny = u.y * cs + w.y * sn;
        float wnz = u.z * cs + w.z * sn;
        float fcx = (v0[i].x + v1[j].x) * 0.5f;
        float fcy = (v0[i].y + v1[j].y) * 0.5f;
        float fcz = (v0[i].z + v1[j].z) * 0.5f;
        if (wnx * (v->cam_x - fcx) + wny * (v->cam_y - fcy) + wnz * (v->cam_z - fcz) > 0.0f) {
            float ndotl = wnx * sun_x + wny * sun_y + wnz * sun_z;
            float lit_f = 0.58f + 0.42f * fl_clampf(ndotl, -0.35f, 1.0f);
            uint32_t shade = (uint32_t)fl_clampi((int)((float)ambient_shade * lit_f), 68, 256);
            uint32_t fcol = m3d_fog_shade(base_c, shade, dist_hint, v->fog_col);
            if (sheen && ndotl > 0.65f) fcol = add_spec(fcol, (uint32_t)((ndotl - 0.65f) * 90.0f));
            rast_tri(v, p0[i], p0[j], p1[j], fcol, true, 0);
            rast_tri(v, p0[i], p1[j], p1[i], fcol, true, 0);
        }
    }
}

/* Fast translucent ground contact shadow at elevation wz */
static void draw_ground_shadow(const View3D *v, float wx, float wy, float wz, float rad) {
    float dx = wx - v->cam_x, dy = wy - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.30f || tz_c > 26.0f) return;

    ProjV p0, p1, p2, p3;
    float sz = wz + 0.015f;
    if (!project_world(v, (V3){wx - rad, wy - rad, sz}, &p0)) return;
    if (!project_world(v, (V3){wx + rad, wy - rad, sz}, &p1)) return;
    if (!project_world(v, (V3){wx + rad, wy + rad, sz}, &p2)) return;
    if (!project_world(v, (V3){wx - rad, wy + rad, sz}, &p3)) return;

    int W = v->w, H = v->h;
    int minx = fl_clampi((int)floorf(fminf(fminf(p0.sx, p1.sx), fminf(p2.sx, p3.sx))), 0, W - 1);
    int maxx = fl_clampi((int)ceilf(fmaxf(fmaxf(p0.sx, p1.sx), fmaxf(p2.sx, p3.sx))),  0, W - 1);
    int miny = fl_clampi((int)floorf(fminf(fminf(p0.sy, p1.sy), fminf(p2.sy, p3.sy))), 0, H - 1);
    int maxy = fl_clampi((int)ceilf(fmaxf(fmaxf(p0.sy, p1.sy), fmaxf(p2.sy, p3.sy))),  0, H - 1);
    if (minx >= maxx || miny >= maxy) return;

    float cx = (float)(minx + maxx) * 0.5f;
    float cy = (float)(miny + maxy) * 0.5f;
    float rx = fmaxf(1.0f, (float)(maxx - minx) * 0.5f);
    float ry = fmaxf(1.0f, (float)(maxy - miny) * 0.5f);
    uint16_t zq = m3d_encode_z(tz_c + 0.14f);

    for (int y = miny; y <= maxy; y++) {
        float ny = ((float)y - cy) / ry;
        float ny2 = ny * ny;
        uint32_t *fb_row = &v->fb[y * W];
        uint16_t *zb_row = &v->zbuf[y * W];
        for (int x = minx; x <= maxx; x++) {
            float nx = ((float)x - cx) / rx;
            if (nx * nx + ny2 <= 1.0f && zq <= zb_row[x] + 120) {
                fb_row[x] = fl_shade(fb_row[x], 150);
            }
        }
    }
}

/* ============================================================================
   1. SCULPTED HUMANOID 3D WWII SOLDIER (TAPERED LIMBS, CHEST RIGGING, HEAD, HELMET)
   ============================================================================ */
void mesh3d_draw_soldier(const View3D *v, float wx, float wy, float wz, float yaw,
                         Side side, SoldierPose pose, float anim_t,
                         uint32_t ambient_shade, uint32_t hurt_tint,
                         bool friendly_marker, bool is_smg, bool helmet_off,
                         bool is_bomber, float hp_ratio) {
    float dx = wx - v->cam_x;
    float dy = wy - v->cam_y;
    float dist2 = dx * dx + dy * dy;
    if (dist2 > M3D_MAX_DIST * M3D_MAX_DIST) return;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.25f || tz_c > M3D_MAX_DIST) return;

    float sc = is_bomber ? 1.24f : 1.0f;
    TexId tunic_tex = is_bomber ? TEX_SOLDIER_BOMBER :
                      ((side == SIDE_ATTACKER) ? TEX_SOLDIER_GER : TEX_SOLDIER_POL);

    uint32_t tunic   = is_bomber ? fl_rgb(68, 72, 74) : ((side == SIDE_ATTACKER) ? fl_rgb(92, 110, 96) : fl_rgb(150, 136, 82));
    uint32_t pants   = is_bomber ? fl_rgb(52, 56, 58) : ((side == SIDE_ATTACKER) ? fl_rgb(70, 80, 78)  : fl_rgb(116, 104, 66));
    uint32_t helmet  = is_bomber ? fl_rgb(46, 50, 54) : ((side == SIDE_ATTACKER) ? fl_rgb(64, 74, 78)  : fl_rgb(104, 100, 62));
    uint32_t boots   = (side == SIDE_ATTACKER) ? fl_rgb(32, 32, 36) : fl_rgb(68, 46, 28);
    uint32_t gear    = is_bomber ? fl_rgb(218, 174, 48) : ((side == SIDE_ATTACKER) ? fl_rgb(44, 40, 36) : fl_rgb(86, 60, 34));
    uint32_t accent  = is_bomber ? fl_rgb(232, 72, 48) : ((side == SIDE_ATTACKER) ? fl_rgb(204, 212, 208) : fl_rgb(220, 56, 48));
    uint32_t skin    = fl_rgb(208, 166, 134);
    uint32_t hair    = fl_rgb(56, 42, 30);
    uint32_t wood    = fl_rgb(124, 78, 42);
    uint32_t steel   = fl_rgb(58, 64, 72);

    if (pose == POSE_DEAD) {
        draw_entity_limb(v, wx, wy, wz, yaw, -0.34f, -0.05f, 0.05f, 0.042f * sc, -0.04f, -0.04f, 0.06f, 0.055f * sc, pants, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_limb(v, wx, wy, wz, yaw, -0.34f,  0.05f, 0.05f, 0.042f * sc, -0.04f,  0.04f, 0.06f, 0.055f * sc, pants, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_box_tex(v, wx, wy, wz, yaw, 0.12f, 0.0f, 0.08f, 0.15f * sc, 0.11f * sc, 0.07f * sc, 0.0f,
                            tunic_tex, tunic_tex, tunic_tex, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_limb(v, wx, wy, wz, yaw,  0.26f,  0.00f, 0.08f, 0.062f * sc,  0.38f,  0.00f, 0.08f, 0.058f * sc, helmet_off ? skin : helmet, ambient_shade, hurt_tint, tz_c, !helmet_off);
        return;
    }

    bool crouch = (pose == POSE_CROUCH);
    bool firing = (pose == POSE_FIRE);
    float stride = (pose == POSE_WALK_A || pose == POSE_WALK_B) ? sinf(anim_t * 2.4f) : 0.0f;
    float z_drop = crouch ? -0.20f : 0.0f;

    if (tz_c > 26.0f) {
        draw_entity_cyl(v, wx, wy, wz, wz + 0.42f * sc + z_drop * 0.5f, 0.095f * sc, 0.110f * sc, yaw, pants, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_box_tex(v, wx, wy, wz, yaw, 0.0f, 0.0f, (0.58f * sc) + z_drop * 0.8f, 0.105f * sc, 0.135f * sc, 0.17f * sc, 0.0f,
                            tunic_tex, tunic_tex, tunic_tex, ambient_shade, hurt_tint, tz_c, is_bomber);
        draw_entity_cyl(v, wx, wy, wz + 0.74f * sc + z_drop, wz + 0.88f * sc + z_drop, 0.058f * sc, 0.062f * sc, yaw, skin, ambient_shade, hurt_tint, tz_c, false);
        if (!helmet_off) {
            draw_entity_cyl(v, wx, wy, wz + 0.85f * sc + z_drop, wz + 0.94f * sc + z_drop, 0.096f * sc, 0.052f * sc, yaw, helmet, ambient_shade, hurt_tint, tz_c, true);
        }
        if (firing) {
            draw_entity_limb(v, wx, wy, wz, yaw, 0.30f, 0.05f, 0.62f * sc + z_drop, 0.025f, 0.46f, 0.05f, 0.62f * sc + z_drop, 0.01f, fl_rgb(255, 224, 96), 256, 0, tz_c, false);
        }
    } else {
        draw_ground_shadow(v, wx, wy, wz, 0.28f * sc);

        float hip_z  = 0.43f * sc + z_drop;
        float knee_z = (crouch ? 0.16f : 0.23f) * sc;
        float lf_x =  stride * 0.16f;
        float rf_x = -stride * 0.16f;
        float lk_x =  stride * 0.11f + (crouch ? 0.12f : 0.03f);
        float rk_x = -stride * 0.11f + (crouch ? 0.06f : 0.03f);

        draw_entity_limb(v, wx, wy, wz, yaw, 0.0f, -0.065f * sc, hip_z, 0.058f * sc, lk_x, -0.065f * sc, knee_z, 0.045f * sc, pants, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_limb(v, wx, wy, wz, yaw, 0.0f,  0.065f * sc, hip_z, 0.058f * sc, rk_x,  0.065f * sc, knee_z, 0.045f * sc, pants, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_limb(v, wx, wy, wz, yaw, lk_x, -0.065f * sc, knee_z, 0.044f * sc, lf_x, -0.065f * sc, 0.055f, 0.040f * sc, boots, ambient_shade, hurt_tint, tz_c, true);
        draw_entity_limb(v, wx, wy, wz, yaw, rk_x,  0.065f * sc, knee_z, 0.044f * sc, rf_x,  0.065f * sc, 0.055f, 0.040f * sc, boots, ambient_shade, hurt_tint, tz_c, true);
        draw_entity_limb(v, wx, wy, wz, yaw, lf_x - 0.01f, -0.065f * sc, 0.036f, 0.038f * sc, lf_x + 0.08f, -0.065f * sc, 0.028f, 0.028f * sc, boots, ambient_shade, hurt_tint, tz_c, true);
        draw_entity_limb(v, wx, wy, wz, yaw, rf_x - 0.01f,  0.065f * sc, 0.036f, 0.038f * sc, rf_x + 0.08f,  0.065f * sc, 0.028f, 0.028f * sc, boots, ambient_shade, hurt_tint, tz_c, true);

        /* 2. NANO BANANA 3 UV-TEXTURED SOLDIER TORSO (Wool Tunic + Y-Straps OR Bomber Juggernaut Steel Plate!) */
        float waist_z = hip_z + 0.04f * sc;
        float chest_z = hip_z + 0.27f * sc;
        draw_entity_box_tex(v, wx, wy, wz, yaw, 0.0f, 0.0f, waist_z + 0.13f * sc,
                            0.105f * sc, 0.135f * sc, 0.165f * sc, 0.0f,
                            tunic_tex, tunic_tex, tunic_tex, ambient_shade, hurt_tint, tz_c, is_bomber);
        if (is_bomber) {
            draw_entity_box_tex(v, wx, wy, wz, yaw, 0.0f, -0.175f * sc, chest_z, 0.085f, 0.065f, 0.085f, 0.0f,
                                TEX_SOLDIER_BOMBER, TEX_SOLDIER_BOMBER, TEX_HELMET_STEEL, ambient_shade, hurt_tint, tz_c, true);
            draw_entity_box_tex(v, wx, wy, wz, yaw, 0.0f,  0.175f * sc, chest_z, 0.085f, 0.065f, 0.085f, 0.0f,
                                TEX_SOLDIER_BOMBER, TEX_SOLDIER_BOMBER, TEX_HELMET_STEEL, ambient_shade, hurt_tint, tz_c, true);
            draw_entity_box_tex(v, wx, wy, wz, yaw, -0.15f * sc, 0.0f, waist_z + 0.15f * sc, 0.07f, 0.11f, 0.14f, 0.0f,
                                TEX_AMMO_CRATE, TEX_AMMO_CRATE, TEX_AMMO_CRATE, ambient_shade, hurt_tint, tz_c, false);
        } else {
            draw_entity_limb(v, wx, wy, wz, yaw, 0.0f, -0.145f, chest_z, 0.050f, 0.0f, 0.145f, chest_z, 0.050f, tunic, ambient_shade, hurt_tint, tz_c, false);
            draw_entity_box_tex(v, wx, wy, wz, yaw, -0.12f, 0.0f, waist_z + 0.14f, 0.045f, 0.085f, 0.095f, 0.0f,
                                TEX_JEEP_INTERIOR, TEX_JEEP_INTERIOR, TEX_JEEP_INTERIOR, ambient_shade, hurt_tint, tz_c, false);
        }
        draw_entity_cyl(v, wx, wy, wz + chest_z + 0.025f * sc, wz + chest_z + 0.060f * sc, 0.072f * sc, 0.056f * sc, yaw, accent, ambient_shade, hurt_tint, tz_c, false);

        /* 3. Articulated Arms + Weapon (Heavy Bomber carries massive Grenade/Rocket Launcher!) */
        float aim_z = chest_z - 0.02f;
        float recoil_x = firing ? -0.025f : 0.0f;
        draw_entity_limb(v, wx, wy, wz, yaw, 0.00f,  0.140f * sc, chest_z, 0.044f * sc, 0.09f * sc,  0.148f * sc, aim_z - 0.08f, 0.036f * sc, tunic, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_limb(v, wx, wy, wz, yaw, 0.09f * sc,  0.148f * sc, aim_z - 0.08f, 0.035f * sc, 0.17f * sc + recoil_x, 0.058f, aim_z - 0.02f, 0.028f * sc, skin, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_limb(v, wx, wy, wz, yaw, 0.00f, -0.140f * sc, chest_z, 0.044f * sc, 0.12f * sc, -0.120f * sc, aim_z - 0.07f, 0.036f * sc, tunic, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_limb(v, wx, wy, wz, yaw, 0.12f * sc, -0.120f * sc, aim_z - 0.07f, 0.035f * sc, 0.28f * sc + recoil_x, 0.038f, aim_z - 0.01f, 0.028f * sc, skin, ambient_shade, hurt_tint, tz_c, false);

        if (is_bomber) {
            draw_entity_limb(v, wx, wy, wz, yaw, 0.04f + recoil_x, 0.06f, aim_z + 0.04f, 0.044f, 0.56f + recoil_x, 0.06f, aim_z + 0.04f, 0.048f, fl_rgb(76, 86, 62), ambient_shade, 0, tz_c, true);
            draw_entity_limb(v, wx, wy, wz, yaw, 0.54f + recoil_x, 0.06f, aim_z + 0.04f, 0.062f, 0.68f + recoil_x, 0.06f, aim_z + 0.04f, 0.022f, gear, 250, 0, tz_c, true);
        } else if (is_smg) {
            draw_entity_limb(v, wx, wy, wz, yaw, 0.10f + recoil_x, 0.05f, aim_z, 0.022f, 0.42f + recoil_x, 0.05f, aim_z, 0.013f, steel, ambient_shade, 0, tz_c, true);
            draw_entity_limb(v, wx, wy, wz, yaw, 0.28f + recoil_x, 0.05f, aim_z - 0.01f, 0.013f, 0.29f + recoil_x, 0.05f, aim_z - 0.13f, 0.011f, steel, ambient_shade, 0, tz_c, true);
        } else {
            draw_entity_limb(v, wx, wy, wz, yaw, 0.05f + recoil_x, 0.05f, aim_z - 0.02f, 0.024f, 0.34f + recoil_x, 0.05f, aim_z, 0.018f, wood, ambient_shade, 0, tz_c, false);
            draw_entity_limb(v, wx, wy, wz, yaw, 0.32f + recoil_x, 0.05f, aim_z + 0.008f, 0.012f, 0.54f + recoil_x, 0.05f, aim_z + 0.008f, 0.009f, steel, ambient_shade, 0, tz_c, true);
        }
        if (firing) {
            float mz_x = is_bomber ? 0.70f : (is_smg ? 0.46f : 0.56f);
            draw_entity_limb(v, wx, wy, wz, yaw, mz_x, 0.05f, aim_z + 0.02f, 0.042f, mz_x + 0.16f, 0.05f, aim_z + 0.02f, 0.006f, fl_rgb(255, 224, 96), 256, 0, tz_c, false);
        }

        /* 4. Sculpted Head + Nano Banana 3 Textured Steel Helmet! */
        float head_base = chest_z + 0.055f * sc;
        draw_entity_cyl(v, wx, wy, wz + head_base, wz + head_base + 0.05f * sc, 0.048f * sc, 0.064f * sc, yaw, skin, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_cyl(v, wx, wy, wz + head_base + 0.05f * sc, wz + head_base + 0.135f * sc, 0.066f * sc, 0.062f * sc, yaw, skin, ambient_shade, hurt_tint, tz_c, false);
        draw_entity_box(v, wx, wy, wz, yaw, 0.060f * sc, 0.0f, head_base + 0.095f * sc, 0.008f, 0.044f * sc, 0.013f, 0.0f, fl_rgb(48, 36, 28), ambient_shade, hurt_tint, tz_c);
        if (!helmet_off) {
            draw_entity_box_tex(v, wx, wy, wz, yaw, 0.0f, 0.0f, head_base + 0.145f * sc,
                                0.088f * sc, 0.088f * sc, 0.055f * sc, 0.0f,
                                TEX_HELMET_STEEL, TEX_HELMET_STEEL, TEX_HELMET_STEEL, ambient_shade, hurt_tint, tz_c, true);
        } else {
            draw_entity_cyl(v, wx, wy, wz + head_base + 0.125f * sc, wz + head_base + 0.165f * sc, 0.066f * sc, 0.042f * sc, yaw, hair, ambient_shade, hurt_tint, tz_c, false);
        }
    }

    if (is_bomber && !friendly_marker) {
        ProjV top_p;
        if (project_world(v, (V3){wx, wy, wz + 1.24f * sc + z_drop}, &top_p)) {
            int cx = (int)top_p.sx, cy = (int)top_p.sy - 6;
            int bw = 34;
            if (cx > bw && cx < v->w - bw && cy > 14 && cy < v->h - 10) {
                int fill = (int)(fl_clampf(hp_ratio, 0.0f, 1.0f) * (float)(bw - 2));
                for (int yy = cy - 3; yy <= cy + 2; yy++)
                    for (int xx = cx - bw / 2; xx < cx + bw / 2; xx++) v->fb[yy * v->w + xx] = fl_rgb(24, 14, 14);
                for (int yy = cy - 2; yy <= cy + 1; yy++)
                    for (int xx = cx - bw / 2 + 1; xx < cx - bw / 2 + 1 + fill; xx++) v->fb[yy * v->w + xx] = fl_rgb(246, 76, 46);
            }
        }
    } else if (friendly_marker && tz_c < 34.0f) {
        ProjV top_p;
        if (project_world(v, (V3){wx, wy, wz + 1.08f * sc + z_drop}, &top_p)) {
            int cx = (int)top_p.sx, cy = (int)top_p.sy - 5;
            uint16_t zq = m3d_encode_z(top_p.tz);
            if (cx > 5 && cx < v->w - 5 && cy > 5 && cy < v->h - 5 && zq < v->zbuf[cy * v->w + cx]) {
                uint32_t mcol = fl_rgb(154, 224, 138);
                for (int k = -2; k <= 2; k++) v->fb[(cy - 1) * v->w + cx + k] = mcol;
                for (int k = -1; k <= 1; k++) v->fb[cy * v->w + cx + k] = mcol;
                v->fb[(cy + 1) * v->w + cx] = mcol;
            }
        }
    }
}

/* ============================================================================
   2. NANO BANANA 3 ORNATE 3D LOOT CHESTS + ANIMATED LID + RARITY LIGHT PILLAR!
   ============================================================================ */
void mesh3d_draw_loot_crate(const View3D *v, const LootCrate *cr, uint32_t ambient_shade) {
    if (!cr->active) return;
    float dx = cr->x - v->cam_x;
    float dy = cr->y - v->cam_y;
    float dist2 = dx * dx + dy * dy;
    if (dist2 > M3D_MAX_DIST * M3D_MAX_DIST) return;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.25f || tz_c > M3D_MAX_DIST) return;

    float pulse = 0.5f + 0.5f * sinf(v->time * 5.2f + cr->x);
    uint32_t rar_col = game_rarity_color(cr->rarity);
    TexId body_tex = (cr->rarity >= RARITY_EPIC) ? TEX_CHEST_LEGEND : TEX_CHEST_FRONT;
    TexId lid_tex  = (cr->rarity >= RARITY_LEGENDARY) ? TEX_CHEST_LEGEND : TEX_CHEST_LID;

    if (!cr->opened) {
        draw_ground_shadow(v, cr->x, cr->y, cr->z, 0.42f);
        draw_entity_box_tex(v, cr->x, cr->y, cr->z, 0.35f, 0.0f, 0.0f, 0.20f, 0.34f, 0.24f, 0.20f, 0.0f,
                            body_tex, body_tex, lid_tex, 250, 0, tz_c, true);
        draw_entity_box_tex(v, cr->x, cr->y, cr->z, 0.35f, 0.0f, 0.0f, 0.43f, 0.36f, 0.25f, 0.065f, 0.0f,
                            lid_tex, body_tex, lid_tex, 256, 0, tz_c, true);
        ProjV b0, b1, t0, t1;
        float w_b = 0.16f + pulse * 0.06f;
        if (project_world(v, (V3){cr->x - v->plane_x * w_b, cr->y - v->plane_y * w_b, cr->z + 0.48f}, &b0) &&
            project_world(v, (V3){cr->x + v->plane_x * w_b, cr->y + v->plane_y * w_b, cr->z + 0.48f}, &b1) &&
            project_world(v, (V3){cr->x - v->plane_x * w_b * 0.4f, cr->y - v->plane_y * w_b * 0.4f, cr->z + 1.55f + pulse * 0.25f}, &t0) &&
            project_world(v, (V3){cr->x + v->plane_x * w_b * 0.4f, cr->y + v->plane_y * w_b * 0.4f, cr->z + 1.55f + pulse * 0.25f}, &t1)) {
            uint32_t a = (uint32_t)(52 + pulse * 44.0f);
            rast_tri_glow(v, b0, b1, t1, fl_rgb(255, 214, 78), a);
            rast_tri_glow(v, b0, t1, t0, fl_rgb(255, 214, 78), a);
        }
    } else {
        draw_ground_shadow(v, cr->x, cr->y, cr->z, 0.42f);
        draw_entity_box_tex(v, cr->x, cr->y, cr->z, 0.35f, 0.0f, 0.0f, 0.18f, 0.34f, 0.24f, 0.18f, 0.0f,
                            body_tex, body_tex, TEX_SCORCH_RUBBLE, ambient_shade, 0, tz_c, false);
        if (cr->beam_t > 0.0f) {
            draw_entity_box(v, cr->x, cr->y, cr->z, 0.35f, 0.0f, 0.0f, 0.34f, 0.26f, 0.16f, 0.03f, 0.0f, rar_col, 256, 0, tz_c);
        }
        float ang = cr->open_anim * 1.45f;
        float lid_y = -0.20f - sinf(ang) * 0.14f;
        float lid_z = 0.40f + sinf(ang) * 0.18f;
        draw_entity_box_tex(v, cr->x, cr->y, cr->z, 0.35f, 0.0f, lid_y, lid_z, 0.35f, 0.20f, 0.05f, -ang,
                            lid_tex, lid_tex, lid_tex, ambient_shade, 0, tz_c, true);
        if (cr->beam_t > 0.0f) {
            float fade = fl_clampf(cr->beam_t / 1.2f, 0.0f, 1.0f);
            float bw = 0.18f + (1.0f - fade) * 0.08f;
            float bh = 4.6f * (0.35f + 0.65f * cr->open_anim);
            ProjV b0, b1, t0, t1;
            if (project_world(v, (V3){cr->x - v->plane_x * bw, cr->y - v->plane_y * bw, cr->z + 0.36f}, &b0) &&
                project_world(v, (V3){cr->x + v->plane_x * bw, cr->y + v->plane_y * bw, cr->z + 0.36f}, &b1) &&
                project_world(v, (V3){cr->x - v->plane_x * bw * 0.65f, cr->y - v->plane_y * bw * 0.65f, cr->z + bh}, &t0) &&
                project_world(v, (V3){cr->x + v->plane_x * bw * 0.65f, cr->y + v->plane_y * bw * 0.65f, cr->z + bh}, &t1)) {
                uint32_t alpha = (uint32_t)(fade * 145.0f);
                rast_tri_glow(v, b0, b1, t1, rar_col, alpha);
                rast_tri_glow(v, b0, t1, t0, rar_col, alpha);
            }
        }
    }
}

void mesh3d_draw_flying_helmet(const View3D *v, const FlyingHelmet *fh, uint32_t ambient_shade) {
    if (!fh->active) return;
    float dx = fh->x - v->cam_x, dy = fh->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.20f || tz_c > M3D_MAX_DIST) return;
    uint32_t hcol = (fh->side == SIDE_ATTACKER) ? fl_rgb(72, 82, 88) : fl_rgb(112, 108, 68);
    draw_entity_cyl(v, fh->x, fh->y, fh->z - 0.03f, fh->z + 0.06f, 0.105f, 0.052f, fh->spin, hcol, ambient_shade, 0, tz_c, true);
}

void mesh3d_draw_decal(const View3D *v, const BulletDecal *dc) {
    if (!dc->active) return;
    float dx = dc->x - v->cam_x, dy = dc->y - v->cam_y;
    if (dx * dx + dy * dy > 22.0f * 22.0f) return;
    /* Backface cull decal against wall normal */
    if (dc->nx * (v->cam_x - dc->x) + dc->ny * (v->cam_y - dc->y) <= 0.0f) return;
    ProjV p;
    if (!project_world(v, (V3){dc->x, dc->y, dc->z}, &p)) return;
    if (p.tz <= 0.20f || p.tz > 22.0f) return;

    int cx = (int)p.sx, cy = (int)p.sy;
    int r = fl_clampi((int)(v->proj_scale * 0.038f / p.tz), 1, 5);
    uint16_t zq = m3d_encode_z(p.tz - 0.04f);
    for (int y = cy - r; y <= cy + r; y++) {
        if (y < 0 || y >= v->h) continue;
        for (int x = cx - r; x <= cx + r; x++) {
            if (x < 0 || x >= v->w) continue;
            int d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (d2 <= r * r && zq <= v->zbuf[y * v->w + x] + 48) {
                v->fb[y * v->w + x] = (d2 <= (r * r) / 3) ? fl_rgb(18, 16, 16) : fl_shade(v->fb[y * v->w + x], 130);
            }
        }
    }
}

/* ============================================================================
   3. TRUE 3D ENVIRONMENTAL PROPS (ELEVATION-AWARE)
   ============================================================================ */
void mesh3d_draw_prop(const View3D *v, const MapProp *pr, float wz, uint32_t ambient_shade) {
    float dx = pr->x - v->cam_x;
    float dy = pr->y - v->cam_y;
    float dist2 = dx * dx + dy * dy;
    if (dist2 > M3D_MAX_DIST * M3D_MAX_DIST) return;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.25f || tz_c > M3D_MAX_DIST) return;

    float s = pr->scale;
    switch (pr->kind) {
        case PROP_CRATE:
            draw_ground_shadow(v, pr->x, pr->y, wz, 0.30f * s);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.25f, 0.0f, 0.0f, 0.22f * s, 0.24f * s, 0.24f * s, 0.22f * s, 0.0f,
                                TEX_AMMO_CRATE, TEX_AMMO_CRATE, TEX_AMMO_CRATE, ambient_shade, 0, tz_c, false);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.25f, 0.0f, 0.0f, 0.45f * s, 0.26f * s, 0.26f * s, 0.03f * s, 0.0f,
                                TEX_GUN_WOOD, TEX_GUN_WOOD, TEX_GUN_WOOD, ambient_shade, 0, tz_c, false);
            break;

        case PROP_BARREL:
            draw_ground_shadow(v, pr->x, pr->y, wz, 0.26f * s);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.35f, 0.0f, 0.0f, 0.25f * s, 0.19f * s, 0.19f * s, 0.25f * s, 0.0f,
                                TEX_CARGO_HULL, TEX_CARGO_HULL, TEX_GUN_METAL, ambient_shade, fl_rgb(176, 32, 28), tz_c, true);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.35f, 0.0f, 0.0f, 0.25f * s, 0.205f * s, 0.205f * s, 0.045f * s, 0.0f,
                                TEX_GUN_GOLD, TEX_GUN_GOLD, TEX_GUN_GOLD, 250, 0, tz_c, true);
            break;

        case PROP_LAMP:
            /* Ornate Kaunas Cast-Iron Street Lamp with multi-pane glowing lantern */
            draw_ground_shadow(v, pr->x, pr->y, wz, 0.18f);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.0f, 0.0f, 0.0f, 0.16f, 0.10f, 0.10f, 0.16f, 0.0f,
                                TEX_GUN_METAL, TEX_GUN_METAL, TEX_GUN_METAL, ambient_shade, 0, tz_c, true);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.0f, 0.0f, 0.0f, 0.90f, 0.042f, 0.042f, 0.62f, 0.0f,
                                TEX_GUN_METAL, TEX_GUN_METAL, TEX_GUN_METAL, ambient_shade, 0, tz_c, true);
            draw_entity_box(v, pr->x, pr->y, wz, 0.0f, 0.0f, 0.0f, 1.60f, 0.095f, 0.095f, 0.11f, 0.0f,
                            fl_rgb(255, 232, 162), 256, 0, tz_c);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.0f, 0.0f, 0.0f, 1.74f, 0.13f, 0.13f, 0.035f, 0.0f,
                                TEX_COPPER_DOME, TEX_COPPER_DOME, TEX_COPPER_DOME, ambient_shade, 0, tz_c, true);
            break;

        case PROP_TREE: {
            /* Textured Kaunas Linden Tree: furrowed bark trunk + 9 layered leafy foliage micro-boxes! */
            draw_ground_shadow(v, pr->x, pr->y, wz, 0.62f * s);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.2f, 0.0f, 0.0f, 0.48f * s, 0.11f * s, 0.11f * s, 0.48f * s, 0.0f,
                                TEX_LINDEN_BARK, TEX_LINDEN_BARK, TEX_LINDEN_BARK, ambient_shade, 0, tz_c, false);
            static const float LO[9][4] = {
                { 0.00f,  0.00f, 1.18f, 0.36f },
                { 0.28f,  0.16f, 1.06f, 0.26f },
                {-0.28f,  0.18f, 1.08f, 0.26f },
                { 0.18f, -0.28f, 1.05f, 0.25f },
                {-0.22f, -0.24f, 1.10f, 0.25f },
                { 0.16f,  0.14f, 1.42f, 0.24f },
                {-0.18f, -0.14f, 1.44f, 0.24f },
                { 0.00f,  0.00f, 1.64f, 0.20f },
                {-0.06f,  0.22f, 1.34f, 0.22f }
            };
            float rot = pr->x * 0.7f + pr->y * 0.4f;
            int nleaf = (tz_c < 22.0f) ? 9 : 4;
            for (int k = 0; k < nleaf; k++) {
                float r = LO[k][3] * s;
                draw_entity_box_tex(v, pr->x, pr->y, wz, rot + (float)k * 0.6f,
                                    LO[k][0] * s, LO[k][1] * s, LO[k][2] * s,
                                    r, r, r * 0.78f, 0.0f,
                                    TEX_LINDEN_LEAF, TEX_LINDEN_LEAF, TEX_LINDEN_LEAF,
                                    (uint32_t)fl_clampi((int)ambient_shade + ((k & 1) ? 14 : -10), 110, 256), 0, tz_c, false);
            }
            break;
        }

        case PROP_RUBBLE_PILE:
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.4f,  0.00f,  0.00f, 0.09f * s, 0.24f * s, 0.20f * s, 0.09f * s, 0.0f,
                                TEX_SCORCH_RUBBLE, TEX_SCORCH_RUBBLE, TEX_SCORCH_RUBBLE, ambient_shade, 0, tz_c, false);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 1.1f,  0.11f, -0.09f, 0.16f * s, 0.13f * s, 0.11f * s, 0.08f * s, 0.2f,
                                TEX_KAUNAS_BRICK, TEX_KAUNAS_BRICK, TEX_KAUNAS_BRICK, ambient_shade, 0, tz_c, false);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 2.0f, -0.13f,  0.10f, 0.13f * s, 0.12f * s, 0.12f * s, 0.07f * s, -0.15f,
                                TEX_SCORCH_RUBBLE, TEX_SCORCH_RUBBLE, TEX_SCORCH_RUBBLE, ambient_shade, 0, tz_c, false);
            break;

        case PROP_SMOKE_FIRE: {
            /* MULTI-BOX MICRO-VOXEL BONFIRE: 5 crossed charred logs + 16 tiny flickering rising flame/spark micro-boxes! */
            draw_ground_shadow(v, pr->x, pr->y, wz, 0.44f * s);
            for (int lg = 0; lg < 5; lg++) {
                float a = (float)lg * (FL_TAU / 5.0f) + 0.3f;
                draw_entity_box_tex(v, pr->x, pr->y, wz, a, 0.06f * s, 0.0f, 0.08f * s,
                                    0.26f * s, 0.055f * s, 0.055f * s, 0.26f,
                                    TEX_BONFIRE_LOGS, TEX_BONFIRE_LOGS, TEX_BONFIRE_LOGS, 238, 0, tz_c, false);
            }
            int nfl = (tz_c < 20.0f) ? 16 : 8;
            for (int f = 0; f < nfl; f++) {
                float ph = fmodf(v->time * (2.6f + (float)(f & 3) * 0.7f) + (float)f * 0.37f, 1.0f);
                float ang = (float)f * 2.399f + v->time * 1.4f;
                float rad = (1.0f - ph * 0.65f) * 0.20f * s;
                float ox = cosf(ang) * rad;
                float oy = sinf(ang) * rad;
                float oz = (0.10f + ph * 0.56f) * s;
                float sz = (0.068f * (1.0f - ph * 0.68f)) * s;
                uint32_t fc = (ph < 0.28f) ? fl_rgb(255, 242, 148)
                            : ((ph < 0.62f) ? fl_rgb(255, 134, 32) : fl_rgb(218, 48, 22));
                draw_entity_box(v, pr->x, pr->y, wz, ang, ox, oy, oz, sz, sz, sz * 1.35f, ph * 0.8f, fc, 256, 0, tz_c);
            }
            break;
        }

        case PROP_FOUNTAIN: {
            /* Iconic Kaunas Laisves Aleja Circular Granite Fountain with animated turquoise water jets! */
            draw_ground_shadow(v, pr->x, pr->y, wz, 1.45f * s);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.0f, 0.0f, 0.0f, 0.16f * s, 1.15f * s, 1.15f * s, 0.16f * s, 0.0f,
                                TEX_LAISVES_PAVE, TEX_LAISVES_PAVE, TEX_OASIS_WATER, ambient_shade, 0, tz_c, false);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.78f, 0.0f, 0.0f, 0.16f * s, 1.12f * s, 1.12f * s, 0.16f * s, 0.0f,
                                TEX_SOBORAS_STONE, TEX_SOBORAS_STONE, TEX_OASIS_WATER, ambient_shade, 0, tz_c, false);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.0f, 0.0f, 0.0f, 0.44f * s, 0.34f * s, 0.34f * s, 0.24f * s, 0.0f,
                                TEX_SOBORAS_STONE, TEX_SOBORAS_STONE, TEX_SOBORAS_STONE, ambient_shade, 0, tz_c, false);
            int nj = (tz_c < 26.0f) ? 12 : 6;
            for (int j = 0; j < nj; j++) {
                float ph = fmodf(v->time * 2.2f + (float)j * (1.0f / (float)nj), 1.0f);
                float a = (float)j * (FL_TAU / (float)nj);
                float r = (0.14f + ph * 0.65f) * s;
                float h = (0.58f + sinf(ph * FL_PI) * 0.68f) * s;
                uint32_t wc = (ph < 0.5f) ? fl_rgb(176, 238, 255) : fl_rgb(96, 198, 234);
                draw_entity_box(v, pr->x, pr->y, wz, a, cosf(a) * r, sinf(a) * r, h,
                                0.055f * s, 0.055f * s, 0.085f * s, 0.0f, wc, 252, 0, tz_c);
            }
            break;
        }

        case PROP_BENCH:
            /* Kaunas Promenade Wooden Park Bench with cast-iron frame */
            draw_ground_shadow(v, pr->x, pr->y, wz, 0.36f * s);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.0f, 0.0f, 0.0f, 0.19f * s, 0.42f * s, 0.16f * s, 0.035f * s, 0.0f,
                                TEX_GUN_WOOD, TEX_GUN_WOOD, TEX_GUN_WOOD, ambient_shade, 0, tz_c, false);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.0f, 0.0f, -0.14f * s, 0.32f * s, 0.42f * s, 0.03f * s, 0.11f * s, 0.0f,
                                TEX_GUN_WOOD, TEX_GUN_WOOD, TEX_GUN_WOOD, ambient_shade, 0, tz_c, false);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.0f, -0.34f * s, 0.0f, 0.10f * s, 0.035f * s, 0.16f * s, 0.10f * s, 0.0f,
                                TEX_GUN_METAL, TEX_GUN_METAL, TEX_GUN_METAL, ambient_shade, 0, tz_c, true);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.0f,  0.34f * s, 0.0f, 0.10f * s, 0.035f * s, 0.16f * s, 0.10f * s, 0.0f,
                                TEX_GUN_METAL, TEX_GUN_METAL, TEX_GUN_METAL, ambient_shade, 0, tz_c, true);
            break;

        case PROP_PALM:
            /* Textured Mediterranean / Sahara Oasis Palm Tree! */
            draw_ground_shadow(v, pr->x, pr->y, wz, 0.52f * s);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.1f, 0.0f, 0.0f, 0.45f * s, 0.10f * s, 0.10f * s, 0.45f * s, 0.05f,
                                TEX_LINDEN_BARK, TEX_LINDEN_BARK, TEX_LINDEN_BARK, ambient_shade, 0, tz_c, false);
            draw_entity_box_tex(v, pr->x, pr->y, wz, 0.2f, 0.06f * s, 0.0f, 1.30f * s, 0.075f * s, 0.075f * s, 0.45f * s, 0.08f,
                                TEX_LINDEN_BARK, TEX_LINDEN_BARK, TEX_LINDEN_BARK, ambient_shade, 0, tz_c, false);
            for (int f = 0; f < 6; f++) {
                float a = (float)f * (FL_TAU / 6.0f) + pr->x * 0.7f;
                draw_entity_box_tex(v, pr->x + 0.06f * s, pr->y, wz, a, 0.34f * s, 0.0f, 1.66f * s,
                                    0.36f * s, 0.09f * s, 0.04f * s, -0.32f,
                                    TEX_LINDEN_LEAF, TEX_LINDEN_LEAF, TEX_LINDEN_LEAF, ambient_shade, 0, tz_c, false);
            }
            break;

        case PROP_FLAG_POL:
        case PROP_FLAG_GER: {
            float wv = sinf(v->time * 4.5f + pr->x) * 0.05f;
            draw_entity_cyl(v, pr->x, pr->y, wz, wz + 1.80f, 0.032f, 0.025f, 0.0f, fl_rgb(96, 92, 84), ambient_shade, 0, tz_c, true);
            draw_entity_cyl(v, pr->x, pr->y, wz + 1.80f, wz + 1.88f, 0.055f, 0.020f, 0.0f, fl_rgb(214, 190, 108), 256, 0, tz_c, true);
            if (pr->kind == PROP_FLAG_POL) {
                draw_entity_box(v, pr->x, pr->y, wz, wv, 0.22f, 0.0f, 1.66f, 0.20f, 0.02f, 0.09f, 0.0f, fl_rgb(232, 228, 220), 250, 0, tz_c);
                draw_entity_box(v, pr->x, pr->y, wz, wv, 0.22f, 0.0f, 1.48f, 0.20f, 0.02f, 0.09f, 0.0f, fl_rgb(196, 42, 46), 250, 0, tz_c);
            } else {
                draw_entity_box(v, pr->x, pr->y, wz, wv, 0.22f, 0.0f, 1.57f, 0.20f, 0.02f, 0.17f, 0.0f, fl_rgb(122, 136, 122), 250, 0, tz_c);
                draw_entity_box(v, pr->x, pr->y, wz, wv, 0.22f, 0.0f, 1.57f, 0.05f, 0.025f, 0.11f, 0.0f, fl_rgb(34, 36, 38), 250, 0, tz_c);
            }
            break;
        }
        default: break;
    }
}

void mesh3d_draw_grenade(const View3D *v, const Grenade *gr) {
    float dx = gr->x - v->cam_x, dy = gr->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.18f || tz_c > M3D_MAX_DIST) return;

    draw_ground_shadow(v, gr->x, gr->y, gr->z - 0.04f, 0.10f);
    if (gr->side == SIDE_ATTACKER) {
        draw_entity_box(v, gr->x, gr->y, gr->z, gr->spin, 0.0f, 0.0f, -0.04f, 0.020f, 0.020f, 0.09f, gr->spin * 0.7f,
                        fl_rgb(146, 102, 58), 240, 0, tz_c);
        draw_entity_box(v, gr->x, gr->y, gr->z, gr->spin, 0.0f, 0.0f,  0.06f, 0.045f, 0.045f, 0.055f, gr->spin * 0.7f,
                        fl_rgb(66, 78, 66), 248, 0, tz_c);
    } else {
        draw_entity_box(v, gr->x, gr->y, gr->z, gr->spin, 0.0f, 0.0f, 0.0f, 0.050f, 0.050f, 0.065f, gr->spin * 0.8f,
                        fl_rgb(76, 86, 60), 248, 0, tz_c);
    }
    if (((int)(gr->fuse * 14.0f)) & 1) {
        draw_entity_box(v, gr->x, gr->y, gr->z + 0.09f, 0.0f, 0.0f, 0.0f, 0.0f, 0.035f, 0.035f, 0.035f, 0.0f,
                        fl_rgb(255, 224, 96), 256, 0, tz_c);
    }
}

void mesh3d_draw_explosion(const View3D *v, const Explosion *ex) {
    float dx = ex->x - v->cam_x, dy = ex->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.25f || tz_c > M3D_MAX_DIST) return;

    float u = fl_clampf(ex->age / ex->max_age, 0.0f, 1.0f);
    float grow = sinf(fl_clampf(u * 1.60f, 0.0f, 1.0f) * FL_HALF_PI);
    float rad = ex->radius * 0.34f;

    /* 1. White-hot incandescent micro-voxels at blast center */
    if (u < 0.40f) {
        float cf = 1.0f - u / 0.40f;
        for (int k = 0; k < 3; k++) {
            float a = (float)k * 2.094f + ex->age * 5.0f;
            float r = rad * 0.22f * grow;
            float s = 0.09f + 0.11f * cf;
            draw_entity_box(v, ex->x + cosf(a) * r, ex->y + sinf(a) * r, ex->z + 0.14f + (float)k * 0.08f + u * 0.5f,
                            a, 0.0f, 0.0f, 0.0f, s, s, s, ex->age * 3.0f, fl_rgb(255, 248, 192), 256, 0, tz_c);
        }
    }
    /* 2. 12 Tumbling vibrant fiery micro-voxels bursting outward */
    if (u < 0.70f) {
        float ff = 1.0f - u / 0.70f;
        for (int k = 0; k < 12; k++) {
            float a = (float)k * 2.39996f;
            float el = 0.15f + (float)(k % 4) * 0.24f;
            float dist = rad * (0.50f + (float)(k & 3) * 0.22f) * (0.22f + 1.10f * grow);
            float s = (0.065f + 0.085f * ff) * (0.8f + (float)(k & 1) * 0.3f);
            uint32_t fc = (k % 3 == 0) ? fl_rgb(255, 212, 62) : ((k & 1) ? fl_rgb(255, 134, 34) : fl_rgb(228, 62, 22));
            draw_entity_box(v, ex->x + cosf(a) * dist, ex->y + sinf(a) * dist, ex->z + 0.12f + el * dist * 1.25f + u * 0.65f,
                            a + ex->age * 3.5f, 0.0f, 0.0f, 0.0f, s, s, s, ex->age * 2.4f, fc, 256, 0, tz_c);
        }
    }
    /* 3. 8 Rising billowing pixel-smoke micro-voxels */
    if (u > 0.08f) {
        float sf = fl_clampf((1.0f - u) * 1.35f, 0.0f, 1.0f);
        for (int k = 0; k < 8; k++) {
            float a = (float)k * 2.39996f + ex->age * 0.8f;
            float rr = rad * (0.20f + 0.55f * u) * (0.5f + 0.5f * sinf((float)k * 1.9f));
            float pz = ex->z + 0.32f + u * (1.45f + (float)(k % 4) * 0.38f);
            float s = (0.10f + 0.12f * grow) * (0.7f + 0.3f * sf);
            uint32_t sc = (k & 1) ? fl_rgb(64, 58, 54) : fl_rgb(86, 80, 74);
            draw_entity_box(v, ex->x + cosf(a) * rr, ex->y + sinf(a) * rr, pz,
                            a, 0.0f, 0.0f, 0.0f, s, s, s * 0.85f, ex->age * 1.2f, sc, 218, 0, tz_c);
        }
    }
    /* 4. 8 Fast arcing shrapnel spark micro-voxels */
    for (int k = 0; k < 8; k++) {
        float a = (float)k * (FL_TAU / 8.0f) + 0.2f;
        float vh = (1.5f + (float)(k % 3) * 0.7f) * rad;
        float vz = 2.5f + (float)(k & 1) * 1.2f;
        float t = ex->age;
        float pz = ex->z + 0.14f + vz * t - 4.4f * t * t;
        if (pz < ex->z + 0.04f) pz = ex->z + 0.04f;
        draw_entity_box(v, ex->x + cosf(a) * vh * t, ex->y + sinf(a) * vh * t, pz,
                        a, 0.0f, 0.0f, 0.0f, 0.032f, 0.032f, 0.055f, t * 6.0f, fl_rgb(255, 224, 96), 256, 0, tz_c);
    }
}

/* ============================================================================
   4. HIGHER-POLY REALISTIC 3D WEAPON VIEWMODELS WITH RARITY FINISHES!
   ============================================================================ */
typedef struct {
    float ox, oy, oz;
    float cp, sp;
    float cy, sy;
    float cr, sr;
    float fov_x, fov_y;
    uint32_t ambient;
} VmRig;

static inline bool vm_project(const View3D *v, const VmRig *rig, V3 local, V3 *out_cam, ProjV *out_p) {
    /* Optional weapon roll (for CS:GO-style [I] Weapon Inspect!) */
    float rx = local.x * rig->cr - local.y * rig->sr;
    float ry = local.x * rig->sr + local.y * rig->cr;
    float y1 = ry * rig->cp - local.z * rig->sp;
    float z1 = ry * rig->sp + local.z * rig->cp;
    float x2 = rx * rig->cy + z1 * rig->sy;
    float z2 = -rx * rig->sy + z1 * rig->cy;

    out_cam->x = rig->ox + x2;
    out_cam->y = rig->oy + y1;
    out_cam->z = rig->oz + z2;
    if (out_cam->z <= 0.045f) return false;

    out_p->sx = (float)v->w * 0.5f + (out_cam->x / out_cam->z) * rig->fov_x;
    out_p->sy = (float)v->h * 0.5f - (out_cam->y / out_cam->z) * rig->fov_y;
    out_p->tz = fl_clampf(out_cam->z * 0.125f, 0.006f, 0.145f);
    return true;
}

static void vm_emit_quad(const View3D *v, const VmRig *rig,
                         V3 c0, V3 c1, V3 c2, V3 c3,
                         ProjV p0, ProjV p1, ProjV p2, ProjV p3,
                         uint32_t col, float spec_strength, bool unlit) {
    V3 a = {c1.x - c0.x, c1.y - c0.y, c1.z - c0.z};
    V3 b = {c2.x - c0.x, c2.y - c0.y, c2.z - c0.z};
    V3 n = {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    float len = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
    if (len < 1e-6f) return;
    n.x /= len; n.y /= len; n.z /= len;

    float fcx = (c0.x + c1.x + c2.x + c3.x) * 0.25f;
    float fcy = (c0.y + c1.y + c2.y + c3.y) * 0.25f;
    float fcz = (c0.z + c1.z + c2.z + c3.z) * 0.25f;
    if (n.x * (-fcx) + n.y * (-fcy) + n.z * (-fcz) <= 0.0f) return;

    uint32_t fcol = col;
    if (!unlit) {
        float ndl = n.x * (-0.36f) + n.y * 0.80f + n.z * (-0.48f);
        float lit_f = 0.58f + 0.42f * fl_clampf(ndl, -0.35f, 1.0f);
        uint32_t sh = (uint32_t)fl_clampi((int)((float)rig->ambient * lit_f), 78, 256);
        fcol = fl_shade(col, sh);
        if (spec_strength > 0.0f && ndl > 0.52f) {
            float sp = (ndl - 0.52f) * (1.0f / 0.48f);
            sp = sp * sp * spec_strength;
            fcol = add_spec(fcol, (uint32_t)fl_clampi((int)(sp * 95.0f), 0, 110));
        }
    }

    rast_tri(v, p0, p1, p2, fcol, true, 0);
    rast_tri(v, p0, p2, p3, fcol, true, 0);
}

static void vm_emit_quad_tex(const View3D *v, const VmRig *rig,
                             V3 c0, V3 c1, V3 c2, V3 c3,
                             ProjV p0, ProjV p1, ProjV p2, ProjV p3,
                             TexId tid, uint32_t tint, float spec_strength) {
    V3 a = {c1.x - c0.x, c1.y - c0.y, c1.z - c0.z};
    V3 b = {c2.x - c0.x, c2.y - c0.y, c2.z - c0.z};
    V3 n = {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    float len = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
    if (len < 1e-6f) return;
    n.x /= len; n.y /= len; n.z /= len;

    float fcx = (c0.x + c1.x + c2.x + c3.x) * 0.25f;
    float fcy = (c0.y + c1.y + c2.y + c3.y) * 0.25f;
    float fcz = (c0.z + c1.z + c2.z + c3.z) * 0.25f;
    if (n.x * (-fcx) + n.y * (-fcy) + n.z * (-fcz) <= 0.0f) return;

    float ndl = n.x * (-0.36f) + n.y * 0.80f + n.z * (-0.48f);
    float lit_f = 0.66f + 0.36f * fl_clampf(ndl, -0.35f, 1.0f);
    uint32_t sh = (uint32_t)fl_clampi((int)((float)rig->ambient * lit_f), 90, 256);
    uint32_t spec = 0u;
    if (spec_strength > 0.0f && ndl > 0.48f) {
        float sp = (ndl - 0.48f) * (1.0f / 0.52f);
        spec = (uint32_t)fl_clampi((int)(sp * sp * spec_strength * 95.0f), 0, 105);
    }
    const uint32_t *tex = v->assets->textures[tid];
    rast_tri_tex(v, p0, 0.04f, 0.96f, p1, 0.96f, 0.96f, p2, 0.96f, 0.04f, tex, sh, spec, tint, 0.0f, false);
    rast_tri_tex(v, p0, 0.04f, 0.96f, p2, 0.96f, 0.04f, p3, 0.04f, 0.04f, tex, sh, spec, tint, 0.0f, false);
}

/* FIXED OUTWARD WINDING: eliminates see-through Pistol & makes all 3D viewmodels 100% solid! */
static void vm_taper(const View3D *v, const VmRig *rig,
                     float x0, float y0, float z0, float hx0, float hy0,
                     float x1, float y1, float z1, float hx1, float hy1,
                     uint32_t col, float spec) {
    V3 lv[8] = {
        {x0 - hx0, y0 - hy0, z0}, {x0 + hx0, y0 - hy0, z0},
        {x0 + hx0, y0 + hy0, z0}, {x0 - hx0, y0 + hy0, z0},
        {x1 - hx1, y1 - hy1, z1}, {x1 + hx1, y1 - hy1, z1},
        {x1 + hx1, y1 + hy1, z1}, {x1 - hx1, y1 + hy1, z1}
    };
    V3 cv[8];
    ProjV pv[8];
    for (int i = 0; i < 8; i++) {
        if (!vm_project(v, rig, lv[i], &cv[i], &pv[i])) return;
    }
    static const int Q[6][4] = {
        {0, 3, 2, 1}, {5, 6, 7, 4}, {4, 7, 3, 0},
        {1, 2, 6, 5}, {3, 7, 6, 2}, {4, 0, 1, 5}
    };
    for (int f = 0; f < 6; f++) {
        int a = Q[f][0], b = Q[f][1], c = Q[f][2], d = Q[f][3];
        vm_emit_quad(v, rig, cv[a], cv[b], cv[c], cv[d], pv[a], pv[b], pv[c], pv[d], col, spec, false);
    }
}

static void vm_taper_tex(const View3D *v, const VmRig *rig,
                         float x0, float y0, float z0, float hx0, float hy0,
                         float x1, float y1, float z1, float hx1, float hy1,
                         TexId tid, uint32_t tint, float spec) {
    if (!v->assets) {
        vm_taper(v, rig, x0, y0, z0, hx0, hy0, x1, y1, z1, hx1, hy1, tint ? tint : fl_rgb(100, 100, 100), spec);
        return;
    }
    V3 lv[8] = {
        {x0 - hx0, y0 - hy0, z0}, {x0 + hx0, y0 - hy0, z0},
        {x0 + hx0, y0 + hy0, z0}, {x0 - hx0, y0 + hy0, z0},
        {x1 - hx1, y1 - hy1, z1}, {x1 + hx1, y1 - hy1, z1},
        {x1 + hx1, y1 + hy1, z1}, {x1 - hx1, y1 + hy1, z1}
    };
    V3 cv[8];
    ProjV pv[8];
    for (int i = 0; i < 8; i++) {
        if (!vm_project(v, rig, lv[i], &cv[i], &pv[i])) return;
    }
    static const int Q[6][4] = {
        {0, 3, 2, 1}, {5, 6, 7, 4}, {4, 7, 3, 0},
        {1, 2, 6, 5}, {3, 7, 6, 2}, {4, 0, 1, 5}
    };
    for (int f = 0; f < 6; f++) {
        int a = Q[f][0], b = Q[f][1], c = Q[f][2], d = Q[f][3];
        vm_emit_quad_tex(v, rig, cv[a], cv[b], cv[c], cv[d], pv[a], pv[b], pv[c], pv[d], tid, tint, spec);
    }
}

static void vm_tube(const View3D *v, const VmRig *rig,
                    float ax, float ay, float az, float r0,
                    float bx, float by, float bz, float r1,
                    int segs, float roll_ang, uint32_t col, float spec, bool unlit) {
    if (segs > 10) segs = 10;
    V3 dir = {bx - ax, by - ay, bz - az};
    float len = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len < 1e-5f) return;
    dir.x /= len; dir.y /= len; dir.z /= len;

    V3 up = (fabsf(dir.y) < 0.90f) ? (V3){0.0f, 1.0f, 0.0f} : (V3){1.0f, 0.0f, 0.0f};
    V3 u = {up.y * dir.z - up.z * dir.y, up.z * dir.x - up.x * dir.z, up.x * dir.y - up.y * dir.x};
    float ulen = sqrtf(u.x * u.x + u.y * u.y + u.z * u.z);
    u.x /= ulen; u.y /= ulen; u.z /= ulen;
    V3 w = {dir.y * u.z - dir.z * u.y, dir.z * u.x - dir.x * u.z, dir.x * u.y - dir.y * u.x};

    V3 c0[10], c1[10], ca, cb;
    ProjV p0[10], p1[10], pa, pb;
    if (!vm_project(v, rig, (V3){ax, ay, az}, &ca, &pa)) return;
    if (!vm_project(v, rig, (V3){bx, by, bz}, &cb, &pb)) return;

    float step = FL_TAU / (float)segs;
    for (int i = 0; i < segs; i++) {
        float ang = roll_ang + (float)i * step;
        float cs = cosf(ang), sn = sinf(ang);
        float ox = u.x * cs + w.x * sn;
        float oy = u.y * cs + w.y * sn;
        float oz = u.z * cs + w.z * sn;
        V3 la = {ax + ox * r0, ay + oy * r0, az + oz * r0};
        V3 lb = {bx + ox * r1, by + oy * r1, bz + oz * r1};
        if (!vm_project(v, rig, la, &c0[i], &p0[i])) return;
        if (!vm_project(v, rig, lb, &c1[i], &p1[i])) return;
    }

    for (int i = 0; i < segs; i++) {
        int j = (i + 1) % segs;
        vm_emit_quad(v, rig, c0[i], c0[j], c1[j], c1[i], p0[i], p0[j], p1[j], p1[i], col, spec, unlit);
        vm_emit_quad(v, rig, ca, c0[j], c0[i], ca, pa, p0[j], p0[i], pa, col, spec * 0.6f, unlit);
        vm_emit_quad(v, rig, cb, c1[i], c1[j], cb, pb, p1[i], p1[j], pb, col, spec * 0.6f, unlit);
    }
}

static void vm_muzzle_flash(const View3D *v, const VmRig *rig, float fx, float fy, float fz, float sz, float spin) {
    uint32_t outer = fl_rgb(255, 198, 58);
    uint32_t core  = fl_rgb(255, 252, 224);
    for (int k = 0; k < 4; k++) {
        float a = spin + (float)k * (FL_PI * 0.25f);
        float dx = cosf(a) * sz;
        float dy = sinf(a) * sz;
        vm_tube(v, rig, fx - dx, fy - dy, fz, 0.004f, fx + dx, fy + dy, fz, 0.004f, 4, 0.0f, outer, 0.0f, true);
    }
    vm_tube(v, rig, fx, fy, fz - sz * 0.25f, sz * 0.28f, fx, fy, fz + sz * 0.95f, 0.003f, 6, spin, core, 0.0f, true);
}

void mesh3d_draw_viewmodel(const View3D *v, const GameState *g, uint32_t ambient_shade) {
    const Player *pl = &g->player;
    if (!pl->alive) return;

    int total = v->w * v->h;
    for (int i = 0; i < total; i++) {
        if (v->zbuf[i] < 80) v->zbuf[i] = 80;
    }

    float bob_x = cosf(pl->bob_phase) * 0.013f * pl->bob_amp * (pl->aiming ? 0.20f : 1.0f);
    float bob_y = fabsf(sinf(pl->bob_phase)) * 0.011f * pl->bob_amp * (pl->aiming ? 0.20f : 1.0f);

    float bx = (pl->aiming ? 0.00f : 0.145f) + bob_x;
    float by = (pl->aiming ? -0.102f : -0.155f) - bob_y;
    float bz = (pl->aiming ? 0.42f : 0.47f) - pl->recoil_pitch * 0.72f;
    float pitch = pl->recoil_pitch * 2.1f;
    float yaw   = pl->aiming ? 0.0f : -0.075f;
    float roll  = 0.0f;

    /* CS:GO-Style Smooth 2.6s Weapon Inspect Animation ([I] key)! */
    if (pl->inspect_t > 0.0f && !pl->aiming && pl->reload_t <= 0.0f) {
        float u = 1.0f - (pl->inspect_t / 2.6f); /* 0 -> 1 */
        float env = sinf(u * FL_PI);
        float twist = sinf(u * FL_TAU);
        bx   -= env * 0.09f;
        by   += env * 0.065f;
        bz   -= env * 0.05f;
        yaw  += env * 0.72f + twist * 0.24f;
        pitch += env * 0.16f - twist * 0.10f;
        roll  = env * 0.34f + twist * 0.42f;
    }

    if (pl->weapon == WEAP_MINIGUN) {
        bx = (pl->aiming ? 0.11f : 0.185f) + bob_x * 0.6f;
        by = (pl->aiming ? -0.135f : -0.155f) - bob_y * 0.6f;
        bz = 0.55f - pl->recoil_pitch * 0.55f;
        yaw = pl->aiming ? -0.10f : -0.17f;
    }

    if (pl->reload_t > 0.0f) {
        const WeaponDef *wd = weapon_get_def(pl->weapon);
        float p = 1.0f - (pl->reload_t / wd->reload_time);
        float dip = sinf(p * FL_PI);
        by -= dip * 0.14f;
        pitch -= dip * 0.55f;
        yaw += dip * 0.35f;
    }
    if (pl->switch_t > 0.0f) {
        float s = pl->switch_t / 0.28f;
        by -= s * 0.22f;
        pitch -= s * 0.45f;
    }

    VmRig rig = {
        .ox = bx, .oy = by, .oz = bz,
        .cp = cosf(pitch), .sp = sinf(pitch),
        .cy = cosf(yaw),   .sy = sinf(yaw),
        .cr = cosf(roll),  .sr = sinf(roll),
        .fov_x = (float)v->w * 0.64f,
        .fov_y = (float)v->h * 1.12f,
        .ambient = ambient_shade
    };

    uint32_t wood     = fl_rgb(132, 82, 44);
    uint32_t wood_dk  = fl_rgb(86, 52, 28);
    uint32_t steel    = fl_rgb(88, 94, 102);
    uint32_t steel_lt = fl_rgb(132, 138, 146);
    uint32_t steel_dk = fl_rgb(44, 48, 54);
    uint32_t brass    = fl_rgb(206, 174, 78);
    uint32_t skin     = fl_rgb(204, 160, 128);
    uint32_t sleeve   = (g->cfg.player_side == SIDE_ATTACKER) ? fl_rgb(88, 104, 88) : fl_rgb(136, 124, 76);

    uint8_t rar = pl->weapon_rarity[pl->weapon];
    TexId metal_tex = (rar >= RARITY_LEGENDARY) ? TEX_GUN_GOLD : TEX_GUN_METAL;
    /* Classy anodized steel finish for Rare/Epic (never neon plastic!) + Engraved Gold for Legendary */
    uint32_t metal_tint = (rar == RARITY_RARE) ? fl_rgb(72, 102, 138) :
                          (rar == RARITY_EPIC ? fl_rgb(108, 72, 134) : 0u);
    if (rar == RARITY_RARE) {
        steel    = fl_rgb(72, 92, 116);
        steel_lt = fl_rgb(102, 128, 158);
    } else if (rar == RARITY_EPIC) {
        steel    = fl_rgb(92, 68, 114);
        steel_lt = fl_rgb(126, 94, 152);
        steel_dk = fl_rgb(48, 36, 58);
    } else if (rar == RARITY_LEGENDARY) {
        steel    = fl_rgb(228, 178, 52);
        steel_lt = fl_rgb(255, 226, 114);
        steel_dk = fl_rgb(154, 112, 26);
        wood     = fl_rgb(104, 46, 28);
    }

    if (pl->melee_t > 0.0f) {
        float mu = sinf((pl->melee_t / 0.24f) * FL_PI);
        VmRig mrig = {
            .ox = 0.16f - mu * 0.34f, .oy = -0.08f + mu * 0.04f, .oz = 0.46f + mu * 0.12f,
            .cp = cosf(-0.15f), .sp = sinf(-0.15f),
            .cy = cosf(-0.85f + mu * 1.45f), .sy = sinf(-0.85f + mu * 1.45f),
            .cr = 1.0f, .sr = 0.0f,
            .fov_x = rig.fov_x, .fov_y = rig.fov_y, .ambient = ambient_shade
        };
        vm_taper(v, &mrig, 0.0f, 0.0f, -0.02f, 0.008f, 0.022f, 0.0f, 0.006f, 0.26f, 0.002f, 0.004f, fl_rgb(206, 214, 222), 1.4f);
        vm_taper(v, &mrig, 0.0f, 0.0f, -0.03f, 0.014f, 0.042f, 0.0f, 0.0f, -0.01f, 0.014f, 0.042f, steel_dk, 0.8f);
        vm_tube(v, &mrig, 0.0f, 0.0f, -0.14f, 0.018f, 0.0f, 0.0f, -0.03f, 0.020f, 8, 0.0f, wood, 0.3f, false);
        vm_tube(v, &mrig, 0.0f, -0.01f, -0.10f, 0.032f, 0.02f, -0.02f, -0.05f, 0.030f, 6, 0.0f, skin, 0.0f, false);
        return;
    }

    if (pl->weapon == WEAP_RIFLE) {
        vm_taper_tex(v, &rig, 0.0f, -0.058f, -0.34f, 0.024f, 0.052f, 0.0f, -0.028f, -0.14f, 0.018f, 0.026f, TEX_GUN_WOOD, 0, 0.25f);
        vm_taper_tex(v, &rig, 0.0f, -0.028f, -0.14f, 0.019f, 0.026f, 0.0f, -0.010f,  0.04f, 0.024f, 0.030f, TEX_GUN_WOOD, 0, 0.30f);
        vm_taper_tex(v, &rig, 0.0f, -0.010f,  0.04f, 0.023f, 0.027f, 0.0f,  0.004f,  0.29f, 0.016f, 0.017f, TEX_GUN_WOOD, 0, 0.30f);
        vm_taper_tex(v, &rig, 0.0f,  0.018f,  0.05f, 0.017f, 0.012f, 0.0f,  0.017f,  0.24f, 0.014f, 0.010f, TEX_GUN_WOOD, 0, 0.20f);

        vm_tube(v, &rig, 0.0f, 0.024f, -0.09f, 0.018f, 0.0f, 0.024f,  0.06f, 0.018f, 8, 0.2f, steel_dk, 1.1f, false);
        vm_tube(v, &rig, 0.0f, 0.024f,  0.06f, 0.013f, 0.0f, 0.024f,  0.46f, 0.009f, 8, 0.2f, steel,    1.25f, false);
        vm_tube(v, &rig, 0.0f, 0.010f,  0.17f, 0.022f, 0.0f, 0.010f,  0.19f, 0.022f, 8, 0.0f, steel_lt, 1.1f, false);
        vm_tube(v, &rig, 0.0f, 0.011f,  0.28f, 0.020f, 0.0f, 0.011f,  0.31f, 0.018f, 8, 0.0f, steel,    1.1f, false);
        vm_tube(v, &rig, 0.0f, 0.004f,  0.30f, 0.004f, 0.0f, 0.004f,  0.42f, 0.004f, 6, 0.0f, steel_dk, 0.8f, false);

        float bolt_pull = (pl->bolt_sfx_t > 0.0f) ? sinf(fl_clampf(pl->bolt_sfx_t / 0.24f, 0.0f, 1.0f) * FL_PI) : 0.0f;
        float bz_bolt = -0.045f - bolt_pull * 0.045f;
        float by_bolt = 0.024f + bolt_pull * 0.018f;
        vm_tube(v, &rig, 0.0f, 0.026f, bz_bolt - 0.04f, 0.012f, 0.0f, 0.026f, bz_bolt + 0.03f, 0.012f, 8, 0.0f, steel_lt, 1.4f, false);
        vm_tube(v, &rig, 0.014f, by_bolt, bz_bolt, 0.006f, 0.046f, by_bolt - 0.014f + bolt_pull * 0.025f, bz_bolt - 0.01f, 0.005f, 6, 0.0f, steel_lt, 1.3f, false);
        vm_tube(v, &rig, 0.044f, by_bolt - 0.016f + bolt_pull * 0.025f, bz_bolt - 0.012f, 0.011f,
                0.054f, by_bolt - 0.018f + bolt_pull * 0.025f, bz_bolt - 0.012f, 0.009f, 6, 0.0f, steel_lt, 1.4f, false);

        vm_taper(v, &rig, -0.010f, 0.041f, 0.09f, 0.004f, 0.007f, -0.010f, 0.041f, 0.14f, 0.004f, 0.005f, steel_dk, 0.9f);
        vm_taper(v, &rig,  0.010f, 0.041f, 0.09f, 0.004f, 0.007f,  0.010f, 0.041f, 0.14f, 0.004f, 0.005f, steel_dk, 0.9f);
        vm_taper(v, &rig, 0.0f, 0.040f, 0.432f, 0.003f, 0.012f, 0.0f, 0.042f, 0.440f, 0.002f, 0.010f, steel_dk, 0.9f);
        vm_tube(v, &rig, 0.0f, 0.042f, 0.425f, 0.013f, 0.0f, 0.042f, 0.442f, 0.013f, 8, 0.0f, steel_dk, 1.0f, false);
        vm_taper(v, &rig, 0.0f, -0.042f, -0.09f, 0.008f, 0.004f, 0.0f, -0.042f, -0.01f, 0.008f, 0.004f, steel_dk, 0.8f);

        vm_tube(v, &rig, -0.032f, -0.025f, 0.14f, 0.026f, 0.005f, -0.015f, 0.18f, 0.024f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, -0.14f, -0.14f, -0.04f, 0.044f, -0.038f, -0.032f, 0.13f, 0.032f, 8, 0.0f, sleeve, 0.1f, false);
        vm_tube(v, &rig, 0.016f, -0.045f, -0.12f, 0.025f, 0.008f, -0.035f, -0.07f, 0.023f, 6, 0.0f, skin, 0.0f, false);

        if (pl->flash_t > 0.0f) vm_muzzle_flash(v, &rig, 0.0f, 0.024f, 0.50f, 0.085f, g->battle_time * 37.0f);
    } else if (pl->weapon == WEAP_SMG) {
        vm_tube(v, &rig, 0.0f, 0.018f, -0.13f, 0.022f, 0.0f, 0.018f, 0.16f, 0.021f, 8, 0.2f, steel, 1.25f, false);
        vm_taper(v, &rig, 0.0f, 0.038f, -0.10f, 0.008f, 0.004f, 0.0f, 0.038f, 0.14f, 0.006f, 0.004f, steel_lt, 1.3f);
        vm_taper(v, &rig, 0.0f, -0.010f, -0.11f, 0.022f, 0.020f, 0.0f, -0.006f, 0.10f, 0.019f, 0.018f, wood_dk, 0.35f);
        vm_taper(v, &rig, 0.0f, -0.110f, -0.11f, 0.016f, 0.018f, 0.0f, -0.022f, -0.075f, 0.017f, 0.020f, wood_dk, 0.30f);
        vm_tube(v, &rig, -0.024f, -0.025f, -0.26f, 0.007f, -0.020f, -0.018f, -0.09f, 0.007f, 6, 0.0f, steel_dk, 1.0f, false);
        vm_tube(v, &rig,  0.024f, -0.025f, -0.26f, 0.007f,  0.020f, -0.018f, -0.09f, 0.007f, 6, 0.0f, steel_dk, 1.0f, false);

        vm_tube(v, &rig, 0.0f, 0.018f, 0.16f, 0.011f, 0.0f, 0.018f, 0.37f, 0.010f, 8, 0.0f, steel_dk, 1.3f, false);
        vm_tube(v, &rig, 0.0f, 0.018f, 0.36f, 0.014f, 0.0f, 0.018f, 0.385f, 0.013f, 8, 0.0f, steel_lt, 1.3f, false);
        vm_taper(v, &rig, 0.0f, 0.002f, 0.22f, 0.006f, 0.008f, 0.0f, -0.004f, 0.34f, 0.006f, 0.012f, wood_dk, 0.4f);
        vm_tube(v, &rig, 0.0f, 0.036f, 0.34f, 0.012f, 0.0f, 0.036f, 0.358f, 0.012f, 8, 0.0f, steel_dk, 1.0f, false);
        vm_taper(v, &rig, 0.0f, 0.035f, 0.346f, 0.002f, 0.010f, 0.0f, 0.035f, 0.352f, 0.002f, 0.010f, steel_lt, 1.0f);

        vm_tube(v, &rig, 0.0f, -0.035f, 0.125f, 0.018f, 0.0f, 0.008f, 0.125f, 0.020f, 8, 0.0f, steel_dk, 1.1f, false);
        vm_taper(v, &rig, 0.0f, -0.175f, 0.138f, 0.011f, 0.018f, 0.0f, -0.030f, 0.125f, 0.013f, 0.018f, steel_dk, 1.0f);
        vm_tube(v, &rig, -0.020f, 0.018f, 0.02f, 0.006f, -0.052f, 0.018f, 0.02f, 0.009f, 6, 0.0f, steel_lt, 1.3f, false);

        vm_tube(v, &rig, -0.026f, -0.040f, 0.11f, 0.026f, 0.008f, -0.032f, 0.13f, 0.024f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, -0.13f, -0.14f, -0.03f, 0.044f, -0.030f, -0.045f, 0.10f, 0.032f, 8, 0.0f, sleeve, 0.1f, false);

        if (pl->flash_t > 0.0f) vm_muzzle_flash(v, &rig, 0.0f, 0.018f, 0.42f, 0.075f, g->battle_time * 51.0f);
    } else if (pl->weapon == WEAP_PISTOL) {
        /* Solid UV-Textured P08 Luger / VIS Sidearm (FIXED winding -> ZERO see-through!) */
        vm_tube(v, &rig, 0.0f, 0.030f, 0.05f, 0.012f, 0.0f, 0.030f, 0.21f, 0.0085f, 8, 0.0f, steel, 1.35f, false);
        vm_taper(v, &rig, 0.0f, 0.042f, 0.188f, 0.003f, 0.008f, 0.0f, 0.044f, 0.204f, 0.002f, 0.009f, steel_dk, 1.0f);
        vm_taper_tex(v, &rig, 0.0f, 0.022f, -0.055f, 0.018f, 0.018f, 0.0f, 0.024f, 0.075f, 0.016f, 0.015f, metal_tex, metal_tint, 1.35f);
        vm_taper_tex(v, &rig, 0.0f, 0.038f, -0.052f, 0.014f, 0.005f, 0.0f, 0.036f, 0.068f, 0.011f, 0.004f, metal_tex, metal_tint, 1.4f);
        vm_tube(v, &rig, -0.022f, 0.032f, -0.022f, 0.009f, 0.022f, 0.032f, -0.022f, 0.009f, 6, 0.0f, steel_dk, 1.2f, false);
        vm_taper(v, &rig, -0.008f, 0.045f, -0.046f, 0.003f, 0.005f, -0.008f, 0.045f, -0.038f, 0.003f, 0.005f, steel_dk, 0.9f);
        vm_taper(v, &rig,  0.008f, 0.045f, -0.046f, 0.003f, 0.005f,  0.008f, 0.045f, -0.038f, 0.003f, 0.005f, steel_dk, 0.9f);
        vm_taper_tex(v, &rig, 0.0f, 0.004f, -0.045f, 0.014f, 0.010f, 0.0f, 0.008f, 0.065f, 0.012f, 0.008f, metal_tex, metal_tint, 1.0f);
        vm_taper(v, &rig, 0.0f, -0.026f, -0.005f, 0.006f, 0.003f, 0.0f, -0.026f, 0.042f, 0.006f, 0.003f, steel_dk, 0.9f);
        vm_taper(v, &rig, 0.0f, -0.022f,  0.040f, 0.005f, 0.016f, 0.0f,  0.004f, 0.046f, 0.005f, 0.004f, steel_dk, 0.9f);
        vm_taper_tex(v, &rig, 0.0f, -0.092f, -0.088f, 0.016f, 0.022f, 0.0f, -0.006f, -0.035f, 0.016f, 0.020f, TEX_GUN_WOOD, 0, 0.35f);
        vm_taper(v, &rig, 0.0f, -0.100f, -0.094f, 0.018f, 0.006f, 0.0f, -0.092f, -0.088f, 0.017f, 0.006f, steel_dk, 0.9f);

        vm_tube(v, &rig, 0.004f, -0.065f, -0.072f, 0.026f, -0.004f, -0.032f, -0.048f, 0.025f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, 0.075f, -0.16f, -0.19f, 0.038f, 0.014f, -0.068f, -0.08f, 0.030f, 8, 0.0f, sleeve, 0.1f, false);
        vm_tube(v, &rig, -0.085f, -0.16f, -0.18f, 0.036f, -0.018f, -0.064f, -0.06f, 0.028f, 8, 0.0f, sleeve, 0.1f, false);

        if (pl->flash_t > 0.0f) vm_muzzle_flash(v, &rig, 0.0f, 0.030f, 0.245f, 0.058f, g->battle_time * 43.0f);
    } else if (pl->weapon == WEAP_SHOTGUN) {
        /* CHEST-EXCLUSIVE M1897 TRENCH SHOTGUN: Walnut Stock + Heat-Shielded Steel Barrel + Pump Forend! */
        float pump = (pl->fire_cd > 0.25f) ? sinf(fl_clampf((pl->fire_cd - 0.25f) / 0.45f, 0.0f, 1.0f) * FL_PI) * 0.07f : 0.0f;
        vm_taper_tex(v, &rig, 0.0f, -0.060f, -0.34f, 0.025f, 0.054f, 0.0f, -0.026f, -0.12f, 0.020f, 0.028f, TEX_GUN_WOOD, 0, 0.30f);
        vm_taper_tex(v, &rig, 0.0f,  0.008f, -0.12f, 0.024f, 0.030f, 0.0f,  0.010f,  0.07f, 0.023f, 0.028f, metal_tex, metal_tint, 1.35f);
        /* Heavy top shotgun barrel + perforated heat shield + lower tubular shell magazine */
        vm_tube(v, &rig, 0.0f, 0.028f, 0.06f, 0.017f, 0.0f, 0.028f, 0.44f, 0.015f, 10, 0.0f, steel, 1.4f, false);
        vm_tube(v, &rig, 0.0f, 0.002f, 0.06f, 0.014f, 0.0f, 0.002f, 0.40f, 0.013f, 8,  0.0f, steel_dk, 1.2f, false);
        /* Chunky ribbed walnut pump forend (slides back after every blast!) */
        vm_taper_tex(v, &rig, 0.0f, -0.002f, 0.14f - pump, 0.023f, 0.022f, 0.0f, -0.002f, 0.29f - pump, 0.023f, 0.022f, TEX_GUN_WOOD, 0, 0.35f);
        vm_taper(v, &rig, 0.0f, 0.044f, 0.42f, 0.003f, 0.007f, 0.0f, 0.044f, 0.435f, 0.003f, 0.007f, brass, 1.4f);
        vm_tube(v, &rig, -0.030f, -0.026f, 0.18f - pump, 0.027f, 0.005f, -0.018f, 0.22f - pump, 0.025f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, -0.15f, -0.15f, -0.04f, 0.044f, -0.035f, -0.034f, 0.17f - pump, 0.032f, 8, 0.0f, sleeve, 0.1f, false);
        if (pl->flash_t > 0.0f) vm_muzzle_flash(v, &rig, 0.0f, 0.028f, 0.48f, 0.12f, g->battle_time * 41.0f);
    } else if (pl->weapon == WEAP_STG44) {
        /* CHEST-EXCLUSIVE STG-44 ASSAULT RIFLE: Stamped Gunmetal Receiver + Iconic Curved Banana Mag! */
        vm_taper_tex(v, &rig, 0.0f, -0.045f, -0.32f, 0.022f, 0.046f, 0.0f, -0.012f, -0.12f, 0.020f, 0.026f, TEX_GUN_WOOD, 0, 0.30f);
        vm_taper_tex(v, &rig, 0.0f,  0.010f, -0.12f, 0.022f, 0.030f, 0.0f,  0.012f,  0.16f, 0.020f, 0.026f, metal_tex, metal_tint, 1.4f);
        /* Handguard shroud + upper gas tube + barrel + hooded front sight */
        vm_taper_tex(v, &rig, 0.0f,  0.012f,  0.16f, 0.018f, 0.020f, 0.0f,  0.014f,  0.34f, 0.015f, 0.017f, metal_tex, metal_tint, 1.25f);
        vm_tube(v, &rig, 0.0f, 0.032f, 0.16f, 0.010f, 0.0f, 0.032f, 0.36f, 0.009f, 8, 0.0f, steel_dk, 1.3f, false);
        vm_tube(v, &rig, 0.0f, 0.016f, 0.34f, 0.011f, 0.0f, 0.016f, 0.48f, 0.009f, 8, 0.0f, steel, 1.4f, false);
        vm_tube(v, &rig, 0.0f, 0.042f, 0.44f, 0.013f, 0.0f, 0.042f, 0.46f, 0.013f, 8, 0.0f, steel_dk, 1.1f, false);
        /* Iconic curved 30-round STG-44 banana magazine + pistol grip */
        vm_taper_tex(v, &rig, 0.0f, -0.095f, 0.11f, 0.012f, 0.022f, 0.0f, -0.015f, 0.09f, 0.013f, 0.022f, metal_tex, metal_tint, 1.2f);
        vm_taper_tex(v, &rig, 0.0f, -0.175f, 0.145f, 0.011f, 0.020f, 0.0f, -0.095f, 0.11f, 0.012f, 0.022f, metal_tex, metal_tint, 1.2f);
        vm_taper_tex(v, &rig, 0.0f, -0.098f, -0.09f, 0.015f, 0.020f, 0.0f, -0.018f, -0.06f, 0.016f, 0.020f, TEX_GUN_WOOD, 0, 0.3f);
        vm_tube(v, &rig, -0.028f, -0.025f, 0.21f, 0.026f, 0.006f, -0.015f, 0.25f, 0.024f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, -0.14f, -0.14f, -0.03f, 0.044f, -0.034f, -0.030f, 0.20f, 0.032f, 8, 0.0f, sleeve, 0.1f, false);
        if (pl->flash_t > 0.0f) vm_muzzle_flash(v, &rig, 0.0f, 0.016f, 0.51f, 0.088f, g->battle_time * 49.0f);
    } else if (pl->weapon == WEAP_ROCKET) {
        /* 3D PANZERFAUST 60 / PIAT ANTI-TANK & WALL-BREACHER LAUNCHER! */
        uint32_t pf_olive = (rar > 0) ? steel : fl_rgb(138, 128, 92);
        uint32_t pf_head  = (rar > 0) ? steel_lt : fl_rgb(82, 92, 72);
        uint32_t pf_band  = fl_rgb(232, 186, 56);
        /* Main steel launch tube */
        vm_tube(v, &rig, 0.02f, 0.01f, -0.22f, 0.024f, 0.02f, 0.01f, 0.34f, 0.024f, 10, 0.0f, pf_olive, 0.9f, false);
        /* Flip-up rangefinder iron sight */
        vm_taper(v, &rig, 0.02f, 0.034f, 0.16f, 0.004f, 0.024f, 0.02f, 0.072f, 0.16f, 0.012f, 0.005f, steel_dk, 1.0f);
        /* Iconic flared Panzerfaust shaped-charge warhead (only shown when loaded!) */
        if (pl->ammo_mag[WEAP_ROCKET] > 0) {
            vm_tube(v, &rig, 0.02f, 0.01f, 0.33f, 0.026f, 0.02f, 0.01f, 0.44f, 0.062f, 10, 0.0f, pf_head, 1.0f, false);
            vm_tube(v, &rig, 0.02f, 0.01f, 0.43f, 0.062f, 0.02f, 0.01f, 0.46f, 0.060f, 10, 0.0f, pf_band, 1.2f, false);
            vm_tube(v, &rig, 0.02f, 0.01f, 0.46f, 0.058f, 0.02f, 0.01f, 0.56f, 0.014f, 10, 0.0f, pf_head, 1.1f, false);
        }
        /* Firing lever & hands gripping launch tube */
        vm_taper(v, &rig, 0.02f, 0.036f, -0.02f, 0.008f, 0.012f, 0.02f, 0.036f, 0.06f, 0.007f, 0.008f, steel_dk, 1.1f);
        vm_tube(v, &rig, -0.022f, -0.035f, 0.12f, 0.026f, 0.016f, -0.018f, 0.14f, 0.025f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, -0.16f, -0.16f, -0.04f, 0.042f, -0.025f, -0.038f, 0.11f, 0.032f, 8, 0.0f, sleeve, 0.1f, false);
        if (pl->flash_t > 0.0f) vm_muzzle_flash(v, &rig, 0.02f, 0.01f, 0.42f, 0.13f, g->battle_time * 37.0f);
    } else {
        float spin = pl->minigun_spin_ang;
        vm_tube(v, &rig, 0.0f, 0.00f, -0.16f, 0.062f, 0.0f, 0.00f,  0.07f, 0.058f, 10, 0.0f, steel_dk, 1.15f, false);
        vm_tube(v, &rig, 0.0f, 0.028f, -0.22f, 0.038f, 0.0f, 0.028f, -0.10f, 0.038f, 8, 0.0f, steel, 1.3f, false);
        vm_tube(v, &rig, 0.0f, 0.028f, -0.24f, 0.030f, 0.0f, 0.028f, -0.22f, 0.035f, 8, 0.0f, brass, 1.4f, false);
        vm_tube(v, &rig, 0.0f, 0.00f, -0.05f, 0.066f, 0.0f, 0.00f, -0.025f, 0.066f, 10, 0.0f, steel, 1.2f, false);
        vm_tube(v, &rig, 0.0f, 0.00f,  0.02f, 0.064f, 0.0f, 0.00f,  0.050f, 0.064f, 10, 0.0f, steel, 1.2f, false);

        const float ring_r = 0.033f;
        for (int b = 0; b < 6; b++) {
            float a = spin + (float)b * (FL_TAU / 6.0f);
            float bx_b = cosf(a) * ring_r;
            float by_b = sinf(a) * ring_r;
            uint32_t bcol = (b & 1) ? steel : steel_lt;
            if (pl->flash_t > 0.0f && (b == 0 || b == 3)) bcol = fl_rgb(168, 134, 114);
            vm_tube(v, &rig, bx_b, by_b, 0.06f, 0.0095f, bx_b, by_b, 0.50f, 0.0085f, 6, a, bcol, 1.35f, false);
        }
        vm_tube(v, &rig, 0.0f, 0.00f, 0.14f, 0.048f, 0.0f, 0.00f, 0.165f, 0.048f, 8, spin, steel_dk, 1.2f, false);
        vm_tube(v, &rig, 0.0f, 0.00f, 0.33f, 0.046f, 0.0f, 0.00f, 0.355f, 0.046f, 8, spin, steel_dk, 1.2f, false);
        vm_tube(v, &rig, 0.0f, 0.00f, 0.46f, 0.047f, 0.0f, 0.00f, 0.485f, 0.047f, 8, spin, steel,    1.3f, false);

        vm_tube(v, &rig, 0.0f, 0.056f, -0.09f, 0.009f, 0.0f, 0.112f, -0.05f, 0.008f, 6, 0.0f, steel_dk, 1.0f, false);
        vm_tube(v, &rig, 0.0f, 0.056f,  0.04f, 0.009f, 0.0f, 0.112f,  0.07f, 0.008f, 6, 0.0f, steel_dk, 1.0f, false);
        vm_tube(v, &rig, 0.0f, 0.112f, -0.06f, 0.011f, 0.0f, 0.112f,  0.08f, 0.011f, 8, 0.0f, wood_dk,  0.4f, false);

        vm_taper(v, &rig, -0.072f, -0.036f, -0.04f, 0.020f, 0.015f, -0.050f, -0.002f, -0.02f, 0.016f, 0.014f, steel_dk, 0.9f);
        vm_tube(v, &rig, -0.092f, -0.068f, -0.09f, 0.048f, -0.092f, -0.068f, 0.03f, 0.048f, 8, 0.0f, fl_rgb(76, 86, 62), 0.7f, false);
        for (int c = 0; c < 4; c++) {
            float cy_c = -0.036f + (float)c * 0.012f;
            float cx_c = -0.070f + (float)c * 0.007f;
            vm_tube(v, &rig, cx_c, cy_c, -0.042f, 0.0055f, cx_c, cy_c, 0.008f, 0.0055f, 4, 0.0f, brass, 1.5f, false);
        }

        vm_tube(v, &rig, -0.052f, -0.068f, 0.08f, 0.022f, -0.012f, -0.058f, 0.11f, 0.021f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, -0.22f, -0.22f, -0.08f, 0.042f, -0.056f, -0.075f, 0.07f, 0.028f, 8, 0.0f, sleeve, 0.1f, false);

        if (pl->flash_t > 0.0f) vm_muzzle_flash(v, &rig, 0.0f, 0.006f, 0.54f, 0.105f, spin * 2.5f);
    }
}

/* ============================================================================
   5. 3D MOTORIZED WWII SCOUT JEEP (WORLD MESH + FIRST-PERSON COCKPIT!)
   ============================================================================ */
void mesh3d_draw_vehicle(const View3D *v, const Vehicle *veh, uint32_t ambient_shade) {
    if (!veh->active) return;
    float dx = veh->x - v->cam_x, dy = veh->y - v->cam_y;
    float dist2 = dx * dx + dy * dy;
    if (dist2 > (M3D_MAX_DIST + 12.0f) * (M3D_MAX_DIST + 12.0f)) return;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.35f || tz_c > M3D_MAX_DIST + 12.0f) return;

    uint32_t olive_dk = fl_rgb(58, 70, 48);
    uint32_t steel    = fl_rgb(56, 60, 64);

    if (veh->kind == VEH_TANK) {
        /* #5 HEAVY WWII TANK: Riveted Rolled Steel Hull + Muddy Caterpillar Treads + 360-deg Turret + 88mm Cannon! */
        draw_ground_shadow(v, veh->x, veh->y, veh->z, 1.35f);
        draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->yaw, 0.0f, -0.68f, 0.24f, 1.28f, 0.22f, 0.24f, 0.0f,
                            TEX_TANK_TREAD, TEX_TANK_TREAD, TEX_TANK_TREAD, ambient_shade, 0, tz_c, false);
        draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->yaw, 0.0f,  0.68f, 0.24f, 1.28f, 0.22f, 0.24f, 0.0f,
                            TEX_TANK_TREAD, TEX_TANK_TREAD, TEX_TANK_TREAD, ambient_shade, 0, tz_c, false);
        draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->yaw, 0.0f, 0.0f, 0.48f, 1.22f, 0.62f, 0.24f, 0.0f,
                            TEX_TANK_ARMOR, TEX_TANK_ARMOR, TEX_TANK_ARMOR, ambient_shade, 0, tz_c, true);
        draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->turret_yaw, -0.05f, 0.0f, 0.88f, 0.58f, 0.48f, 0.22f, 0.0f,
                            TEX_TANK_ARMOR, TEX_TANK_ARMOR, TEX_TANK_ARMOR, ambient_shade, 0, tz_c, true);
        draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->turret_yaw, -0.18f, -0.18f, 1.14f, 0.16f, 0.16f, 0.08f, 0.0f,
                            TEX_GUN_METAL, TEX_GUN_METAL, TEX_GUN_METAL, ambient_shade, 0, tz_c, true);
        draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->turret_yaw, 1.15f, 0.0f, 0.90f, 0.78f, 0.068f, 0.068f, 0.0f,
                            TEX_GUN_METAL, TEX_GUN_METAL, TEX_GUN_METAL, ambient_shade, 0, tz_c, true);
        draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->turret_yaw, 1.94f, 0.0f, 0.90f, 0.11f, 0.105f, 0.095f, 0.0f,
                            TEX_GUN_METAL, TEX_GUN_METAL, TEX_GUN_METAL, ambient_shade, 0, tz_c, true);
        return;
    }

    draw_ground_shadow(v, veh->x, veh->y, veh->z, 0.96f);

    /* NANO BANANA 3 UV-TEXTURED WWII SCOUT JEEP!
       Main Riveted Armor Tub + Hood w/ White Star + Iconic 7-Slot Radiator Grille & Round Headlights! */
    draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->yaw, -0.05f, 0.0f, 0.34f, 0.92f, 0.48f, 0.16f, 0.0f,
                        TEX_JEEP_BODY, TEX_JEEP_GRILLE, TEX_JEEP_BODY, ambient_shade, 0, tz_c, true);
    draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->yaw,  0.52f, 0.0f, 0.54f, 0.39f, 0.38f, 0.13f, 0.0f,
                        TEX_JEEP_BODY, TEX_JEEP_GRILLE, TEX_JEEP_BODY, ambient_shade, 0, tz_c, true);
    draw_entity_box(v, veh->x, veh->y, veh->z, veh->yaw,  0.98f, 0.0f, 0.25f, 0.06f, 0.52f, 0.05f, 0.0f, steel, ambient_shade, 0, tz_c);

    /* Open-air steel windshield frame + textured tan canvas seats + spare knobby tire! */
    draw_entity_box(v, veh->x, veh->y, veh->z, veh->yaw,  0.14f, -0.44f, 0.78f, 0.03f, 0.03f, 0.22f, -0.22f, olive_dk, ambient_shade, 0, tz_c);
    draw_entity_box(v, veh->x, veh->y, veh->z, veh->yaw,  0.14f,  0.44f, 0.78f, 0.03f, 0.03f, 0.22f, -0.22f, olive_dk, ambient_shade, 0, tz_c);
    draw_entity_box(v, veh->x, veh->y, veh->z, veh->yaw,  0.08f,  0.00f, 0.98f, 0.03f, 0.46f, 0.03f,  0.0f,  olive_dk, ambient_shade, 0, tz_c);
    draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->yaw, -0.35f, 0.00f, 0.54f, 0.16f, 0.42f, 0.18f, 0.0f,
                        TEX_JEEP_INTERIOR, TEX_JEEP_INTERIOR, TEX_JEEP_INTERIOR, ambient_shade, 0, tz_c, false);
    draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->yaw, -0.98f, 0.00f, 0.46f, 0.09f, 0.21f, 0.21f, 0.0f,
                        TEX_JEEP_TIRE, TEX_JEEP_TIRE, TEX_JEEP_TIRE, ambient_shade, 0, tz_c, false);
    /* Mounted hood .30 cal MG */
    draw_entity_limb(v, veh->x, veh->y, veh->z, veh->yaw, 0.24f, 0.22f, 0.64f, 0.025f, 0.92f, 0.22f, 0.68f, 0.015f, steel, ambient_shade, 0, tz_c, true);

    /* 4 Chunky Textured Off-Road Tires + Olive Steel Hubcaps! */
    const float wx_off[4] = { 0.62f,  0.62f, -0.60f, -0.60f };
    const float wy_off[4] = {-0.50f,  0.50f, -0.50f,  0.50f };
    for (int w = 0; w < 4; w++) {
        draw_entity_box_tex(v, veh->x, veh->y, veh->z, veh->yaw, wx_off[w], wy_off[w], 0.22f, 0.21f, 0.09f, 0.21f, 0.0f,
                            TEX_JEEP_TIRE, TEX_JEEP_TIRE, TEX_JEEP_TIRE, ambient_shade, 0, tz_c, false);
        float rim_y = wy_off[w] + ((wy_off[w] > 0.0f) ? 0.095f : -0.095f);
        draw_entity_box(v, veh->x, veh->y, veh->z, veh->yaw, wx_off[w], rim_y, 0.22f, 0.09f, 0.015f, 0.09f, 0.0f,
                        olive_dk, ambient_shade, 0, tz_c);
    }
}

void mesh3d_draw_vehicle_cockpit(const View3D *v, const GameState *g, const Vehicle *veh, uint32_t ambient_shade) {
    if (!g->player.alive) return;
    int total = v->w * v->h;
    for (int i = 0; i < total; i++) {
        if (v->zbuf[i] < 80) v->zbuf[i] = 80;
    }

    float bounce = sinf(g->player.bob_phase) * 0.008f * g->player.bob_amp;
    VmRig rig = {
        .ox = 0.0f, .oy = -0.18f - bounce, .oz = 0.42f,
        .cp = cosf(-g->player.pitch * 0.45f), .sp = sinf(-g->player.pitch * 0.45f),
        .cy = cosf(-g->player.veh_look_yaw * 0.85f), .sy = sinf(-g->player.veh_look_yaw * 0.85f),
        .cr = 1.0f, .sr = 0.0f,
        .fov_x = (float)v->w * 0.62f,
        .fov_y = (float)v->h * 1.08f,
        .ambient = ambient_shade
    };

    uint32_t olive_dk = fl_rgb(52, 64, 44);
    uint32_t steel    = fl_rgb(56, 62, 68);
    uint32_t wheel_c  = fl_rgb(30, 32, 34);
    uint32_t skin     = fl_rgb(204, 160, 128);
    uint32_t sleeve   = (g->cfg.player_side == SIDE_ATTACKER) ? fl_rgb(88, 104, 88) : fl_rgb(136, 124, 76);

    if (veh->kind == VEH_TANK) {
        /* 1st-Person Heavy Tank Commander/Gunner View: Armored Glacis + Long 88mm Cannon Barrel! */
        vm_taper_tex(v, &rig, 0.0f, -0.18f, 0.18f, 0.46f, 0.05f, 0.0f, -0.16f, 0.56f, 0.40f, 0.04f, TEX_TANK_ARMOR, 0, 1.0f);
        float kick = (veh->cannon_cd > 1.75f) ? ((veh->cannon_cd - 1.75f) * 0.25f) : 0.0f;
        vm_taper_tex(v, &rig, 0.0f, -0.06f, 0.30f - kick, 0.044f, 0.044f, 0.0f, -0.04f, 1.12f - kick, 0.032f, 0.032f, TEX_GUN_METAL, 0, 1.3f);
        vm_taper_tex(v, &rig, 0.0f, -0.04f, 1.10f - kick, 0.058f, 0.048f, 0.0f, -0.04f, 1.20f - kick, 0.054f, 0.044f, TEX_GUN_METAL, 0, 1.4f);
        if (veh->mg_flash_t > 0.0f) {
            vm_muzzle_flash(v, &rig, 0.0f, -0.04f, 1.26f, 0.18f, g->battle_time * 42.0f);
        }
        return;
    }

    /* 1. Nano Banana 3 UV-Textured Riveted Military Jeep Hood & Fenders! */
    vm_taper_tex(v, &rig, 0.0f, -0.02f, 0.16f, 0.34f, 0.05f, 0.0f, -0.03f, 0.72f, 0.25f, 0.04f, TEX_JEEP_BODY, 0, 0.55f);
    vm_taper_tex(v, &rig, -0.34f, -0.04f, 0.22f, 0.09f, 0.03f, -0.30f, -0.05f, 0.68f, 0.08f, 0.03f, TEX_JEEP_BODY, 0, 0.45f);
    vm_taper_tex(v, &rig,  0.34f, -0.04f, 0.22f, 0.09f, 0.03f,  0.30f, -0.05f, 0.68f, 0.08f, 0.03f, TEX_JEEP_BODY, 0, 0.45f);

    /* 2. Open-Air Windshield Steel Frame Pillars */
    vm_tube(v, &rig, -0.36f, -0.02f, 0.18f, 0.014f, -0.38f, 0.28f, 0.16f, 0.014f, 6, 0.0f, olive_dk, 0.6f, false);
    vm_tube(v, &rig,  0.36f, -0.02f, 0.18f, 0.014f,  0.38f, 0.28f, 0.16f, 0.014f, 6, 0.0f, olive_dk, 0.6f, false);
    vm_tube(v, &rig, -0.38f,  0.28f, 0.16f, 0.014f,  0.38f, 0.28f, 0.16f, 0.014f, 6, 0.0f, olive_dk, 0.6f, false);

    /* 3. Textured Dashboard Panel + Live Speedometer Dial & Red Needle! */
    vm_taper_tex(v, &rig, 0.0f, -0.05f, 0.08f, 0.36f, 0.06f, 0.0f, -0.02f, 0.16f, 0.36f, 0.05f, TEX_JEEP_INTERIOR, 0, 0.25f);
    vm_tube(v, &rig, -0.02f, -0.01f, 0.10f, 0.032f, -0.02f, -0.01f, 0.11f, 0.032f, 8, 0.0f, fl_rgb(218, 214, 186), 0.1f, false);
    float spd_frac = fl_clampf(fabsf(veh->speed) / 9.0f, 0.0f, 1.0f);
    float needle_a = 2.35f - spd_frac * 3.1f;
    vm_tube(v, &rig, -0.02f, -0.01f, 0.095f, 0.004f,
                     -0.02f + cosf(needle_a) * 0.024f, -0.01f + sinf(needle_a) * 0.024f, 0.095f, 0.003f,
                     4, 0.0f, fl_rgb(228, 42, 34), 0.0f, false);

    /* 4. Animated Rotating 3-Spoke Steering Wheel + Driver Hands! */
    float sw_x = -0.14f, sw_y = -0.04f, sw_z = 0.04f;
    float st = veh->steer_vis * 2.2f;
    vm_tube(v, &rig, sw_x, sw_y - 0.06f, sw_z + 0.08f, 0.018f, sw_x, sw_y, sw_z, 0.022f, 6, 0.0f, steel, 0.8f, false);
    const float wr = 0.095f;
    for (int s = 0; s < 10; s++) {
        float a0 = st + (float)s * (FL_TAU / 10.0f);
        float a1 = st + (float)(s + 1) * (FL_TAU / 10.0f);
        vm_tube(v, &rig, sw_x + cosf(a0) * wr, sw_y + sinf(a0) * wr, sw_z, 0.011f,
                         sw_x + cosf(a1) * wr, sw_y + sinf(a1) * wr, sw_z, 0.011f, 5, 0.0f, wheel_c, 0.4f, false);
    }
    for (int k = 0; k < 3; k++) {
        float a = st + (float)k * (FL_TAU / 3.0f) - FL_HALF_PI;
        vm_tube(v, &rig, sw_x, sw_y, sw_z, 0.008f, sw_x + cosf(a) * wr, sw_y + sinf(a) * wr, sw_z, 0.007f, 4, 0.0f, steel, 0.7f, false);
    }
    /* Left & right driver hands gripping steering rim */
    float hl_a = st + FL_PI - 0.25f, hr_a = st + 0.25f;
    vm_tube(v, &rig, sw_x + cosf(hl_a) * wr, sw_y + sinf(hl_a) * wr, sw_z - 0.01f, 0.022f,
                     sw_x - 0.18f, sw_y - 0.14f, sw_z - 0.10f, 0.032f, 6, 0.0f, sleeve, 0.1f, false);
    vm_tube(v, &rig, sw_x + cosf(hl_a) * wr, sw_y + sinf(hl_a) * wr, sw_z, 0.022f,
                     sw_x + cosf(hl_a) * wr, sw_y + sinf(hl_a) * wr + 0.01f, sw_z + 0.01f, 0.020f, 6, 0.0f, skin, 0.0f, false);
    vm_tube(v, &rig, sw_x + cosf(hr_a) * wr, sw_y + sinf(hr_a) * wr, sw_z - 0.01f, 0.022f,
                     sw_x + 0.18f, sw_y - 0.14f, sw_z - 0.10f, 0.032f, 6, 0.0f, sleeve, 0.1f, false);
    vm_tube(v, &rig, sw_x + cosf(hr_a) * wr, sw_y + sinf(hr_a) * wr, sw_z, 0.022f,
                     sw_x + cosf(hr_a) * wr, sw_y + sinf(hr_a) * wr + 0.01f, sw_z + 0.01f, 0.020f, 6, 0.0f, skin, 0.0f, false);

    /* 5. Hood-Mounted .30 Cal Pintle Machine Gun on Right Fender + Muzzle Flash! */
    vm_tube(v, &rig, 0.22f, 0.02f, 0.22f, 0.022f, 0.22f, 0.02f, 0.68f, 0.014f, 8, 0.0f, steel, 1.3f, false);
    if (veh->mg_flash_t > 0.0f) {
        vm_muzzle_flash(v, &rig, 0.22f, 0.02f, 0.72f, 0.095f, g->battle_time * 47.0f);
    }
}

/* ============================================================================
   6. BATTLEFIELD V4 3D ENTITIES: ROCKETS, MEDKIT/AMMO CRATES, PARACHUTE & PLANES
   ============================================================================ */
void mesh3d_draw_rocket(const View3D *v, const Rocket *rk) {
    if (!rk->active) return;
    float dx = rk->x - v->cam_x, dy = rk->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.20f || tz_c > M3D_MAX_DIST + 20.0f) return;

    draw_entity_box(v, rk->x, rk->y, rk->z, rk->yaw, 0.14f, 0.0f, 0.0f, 0.14f, 0.055f, 0.055f, 0.0f,
                    fl_rgb(92, 102, 78), 248, 0, tz_c);
    draw_entity_box(v, rk->x, rk->y, rk->z, rk->yaw, -0.10f, 0.0f, 0.0f, 0.14f, 0.032f, 0.032f, 0.0f,
                    fl_rgb(255, 224, 92), 256, 0, tz_c);
    draw_entity_box(v, rk->x, rk->y, rk->z, rk->yaw, -0.26f, 0.0f, 0.0f, 0.10f, 0.055f, 0.055f, 0.0f,
                    fl_rgb(255, 134, 38), 256, 0, tz_c);
}

void mesh3d_draw_gadget(const View3D *v, const GadgetCrate *gc, uint32_t ambient_shade) {
    if (!gc->active) return;
    float dx = gc->x - v->cam_x, dy = gc->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.25f || tz_c > M3D_MAX_DIST) return;

    draw_ground_shadow(v, gc->x, gc->y, gc->z, 0.32f);
    TexId tid = (gc->kind == 0) ? TEX_MEDKIT_CASE : TEX_AMMO_CRATE;
    draw_entity_box_tex(v, gc->x, gc->y, gc->z, 0.30f, 0.0f, 0.0f, 0.16f, 0.26f, 0.20f, 0.16f, 0.0f,
                        tid, tid, tid, ambient_shade, 0, tz_c, true);
}

void mesh3d_draw_supply_drop(const View3D *v, const SupplyDrop *sd, uint32_t ambient_shade) {
    if (!sd->active) return;
    float dx = sd->x - v->cam_x, dy = sd->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.35f || tz_c > M3D_MAX_DIST + 40.0f) return;

    float sway = sinf(sd->sway_t) * 0.22f;
    /* Heavy gold-banded supply crate */
    draw_entity_box(v, sd->x, sd->y, sd->z, sway, 0.0f, 0.0f, 0.38f, 0.44f, 0.44f, 0.38f, 0.0f,
                    fl_rgb(92, 102, 70), ambient_shade, 0, tz_c);
    draw_entity_box(v, sd->x, sd->y, sd->z, sway, 0.0f, 0.0f, 0.38f, 0.46f, 0.10f, 0.40f, 0.0f,
                    fl_rgb(255, 202, 56), 256, 0, tz_c);
    /* Billowing 3D White Silk Parachute Canopy overhead! */
    uint32_t silk = fl_rgb(236, 232, 222);
    uint32_t silk_dk = fl_rgb(198, 192, 180);
    draw_entity_box(v, sd->x, sd->y, sd->z, sway, 0.0f, 0.0f, 2.45f, 1.35f, 1.35f, 0.28f, 0.0f, silk, 250, 0, tz_c);
    draw_entity_box(v, sd->x, sd->y, sd->z, sway, 0.0f, 0.0f, 2.15f, 1.55f, 1.55f, 0.16f, 0.0f, silk_dk, 238, 0, tz_c);
    /* Rigging shrouds */
    draw_entity_limb(v, sd->x, sd->y, sd->z, sway, -0.35f, -0.35f, 0.72f, 0.015f, -1.15f, -1.15f, 2.05f, 0.015f, silk_dk, 220, 0, tz_c, false);
    draw_entity_limb(v, sd->x, sd->y, sd->z, sway,  0.35f,  0.35f, 0.72f, 0.015f,  1.15f,  1.15f, 2.05f, 0.015f, silk_dk, 220, 0, tz_c, false);
    draw_entity_limb(v, sd->x, sd->y, sd->z, sway, -0.35f,  0.35f, 0.72f, 0.015f, -1.15f,  1.15f, 2.05f, 0.015f, silk_dk, 220, 0, tz_c, false);
    draw_entity_limb(v, sd->x, sd->y, sd->z, sway,  0.35f, -0.35f, 0.72f, 0.015f,  1.15f, -1.15f, 2.05f, 0.015f, silk_dk, 220, 0, tz_c, false);
}

void mesh3d_draw_sky_plane(const View3D *v, const SkyPlane *sp) {
    if (!sp->active) return;
    float dx = sp->x - v->cam_x, dy = sp->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 2.0f || tz_c > 110.0f) return;

    uint32_t body = fl_rgb(76, 84, 78);
    uint32_t wing = fl_rgb(92, 98, 90);
    uint32_t nose = fl_rgb(214, 178, 56);
    /* Fuselage + Swept Wings + Tailplane + Vertical Stabilizer + Yellow Cowling */
    draw_entity_box(v, sp->x, sp->y, sp->z, sp->yaw, 0.0f,  0.0f, 0.0f,  1.95f, 0.28f, 0.26f, 0.0f, body, 232, 0, tz_c);
    draw_entity_box(v, sp->x, sp->y, sp->z, sp->yaw, 0.35f, 0.0f, -0.05f, 0.55f, 2.45f, 0.08f, 0.0f, wing, 240, 0, tz_c);
    draw_entity_box(v, sp->x, sp->y, sp->z, sp->yaw, -1.55f, 0.0f, 0.12f, 0.35f, 0.90f, 0.06f, 0.0f, wing, 235, 0, tz_c);
    draw_entity_box(v, sp->x, sp->y, sp->z, sp->yaw, -1.65f, 0.0f, 0.42f, 0.32f, 0.06f, 0.42f, 0.0f, body, 228, 0, tz_c);
    draw_entity_box(v, sp->x, sp->y, sp->z, sp->yaw,  1.98f, 0.0f, 0.0f,  0.22f, 0.24f, 0.24f, 0.0f, nose, 250, 0, tz_c);
}

/* ============================================================================
   7. V6 TECH-BREAKING 3D ENTITIES: VERLET RAGDOLLS, BRICK DEBRIS, SMOKE, STUKA & CONVOY
   ============================================================================ */
void mesh3d_draw_ragdoll(const View3D *v, const Ragdoll *rg, uint32_t ambient_shade) {
    if (!rg->active) return;
    float cx = rg->px[0], cy = rg->py[0];
    float dx = cx - v->cam_x, dy = cy - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.25f || tz_c > M3D_MAX_DIST) return;

    TexId uni = rg->is_bomber ? TEX_SOLDIER_BOMBER
                              : ((rg->side == SIDE_ATTACKER) ? TEX_SOLDIER_GER : TEX_SOLDIER_POL);
    float body_yaw = atan2f(rg->py[1] - rg->py[0], rg->px[1] - rg->px[0]);
    float tx = (rg->px[0] + rg->px[1]) * 0.5f;
    float ty = (rg->py[0] + rg->py[1]) * 0.5f;
    float tz = (rg->pz[0] + rg->pz[1]) * 0.5f;
    draw_entity_box_tex(v, tx, ty, tz, body_yaw, 0.0f, 0.0f, 0.0f, 0.18f, 0.15f, 0.10f, 0.0f,
                        uni, uni, uni, ambient_shade, 0, tz_c, false);
    draw_entity_box_tex(v, rg->px[2], rg->py[2], rg->pz[2], body_yaw, 0.0f, 0.0f, 0.0f, 0.09f, 0.09f, 0.09f, 0.0f,
                        TEX_HELMET_STEEL, TEX_HELMET_STEEL, TEX_HELMET_STEEL, ambient_shade, 0, tz_c, true);
    float lx = (rg->px[0] + rg->px[3]) * 0.5f;
    float ly = (rg->py[0] + rg->py[3]) * 0.5f;
    float lz = (rg->pz[0] + rg->pz[3]) * 0.5f;
    draw_entity_box_tex(v, lx, ly, lz, body_yaw, 0.0f, 0.0f, 0.0f, 0.18f, 0.11f, 0.07f, 0.0f,
                        uni, uni, uni, (ambient_shade * 200) >> 8, 0, tz_c, false);
}

void mesh3d_draw_debris(const View3D *v, const DebrisChunk *db, uint32_t ambient_shade) {
    if (!db->active) return;
    float dx = db->x - v->cam_x, dy = db->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.20f || tz_c > 32.0f) return;
    float s = db->size;
    draw_entity_box_tex(v, db->x, db->y, db->z, db->rot, 0.0f, 0.0f, 0.0f,
                        s, s * 0.72f, s * 0.58f, db->rot * 0.6f,
                        (TexId)db->tex_id, (TexId)db->tex_id, (TexId)db->tex_id,
                        ambient_shade, 0, tz_c, false);
}

void mesh3d_draw_smoke(const View3D *v, const SmokeCloud *sm) {
    if (!sm->active) return;
    float dx = sm->x - v->cam_x, dy = sm->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.45f || tz_c > M3D_MAX_DIST) return;
    float fade = fl_clampf(sm->life / 2.2f, 0.0f, 1.0f);
    float r = sm->radius * (0.45f + 0.55f * (1.0f - sm->life / sm->max_life));
    static const float OFFS[5][3] = {
        { 0.00f,  0.00f,  0.20f }, { 0.42f,  0.24f,  0.10f },
        {-0.40f,  0.26f,  0.35f }, { 0.22f, -0.42f,  0.48f },
        {-0.26f, -0.34f,  0.75f }
    };
    for (int k = 0; k < 5; k++) {
        float px = sm->x + OFFS[k][0] * r;
        float py = sm->y + OFFS[k][1] * r;
        float pz = sm->z + OFFS[k][2] * r;
        ProjV p;
        if (!project_world(v, (V3){px, py, pz}, &p)) continue;
        int sz = fl_clampi((int)(r * 0.46f * v->proj_scale / p.tz), 4, 58);
        int cx = (int)p.sx, cy = (int)p.sy;
        uint16_t zq = m3d_encode_z(p.tz);
        uint32_t scol = fl_rgb(86 + k * 6, 84 + k * 6, 82 + k * 5);
        uint32_t alpha = (uint32_t)(fade * 110.0f);
        int x0 = fl_clampi(cx - sz, 0, v->w - 1), x1 = fl_clampi(cx + sz, 0, v->w - 1);
        int y0 = fl_clampi(cy - sz, 0, v->h - 1), y1 = fl_clampi(cy + sz, 0, v->h - 1);
        int r2 = sz * sz;
        for (int yy = y0; yy <= y1; yy += 2) {
            int ddy = yy - cy;
            uint32_t *row = &v->fb[yy * v->w];
            uint16_t *zrow = &v->zbuf[yy * v->w];
            for (int xx = x0; xx <= x1; xx += 2) {
                int ddx = xx - cx;
                if (ddx * ddx + ddy * ddy <= r2 && zq < zrow[xx]) {
                    uint32_t bl = fl_lerp_rgb(row[xx], scol, alpha);
                    row[xx] = bl;
                    if (xx + 1 < v->w) row[xx + 1] = bl;
                    if (yy + 1 < v->h) {
                        v->fb[(yy + 1) * v->w + xx] = bl;
                        if (xx + 1 < v->w) v->fb[(yy + 1) * v->w + xx + 1] = bl;
                    }
                }
            }
        }
    }
}

void mesh3d_draw_stuka(const View3D *v, const StukaEvent *st) {
    if (!st->active) return;
    float dx = st->x - v->cam_x, dy = st->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 1.5f || tz_c > 120.0f) return;
    float pitch = (st->vz < 0.0f) ? 0.36f : -0.30f;
    draw_entity_box_tex(v, st->x, st->y, st->z, st->yaw, 0.0f, 0.0f, 0.0f, 2.2f, 0.34f, 0.32f, pitch,
                        TEX_TANK_ARMOR, TEX_TANK_ARMOR, TEX_TANK_ARMOR, 240, 0, tz_c, true);
    draw_entity_box_tex(v, st->x, st->y, st->z, st->yaw, 0.35f, 0.0f, -0.14f, 0.62f, 3.10f, 0.09f, pitch,
                        TEX_TANK_ARMOR, TEX_TANK_ARMOR, TEX_TANK_ARMOR, 245, 0, tz_c, true);
    draw_entity_box(v, st->x, st->y, st->z, st->yaw, 2.25f, 0.0f, 0.0f, 0.25f, 0.28f, 0.28f, pitch,
                    fl_rgb(244, 198, 52), 256, 0, tz_c);
}

void mesh3d_draw_convoy(const View3D *v, const ArmoredConvoy *cv, uint32_t ambient_shade) {
    if (!cv->active) return;
    float dx = cv->x - v->cam_x, dy = cv->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.45f || tz_c > M3D_MAX_DIST + 14.0f) return;
    draw_ground_shadow(v, cv->x, cv->y, cv->z, 1.35f);
    draw_entity_box_tex(v, cv->x, cv->y, cv->z, cv->yaw, 0.0f, 0.0f, 0.46f, 1.48f, 0.68f, 0.34f, 0.0f,
                        TEX_TANK_ARMOR, TEX_TANK_ARMOR, TEX_TANK_ARMOR, ambient_shade, fl_rgb(122, 34, 28), tz_c, true);
    draw_entity_box_tex(v, cv->x, cv->y, cv->z, cv->yaw, 0.0f, -0.72f, 0.24f, 1.42f, 0.16f, 0.22f, 0.0f,
                        TEX_TANK_TREAD, TEX_TANK_TREAD, TEX_TANK_TREAD, ambient_shade, 0, tz_c, false);
    draw_entity_box_tex(v, cv->x, cv->y, cv->z, cv->yaw, 0.0f,  0.72f, 0.24f, 1.42f, 0.16f, 0.22f, 0.0f,
                        TEX_TANK_TREAD, TEX_TANK_TREAD, TEX_TANK_TREAD, ambient_shade, 0, tz_c, false);
    draw_entity_box_tex(v, cv->x, cv->y, cv->z, cv->yaw, 0.0f, 0.0f, 0.94f, 0.48f, 0.42f, 0.20f, 0.0f,
                        TEX_GUN_METAL, TEX_GUN_METAL, TEX_GUN_METAL, ambient_shade, 0, tz_c, true);
    /* Boss Health Bar above Armored Convoy */
    ProjV top_p;
    if (project_world(v, (V3){cv->x, cv->y, cv->z + 1.55f}, &top_p)) {
        int cx = (int)top_p.sx, cy = (int)top_p.sy - 6;
        int bw = 48;
        if (cx > bw && cx < v->w - bw && cy > 14 && cy < v->h - 10) {
            int fill = (int)(fl_clampf(cv->hp / cv->max_hp, 0.0f, 1.0f) * (float)(bw - 2));
            for (int yy = cy - 3; yy <= cy + 2; yy++)
                for (int xx = cx - bw / 2; xx < cx + bw / 2; xx++) v->fb[yy * v->w + xx] = fl_rgb(24, 14, 14);
            for (int yy = cy - 2; yy <= cy + 1; yy++)
                for (int xx = cx - bw / 2 + 1; xx < cx - bw / 2 + 1 + fill; xx++) v->fb[yy * v->w + xx] = fl_rgb(255, 142, 42);
        }
    }
}
