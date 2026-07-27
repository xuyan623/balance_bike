#ifndef SETTINGS_H
#define SETTINGS_H

/**
 * @file Settings.h
 * @brief Persistent remote-control settings stored in the final two Flash pages.
 */

#include "stm32f1xx_hal.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SETTINGS_FLASH_PAGE_0_ADDRESS 0x0800F800UL
#define SETTINGS_FLASH_PAGE_1_ADDRESS 0x0800FC00UL
#define SETTINGS_FLASH_PAGE_SIZE      0x00000400UL

typedef enum
{
    SETTINGS_DISPLAY_STATUS = 0,
    SETTINGS_DISPLAY_DEBUG = 1,
} SettingsDisplay_t;

typedef enum
{
    SETTINGS_EQ_NORMAL = 0,
    SETTINGS_EQ_POP = 1,
    SETTINGS_EQ_ROCK = 2,
    SETTINGS_EQ_JAZZ = 3,
    SETTINGS_EQ_CLASSIC = 4,
    SETTINGS_EQ_BASS = 5,
} SettingsEq_t;

/** All values whose changes must survive reset and complete power loss. */
typedef struct
{
    uint8_t display;
    uint8_t audio_enabled;
    uint8_t volume;
    uint8_t eq;
    uint8_t calibrated;
    uint8_t reserved;
    uint16_t joystick1_center_x;
    uint16_t joystick1_center_y;
    uint16_t joystick2_center_x;
    uint16_t joystick2_center_y;
    uint16_t lever1_center;
    uint16_t lever2_center;
} SettingsData_t;

typedef enum
{
    SETTINGS_RESULT_OK = 0,
    SETTINGS_RESULT_DEFAULTS = 1,
    SETTINGS_RESULT_BAD_ARGUMENT = -1,
    SETTINGS_RESULT_INVALID_DATA = -2,
    SETTINGS_RESULT_FLASH_ERROR = -3,
    SETTINGS_RESULT_VERIFY_ERROR = -4,
} SettingsResult_t;

/** Populate the documented factory defaults, including invalid calibration. */
void Settings_Defaults(SettingsData_t *data);

/**
 * Load the newest committed, CRC-valid record from either reserved page.
 * SETTINGS_RESULT_DEFAULTS means no valid record existed and defaults were
 * returned through data; it is not a hardware failure.
 */
SettingsResult_t Settings_Load(SettingsData_t *data);

/**
 * Append and read-back verify one record. The commit marker is programmed last,
 * so an interrupted write cannot replace the previous valid record.
 */
SettingsResult_t Settings_Save(const SettingsData_t *data);

#ifdef __cplusplus
}
#endif

#endif
