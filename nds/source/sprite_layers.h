// 몸체와 장비형 머리 부품을 공통 팔레트 A3I5로 실행 중 조립한다.
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *pixels;
    size_t bytes;
    uint16_t w, h, stride;
} SpriteLayerImage;

typedef struct {
    SpriteLayerImage image;
    int32_t pivot_x_q8, pivot_y_q8;   // 부품 원본의 부착 기준점
    int32_t x_q8, y_q8;               // 몸체 캔버스의 부착 위치
    uint16_t scale_q12;
    int32_t angle_q8;                // 시계 방향 각도, 1도 = 256
} SpriteLayerPart;

typedef struct {
    uint16_t w, h;
    SpriteLayerImage body;
    SpriteLayerPart back, front;
    SpriteLayerImage occlusion;      // 몸체와 같은 크기, 앞 팔·손은 255
} SpriteLayerPose;

enum { SPR_LAYER_OK = 0, SPR_LAYER_INVALID = -1, SPR_LAYER_BOUNDS = -2 };

// 잘림·손상 입력은 출력 버퍼를 건드리기 전에 거부한다. 행의 여분 바이트는 보존한다.
int sprite_layers_compose(uint8_t *output, size_t capacity, unsigned stride,
                          const SpriteLayerPose *pose);
