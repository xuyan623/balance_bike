#ifndef JOYSTICK_H
#define JOYSTICK_H

#include "stm32f1xx_hal.h"
#include <stdint.h>

#define JOYSTICK_CREATE(hadc_handle, adc_buffer_ptr, adc_buffer_length_value, x_index_value, y_index_value, button_port_ptr, button_pin_value, button_pressed_level_value, deadzone_value) \
        {                                                       \
            {                                                   \
                hadc_handle,                                    \
                adc_buffer_ptr,                                 \
                adc_buffer_length_value,                        \
                x_index_value,                                  \
                y_index_value,                                  \
                button_port_ptr,                                \
                button_pin_value,                               \
                button_pressed_level_value,                     \
                deadzone_value,                                 \
            },                                                  \
            {0},                                                \
        }                                                       \

typedef struct {
    ADC_HandleTypeDef *hadc;
    volatile uint16_t *adc_buffer;
    uint16_t adc_buffer_length;
    uint8_t x_index;
    uint8_t y_index;
    GPIO_TypeDef *button_port;
    uint16_t button_pin;
    GPIO_PinState button_pressed_level;
    uint16_t deadzone;
} JoystickConfig_t;

typedef struct {
    uint16_t raw_x;
    uint16_t raw_y;
    int16_t x;
    int16_t y;
    uint8_t pressed;
} JoystickState_t;

typedef struct {
    JoystickConfig_t config;
    JoystickState_t state;
} Joystick_t;

#ifdef __cplusplus
extern "C" {
#endif

HAL_StatusTypeDef Joystick_Init(Joystick_t *joy);
HAL_StatusTypeDef Joystick_Calibrate(Joystick_t *joy);
HAL_StatusTypeDef Joystick_Update(Joystick_t *joy);
const JoystickState_t *Joystick_GetState(const Joystick_t *joy);

#ifdef __cplusplus
}
#endif

#endif
