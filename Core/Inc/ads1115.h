#ifndef ADS1115_H
#define ADS1115_H

#include "i2c.h"
#include <stdint.h>

#define ADS1115_DEFAULT_I2C_ADDRESS ((uint16_t)(0x48U << 1))

#define ADS1115_CONFIG_MUX_AIN0 ((uint16_t)0x4000U)
#define ADS1115_CONFIG_MUX_AIN1 ((uint16_t)0x5000U)
#define ADS1115_CONFIG_MUX_AIN2 ((uint16_t)0x6000U)
#define ADS1115_CONFIG_MUX_AIN3 ((uint16_t)0x7000U)
#define ADS1115_CHANNEL_COUNT   4U

typedef enum
{
    ADS1115_PHASE_START = 0,
    ADS1115_PHASE_WAIT = 1,
} Ads1115Phase_t;

typedef struct
{
    I2C_HandleTypeDef *hi2c;
    uint16_t address;
    uint16_t raw[ADS1115_CHANNEL_COUNT];
    uint32_t ready_at_ms;
    uint32_t error_count;
    uint8_t channel;
    uint8_t valid_mask;
    Ads1115Phase_t phase;
} Ads1115_t;

typedef struct
{
    Ads1115_t *device;
    uint16_t channel_1_mux;
    uint16_t channel_2_mux;
} Ads1115DualChannelContext_t;

typedef struct
{
    Ads1115_t *device;
    uint16_t mux;
} Ads1115ChannelContext_t;

#ifdef __cplusplus
extern "C" {
#endif

HAL_StatusTypeDef Ads1115_WriteRegister(Ads1115_t *device, uint8_t reg, uint16_t value);
HAL_StatusTypeDef Ads1115_ReadRegister(Ads1115_t *device, uint8_t reg, uint16_t *value);
/** Reset the non-blocking scan state and invalidate every cached channel. */
HAL_StatusTypeDef Ads1115_Init(Ads1115_t *device);
/**
 * Advance the four-channel single-shot scan by at most one I2C transaction.
 * Call this frequently from the main loop; it never waits for a conversion.
 */
HAL_StatusTypeDef Ads1115_Update(Ads1115_t *device, uint32_t now_ms);
HAL_StatusTypeDef Ads1115_ReadSingleEnded(Ads1115_t *device, uint16_t mux_config, uint16_t *raw_value);
/** Return the newest cached sample for a mux, or HAL_BUSY until it is valid. */
HAL_StatusTypeDef Ads1115_ReadCached(const Ads1115_t *device, uint16_t mux_config, uint16_t *raw_value);
HAL_StatusTypeDef Ads1115_ReadDualChannelRaw(void *context, uint16_t *raw_channel_1, uint16_t *raw_channel_2);
HAL_StatusTypeDef Ads1115_ReadChannelRaw(void *context, uint16_t *raw_value);

#ifdef __cplusplus
}
#endif

#endif
