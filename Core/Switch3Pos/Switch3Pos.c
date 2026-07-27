#include "Switch3Pos.h"

static HAL_StatusTypeDef Switch3Pos_Validate(const Switch3Pos_t *sw)
{
    if ((sw == NULL) || (sw->config.high_port == NULL) || (sw->config.low_port == NULL))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

static uint8_t Switch3Pos_IsActive(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState active_level)
{
    return (HAL_GPIO_ReadPin(port, pin) == active_level) ? 1U : 0U;
}

static Switch3PosPosition_t Switch3Pos_ResolvePosition(uint8_t high_active, uint8_t low_active)
{
    if ((high_active != 0U) && (low_active != 0U))
    {
        return SWITCH3POS_POSITION_INVALID;
    }

    if (high_active != 0U)
    {
        return SWITCH3POS_POSITION_HIGH;
    }

    if (low_active != 0U)
    {
        return SWITCH3POS_POSITION_LOW;
    }

    return SWITCH3POS_POSITION_CENTER;
}

HAL_StatusTypeDef Switch3Pos_Init(Switch3Pos_t *sw)
{
    if (Switch3Pos_Validate(sw) != HAL_OK)
    {
        return HAL_ERROR;
    }

    sw->state.high_active = 0U;
    sw->state.low_active = 0U;
    sw->state.changed = 0U;
    sw->state.position = SWITCH3POS_POSITION_INVALID;
    sw->state.previous_position = SWITCH3POS_POSITION_INVALID;

    return HAL_OK;
}

HAL_StatusTypeDef Switch3Pos_Update(Switch3Pos_t *sw)
{
    Switch3PosPosition_t position = SWITCH3POS_POSITION_INVALID;

    if (Switch3Pos_Validate(sw) != HAL_OK)
    {
        return HAL_ERROR;
    }

    sw->state.high_active = Switch3Pos_IsActive(sw->config.high_port,
                                                sw->config.high_pin,
                                                sw->config.active_level);
    sw->state.low_active = Switch3Pos_IsActive(sw->config.low_port,
                                               sw->config.low_pin,
                                               sw->config.active_level);

    position = Switch3Pos_ResolvePosition(sw->state.high_active, sw->state.low_active);
    sw->state.previous_position = sw->state.position;
    sw->state.position = position;
    sw->state.changed = (sw->state.position != sw->state.previous_position) ? 1U : 0U;

    return HAL_OK;
}

const Switch3PosState_t *Switch3Pos_GetState(const Switch3Pos_t *sw)
{
    if (sw == NULL)
    {
        return NULL;
    }

    return &sw->state;
}
