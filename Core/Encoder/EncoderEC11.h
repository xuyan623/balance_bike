#ifndef ENCODER_EC11_H
#define ENCODER_EC11_H

#include "tim.h"
#include <stdint.h>

#define ENCODER_EC11_CREATE(htim_ptr)                     \
        {                                                       \
            {                                                   \
                htim_ptr,                                       \
            },                                                  \
            {0},                                                \
        }                                                       \

typedef struct {
    TIM_HandleTypeDef *htim;
} EncoderEC11Config_t;

typedef struct {
    uint16_t raw_count;
    uint16_t previous_raw_count;
    int16_t delta;  //逆时针旋转为负，顺时针旋转为正
    int32_t position; //逆时针旋转为负，顺时针旋转为正
} EncoderEC11State_t;

typedef struct {
    EncoderEC11Config_t config;
    EncoderEC11State_t state;
} EncoderEC11_t;

#ifdef __cplusplus
extern "C" {
#endif

HAL_StatusTypeDef EncoderEC11_Init(EncoderEC11_t *encoder);
HAL_StatusTypeDef EncoderEC11_Start(EncoderEC11_t *encoder);
HAL_StatusTypeDef EncoderEC11_Update(EncoderEC11_t *encoder);
HAL_StatusTypeDef EncoderEC11_Reset(EncoderEC11_t *encoder);
void EncoderEC11_SetPosition(EncoderEC11_t *encoder, int32_t position);
const EncoderEC11State_t *EncoderEC11_GetState(const EncoderEC11_t *encoder);

#ifdef __cplusplus
}
#endif

#endif
