#ifndef DBUS_PROTOCOL_H
#define DBUS_PROTOCOL_H

#include "stm32f1xx_hal.h"
#include <stdint.h>

#define DBUS_PROTOCOL_FRAME_LENGTH      18U
#define DBUS_PROTOCOL_CHANNEL_CENTER    1024U
#define DBUS_PROTOCOL_CHANNEL_MIN       364U
#define DBUS_PROTOCOL_CHANNEL_MAX       1684U

typedef enum
{
    DBUS_SWITCH_UP = 1,
    DBUS_SWITCH_DOWN = 2,
    DBUS_SWITCH_MIDDLE = 3,
} DbusSwitchPosition_t;

typedef enum
{
    DBUS_KEY_W = (1U << 0),
    DBUS_KEY_S = (1U << 1),
    DBUS_KEY_A = (1U << 2),
    DBUS_KEY_D = (1U << 3),
    DBUS_KEY_SHIFT = (1U << 4),
    DBUS_KEY_CTRL = (1U << 5),
    DBUS_KEY_Q = (1U << 6),
    DBUS_KEY_E = (1U << 7),
    DBUS_KEY_R = (1U << 8),
    DBUS_KEY_F = (1U << 9),
    DBUS_KEY_G = (1U << 10),
    DBUS_KEY_Z = (1U << 11),
    DBUS_KEY_X = (1U << 12),
    DBUS_KEY_C = (1U << 13),
    DBUS_KEY_V = (1U << 14),
    DBUS_KEY_B = (1U << 15),
} DbusKeyMask_t;

typedef struct
{
    /*
     * ch1..ch4 and wheel/iw are final DBUS wire values in the inclusive
     * 364..1684 range. DbusFrame_Pack() validates and packs them unchanged;
     * the receiver subtracts 1024 from every channel, including wheel/iw.
     */
    uint16_t ch1;
    uint16_t ch2;
    uint16_t ch3;
    uint16_t ch4;
    DbusSwitchPosition_t sw1;
    DbusSwitchPosition_t sw2;
    int16_t mouse_x;
    int16_t mouse_y;
    int16_t mouse_z;
    uint8_t mouse_l;
    uint8_t mouse_r;
    uint16_t key_code;
    uint16_t wheel;
} DbusFrameFields_t;

/*
 * This module only packs a DBUS-compatible 18-byte frame.
 * Input-to-field mapping should stay in the application layer so the same
 * packet format can be reused with different controller layouts.
 *
 * For incremental inputs such as EC11, mouse_z is the recommended DBUS field.
 */

#ifdef __cplusplus
extern "C" {
#endif

HAL_StatusTypeDef DbusFrame_InitFields(DbusFrameFields_t *fields);
HAL_StatusTypeDef DbusFrame_Pack(const DbusFrameFields_t *fields,
                                 uint8_t frame[DBUS_PROTOCOL_FRAME_LENGTH]);
HAL_StatusTypeDef DbusFrame_SetKey(uint16_t *key_code, DbusKeyMask_t key_mask, uint8_t pressed);
HAL_StatusTypeDef DbusFrame_SetMouseZFromEncoderDelta(DbusFrameFields_t *fields, int16_t encoder_delta);

#ifdef __cplusplus
}
#endif

#endif
