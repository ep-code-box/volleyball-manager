// 승인 원화의 부착점·앞뒤 부품·흔들림 변형을 실행 중 선택한다.
#pragma once
#include <stdbool.h>
#include "sprite_layers.h"
#include "sprite_data.h"

typedef struct {
    SpriteLayerImage image;
    int32_t pivot_x_q8, pivot_y_q8;
} SpriteHairPiece;

typedef struct {
    SpriteHairPiece piece;
    int16_t sway_q12;
    int8_t velocity_sign;
} SpriteHairVariant;

typedef struct {
    SpriteHairPiece front;
    const SpriteHairVariant *back;
    uint16_t back_count;
} SpriteHairView;

typedef struct { uint8_t x, y, n; } SpriteMaskRun;

typedef struct {
    int32_t x_q8, y_q8, angle_q8;
    uint16_t scale_q12;
    uint8_t view;
    const SpriteMaskRun *occlusion_runs;
    uint16_t occlusion_count;
} SpriteHairMount;

typedef struct {
    bool bald_body;
    uint16_t pose_count, style_count, view_count;
    const SpriteHairMount *mounts;
    const SpriteHairView *hair;       // 머리 모양 × 고개 방향
} SpriteAttachmentSet;

extern const SpriteAttachmentSet SPR_ATTACHMENTS;
extern uint32_t sprite_attachment_errors, sprite_attachment_composes;
bool sprite_attachments_active(void);
int sprite_attachments_key(int frame, int style, float sway, float velocity);
const uint8_t *sprite_attachments_frame(int frame, int key, const uint8_t *body, const SprFrame *geometry);
void sprite_attachments_reset(void);
