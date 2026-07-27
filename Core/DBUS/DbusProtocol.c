#include "DbusProtocol.h"
#include <string.h>

static HAL_StatusTypeDef DbusFrame_ValidateChannel(uint16_t raw_value)
{
    if ((raw_value < DBUS_PROTOCOL_CHANNEL_MIN) ||
        (raw_value > DBUS_PROTOCOL_CHANNEL_MAX))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

static HAL_StatusTypeDef DbusFrame_ValidateSwitch(DbusSwitchPosition_t sw)
{
    if ((sw != DBUS_SWITCH_UP) &&
        (sw != DBUS_SWITCH_DOWN) &&
        (sw != DBUS_SWITCH_MIDDLE))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

static HAL_StatusTypeDef DbusFrame_Validate(const DbusFrameFields_t *fields, const uint8_t *frame)
{
    if ((fields == NULL) || (frame == NULL))
    {
        return HAL_ERROR;
    }

    if ((DbusFrame_ValidateChannel(fields->ch1) != HAL_OK) ||
        (DbusFrame_ValidateChannel(fields->ch2) != HAL_OK) ||
        (DbusFrame_ValidateChannel(fields->ch3) != HAL_OK) ||
        (DbusFrame_ValidateChannel(fields->ch4) != HAL_OK) ||
        (DbusFrame_ValidateChannel(fields->wheel) != HAL_OK) ||
        (DbusFrame_ValidateSwitch(fields->sw1) != HAL_OK) ||
        (DbusFrame_ValidateSwitch(fields->sw2) != HAL_OK))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

static void DbusFrame_WriteInt16(int16_t value, uint8_t *low_byte, uint8_t *high_byte)
{
    uint16_t raw = (uint16_t)value;

    *low_byte = (uint8_t)(raw & 0xFFU);
    *high_byte = (uint8_t)((raw >> 8) & 0xFFU);
}

HAL_StatusTypeDef DbusFrame_InitFields(DbusFrameFields_t *fields)
{
    if (fields == NULL)
    {
        return HAL_ERROR;
    }

    memset(fields, 0, sizeof(*fields));
    fields->ch1 = DBUS_PROTOCOL_CHANNEL_CENTER;
    fields->ch2 = DBUS_PROTOCOL_CHANNEL_CENTER;
    fields->ch3 = DBUS_PROTOCOL_CHANNEL_CENTER;
    fields->ch4 = DBUS_PROTOCOL_CHANNEL_CENTER;
    fields->wheel = DBUS_PROTOCOL_CHANNEL_CENTER;
    fields->sw1 = DBUS_SWITCH_MIDDLE;
    fields->sw2 = DBUS_SWITCH_MIDDLE;

    return HAL_OK;
}

HAL_StatusTypeDef DbusFrame_SetKey(uint16_t *key_code, DbusKeyMask_t key_mask, uint8_t pressed)
{
    if (key_code == NULL)
    {
        return HAL_ERROR;
    }

    if (pressed != 0U)
    {
        *key_code |= (uint16_t)key_mask;
    }
    else
    {
        *key_code &= (uint16_t)(~((uint16_t)key_mask));
    }

    return HAL_OK;
}

HAL_StatusTypeDef DbusFrame_SetMouseZFromEncoderDelta(DbusFrameFields_t *fields, int16_t encoder_delta)
{
    if (fields == NULL)
    {
        return HAL_ERROR;
    }

    fields->mouse_z = encoder_delta;
    return HAL_OK;
}

HAL_StatusTypeDef DbusFrame_Pack(const DbusFrameFields_t *fields,
                                 uint8_t frame[DBUS_PROTOCOL_FRAME_LENGTH])
{
    uint16_t ch1 = 0U;
    uint16_t ch2 = 0U;
    uint16_t ch3 = 0U;
    uint16_t ch4 = 0U;
    uint16_t wheel = 0U;

    if (DbusFrame_Validate(fields, frame) != HAL_OK)
    {
        return HAL_ERROR;
    }

    ch1 = fields->ch1;
    ch2 = fields->ch2;
    ch3 = fields->ch3;
    ch4 = fields->ch4;
    wheel = fields->wheel;

    memset(frame, 0, DBUS_PROTOCOL_FRAME_LENGTH);

    frame[0] = (uint8_t)(ch1 & 0xFFU);
    frame[1] = (uint8_t)(((ch1 >> 8) & 0x07U) | ((ch2 & 0x1FU) << 3));
    frame[2] = (uint8_t)(((ch2 >> 5) & 0x3FU) | ((ch3 & 0x03U) << 6));
    frame[3] = (uint8_t)((ch3 >> 2) & 0xFFU);
    frame[4] = (uint8_t)(((ch3 >> 10) & 0x01U) | ((ch4 & 0x7FU) << 1));
    frame[5] = (uint8_t)(((ch4 >> 7) & 0x0FU) |
                         ((((uint8_t)fields->sw2) & 0x03U) << 4) |
                         ((((uint8_t)fields->sw1) & 0x03U) << 6));

    DbusFrame_WriteInt16(fields->mouse_x, &frame[6], &frame[7]);
    DbusFrame_WriteInt16(fields->mouse_y, &frame[8], &frame[9]);
    DbusFrame_WriteInt16(fields->mouse_z, &frame[10], &frame[11]);

    frame[12] = (fields->mouse_l != 0U) ? 1U : 0U;
    frame[13] = (fields->mouse_r != 0U) ? 1U : 0U;
    frame[14] = (uint8_t)(fields->key_code & 0xFFU);
    frame[15] = (uint8_t)((fields->key_code >> 8) & 0xFFU);
    frame[16] = (uint8_t)(wheel & 0xFFU);
    frame[17] = (uint8_t)((wheel >> 8) & 0x07U);

    return HAL_OK;
}
