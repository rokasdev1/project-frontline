#ifndef FRONTLINE_MESH3D_H
#define FRONTLINE_MESH3D_H

#include "types.h"
#include "render.h"

typedef struct {
    int      w, h;
    uint32_t *fb;
    uint16_t *zbuf;
    const AssetPack *assets;
    float    cam_x, cam_y, cam_z;
    float    dir_x, dir_y;
    float    plane_x, plane_y;
    float    inv_det;
    int      horizon_y;
    float    proj_scale;
    uint32_t fog_col;
    float    time;
} View3D;

/* Draw a true 3D sculpted & UV-textured humanoid WWII soldier (incl. Heavy Bomber Juggernaut!) */
void mesh3d_draw_soldier(const View3D *v, float wx, float wy, float wz, float yaw,
                         Side side, SoldierPose pose, float anim_t,
                         uint32_t ambient_shade, uint32_t hurt_tint,
                         bool friendly_marker, bool is_smg, bool helmet_off,
                         bool is_bomber, float hp_ratio);

/* Draw true 3D environmental props at elevation wz */
void mesh3d_draw_prop(const View3D *v, const MapProp *pr, float wz, uint32_t ambient_shade);

/* Draw Fortnite-style glowing 3D Loot Chest with animated lid & rarity light pillar */
void mesh3d_draw_loot_crate(const View3D *v, const LootCrate *cr, uint32_t ambient_shade);

/* Draw spinning flying steel helmet popped off on a headshot */
void mesh3d_draw_flying_helmet(const View3D *v, const FlyingHelmet *fh, uint32_t ambient_shade);

/* Draw persistent wall bullet-hole scorch decal */
void mesh3d_draw_decal(const View3D *v, const BulletDecal *dc);

/* Draw 3D tumbling hand grenade */
void mesh3d_draw_grenade(const View3D *v, const Grenade *gr);

/* Draw 3D multi-layered expanding fireball & smoke explosion */
void mesh3d_draw_explosion(const View3D *v, const Explosion *ex);

/* Draw higher-poly 3D first-person weapon viewmodel with rarity finish (Common/Rare/Epic/Legendary) */
void mesh3d_draw_viewmodel(const View3D *v, const GameState *g, uint32_t ambient_shade);

/* Draw 3D Motorized WWII Scout Jeep in world space */
void mesh3d_draw_vehicle(const View3D *v, const Vehicle *veh, uint32_t ambient_shade);

/* Draw 3D First-Person Open-Top Scout Jeep Cockpit (hood, rotating steering wheel, pintle MG) */
void mesh3d_draw_vehicle_cockpit(const View3D *v, const GameState *g, const Vehicle *veh, uint32_t ambient_shade);

/* Battlefield V4 3D Entities: Panzerfaust Rockets, Medkit/Ammo Gadgets, Parachute Drops & WWII Aircraft */
void mesh3d_draw_rocket(const View3D *v, const Rocket *rk);
void mesh3d_draw_gadget(const View3D *v, const GadgetCrate *gc, uint32_t ambient_shade);
void mesh3d_draw_supply_drop(const View3D *v, const SupplyDrop *sd, uint32_t ambient_shade);
void mesh3d_draw_sky_plane(const View3D *v, const SkyPlane *sp);

/* V6 Tech-Breaking 3D Entities: Verlet Ragdolls, Brick Debris, Volumetric Smoke, Stuka & Armored Convoy! */
void mesh3d_draw_ragdoll(const View3D *v, const Ragdoll *rg, uint32_t ambient_shade);
void mesh3d_draw_debris(const View3D *v, const DebrisChunk *db, uint32_t ambient_shade);
void mesh3d_draw_smoke(const View3D *v, const SmokeCloud *sm);
void mesh3d_draw_stuka(const View3D *v, const StukaEvent *st);
void mesh3d_draw_convoy(const View3D *v, const ArmoredConvoy *cv, uint32_t ambient_shade);

#endif /* FRONTLINE_MESH3D_H */
