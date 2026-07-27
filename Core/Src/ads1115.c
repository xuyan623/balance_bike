#include "ads1115.h"

static const uint8_t ADS1115_REG_CONVERSION = 0x00U;
static const uint8_t ADS1115_REG_CONFIG = 0x01U;
static const uint16_t ADS1115_CONFIG_BASE = 0x83E3U;
static const uint32_t ADS1115_CONVERSION_TIME_MS = 2U;

/** Convert the public mux field into the corresponding cache slot. */
static HAL_StatusTypeDef Ads1115_MuxToChannel(uint16_t mux_config, uint8_t *channel)
{
    if (channel == NULL)
    {
        return HAL_ERROR;
    }

    switch (mux_config)
    {
        case ADS1115_CONFIG_MUX_AIN0:
            *channel = 0U;
            break;
        case ADS1115_CONFIG_MUX_AIN1:
            *channel = 1U;
            break;
        case ADS1115_CONFIG_MUX_AIN2:
            *channel = 2U;
            break;
        case ADS1115_CONFIG_MUX_AIN3:
            *channel = 3U;
            break;
        default:
            return HAL_ERROR;
    }

    return HAL_OK;
}

/** Convert a cache slot into the ADS1115 single-ended mux field. */
static uint16_t Ads1115_ChannelToMux(uint8_t channel)
{
    static const uint16_t mux[ADS1115_CHANNEL_COUNT] = {
        ADS1115_CONFIG_MUX_AIN0,
        ADS1115_CONFIG_MUX_AIN1,
        ADS1115_CONFIG_MUX_AIN2,
        ADS1115_CONFIG_MUX_AIN3,
    };

    return mux[channel];
}

HAL_StatusTypeDef Ads1115_WriteRegister(Ads1115_t *device, uint8_t reg, uint16_t value)
{
    uint8_t payload[3] = {
        reg,
        (uint8_t)(value >> 8),
        (uint8_t)(value & 0xFFU),
    };

    if ((device == NULL) || (device->hi2c == NULL))
    {
        return HAL_ERROR;
    }

    return HAL_I2C_Master_Transmit(device->hi2c, device->address, payload, sizeof(payload), 50U);
}

HAL_StatusTypeDef Ads1115_ReadRegister(Ads1115_t *device, uint8_t reg, uint16_t *value)
{
    uint8_t buffer[2] = {0};

    if ((device == NULL) || (device->hi2c == NULL) || (value == NULL))
    {
        return HAL_ERROR;
    }

    if (HAL_I2C_Mem_Read(device->hi2c,
                         device->address,
                         reg,
                         I2C_MEMADD_SIZE_8BIT,
                         buffer,
                         sizeof(buffer),
                         50U) != HAL_OK)
    {
        return HAL_ERROR;
    }

    *value = (uint16_t)(((uint16_t)buffer[0] << 8) | buffer[1]);
    return HAL_OK;
}

HAL_StatusTypeDef Ads1115_Init(Ads1115_t *device)
{
    uint8_t channel = 0U;

    if ((device == NULL) || (device->hi2c == NULL))
    {
        return HAL_ERROR;
    }

    for (channel = 0U; channel < ADS1115_CHANNEL_COUNT; channel++)
    {
        device->raw[channel] = 0U;
    }
    device->ready_at_ms = 0U;
    device->error_count = 0U;
    device->channel = 0U;
    device->valid_mask = 0U;
    device->phase = ADS1115_PHASE_START;
    return HAL_OK;
}

