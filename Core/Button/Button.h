#ifndef BUTTON_H
#define BUTTON_H

#include "stm32f1xx_hal.h"
#include <stdint.h>

#define BUTTON_DEFAULT_LONG_PRESS_MS 500U
#define BUTTON_INTERRUPT_QUEUE_LENGTH 4U

typedef enum
{
    BUTTON_BACKEND_POLLING = 0,
    BUTTON_BACKEND_INTERRUPT = 1,
} ButtonBackend_t;

typedef struct
{
    GPIO_TypeDef *port;
    uint16_t pin;
    GPIO_PinState pressed_level;
    uint16_t debounce_ms;
    uint16_t long_press_ms;
    ButtonBackend_t backend;
} ButtonConfig_t;

typedef struct
{
    uint8_t raw_pressed;
    uint8_t pressed;
    uint8_t pressed_edge;
    uint8_t released_edge;
    /* Remains set from the long-press threshold until stable release. */
    uint8_t long_pressed;
    /* Set for exactly one Button_Update() call when the threshold is crossed. */
    uint8_t long_press_edge;
} ButtonState_t;

typedef struct
{
    ButtonConfig_t config;
    ButtonState_t state;
    uint8_t candidate_pressed;
    uint8_t candidate_valid;
    uint8_t long_press_reported;
    uint32_t candidate_tick;
    uint32_t press_tick;
    uint8_t interrupt_queue_pressed[BUTTON_INTERRUPT_QUEUE_LENGTH];
    uint32_t interrupt_queue_tick[BUTTON_INTERRUPT_QUEUE_LENGTH];
    uint8_t interrupt_queue_head;
    uint8_t interrupt_queue_tail;
    uint8_t interrupt_queue_count;
} Button_t;

#define BUTTON_CREATE_POLLING(port_ptr, pin_value, pressed_level_value, debounce_ms_value, long_press_ms_value) \
        {                                                                                                       \
            {                                                                                                   \
                port_ptr,                                                                                       \
                pin_value,                                                                                      \
                pressed_level_value,                                                                            \
                debounce_ms_value,                                                                              \
                long_press_ms_value,                                                                            \
                BUTTON_BACKEND_POLLING,                                                                         \
            },                                                                                                  \
            {0},                                                                                                \
        }                                                                                                       \

#define BUTTON_CREATE_INTERRUPT(port_ptr, pin_value, pressed_level_value, debounce_ms_value, long_press_ms_value) \
        {                                                                                                         \
            {                                                                                                     \
                port_ptr,                                                                                         \
                pin_value,                                                                                        \
                pressed_level_value,                                                                              \
                debounce_ms_value,                                                                                \
                long_press_ms_value,                                                                              \
                BUTTON_BACKEND_INTERRUPT,                                                                         \
            },                                                                                                    \
            {0},                                                                                                  \
        }                                                                                                         \

/*
 * Intended for the four standalone BIN1~4 buttons currently wired to:
 * BIN1 -> PA0
 * BIN2 -> PB9
 * BIN3 -> PB14
 * BIN4 -> PB15
 *
 * Polling backend:
 *   call Button_Update(button, now_ms) periodically.
 *
 * Interrupt backend:
 *   in user-owned HAL_GPIO_EXTI_Callback, dispatch by GPIO_Pin and call
 *   Button_NotifyInterrupt(button, now_ms), then continue calling
 *   Button_Update(button, now_ms) periodically in the main loop/task.
 */

#ifdef __cplusplus
extern "C" {
#endif

HAL_StatusTypeDef Button_Init(Button_t *button);
HAL_StatusTypeDef Button_Update(Button_t *button, uint32_t now_ms);
HAL_StatusTypeDef Button_NotifyInterrupt(Button_t *button, uint32_t now_ms);
uint8_t Button_DebounceAccept(uint32_t now_ms, uint32_t *last_tick, uint16_t debounce_ms);
const ButtonState_t *Button_GetState(const Button_t *button);

#ifdef __cplusplus
}
#endif

#endif
