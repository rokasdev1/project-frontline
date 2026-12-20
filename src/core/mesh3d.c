#include "mesh3d.h"
#include <math.h>
#include <string.h>

#define M3D_MAX_DIST 36.0f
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
    if (dist <= 9.0f) return lit;
    float f = (dist - 9.0f) * (1.0f / (M3D_MAX_DIST - 9.0f));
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

/* 8-sided vertical cylinder / tapered cone in world space (helmets, fuel barrels, trunks, lamps!) */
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
            if (sheen && ndotl > 0.68f) fcol = add_spec(fcol, (uint32_t)((ndotl - 0.68f) * 95.0f));
            rast_tri(v, pb[i], pb[j], pt[j], fcol, true, 0);
            rast_tri(v, pb[i], pt[j], pt[i], fcol, true, 0);
        }
    }
    /* Top cap when camera is above */
    if (v->cam_z > z1) {
        uint32_t tcol = m3d_fog_shade(base_c, (uint32_t)fl_clampi((int)(ambient_shade * 1.08f), 80, 256), dist_hint, v->fog_col);
        if (sheen) tcol = add_spec(tcol, 16);
        for (int i = 0; i < 8; i++) {
            int j = (i + 1) & 7;
            rast_tri(v, ptc, pt[i], pt[j], tcol, true, 0);
        }
    }
}

/* Fast translucent ground contact shadow */
static void draw_ground_shadow(const View3D *v, float wx, float wy, float rad) {
    float dx = wx - v->cam_x, dy = wy - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.30f || tz_c > 24.0f) return;

    ProjV p0, p1, p2, p3;
    if (!project_world(v, (V3){wx - rad, wy - rad, 0.012f}, &p0)) return;
    if (!project_world(v, (V3){wx + rad, wy - rad, 0.012f}, &p1)) return;
    if (!project_world(v, (V3){wx + rad, wy + rad, 0.012f}, &p2)) return;
    if (!project_world(v, (V3){wx - rad, wy + rad, 0.012f}, &p3)) return;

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
    uint16_t zq = m3d_encode_z(tz_c + 0.12f);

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
   1. TRUE 3D ARTICULATED WWII SOLDIER (WITH ROUND CYLINDRICAL STEEL HELMETS)
   ============================================================================ */