HAL_StatusTypeDef Ads1115_Update(Ads1115_t *device, uint32_t now_ms)
{
    uint16_t conversion = 0U;

    if ((device == NULL) || (device->hi2c == NULL) ||
        (device->channel >= ADS1115_CHANNEL_COUNT))
    {
        return HAL_ERROR;
    }

    if (device->phase == ADS1115_PHASE_START)
    {
        if (Ads1115_WriteRegister(device,
                                  ADS1115_REG_CONFIG,
                                  (uint16_t)(ADS1115_CONFIG_BASE |
                                             Ads1115_ChannelToMux(device->channel))) != HAL_OK)
        {
            device->error_count++;
            return HAL_ERROR;
        }

        device->ready_at_ms = now_ms + ADS1115_CONVERSION_TIME_MS;
        device->phase = ADS1115_PHASE_WAIT;
        return HAL_OK;
    }

    if ((int32_t)(now_ms - device->ready_at_ms) < 0)
    {
        return HAL_BUSY;
    }

    if (Ads1115_ReadRegister(device, ADS1115_REG_CONVERSION, &conversion) != HAL_OK)
    {
        device->error_count++;
        device->phase = ADS1115_PHASE_START;
        return HAL_ERROR;
    }

    device->raw[device->channel] = conversion;
    device->valid_mask |= (uint8_t)(1U << device->channel);
    device->channel = (uint8_t)((device->channel + 1U) % ADS1115_CHANNEL_COUNT);
    device->phase = ADS1115_PHASE_START;
    return HAL_OK;
}

HAL_StatusTypeDef Ads1115_ReadSingleEnded(Ads1115_t *device, uint16_t mux_config, uint16_t *raw_value)
{
    uint16_t config = 0U;
    uint16_t conversion = 0U;
    const uint32_t start_tick = HAL_GetTick();

    if ((device == NULL) || (raw_value == NULL))
    {
        return HAL_ERROR;
    }

    if (Ads1115_WriteRegister(device, ADS1115_REG_CONFIG, (uint16_t)(ADS1115_CONFIG_BASE | mux_config)) != HAL_OK)
    {
        return HAL_ERROR;
    }

    do
    {
        if (Ads1115_ReadRegister(device, ADS1115_REG_CONFIG, &config) != HAL_OK)
        {
            return HAL_ERROR;
        }

        if ((config & 0x8000U) != 0U)
        {
            break;
        }
    } while ((HAL_GetTick() - start_tick) < 10U);

    if ((config & 0x8000U) == 0U)
    {
        return HAL_TIMEOUT;
    }

    if (Ads1115_ReadRegister(device, ADS1115_REG_CONVERSION, &conversion) != HAL_OK)
    {
        return HAL_ERROR;
    }

    *raw_value = conversion;
    return HAL_OK;
}

HAL_StatusTypeDef Ads1115_ReadCached(const Ads1115_t *device,
                                    uint16_t mux_config,
                                    uint16_t *raw_value)
{
    uint8_t channel = 0U;

    if ((device == NULL) || (raw_value == NULL) ||
        (Ads1115_MuxToChannel(mux_config, &channel) != HAL_OK))
    {
        return HAL_ERROR;
    }
    if ((device->valid_mask & (uint8_t)(1U << channel)) == 0U)
    {
        return HAL_BUSY;
    }

    *raw_value = device->raw[channel];
    return HAL_OK;
}

HAL_StatusTypeDef Ads1115_ReadDualChannelRaw(void *context, uint16_t *raw_channel_1, uint16_t *raw_channel_2)
{
    Ads1115DualChannelContext_t *dual_channel = (Ads1115DualChannelContext_t *)context;

    if ((dual_channel == NULL) || (raw_channel_1 == NULL) || (raw_channel_2 == NULL))
    {
        return HAL_ERROR;
    }

    if (Ads1115_ReadCached(dual_channel->device, dual_channel->channel_1_mux, raw_channel_1) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (Ads1115_ReadCached(dual_channel->device, dual_channel->channel_2_mux, raw_channel_2) != HAL_OK)
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

HAL_StatusTypeDef Ads1115_ReadChannelRaw(void *context, uint16_t *raw_value)
{
    Ads1115ChannelContext_t *channel = (Ads1115ChannelContext_t *)context;

    if ((channel == NULL) || (raw_value == NULL))
    {
        return HAL_ERROR;
    }

    return Ads1115_ReadCached(channel->device, channel->mux, raw_value);
}
