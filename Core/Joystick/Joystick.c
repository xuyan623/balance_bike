#include "Joystick.h"

static int16_t Joystick_ApplyDeadzone(int16_t value, uint16_t deadzone)
{
    if ((value > -(int16_t)deadzone) && (value < (int16_t)deadzone))
    {
        return 0;
    }

    return value;
}

static HAL_StatusTypeDef Joystick_Validate(const Joystick_t *joy)
{
    if (joy == NULL)
    {
        return HAL_ERROR;
    }

    if (joy->config.read_raw != NULL)
    {
        return HAL_OK;
    }

    if ((joy->config.hadc == NULL) ||
        (joy->config.adc_buffer == NULL) ||
        (joy->config.adc_buffer_length < 2U) ||
        (joy->config.x_index >= joy->config.adc_buffer_length) ||
        (joy->config.y_index >= joy->config.adc_buffer_length) ||
        (joy->config.x_index == joy->config.y_index))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

static HAL_StatusTypeDef Joystick_ReadRaw(Joystick_t *joy, uint16_t *raw_x, uint16_t *raw_y)
{
    if ((joy == NULL) || (raw_x == NULL) || (raw_y == NULL))
    {
        return HAL_ERROR;
    }

    if (joy->config.read_raw != NULL)
    {
        return joy->config.read_raw(joy->config.read_context, raw_x, raw_y);
    }

    *raw_x = joy->config.adc_buffer[joy->config.x_index];
    *raw_y = joy->config.adc_buffer[joy->config.y_index];
    return HAL_OK;
}

HAL_StatusTypeDef Joystick_Init(Joystick_t *joy)
{
    if (Joystick_Validate(joy) != HAL_OK)
    {
        return HAL_ERROR;
    }

    joy->state.raw_x = 0U;
    joy->state.raw_y = 0U;
    joy->state.center_x = 0U;
    joy->state.center_y = 0U;
    joy->state.x = 0;
    joy->state.y = 0;
    joy->state.pressed = 0U;
    joy->state.is_calibrated = 0U;

    return HAL_OK;
}

HAL_StatusTypeDef Joystick_StartAdcDma(Joystick_t *joy)
{
    if (Joystick_Validate(joy) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (joy->config.read_raw != NULL)
    {
        return HAL_OK;
    }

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

    /* Circular DMA continuously refreshes the two samples. The application
     * consumes the memory directly, so half/full callbacks would only create
     * a conversion-rate interrupt storm. Keep the transfer-error interrupt.
     */
    __HAL_DMA_DISABLE_IT(joy->config.hadc->DMA_Handle, DMA_IT_HT | DMA_IT_TC);

    return HAL_OK;
}

HAL_StatusTypeDef Joystick_Calibrate(Joystick_t *joy)
{
    uint16_t raw_x = 0U;
    uint16_t raw_y = 0U;

    if (Joystick_Validate(joy) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (Joystick_ReadRaw(joy, &raw_x, &raw_y) != HAL_OK)
    {
        return HAL_ERROR;
    }

    joy->state.center_x = raw_x;
    joy->state.center_y = raw_y;
    joy->state.raw_x = joy->state.center_x;
    joy->state.raw_y = joy->state.center_y;
    joy->state.x = 0;
    joy->state.y = 0;
    joy->state.pressed = 0U;
    joy->state.is_calibrated = 1U;

    return HAL_OK;
}

HAL_StatusTypeDef Joystick_Update(Joystick_t *joy)
{
    uint16_t raw_x = 0U;
    uint16_t raw_y = 0U;

    if (Joystick_Validate(joy) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (Joystick_ReadRaw(joy, &raw_x, &raw_y) != HAL_OK)
    {
        return HAL_ERROR;
    }

    joy->state.raw_x = raw_x;
    joy->state.raw_y = raw_y;

    if (joy->state.is_calibrated != 0U)
    {
        joy->state.x = (int16_t)-Joystick_ApplyDeadzone((int16_t)joy->state.raw_x - (int16_t)joy->state.center_x,
                                                        joy->config.deadzone);
        joy->state.y = Joystick_ApplyDeadzone((int16_t)joy->state.raw_y - (int16_t)joy->state.center_y,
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
