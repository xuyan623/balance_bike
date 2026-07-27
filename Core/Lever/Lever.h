#ifndef LEVER_H
#define LEVER_H

#include "stm32f1xx_hal.h"
#include <stdint.h>

typedef HAL_StatusTypeDef (*LeverReadRawFn)(void *context, uint16_t *raw_value);

typedef struct
{
    uint16_t deadzone;
    LeverReadRawFn read_raw;
    void *read_context;
} LeverConfig_t;

typedef struct
{
    uint16_t raw;  //0~4096
    uint16_t center;
    int16_t value;  //-2048~2048 左负右正（头朝前）
    uint8_t is_calibrated;
} LeverState_t;

typedef struct
{
    LeverConfig_t config;
    LeverState_t state;
} Lever_t;

#define LEVER_CREATE_CUSTOM(read_raw_fn, read_context_ptr, deadzone_value) \
        {                                                                  \
            {                                                              \
                deadzone_value,                                            \
                read_raw_fn,                                               \
                read_context_ptr,                                          \
            },                                                             \
            {0},                                                           \
        }                                                                  \

#ifdef __cplusplus
extern "C" {
#endif

HAL_StatusTypeDef Lever_Init(Lever_t *lever);
HAL_StatusTypeDef Lever_Calibrate(Lever_t *lever);
HAL_StatusTypeDef Lever_Update(Lever_t *lever);
const LeverState_t *Lever_GetState(const Lever_t *lever);

#ifdef __cplusplus
}
#endif

#endif