void mesh3d_draw_soldier(const View3D *v, float wx, float wy, float yaw,
                         Side side, SoldierPose pose, float anim_t,
                         uint32_t ambient_shade, uint32_t hurt_tint,
                         bool friendly_marker, bool is_smg) {
    float dx = wx - v->cam_x;
    float dy = wy - v->cam_y;
    float dist2 = dx * dx + dy * dy;
    if (dist2 > M3D_MAX_DIST * M3D_MAX_DIST) return;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.25f || tz_c > M3D_MAX_DIST) return;

    uint32_t tunic   = (side == SIDE_ATTACKER) ? fl_rgb(94, 110, 96)   : fl_rgb(148, 134, 82);
    uint32_t pants   = (side == SIDE_ATTACKER) ? fl_rgb(74, 84, 80)    : fl_rgb(120, 108, 68);
    uint32_t helmet  = (side == SIDE_ATTACKER) ? fl_rgb(66, 74, 78)    : fl_rgb(104, 100, 62);
    uint32_t boots   = (side == SIDE_ATTACKER) ? fl_rgb(34, 34, 36)    : fl_rgb(70, 48, 30);
    uint32_t gear    = (side == SIDE_ATTACKER) ? fl_rgb(44, 40, 36)    : fl_rgb(88, 62, 36);
    uint32_t accent  = (side == SIDE_ATTACKER) ? fl_rgb(198, 206, 202) : fl_rgb(218, 56, 48);
    uint32_t skin    = fl_rgb(208, 166, 134);
    uint32_t wood    = fl_rgb(122, 78, 44);
    uint32_t steel   = fl_rgb(54, 58, 64);

    if (pose == POSE_DEAD) {
        draw_entity_box(v, wx, wy, 0.0f, yaw, -0.18f, 0.0f, 0.06f, 0.20f, 0.12f, 0.06f, 0.0f, pants, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw,  0.12f, 0.0f, 0.07f, 0.16f, 0.14f, 0.07f, 0.0f, tunic, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw,  0.34f, 0.0f, 0.08f, 0.09f, 0.09f, 0.08f, 0.0f, helmet, ambient_shade, hurt_tint, tz_c);
        return;
    }

    bool crouch = (pose == POSE_CROUCH);
    bool firing = (pose == POSE_FIRE);
    float stride = (pose == POSE_WALK_A || pose == POSE_WALK_B) ? sinf(anim_t * 2.2f) * 0.44f : 0.0f;
    float z_drop = crouch ? -0.20f : 0.0f;

    if (tz_c > 25.0f) {
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.0f, 0.0f, 0.21f + z_drop * 0.4f, 0.065f, 0.095f, 0.21f + z_drop * 0.4f, 0.0f, pants, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.0f, 0.0f, 0.56f + z_drop, 0.080f, 0.115f, 0.175f, 0.0f, tunic, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.0f, 0.0f, 0.80f + z_drop, 0.062f, 0.062f, 0.072f, 0.0f, skin, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.0f, 0.0f, 0.88f + z_drop, 0.088f, 0.088f, 0.048f, 0.0f, helmet, ambient_shade, hurt_tint, tz_c);
        if (firing) {
            draw_entity_box(v, wx, wy, 0.0f, yaw, 0.36f, 0.06f, 0.60f + z_drop, 0.07f, 0.025f, 0.025f, 0.0f, fl_rgb(255, 224, 96), 256, 0, tz_c);
        }
    } else {
        draw_ground_shadow(v, wx, wy, 0.24f);
        /* 1. Articulated Legs + Boots */
        float leg_h = crouch ? 0.13f : 0.19f;
        float leg_z = crouch ? 0.15f : 0.23f;
        draw_entity_box(v, wx, wy, 0.0f, yaw,  stride * 0.12f, -0.052f, leg_z, 0.044f, 0.042f, leg_h,  stride, pants, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, -stride * 0.12f,  0.052f, leg_z, 0.044f, 0.042f, leg_h, -stride, pants, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw,  stride * 0.18f + 0.02f, -0.052f, 0.045f, 0.058f, 0.042f, 0.045f, 0.0f, boots, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, -stride * 0.18f + 0.02f,  0.052f, 0.045f, 0.058f, 0.042f, 0.045f, 0.0f, boots, ambient_shade, hurt_tint, tz_c);

        /* 2. Torso Tunic + Shoulder Pads + Belt + Field Pack + Faction Collar/Armband */
        float torso_z = 0.57f + z_drop;
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.0f, 0.0f, torso_z, 0.068f, 0.106f, 0.168f, crouch ? 0.14f : 0.0f, tunic, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.0f, 0.0f, torso_z - 0.11f, 0.074f, 0.112f, 0.026f, 0.0f, gear, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, -0.088f, 0.0f, torso_z + 0.01f, 0.036f, 0.076f, 0.095f, 0.0f, gear, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.02f, 0.0f, torso_z + 0.135f, 0.056f, 0.118f, 0.022f, 0.0f, accent, ambient_shade, hurt_tint, tz_c);

        /* 3. Arms + 3D Weapon */
        float aim_z = torso_z + 0.045f;
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.08f,  0.126f, aim_z - 0.02f, 0.095f, 0.033f, 0.036f, firing ? -0.10f : 0.12f, tunic, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.10f, -0.105f, aim_z - 0.03f, 0.105f, 0.033f, 0.036f, firing ? -0.08f : 0.18f, tunic, ambient_shade, hurt_tint, tz_c);

        if (is_smg) {
            draw_entity_box(v, wx, wy, 0.0f, yaw, 0.22f, 0.05f, aim_z, 0.15f, 0.018f, 0.024f, 0.0f, steel, ambient_shade, 0, tz_c);
            draw_entity_box(v, wx, wy, 0.0f, yaw, 0.26f, 0.05f, aim_z - 0.07f, 0.014f, 0.012f, 0.062f, 0.0f, steel, ambient_shade, 0, tz_c);
        } else {
            draw_entity_box(v, wx, wy, 0.0f, yaw, 0.23f, 0.05f, aim_z - 0.01f, 0.18f, 0.018f, 0.024f, 0.0f, wood, ambient_shade, 0, tz_c);
            draw_entity_box(v, wx, wy, 0.0f, yaw, 0.35f, 0.05f, aim_z + 0.01f, 0.13f, 0.010f, 0.010f, 0.0f, steel, ambient_shade, 0, tz_c);
        }
        if (firing) {
            float mz_x = is_smg ? 0.42f : 0.50f;
            draw_entity_box(v, wx, wy, 0.0f, yaw, mz_x, 0.05f, aim_z + 0.01f, 0.08f, 0.018f, 0.018f, 0.0f, fl_rgb(255, 214, 74), 256, 0, tz_c);
            draw_entity_box(v, wx, wy, 0.0f, yaw, mz_x, 0.05f, aim_z + 0.01f, 0.02f, 0.065f, 0.018f, 0.0f, fl_rgb(255, 242, 178), 256, 0, tz_c);
        }

        /* 4. 3D Head + True Round 8-Sided Metallic WWII Helmet (Stahlhelm / wz. 31) */
        float head_z = 0.81f + z_drop;
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.01f, 0.0f, head_z, 0.056f, 0.056f, 0.066f, 0.0f, skin, ambient_shade, hurt_tint, tz_c);
        draw_entity_box(v, wx, wy, 0.0f, yaw, 0.064f, 0.0f, head_z + 0.008f, 0.006f, 0.042f, 0.012f, 0.0f, fl_rgb(46, 36, 30), ambient_shade, hurt_tint, tz_c);
        if (side == SIDE_ATTACKER) {
            /* M35 Stahlhelm: flared cylindrical skirt + domed steel crown with metallic sheen */
            draw_entity_cyl(v, wx, wy, head_z + 0.005f, head_z + 0.045f, 0.095f, 0.084f, yaw, helmet, ambient_shade, hurt_tint, tz_c, true);
            draw_entity_cyl(v, wx, wy, head_z + 0.045f, head_z + 0.098f, 0.084f, 0.046f, yaw, helmet, ambient_shade, hurt_tint, tz_c, true);
        } else {
            /* Polish wz. 31 helmet: broad rounded brim + tapered olive dome */
            draw_entity_cyl(v, wx, wy, head_z + 0.022f, head_z + 0.046f, 0.106f, 0.084f, yaw, helmet, ambient_shade, hurt_tint, tz_c, true);
            draw_entity_cyl(v, wx, wy, head_z + 0.046f, head_z + 0.100f, 0.084f, 0.042f, yaw, helmet, ambient_shade, hurt_tint, tz_c, true);
        }
    }

    /* Subtle green friendly chevron above teammates */
    if (friendly_marker && tz_c < 30.0f) {
        ProjV top_p;
        if (project_world(v, (V3){wx, wy, 1.06f + z_drop}, &top_p)) {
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
   2. TRUE 3D ENVIRONMENTAL PROPS (CYLINDRICAL BARRELS, LAMPS, TREES, FLAGS)
   ============================================================================ */
void mesh3d_draw_prop(const View3D *v, const MapProp *pr, uint32_t ambient_shade) {
    float dx = pr->x - v->cam_x;
    float dy = pr->y - v->cam_y;
    float dist2 = dx * dx + dy * dy;
    if (dist2 > M3D_MAX_DIST * M3D_MAX_DIST) return;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.25f || tz_c > M3D_MAX_DIST) return;

    float s = pr->scale;
    switch (pr->kind) {
        case PROP_CRATE:
            draw_ground_shadow(v, pr->x, pr->y, 0.30f * s);
            draw_entity_box(v, pr->x, pr->y, 0.0f, 0.25f, 0.0f, 0.0f, 0.22f * s, 0.24f * s, 0.24f * s, 0.22f * s, 0.0f,
                            fl_rgb(122, 92, 58), ambient_shade, 0, tz_c);
            draw_entity_box(v, pr->x, pr->y, 0.0f, 0.25f, 0.0f, 0.0f, 0.44f * s, 0.26f * s, 0.26f * s, 0.03f * s, 0.0f,
                            fl_rgb(142, 110, 72), ambient_shade, 0, tz_c);
            break;

        case PROP_BARREL:
            /* True 8-sided cylindrical crimson explosive fuel drum with steel ribs & hazard stripe! */
            draw_ground_shadow(v, pr->x, pr->y, 0.26f * s);
            draw_entity_cyl(v, pr->x, pr->y, 0.0f, 0.49f * s, 0.20f * s, 0.20f * s, 0.2f,
                            fl_rgb(178, 36, 32), ambient_shade, 0, tz_c, true);
            draw_entity_cyl(v, pr->x, pr->y, 0.20f * s, 0.29f * s, 0.215f * s, 0.215f * s, 0.2f,
                            fl_rgb(236, 196, 60), 252, 0, tz_c, true);
            draw_entity_cyl(v, pr->x, pr->y, 0.47f * s, 0.51f * s, 0.212f * s, 0.205f * s, 0.2f,
                            fl_rgb(56, 56, 58), ambient_shade, 0, tz_c, true);
            break;

        case PROP_LAMP:
            draw_ground_shadow(v, pr->x, pr->y, 0.16f);
            draw_entity_cyl(v, pr->x, pr->y, 0.0f, 0.32f, 0.11f, 0.07f, 0.0f, fl_rgb(46, 50, 48), ambient_shade, 0, tz_c, true);
            draw_entity_cyl(v, pr->x, pr->y, 0.32f, 1.48f, 0.045f, 0.035f, 0.0f, fl_rgb(52, 56, 54), ambient_shade, 0, tz_c, true);
            draw_entity_cyl(v, pr->x, pr->y, 1.48f, 1.68f, 0.08f, 0.115f, 0.0f, fl_rgb(238, 220, 156), 256, 0, tz_c, false);
            draw_entity_cyl(v, pr->x, pr->y, 1.68f, 1.76f, 0.135f, 0.025f, 0.0f, fl_rgb(42, 44, 44), ambient_shade, 0, tz_c, true);
            break;

        case PROP_TREE:
            draw_ground_shadow(v, pr->x, pr->y, 0.56f * s);
            draw_entity_cyl(v, pr->x, pr->y, 0.0f, 0.90f * s, 0.13f * s, 0.09f * s, 0.0f, fl_rgb(82, 60, 42), ambient_shade, 0, tz_c, false);
            draw_entity_cyl(v, pr->x, pr->y, 0.80f * s, 1.32f * s, 0.56f * s, 0.42f * s, 0.35f, fl_rgb(66, 86, 48), ambient_shade, 0, tz_c, false);
            draw_entity_cyl(v, pr->x, pr->y, 1.24f * s, 1.64f * s, 0.44f * s, 0.26f * s, 0.70f, fl_rgb(88, 102, 54), ambient_shade, 0, tz_c, false);
            draw_entity_cyl(v, pr->x, pr->y, 1.56f * s, 1.84f * s, 0.28f * s, 0.08f * s, 0.15f, fl_rgb(138, 102, 50), ambient_shade, 0, tz_c, false);
            break;

        case PROP_RUBBLE_PILE:
            draw_entity_box(v, pr->x, pr->y, 0.0f, 0.4f,  0.00f,  0.00f, 0.10f * s, 0.28f * s, 0.24f * s, 0.10f * s, 0.0f, fl_rgb(112, 106, 98), ambient_shade, 0, tz_c);
            draw_entity_box(v, pr->x, pr->y, 0.0f, 1.1f,  0.10f, -0.08f, 0.18f * s, 0.16f * s, 0.14f * s, 0.09f * s, 0.2f, fl_rgb(142, 78, 62), ambient_shade, 0, tz_c);
            draw_entity_box(v, pr->x, pr->y, 0.0f, 2.0f, -0.12f,  0.09f, 0.15f * s, 0.14f * s, 0.15f * s, 0.08f * s, -0.15f, fl_rgb(94, 90, 84), ambient_shade, 0, tz_c);
            break;

        case PROP_SMOKE_FIRE: {
            float flk = 0.06f * sinf(v->time * 14.0f + pr->x);
            draw_entity_box(v, pr->x, pr->y, 0.0f, 0.5f, 0.0f, 0.0f, 0.10f, 0.30f, 0.26f, 0.10f, 0.0f, fl_rgb(46, 44, 42), ambient_shade, 0, tz_c);
            draw_entity_box(v, pr->x, pr->y, 0.0f, v->time * 2.5f, 0.0f, 0.0f, 0.28f + flk, 0.16f, 0.16f, 0.18f + flk, 0.0f, fl_rgb(236, 114, 34), 256, 0, tz_c);
            draw_entity_box(v, pr->x, pr->y, 0.0f, -v->time * 3.0f, 0.0f, 0.0f, 0.22f, 0.10f, 0.10f, 0.12f, 0.0f, fl_rgb(255, 224, 110), 256, 0, tz_c);
            break;
        }

        case PROP_FLAG_POL:
        case PROP_FLAG_GER: {
            float wv = sinf(v->time * 4.5f + pr->x) * 0.05f;
            draw_entity_cyl(v, pr->x, pr->y, 0.0f, 1.80f, 0.032f, 0.025f, 0.0f, fl_rgb(96, 92, 84), ambient_shade, 0, tz_c, true);
            draw_entity_cyl(v, pr->x, pr->y, 1.80f, 1.88f, 0.055f, 0.020f, 0.0f, fl_rgb(214, 190, 108), 256, 0, tz_c, true);
            if (pr->kind == PROP_FLAG_POL) {
                draw_entity_box(v, pr->x, pr->y, 0.0f, wv, 0.22f, 0.0f, 1.66f, 0.20f, 0.02f, 0.09f, 0.0f, fl_rgb(232, 228, 220), 250, 0, tz_c);
                draw_entity_box(v, pr->x, pr->y, 0.0f, wv, 0.22f, 0.0f, 1.48f, 0.20f, 0.02f, 0.09f, 0.0f, fl_rgb(196, 42, 46), 250, 0, tz_c);
            } else {
                draw_entity_box(v, pr->x, pr->y, 0.0f, wv, 0.22f, 0.0f, 1.57f, 0.20f, 0.02f, 0.17f, 0.0f, fl_rgb(122, 136, 122), 250, 0, tz_c);
                draw_entity_box(v, pr->x, pr->y, 0.0f, wv, 0.22f, 0.0f, 1.57f, 0.05f, 0.025f, 0.11f, 0.0f, fl_rgb(34, 36, 38), 250, 0, tz_c);
            }
            break;
        }
        default: break;
    }
}

/* ============================================================================
   2B. 3D GRENADES & MULTI-PUFF VOLUMETRIC EXPLOSIONS
   ============================================================================ */
void mesh3d_draw_grenade(const View3D *v, const Grenade *gr) {
    float dx = gr->x - v->cam_x, dy = gr->y - v->cam_y;
    float tz_c = v->inv_det * (-v->plane_y * dx + v->plane_x * dy);
    if (tz_c <= 0.18f || tz_c > M3D_MAX_DIST) return;

    draw_ground_shadow(v, gr->x, gr->y, 0.10f);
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

    float u = ex->age / ex->max_age;
    float grow = sinf(fl_clampf(u * 1.45f, 0.0f, 1.0f) * FL_HALF_PI);
    float rad = ex->radius * 0.22f * (0.25f + 0.75f * grow);

    if (u < 0.58f) {
        float fl = (1.0f - u / 0.58f);
        float r_core = rad * (0.55f + 0.45f * fl);
        draw_entity_box(v, ex->x, ex->y, ex->z + 0.12f + u * 0.4f, ex->age * 5.0f, 0.0f, 0.0f, 0.0f,
                        r_core, r_core, r_core * 1.1f, 0.35f, fl_rgb(255, 244, 176), 256, 0, tz_c);

        static const float OFFS[4][3] = {
            { 0.55f,  0.30f, 0.20f}, {-0.50f,  0.35f, 0.32f},
            { 0.30f, -0.55f, 0.26f}, {-0.40f, -0.45f, 0.45f}
        };
        for (int k = 0; k < 4; k++) {
            float ox = OFFS[k][0] * rad * (1.2f + u * 1.4f);
            float oy = OFFS[k][1] * rad * (1.2f + u * 1.4f);
            float oz = OFFS[k][2] * rad * (1.0f + u * 2.2f);
            float lr = rad * (0.42f + 0.22f * fl);
            uint32_t fc = (k & 1) ? fl_rgb(255, 166, 42) : fl_rgb(236, 94, 24);
            draw_entity_box(v, ex->x + ox, ex->y + oy, ex->z + oz, ex->age * (3.0f + k), 0.0f, 0.0f, 0.0f,
                            lr, lr, lr, ex->age * 1.5f, fc, 256, 0, tz_c);
        }
    }
    if (u > 0.10f) {
        float sr = rad * (0.40f + u * 0.55f);
        float sh = ex->z + 0.45f + u * 1.65f;
        draw_entity_box(v, ex->x + 0.18f, ex->y - 0.12f, sh, ex->age * 1.4f, 0.0f, 0.0f, 0.0f,
                        sr, sr, sr * 0.8f, 0.2f, fl_rgb(64, 60, 56), 220, 0, tz_c);
        draw_entity_box(v, ex->x - 0.25f, ex->y + 0.22f, sh + 0.32f, -ex->age * 1.8f, 0.0f, 0.0f, 0.0f,
                        sr * 0.78f, sr * 0.78f, sr * 0.72f, -0.2f, fl_rgb(82, 78, 74), 215, 0, tz_c);
    }
}

/* ============================================================================
   3. HIGHER-POLY REALISTIC 3D WEAPON VIEWMODELS (CYLINDERS + TAPERED FRUSTUMS)
      All parts share a coherent gun-local coordinate frame:
      +X = right, +Y = up, +Z = forward toward muzzle!
   ============================================================================ */
typedef struct {
    float ox, oy, oz;
    float cp, sp;
    float cy, sy;
    float fov_x, fov_y;
    uint32_t ambient;
} VmRig;

static inline bool vm_project(const View3D *v, const VmRig *rig, V3 local, V3 *out_cam, ProjV *out_p) {
    /* Pitch around X, then Yaw around Y, then translate to rig origin */
    float y1 = local.y * rig->cp - local.z * rig->sp;
    float z1 = local.y * rig->sp + local.z * rig->cp;
    float x2 = local.x * rig->cy + z1 * rig->sy;
    float z2 = -local.x * rig->sy + z1 * rig->cy;

    out_cam->x = rig->ox + x2;
    out_cam->y = rig->oy + y1;
    out_cam->z = rig->oz + z2;
    if (out_cam->z <= 0.045f) return false;

    out_p->sx = (float)v->w * 0.5f + (out_cam->x / out_cam->z) * rig->fov_x;
    out_p->sy = (float)v->h * 0.5f - (out_cam->y / out_cam->z) * rig->fov_y;
    /* Scale viewmodel depth into exact near Z range [3..75] for per-pixel self-occlusion (< 80) */
    out_p->tz = fl_clampf(out_cam->z * 0.125f, 0.006f, 0.145f);
    return true;
}

/* Shade and rasterize a quad in viewmodel camera space (handles backface culling + metallic specular!) */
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
        /* Top-left key light + warm rim highlight for crisp gunmetal & walnut contours */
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

    /* Per-pixel Z-buffered triangle rasterization for razor-sharp machined weapon intersections! */
    rast_tri(v, p0, p1, p2, fcol, true, 0);
    rast_tri(v, p0, p2, p3, fcol, true, 0);
}

