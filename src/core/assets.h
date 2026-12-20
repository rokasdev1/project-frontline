#ifndef FRONTLINE_ASSETS_H
#define FRONTLINE_ASSETS_H

#include "types.h"
#include "map.h"

#define TEX_SIZE 128
#define TEX_MASK 127

#define SOLDIER_W 32
#define SOLDIER_H 48

#define PROP_W 32
#define PROP_H 48

#define WEAP_W 112
#define WEAP_H 80

typedef enum {
    POSE_IDLE = 0,
    POSE_WALK_A,
    POSE_WALK_B,
    POSE_FIRE,
    POSE_CROUCH,
    POSE_DEAD,
    POSE_COUNT
} SoldierPose;

/* 4 generated angles (0=front, 1=front-left, 2=left, 3=back);
   right & front-right use horizontal flip at draw time -> 8 directions! */
#define SOLDIER_ANGLES 4

typedef struct {
#ifdef FRONTLINE_WEBGL
    uint8_t dummy;
#else
    uint32_t textures[TEX_COUNT][TEX_SIZE * TEX_SIZE];
#endif
} AssetPack;

void assets_generate(AssetPack *a, uint32_t seed);

/* Compact 5x7 uppercase bitmap font glyph row (0..6), 5 bits LSB-left */
uint8_t font_glyph_row(char ch, int row);

#endif /* FRONTLINE_ASSETS_H */
