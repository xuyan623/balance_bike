#include "EncoderEC11.h"

static HAL_StatusTypeDef EncoderEC11_Validate(const EncoderEC11_t *encoder)
{
    if ((encoder == NULL) || (encoder->config.htim == NULL))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

HAL_StatusTypeDef EncoderEC11_Init(EncoderEC11_t *encoder)
{
    if (EncoderEC11_Validate(encoder) != HAL_OK)
    {
        return HAL_ERROR;
    }

    encoder->state.raw_count = 0U;
    encoder->state.previous_raw_count = 0U;
    encoder->state.delta = 0;
    encoder->state.position = 0;

    return HAL_OK;
}

HAL_StatusTypeDef EncoderEC11_Start(EncoderEC11_t *encoder)
{
    if (EncoderEC11_Validate(encoder) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (HAL_TIM_Encoder_Start(encoder->config.htim, TIM_CHANNEL_ALL) != HAL_OK)
    {
        return HAL_ERROR;
    }

    return EncoderEC11_Reset(encoder);
}

HAL_StatusTypeDef EncoderEC11_Reset(EncoderEC11_t *encoder)
{
    uint16_t counter = 0U;

    if (EncoderEC11_Validate(encoder) != HAL_OK)
    {
        return HAL_ERROR;
    }

    __HAL_TIM_SET_COUNTER(encoder->config.htim, 0U);
    counter = (uint16_t)__HAL_TIM_GET_COUNTER(encoder->config.htim);

    encoder->state.raw_count = counter;
    encoder->state.previous_raw_count = counter;
    encoder->state.delta = 0;
    encoder->state.position = 0;

    return HAL_OK;
}

void EncoderEC11_SetPosition(EncoderEC11_t *encoder, int32_t position)
{
    if (encoder == NULL)
    {
        return;
    }

    encoder->state.position = position;
}

HAL_StatusTypeDef EncoderEC11_Update(EncoderEC11_t *encoder)
{
    uint16_t counter = 0U;

    if (EncoderEC11_Validate(encoder) != HAL_OK)
    {
        return HAL_ERROR;
    }

    counter = (uint16_t)__HAL_TIM_GET_COUNTER(encoder->config.htim);
    encoder->state.raw_count = counter;
    encoder->state.delta = (int16_t)(encoder->state.raw_count - encoder->state.previous_raw_count);
    encoder->state.position += encoder->state.delta;
    encoder->state.previous_raw_count = encoder->state.raw_count;

    return HAL_OK;
}

const EncoderEC11State_t *EncoderEC11_GetState(const EncoderEC11_t *encoder)
{
    if (encoder == NULL)
    {
        return NULL;
    }

    return &encoder->state;
}