/* Tapered / sloped frustum prism between Z=z0 (centered at x0,y0 with half-size hx0,hy0)
   and Z=z1 (centered at x1,y1 with half-size hx1,hy1). Perfect for stocks, grips, slides, triggers! */
static void vm_taper(const View3D *v, const VmRig *rig,
                     float x0, float y0, float z0, float hx0, float hy0,
                     float x1, float y1, float z1, float hx1, float hy1,
                     uint32_t col, float spec) {
    /* 0..3 = rear face (z0), 4..7 = front face (z1) */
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
    /* Outward CCW winding when viewed from outside in +X right, +Y up, +Z forward */
    static const int Q[6][4] = {
        {0, 1, 2, 3}, /* back (-Z) */
        {5, 4, 7, 6}, /* front (+Z) */
        {4, 0, 3, 7}, /* left (-X) */
        {1, 5, 6, 2}, /* right (+X) */
        {3, 2, 6, 7}, /* top (+Y) */
        {4, 5, 1, 0}  /* bottom (-Y) */
    };
    for (int f = 0; f < 6; f++) {
        int a = Q[f][0], b = Q[f][1], c = Q[f][2], d = Q[f][3];
        vm_emit_quad(v, rig, cv[a], cv[b], cv[c], cv[d], pv[a], pv[b], pv[c], pv[d], col, spec, false);
    }
}

