#ifndef SWITCH3POS_H
#define SWITCH3POS_H

#include "stm32f1xx_hal.h"
#include <stdint.h>

typedef enum
{
    SWITCH3POS_POSITION_INVALID = 0,
    SWITCH3POS_POSITION_CENTER = 1,
    SWITCH3POS_POSITION_HIGH = 2,
    SWITCH3POS_POSITION_LOW = 3,
} Switch3PosPosition_t;

typedef struct
{
    GPIO_TypeDef *high_port;
    uint16_t high_pin;
    GPIO_TypeDef *low_port;
    uint16_t low_pin;
    GPIO_PinState active_level;
} Switch3PosConfig_t;

typedef struct
{
    uint8_t high_active;
    uint8_t low_active;
    uint8_t changed;
    Switch3PosPosition_t position;
    Switch3PosPosition_t previous_position;
} Switch3PosState_t;

typedef struct
{
    Switch3PosConfig_t config;
    Switch3PosState_t state;
} Switch3Pos_t;

#define SWITCH3POS_CREATE(high_port_ptr, high_pin_value, low_port_ptr, low_pin_value, active_level_value) \
        {                                                                                                  \
            {                                                                                              \
                high_port_ptr,                                                                             \
                high_pin_value,                                                                            \
                low_port_ptr,                                                                              \
                low_pin_value,                                                                             \
                active_level_value,                                                                        \
            },                                                                                             \
            {0},                                                                                           \
        }                                                                                                  \

/*
 * Intended for the two 3-position switches currently wired as:
 * SW1_H -> PA11, SW1_L -> PA12
 * SW2_H -> PA15, SW2_L -> PB3
 *
 * Current CubeMX config uses pull-up inputs, so the common wiring is:
 * - active pin pulled to GND when that side is selected
 * - center position leaves both inputs inactive
 * Therefore current hardware should use active_level = GPIO_PIN_RESET.
 */

#ifdef __cplusplus
extern "C" {
#endif

HAL_StatusTypeDef Switch3Pos_Init(Switch3Pos_t *sw);
HAL_StatusTypeDef Switch3Pos_Update(Switch3Pos_t *sw);
const Switch3PosState_t *Switch3Pos_GetState(const Switch3Pos_t *sw);

#ifdef __cplusplus
}
#endif

#endif
