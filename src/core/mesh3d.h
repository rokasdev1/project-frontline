#ifndef FRONTLINE_MESH3D_H
#define FRONTLINE_MESH3D_H

#include "types.h"
#include "render.h"

typedef struct {
    int      w, h;
    uint32_t *fb;
    uint16_t *zbuf;
    float    cam_x, cam_y, cam_z;
    float    dir_x, dir_y;
    float    plane_x, plane_y;
    float    inv_det;
    int      horizon_y;
    float    proj_scale;
    uint32_t fog_col;
    float    time;
} View3D;

/* Draw a true 3D articulated low-poly WWII soldier (GTA 3 faceted + cylindrical helmet) */
void mesh3d_draw_soldier(const View3D *v, float wx, float wy, float yaw,
                         Side side, SoldierPose pose, float anim_t,
                         uint32_t ambient_shade, uint32_t hurt_tint,
                         bool friendly_marker, bool is_smg);

/* Draw true 3D environmental props (crates, lamps, trees, flags, rubble, fire, cylindrical barrels) */
void mesh3d_draw_prop(const View3D *v, const MapProp *pr, uint32_t ambient_shade);

/* Draw 3D tumbling hand grenade */
void mesh3d_draw_grenade(const View3D *v, const Grenade *gr);

/* Draw 3D multi-layered expanding fireball & smoke explosion */
void mesh3d_draw_explosion(const View3D *v, const Explosion *ex);

/* Draw higher-poly 3D first-person weapon viewmodel (Rifle, SMG, Pistol, Spinning Minigun) */
void mesh3d_draw_viewmodel(const View3D *v, const GameState *g, uint32_t ambient_shade);

#endif /* FRONTLINE_MESH3D_H */
