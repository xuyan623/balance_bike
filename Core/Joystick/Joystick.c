#include "Joystick.h"

static uint16_t joystick_center_x;
static uint16_t joystick_center_y;
static uint8_t joystick_is_calibrated;

static int16_t Joystick_ApplyDeadzone(int16_t value, uint16_t deadzone)
{
    if ((value > -(int16_t)deadzone) && (value < (int16_t)deadzone))
    {
        return 0;
    }

    return value;
}

HAL_StatusTypeDef Joystick_Init(Joystick_t *joy)
{
    if ((joy == NULL) ||
        (joy->config.hadc == NULL) ||
        (joy->config.adc_buffer == NULL) ||
        (joy->config.adc_buffer_length < 2U) ||
        (joy->config.x_index >= joy->config.adc_buffer_length) ||
        (joy->config.y_index >= joy->config.adc_buffer_length) ||
        (joy->config.x_index == joy->config.y_index))
    {
        return HAL_ERROR;
    }

    joy->state.raw_x = 0U;
    joy->state.raw_y = 0U;
    joy->state.x = 0;
    joy->state.y = 0;
    joy->state.pressed = 0U;

    if (HAL_ADCEx_Calibration_Start(joy->config.hadc) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (HAL_ADC_Start_DMA(joy->config.hadc,
                          (uint32_t *)joy->config.adc_buffer,
                          joy->config.adc_buffer_length) != HAL_OK)
    {
        return HAL_ERROR;
    }

    joystick_center_x = 0U;
    joystick_center_y = 0U;
    joystick_is_calibrated = 0U;
    return HAL_OK;
}

HAL_StatusTypeDef Joystick_Calibrate(Joystick_t *joy)
{
    if ((joy == NULL) ||
        (joy->config.adc_buffer == NULL) ||
        (joy->config.adc_buffer_length < 2U) ||
        (joy->config.x_index >= joy->config.adc_buffer_length) ||
        (joy->config.y_index >= joy->config.adc_buffer_length))
    {
        return HAL_ERROR;
    }

    joystick_center_x = joy->config.adc_buffer[joy->config.x_index];
    joystick_center_y = joy->config.adc_buffer[joy->config.y_index];
    joy->state.raw_x = joystick_center_x;
    joy->state.raw_y = joystick_center_y;
    joy->state.x = 0;
    joy->state.y = 0;
    joy->state.pressed = 0U;
    joystick_is_calibrated = 1U;

    return HAL_OK;
}

HAL_StatusTypeDef Joystick_Update(Joystick_t *joy)
{
    if ((joy == NULL) ||
        (joy->config.adc_buffer == NULL) ||
        (joy->config.adc_buffer_length < 2U) ||
        (joy->config.x_index >= joy->config.adc_buffer_length) ||
        (joy->config.y_index >= joy->config.adc_buffer_length))
    {
        return HAL_ERROR;
    }

    joy->state.raw_x = joy->config.adc_buffer[joy->config.x_index];
    joy->state.raw_y = joy->config.adc_buffer[joy->config.y_index];

    if (joystick_is_calibrated != 0U)
    {
        joy->state.x = Joystick_ApplyDeadzone((int16_t)joy->state.raw_x - (int16_t)joystick_center_x,
                                              joy->config.deadzone);
        joy->state.y = Joystick_ApplyDeadzone((int16_t)joy->state.raw_y - (int16_t)joystick_center_y,
                                              joy->config.deadzone);
    }
    else
    {
        joy->state.x = 0;
        joy->state.y = 0;
    }

    if (joy->config.button_port != NULL)
    {
        joy->state.pressed = (HAL_GPIO_ReadPin(joy->config.button_port, joy->config.button_pin) ==
                              joy->config.button_pressed_level) ? 1U : 0U;
    }
    else
    {
        joy->state.pressed = 0U;
    }

    return HAL_OK;
}

const JoystickState_t *Joystick_GetState(const Joystick_t *joy)
{
    if (joy == NULL)
    {
        return NULL;
    }

    return &joy->state;
}
