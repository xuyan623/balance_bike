#include "Lever.h"

static int16_t Lever_ApplyDeadzone(int16_t value, uint16_t deadzone)
{
    if ((value > -(int16_t)deadzone) && (value < (int16_t)deadzone))
    {
        return 0;
    }

    return value;
}

static HAL_StatusTypeDef Lever_Validate(const Lever_t *lever)
{
    if ((lever == NULL) || (lever->config.read_raw == NULL))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

HAL_StatusTypeDef Lever_Init(Lever_t *lever)
{
    if (Lever_Validate(lever) != HAL_OK)
    {
        return HAL_ERROR;
    }

    lever->state.raw = 0U;
    lever->state.center = 0U;
    lever->state.value = 0;
    lever->state.is_calibrated = 0U;

    return HAL_OK;
}

HAL_StatusTypeDef Lever_Calibrate(Lever_t *lever)
{
    uint16_t raw = 0U;

    if (Lever_Validate(lever) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (lever->config.read_raw(lever->config.read_context, &raw) != HAL_OK)
    {
        return HAL_ERROR;
    }

    lever->state.center = raw;
    lever->state.raw = raw;
    lever->state.value = 0;
    lever->state.is_calibrated = 1U;

    return HAL_OK;
}

HAL_StatusTypeDef Lever_Update(Lever_t *lever)
{
    uint16_t raw = 0U;

    if (Lever_Validate(lever) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (lever->config.read_raw(lever->config.read_context, &raw) != HAL_OK)
    {
        return HAL_ERROR;
    }

    lever->state.raw = raw;

    if (lever->state.is_calibrated != 0U)
    {
        lever->state.value = Lever_ApplyDeadzone((int16_t)lever->state.raw - (int16_t)lever->state.center,
                                                 lever->config.deadzone);
    }
    else
    {
        lever->state.value = 0;
    }

    return HAL_OK;
}

const LeverState_t *Lever_GetState(const Lever_t *lever)
{
    if (lever == NULL)
    {
        return NULL;
    }

    return &lever->state;
}