/* True N-sided cylindrical / conical tube between ANY two 3D gun-local endpoints A and B!
   (Round rifle barrels, Luger tapered barrels, MP38 receivers, 6 spinning Minigun barrels,
    circular clamp rings, hooded sights, cylindrical drums, bolt knobs, carry handles!) */
static void vm_tube(const View3D *v, const VmRig *rig,
                    float ax, float ay, float az, float r0,
                    float bx, float by, float bz, float r1,
                    int segs, float roll_ang, uint32_t col, float spec, bool unlit) {
    if (segs > 10) segs = 10;
    V3 dir = {bx - ax, by - ay, bz - az};
    float len = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len < 1e-5f) return;
    dir.x /= len; dir.y /= len; dir.z /= len;

    /* Orthonormal basis (u, w) perpendicular to tube axis */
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
        /* End caps */
        vm_emit_quad(v, rig, ca, c0[j], c0[i], ca, pa, p0[j], p0[i], pa, col, spec * 0.6f, unlit);
        vm_emit_quad(v, rig, cb, c1[i], c1[j], cb, pb, p1[i], p1[j], pb, col, spec * 0.6f, unlit);
    }
}

/* Blazing 3D multi-ray muzzle flash at gun-local (fx, fy, fz) */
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

    /* Reserve near Z [1..79] cleanly for 3D weapon self-occlusion */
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

    if (pl->weapon == WEAP_MINIGUN) {
        /* Iconic unobstructed hip-mounted rotary framing — full 6-barrel cluster & brass belt visible! */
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

    /* Close-Quarters Bayonet Slash (T key) — sculpted steel blade + crossguard + walnut pommel! */
    if (pl->melee_t > 0.0f) {
        float mu = sinf((pl->melee_t / 0.24f) * FL_PI);
        VmRig mrig = {
            .ox = 0.16f - mu * 0.34f, .oy = -0.08f + mu * 0.04f, .oz = 0.46f + mu * 0.12f,
            .cp = cosf(-0.15f), .sp = sinf(-0.15f),
            .cy = cosf(-0.85f + mu * 1.45f), .sy = sinf(-0.85f + mu * 1.45f),
            .fov_x = rig.fov_x, .fov_y = rig.fov_y, .ambient = ambient_shade
        };
        vm_taper(v, &mrig, 0.0f, 0.0f, -0.02f, 0.008f, 0.022f, 0.0f, 0.006f, 0.26f, 0.002f, 0.004f, fl_rgb(206, 214, 222), 1.4f);
        vm_taper(v, &mrig, 0.0f, 0.0f, -0.03f, 0.014f, 0.042f, 0.0f, 0.0f, -0.01f, 0.014f, 0.042f, steel_dk, 0.8f);
        vm_tube(v, &mrig, 0.0f, 0.0f, -0.14f, 0.018f, 0.0f, 0.0f, -0.03f, 0.020f, 8, 0.0f, wood, 0.3f, false);
        vm_tube(v, &mrig, 0.0f, -0.01f, -0.10f, 0.032f, 0.02f, -0.02f, -0.05f, 0.030f, 6, 0.0f, skin, 0.0f, false);
        return;
    }

    if (pl->weapon == WEAP_RIFLE) {
        /* ===== 1. KARABINER 98K / KBK WZ. 29 BOLT-ACTION RIFLE ===== */
        /* Tapered walnut buttstock -> slim wrist -> contoured forend -> upper handguard */
        vm_taper(v, &rig, 0.0f, -0.058f, -0.34f, 0.024f, 0.052f, 0.0f, -0.028f, -0.14f, 0.018f, 0.026f, wood_dk, 0.25f);
        vm_taper(v, &rig, 0.0f, -0.028f, -0.14f, 0.019f, 0.026f, 0.0f, -0.010f,  0.04f, 0.024f, 0.030f, wood,    0.30f);
        vm_taper(v, &rig, 0.0f, -0.010f,  0.04f, 0.023f, 0.027f, 0.0f,  0.004f,  0.29f, 0.016f, 0.017f, wood,    0.30f);
        vm_taper(v, &rig, 0.0f,  0.018f,  0.05f, 0.017f, 0.012f, 0.0f,  0.017f,  0.24f, 0.014f, 0.010f, wood_dk, 0.20f);

        /* Cylindrical blued-steel receiver + chamber + long tapered round steel barrel */
        vm_tube(v, &rig, 0.0f, 0.024f, -0.09f, 0.018f, 0.0f, 0.024f,  0.06f, 0.018f, 8, 0.2f, steel_dk, 1.1f, false);
        vm_tube(v, &rig, 0.0f, 0.024f,  0.06f, 0.013f, 0.0f, 0.024f,  0.46f, 0.009f, 8, 0.2f, steel,    1.2f, false);
        /* Twin steel barrel bands + nose cap + under-barrel cleaning rod */
        vm_tube(v, &rig, 0.0f, 0.010f,  0.17f, 0.022f, 0.0f, 0.010f,  0.19f, 0.022f, 8, 0.0f, steel_lt, 1.1f, false);
        vm_tube(v, &rig, 0.0f, 0.011f,  0.28f, 0.020f, 0.0f, 0.011f,  0.31f, 0.018f, 8, 0.0f, steel,    1.1f, false);
        vm_tube(v, &rig, 0.0f, 0.004f,  0.30f, 0.004f, 0.0f, 0.004f,  0.42f, 0.004f, 6, 0.0f, steel_dk, 0.8f, false);

        /* Animated cylindrical bolt + angled bolt handle + spherical bolt knob! */
        float bolt_pull = (pl->bolt_sfx_t > 0.0f) ? sinf(fl_clampf(pl->bolt_sfx_t / 0.24f, 0.0f, 1.0f) * FL_PI) : 0.0f;
        float bz_bolt = -0.045f - bolt_pull * 0.045f;
        float by_bolt = 0.024f + bolt_pull * 0.018f;
        vm_tube(v, &rig, 0.0f, 0.026f, bz_bolt - 0.04f, 0.012f, 0.0f, 0.026f, bz_bolt + 0.03f, 0.012f, 8, 0.0f, steel_lt, 1.4f, false);
        vm_tube(v, &rig, 0.014f, by_bolt, bz_bolt, 0.006f, 0.046f, by_bolt - 0.014f + bolt_pull * 0.025f, bz_bolt - 0.01f, 0.005f, 6, 0.0f, steel_lt, 1.3f, false);
        vm_tube(v, &rig, 0.044f, by_bolt - 0.016f + bolt_pull * 0.025f, bz_bolt - 0.012f, 0.011f,
                0.054f, by_bolt - 0.018f + bolt_pull * 0.025f, bz_bolt - 0.012f, 0.009f, 6, 0.0f, steel_lt, 1.4f, false);

        /* Tangent rear sight leaf + hooded circular front sight! */
        vm_taper(v, &rig, -0.010f, 0.041f, 0.09f, 0.004f, 0.007f, -0.010f, 0.041f, 0.14f, 0.004f, 0.005f, steel_dk, 0.9f);
        vm_taper(v, &rig,  0.010f, 0.041f, 0.09f, 0.004f, 0.007f,  0.010f, 0.041f, 0.14f, 0.004f, 0.005f, steel_dk, 0.9f);
        vm_taper(v, &rig, 0.0f, 0.040f, 0.432f, 0.003f, 0.012f, 0.0f, 0.042f, 0.440f, 0.002f, 0.010f, steel_dk, 0.9f); /* front blade */
        vm_tube(v, &rig, 0.0f, 0.042f, 0.425f, 0.013f, 0.0f, 0.042f, 0.442f, 0.013f, 8, 0.0f, steel_dk, 1.0f, false); /* sight hood */

        /* Trigger guard + trigger */
        vm_taper(v, &rig, 0.0f, -0.042f, -0.09f, 0.008f, 0.004f, 0.0f, -0.042f, -0.01f, 0.008f, 0.004f, steel_dk, 0.8f);

        /* Left support hand gripping forend + angled uniform sleeve */
        vm_tube(v, &rig, -0.032f, -0.025f, 0.14f, 0.026f, 0.005f, -0.015f, 0.18f, 0.024f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, -0.14f, -0.14f, -0.04f, 0.044f, -0.038f, -0.032f, 0.13f, 0.032f, 8, 0.0f, sleeve, 0.1f, false);
        /* Right trigger hand */
        vm_tube(v, &rig, 0.016f, -0.045f, -0.12f, 0.025f, 0.008f, -0.035f, -0.07f, 0.023f, 6, 0.0f, skin, 0.0f, false);

        if (pl->flash_t > 0.0f) {
            vm_muzzle_flash(v, &rig, 0.0f, 0.024f, 0.50f, 0.085f, g->battle_time * 37.0f);
        }
    } else if (pl->weapon == WEAP_SMG) {
        /* ===== 2. MP 38 / PM WZ. 39 MORS SUBMACHINE GUN ===== */
        /* Iconic fluted cylindrical steel upper receiver + rear cap */
        vm_tube(v, &rig, 0.0f, 0.018f, -0.13f, 0.022f, 0.0f, 0.018f, 0.16f, 0.021f, 8, 0.2f, steel, 1.25f, false);
        vm_taper(v, &rig, 0.0f, 0.038f, -0.10f, 0.008f, 0.004f, 0.0f, 0.038f, 0.14f, 0.006f, 0.004f, steel_lt, 1.3f); /* top rib */
        /* Tapered brown bakelite lower receiver & pistol grip */
        vm_taper(v, &rig, 0.0f, -0.010f, -0.11f, 0.022f, 0.020f, 0.0f, -0.006f, 0.10f, 0.019f, 0.018f, wood_dk, 0.35f);
        vm_taper(v, &rig, 0.0f, -0.110f, -0.11f, 0.016f, 0.018f, 0.0f, -0.022f, -0.075f, 0.017f, 0.020f, wood_dk, 0.30f);
        /* Folding metal stock tube underneath */
        vm_tube(v, &rig, -0.024f, -0.025f, -0.26f, 0.007f, -0.020f, -0.018f, -0.09f, 0.007f, 6, 0.0f, steel_dk, 1.0f, false);
        vm_tube(v, &rig,  0.024f, -0.025f, -0.26f, 0.007f,  0.020f, -0.018f, -0.09f, 0.007f, 6, 0.0f, steel_dk, 1.0f, false);

        /* Slender cylindrical steel barrel + muzzle nut + signature under-barrel resting bar + hooded front sight */
        vm_tube(v, &rig, 0.0f, 0.018f, 0.16f, 0.011f, 0.0f, 0.018f, 0.37f, 0.010f, 8, 0.0f, steel_dk, 1.3f, false);
        vm_tube(v, &rig, 0.0f, 0.018f, 0.36f, 0.014f, 0.0f, 0.018f, 0.385f, 0.013f, 8, 0.0f, steel_lt, 1.3f, false);
        vm_taper(v, &rig, 0.0f, 0.002f, 0.22f, 0.006f, 0.008f, 0.0f, -0.004f, 0.34f, 0.006f, 0.012f, wood_dk, 0.4f); /* resting bar */
        vm_tube(v, &rig, 0.0f, 0.036f, 0.34f, 0.012f, 0.0f, 0.036f, 0.358f, 0.012f, 8, 0.0f, steel_dk, 1.0f, false); /* sight hood */
        vm_taper(v, &rig, 0.0f, 0.035f, 0.346f, 0.002f, 0.010f, 0.0f, 0.035f, 0.352f, 0.002f, 0.010f, steel_lt, 1.0f);

        /* Magazine housing + long angled 32-round vertical steel box magazine + side cocking handle */
        vm_tube(v, &rig, 0.0f, -0.035f, 0.125f, 0.018f, 0.0f, 0.008f, 0.125f, 0.020f, 8, 0.0f, steel_dk, 1.1f, false);
        vm_taper(v, &rig, 0.0f, -0.175f, 0.138f, 0.011f, 0.018f, 0.0f, -0.030f, 0.125f, 0.013f, 0.018f, steel_dk, 1.0f);
        vm_tube(v, &rig, -0.020f, 0.018f, 0.02f, 0.006f, -0.052f, 0.018f, 0.02f, 0.009f, 6, 0.0f, steel_lt, 1.3f, false);

        /* Left support hand gripping magazine housing + sleeve */
        vm_tube(v, &rig, -0.026f, -0.040f, 0.11f, 0.026f, 0.008f, -0.032f, 0.13f, 0.024f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, -0.13f, -0.14f, -0.03f, 0.044f, -0.030f, -0.045f, 0.10f, 0.032f, 8, 0.0f, sleeve, 0.1f, false);

        if (pl->flash_t > 0.0f) {
            vm_muzzle_flash(v, &rig, 0.0f, 0.018f, 0.42f, 0.075f, g->battle_time * 51.0f);
        }
    } else if (pl->weapon == WEAP_PISTOL) {
        /* ===== 3. P08 LUGER / VIS WZ. 35 SIDEARM ===== */
        /* Tapered cylindrical blued-steel barrel + front sight ramp */
        vm_tube(v, &rig, 0.0f, 0.030f, 0.05f, 0.012f, 0.0f, 0.030f, 0.21f, 0.0085f, 8, 0.0f, steel, 1.35f, false);
        vm_taper(v, &rig, 0.0f, 0.042f, 0.188f, 0.003f, 0.008f, 0.0f, 0.044f, 0.204f, 0.002f, 0.009f, steel_dk, 1.0f);

        /* Chamfered steel receiver / slide + toggle-lock side knobs + twin rear iron sights */
        vm_taper(v, &rig, 0.0f, 0.022f, -0.055f, 0.018f, 0.018f, 0.0f, 0.024f, 0.075f, 0.016f, 0.015f, steel, 1.25f);
        vm_taper(v, &rig, 0.0f, 0.038f, -0.052f, 0.014f, 0.005f, 0.0f, 0.036f, 0.068f, 0.011f, 0.004f, steel_lt, 1.4f); /* bevel top */
        vm_tube(v, &rig, -0.022f, 0.032f, -0.022f, 0.009f, 0.022f, 0.032f, -0.022f, 0.009f, 6, 0.0f, steel_dk, 1.2f, false); /* toggle knobs */
        vm_taper(v, &rig, -0.008f, 0.045f, -0.046f, 0.003f, 0.005f, -0.008f, 0.045f, -0.038f, 0.003f, 0.005f, steel_dk, 0.9f);
        vm_taper(v, &rig,  0.008f, 0.045f, -0.046f, 0.003f, 0.005f,  0.008f, 0.045f, -0.038f, 0.003f, 0.005f, steel_dk, 0.9f);

        /* Lower frame + open trigger guard + curved trigger */
        vm_taper(v, &rig, 0.0f, 0.004f, -0.045f, 0.014f, 0.010f, 0.0f, 0.008f, 0.065f, 0.012f, 0.008f, steel_dk, 1.0f);
        vm_taper(v, &rig, 0.0f, -0.026f, -0.005f, 0.006f, 0.003f, 0.0f, -0.026f, 0.042f, 0.006f, 0.003f, steel_dk, 0.9f);
        vm_taper(v, &rig, 0.0f, -0.022f,  0.040f, 0.005f, 0.016f, 0.0f,  0.004f, 0.046f, 0.005f, 0.004f, steel_dk, 0.9f);

        /* Swept-back angled checkered walnut pistol grip + magazine heel */
        vm_taper(v, &rig, 0.0f, -0.092f, -0.088f, 0.016f, 0.022f, 0.0f, -0.006f, -0.035f, 0.016f, 0.020f, wood, 0.35f);
        vm_taper(v, &rig, 0.0f, -0.100f, -0.094f, 0.018f, 0.006f, 0.0f, -0.092f, -0.088f, 0.017f, 0.006f, steel_dk, 0.9f);

        /* Two-handed tactical grip & cuffs */
        vm_tube(v, &rig, 0.004f, -0.065f, -0.072f, 0.026f, -0.004f, -0.032f, -0.048f, 0.025f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, 0.075f, -0.16f, -0.19f, 0.038f, 0.014f, -0.068f, -0.08f, 0.030f, 8, 0.0f, sleeve, 0.1f, false);
        vm_tube(v, &rig, -0.085f, -0.16f, -0.18f, 0.036f, -0.018f, -0.064f, -0.06f, 0.028f, 8, 0.0f, sleeve, 0.1f, false);

        if (pl->flash_t > 0.0f) {
            vm_muzzle_flash(v, &rig, 0.0f, 0.030f, 0.245f, 0.058f, g->battle_time * 43.0f);
        }
    } else {
        /* ===== 4. MG-134 / CKM-6 SIX-BARREL ROTARY MINIGUN! ===== */
        float spin = pl->minigun_spin_ang;

        /* Heavy cylindrical receiver housing + rear electric drive motor drum + bronze end-cap */
        vm_tube(v, &rig, 0.0f, 0.00f, -0.16f, 0.062f, 0.0f, 0.00f,  0.07f, 0.058f, 10, 0.0f, steel_dk, 1.15f, false);
        vm_tube(v, &rig, 0.0f, 0.028f, -0.22f, 0.038f, 0.0f, 0.028f, -0.10f, 0.038f, 8, 0.0f, steel, 1.3f, false); /* electric drive motor */
        vm_tube(v, &rig, 0.0f, 0.028f, -0.24f, 0.030f, 0.0f, 0.028f, -0.22f, 0.035f, 8, 0.0f, brass, 1.4f, false); /* motor cap */
        /* Cooling ribs around receiver */
        vm_tube(v, &rig, 0.0f, 0.00f, -0.05f, 0.066f, 0.0f, 0.00f, -0.025f, 0.066f, 10, 0.0f, steel, 1.2f, false);
        vm_tube(v, &rig, 0.0f, 0.00f,  0.02f, 0.064f, 0.0f, 0.00f,  0.050f, 0.064f, 10, 0.0f, steel, 1.2f, false);

        /* 6 INDIVIDUAL SPINNING CYLINDRICAL STEEL BARRELS in hexagonal cluster! */
        const float ring_r = 0.033f;
        for (int b = 0; b < 6; b++) {
            float a = spin + (float)b * (FL_TAU / 6.0f);
            float bx_b = cosf(a) * ring_r;
            float by_b = sinf(a) * ring_r;
            uint32_t bcol = (b & 1) ? steel : steel_lt;
            /* Heat glow on barrel tips when firing fast! */
            if (pl->flash_t > 0.0f && (b == 0 || b == 3)) bcol = fl_rgb(168, 134, 114);
            vm_tube(v, &rig, bx_b, by_b, 0.06f, 0.0095f, bx_b, by_b, 0.50f, 0.0085f, 6, a, bcol, 1.35f, false);
        }

        /* 3 Circular 8-sided Barrel Clamp Discs rotating in sync with the 6 barrels! */
        vm_tube(v, &rig, 0.0f, 0.00f, 0.14f, 0.048f, 0.0f, 0.00f, 0.165f, 0.048f, 8, spin, steel_dk, 1.2f, false);
        vm_tube(v, &rig, 0.0f, 0.00f, 0.33f, 0.046f, 0.0f, 0.00f, 0.355f, 0.046f, 8, spin, steel_dk, 1.2f, false);
        vm_tube(v, &rig, 0.0f, 0.00f, 0.46f, 0.047f, 0.0f, 0.00f, 0.485f, 0.047f, 8, spin, steel,    1.3f, false);

        /* Iconic Top Tubular Chainsaw Carry Handle + Struts (recessed cleanly over rear housing) */
        vm_tube(v, &rig, 0.0f, 0.056f, -0.09f, 0.009f, 0.0f, 0.112f, -0.05f, 0.008f, 6, 0.0f, steel_dk, 1.0f, false);
        vm_tube(v, &rig, 0.0f, 0.056f,  0.04f, 0.009f, 0.0f, 0.112f,  0.07f, 0.008f, 6, 0.0f, steel_dk, 1.0f, false);
        vm_tube(v, &rig, 0.0f, 0.112f, -0.06f, 0.011f, 0.0f, 0.112f,  0.08f, 0.011f, 8, 0.0f, wood_dk,  0.4f, false);

        /* Side Brass Ammunition Feed Chute & Cylindrical Rotary Drum + Gleaming Brass Belt! */
        vm_taper(v, &rig, -0.072f, -0.036f, -0.04f, 0.020f, 0.015f, -0.050f, -0.002f, -0.02f, 0.016f, 0.014f, steel_dk, 0.9f);
        vm_tube(v, &rig, -0.092f, -0.068f, -0.09f, 0.048f, -0.092f, -0.068f, 0.03f, 0.048f, 8, 0.0f, fl_rgb(76, 86, 62), 0.7f, false);
        /* Visible gleaming golden brass cartridge belt links feeding into receiver! */
        for (int c = 0; c < 4; c++) {
            float cy_c = -0.036f + (float)c * 0.012f;
            float cx_c = -0.070f + (float)c * 0.007f;
            vm_tube(v, &rig, cx_c, cy_c, -0.042f, 0.0055f, cx_c, cy_c, 0.008f, 0.0055f, 4, 0.0f, brass, 1.5f, false);
        }

        /* Left hand gripping lower-left support handle cleanly below the 6 barrels (zero obstruction!) */
        vm_tube(v, &rig, -0.052f, -0.068f, 0.08f, 0.022f, -0.012f, -0.058f, 0.11f, 0.021f, 6, 0.0f, skin, 0.0f, false);
        vm_tube(v, &rig, -0.22f, -0.22f, -0.08f, 0.042f, -0.056f, -0.075f, 0.07f, 0.028f, 8, 0.0f, sleeve, 0.1f, false);

        if (pl->flash_t > 0.0f) {
            vm_muzzle_flash(v, &rig, 0.0f, 0.006f, 0.54f, 0.105f, spin * 2.5f);
        }
    }
}
