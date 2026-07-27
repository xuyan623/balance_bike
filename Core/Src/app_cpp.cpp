/**
 * @file app_cpp.cpp
 * @brief Board-level application integration for every populated PCB function.
 *
 * The application samples local controls, maintains display and MP3 behavior,
 * reads MPU6050 DMP orientation, and publishes a DBUS-compatible frame on U11.
 */

#include "main.h"
#include "adc.h"
#include "dma.h"
#include "i2c.h"
#include "spi.h"
#include "gpio.h"
#include "usart.h"

#include "app_cpp.h"
#include "app_cpp.hpp"
#include "ads1115.h"
#include "DbusProtocol.h"
#include "DbgDisp.h"
#include "EncoderEC11.h"
#include "inv_mpu.h"
#include "st7789.h"
#include "joystick.h"
#include "UartPort.h"
#include <stdint.h>
#include <stdio.h>
#include "image_data.h"
#include "MiniMP3.h"
#include "Lever.h"
#include "Button.h"
#include "Settings.h"
#include "SettingsMenu.h"
#include "Switch3Pos.h"
#include <string.h>



/* MP3 player */
static Mp3Port_t g_mp3_port = MP3_PORT_CREATE(&huart3,
                                              MP3_TX_GPIO_Port,
                                              MP3_TX_Pin,
                                              MP3_RX_GPIO_Port,
                                              MP3_RX_Pin,
                                              MP3_BUSY_GPIO_Port,
                                              MP3_BUSY_Pin);
static MiniMP3_t g_mp3 =
    MINI_MP3_CREATE(&g_mp3_port,
                    Mp3_WriteBytes,
                    Mp3_DelayMs,
                    Mp3_ReadBusy,
                    1,
                    0);
static uint8_t g_mp3_rx_byte = 0;


/* Remote-control communication on PCB connector U11 (PA9/PA10). */
static UartPort_t g_dbus_port = UART_PORT_CREATE(&huart1,
                                                 UART_TX_DMA,
                                                 UART_RX_INT,
                                                 NULL,
                                                 0U);
static DbusFrameFields_t g_dbus_fields;
static uint8_t g_dbus_tx_frame[DBUS_PROTOCOL_FRAME_LENGTH];
static uint32_t g_dbus_last_tx_ms = 0U;
static uint32_t g_dbus_tx_count = 0U;
static uint8_t g_dbus_ready = 0U;


/* Debug packets share USART1 with DBUS by using the independent RX direction. */
DBG_CREATE(g_debug, &huart1, DBG_TX_DMA);

typedef enum
{
    APP_DEBUG_RENDER_IDLE = 0,
    APP_DEBUG_RENDER_CLEAR_SCREEN = 1,
    APP_DEBUG_RENDER_UPDATE_OLD = 2,
    APP_DEBUG_RENDER_DRAW_NEW = 3,
} AppDebugRenderPhase_t;

static DbgObj_t g_debug_pending_objects[DBG_MAX_OBJ];
static DbgFrame_t g_debug_pending_frame = {
    0U,
    0U,
    0U,
    g_debug_pending_objects,
};
static DbgObj_t g_debug_drawn_objects[DBG_MAX_OBJ];
static uint8_t g_debug_drawn_count = 0U;
static AppDebugRenderPhase_t g_debug_render_phase = APP_DEBUG_RENDER_IDLE;
static uint8_t g_debug_render_index = 0U;
static uint16_t g_debug_matched_mask = 0U;


/* ADC */
static Ads1115_t g_ads1115 = {
    &hi2c1,
    ADS1115_DEFAULT_I2C_ADDRESS,
};
static Ads1115DualChannelContext_t g_joy2_dual_channel_ads1115 = {
    &g_ads1115,
    ADS1115_CONFIG_MUX_AIN0,
    ADS1115_CONFIG_MUX_AIN1,
};
uint16_t adc_buffer[2];


/* joystick */
static Joystick_t joystick1 = JOYSTICK_CREATE(&hadc1, adc_buffer, 2, 0, 1, JOY1_PRESS_GPIO_Port, JOY1_PRESS_Pin, GPIO_PIN_RESET, 100);
static Joystick_t joystick2 = JOYSTICK_CREATE_CUSTOM(Ads1115_ReadDualChannelRaw,
                                              &g_joy2_dual_channel_ads1115,
                                              JOY2_PRESS_GPIO_Port,
                                              JOY2_PRESS_Pin,
                                              GPIO_PIN_RESET,
                                              100);


/* Encoder */
static EncoderEC11_t encoder1 = ENCODER_EC11_CREATE(&htim3);


/* Lever*/
static Ads1115ChannelContext_t g_lever1_channel = {
    &g_ads1115,
    ADS1115_CONFIG_MUX_AIN3,
};
static Ads1115ChannelContext_t g_lever2_channel = {
    &g_ads1115,
    ADS1115_CONFIG_MUX_AIN2,
};
static Lever_t lever1 = LEVER_CREATE_CUSTOM(Ads1115_ReadChannelRaw, &g_lever1_channel, 100);
static Lever_t lever2 = LEVER_CREATE_CUSTOM(Ads1115_ReadChannelRaw, &g_lever2_channel, 100);


/* 3-position switches use pull-up inputs: selected upper/lower contact is low. */
static Switch3Pos_t switch1 = SWITCH3POS_CREATE(SW1_H_GPIO_Port,
                                                 SW1_H_Pin,
                                                 SW1_L_GPIO_Port,
                                                 SW1_L_Pin,
                                                 GPIO_PIN_RESET);
static Switch3Pos_t switch2 = SWITCH3POS_CREATE(SW2_H_GPIO_Port,
                                                 SW2_H_Pin,
                                                 SW2_L_GPIO_Port,
                                                 SW2_L_Pin,
                                                 GPIO_PIN_RESET);


/* Button */
static const uint16_t APP_SETTINGS_LONG_PRESS_MS = 1000U;
static Button_t button1 = BUTTON_CREATE_INTERRUPT(BIN1_GPIO_Port,
                                                  BIN1_Pin,
                                                  GPIO_PIN_SET,
                                                  20,
                                                  APP_SETTINGS_LONG_PRESS_MS);
static Button_t button2 = BUTTON_CREATE_INTERRUPT(BIN2_GPIO_Port,
                                                  BIN2_Pin,
                                                  GPIO_PIN_SET,
                                                  20,
                                                  APP_SETTINGS_LONG_PRESS_MS);
static Button_t button3 = BUTTON_CREATE_INTERRUPT(BIN3_GPIO_Port,
                                                  BIN3_Pin,
                                                  GPIO_PIN_SET,
                                                  20,
                                                  APP_SETTINGS_LONG_PRESS_MS);
static Button_t button4 = BUTTON_CREATE_INTERRUPT(BIN4_GPIO_Port,
                                                  BIN4_Pin,
                                                  GPIO_PIN_SET,
                                                  20,
                                                  APP_SETTINGS_LONG_PRESS_MS);


/* Persistent settings and their text-only navigation state. */
static SettingsData_t g_settings;
static SettingsMenu_t g_settings_menu;


/* MPU6050 DMP state. PA8 is used as the data-ready interrupt input. */
static volatile uint8_t g_mpu_data_ready = 0U;
static uint8_t g_mpu_data_valid = 0U;
static uint8_t g_mpu_init_error = 0U;
static uint32_t g_mpu_last_poll_ms = 0U;
static float g_mpu_pitch = 0.0f;
static float g_mpu_roll = 0.0f;
static float g_mpu_yaw = 0.0f;

typedef enum
{
    APP_MPU_AUX_PITCH = 0,
    APP_MPU_AUX_ROLL = 1,
    APP_MPU_AUX_YAW = 2,
    APP_MPU_AUX_INVALID = 3,
} AppMpuAuxAxis_t;

static AppMpuAuxAxis_t g_mpu_tx_axis = APP_MPU_AUX_PITCH;


static const uint32_t APP_DBUS_TX_PERIOD_MS = 7U;
static const uint16_t APP_CONTROL_INPUT_MAX = 4096U;
static const uint32_t APP_MPU_FALLBACK_POLL_MS = 20U;
static const uint8_t APP_DISPLAY_LINE_COUNT = 9U;

static uint8_t g_display_line = 0U;
static uint32_t g_init_error_mask = 0U;
static uint32_t g_runtime_error_mask = 0U;
static char display_buf[48];
App app;


/** Record a HAL failure in a persistent diagnostic mask. */
static void App_RecordStatus(HAL_StatusTypeDef status, uint32_t error_mask, uint32_t *error_state)
{
    if ((status != HAL_OK) && (error_state != NULL))
    {
        *error_state |= error_mask;
    }
}

/**
 * Map one calibrated 0..4096 control sample directly to its final DBUS wire
 * value. The calibrated center maps to 1024, both endpoints map to 364/1684,
 * and the configured input deadzone maps to the neutral wire value. The
 * receiver subtracts 1024 from both joystick channels and wheel/iw.
 */
static uint16_t App_MapControlRawToDbus(uint16_t raw,
                                       uint16_t center,
                                       uint16_t deadzone,
                                       uint8_t inverted)
{
    uint32_t limited_raw = raw;
    uint32_t mapped = DBUS_PROTOCOL_CHANNEL_CENTER;
    uint32_t distance = 0U;
    uint32_t denominator = 0U;

    if ((center == 0U) || (center >= APP_CONTROL_INPUT_MAX))
    {
        return DBUS_PROTOCOL_CHANNEL_CENTER;
    }

    if (limited_raw > APP_CONTROL_INPUT_MAX)
    {
        limited_raw = APP_CONTROL_INPUT_MAX;
    }

    distance = (limited_raw >= center)
                   ? (limited_raw - center)
                   : ((uint32_t)center - limited_raw);
    if (distance < deadzone)
    {
        return DBUS_PROTOCOL_CHANNEL_CENTER;
    }

    if (limited_raw >= center)
    {
        denominator = (uint32_t)APP_CONTROL_INPUT_MAX - center;
        mapped +=
            (distance * (DBUS_PROTOCOL_CHANNEL_MAX -
                         DBUS_PROTOCOL_CHANNEL_CENTER) +
             denominator / 2U) /
            denominator;
    }
    else
    {
        denominator = center;
        mapped -=
            (distance * (DBUS_PROTOCOL_CHANNEL_CENTER -
                         DBUS_PROTOCOL_CHANNEL_MIN) +
             denominator / 2U) /
            denominator;
    }

    if (inverted != 0U)
    {
        mapped = DBUS_PROTOCOL_CHANNEL_MIN +
                 DBUS_PROTOCOL_CHANNEL_MAX -
                 mapped;
    }

    return (uint16_t)mapped;
}

/** Quantize -180..180 degrees into the DBUS keyboard auxiliary byte. */
static uint8_t App_QuantizeMpuAngle(float angle_deg)
{
    float limited_angle = angle_deg;

    if (limited_angle > 180.0f)
    {
        limited_angle = 180.0f;
    }
    else if (limited_angle < -180.0f)
    {
        limited_angle = -180.0f;
    }

    return (uint8_t)(((limited_angle + 180.0f) * 255.0f / 360.0f) + 0.5f);
}

/** Encode one MPU axis into keyboard bits 15..6; bits 5..0 stay controls. */
static uint16_t App_EncodeMpuAux(AppMpuAuxAxis_t axis)
{
    float angle_deg = 0.0f;
    uint16_t payload;

    if (g_mpu_data_valid == 0U)
    {
        return (uint16_t)((uint16_t)APP_MPU_AUX_INVALID << 14U);
    }

    if (axis == APP_MPU_AUX_PITCH)
    {
        angle_deg = g_mpu_pitch;
    }
    else if (axis == APP_MPU_AUX_ROLL)
    {
        angle_deg = g_mpu_roll;
    }
    else
    {
        angle_deg = g_mpu_yaw;
    }

    payload = (uint16_t)(((uint16_t)axis << 8U) |
                         App_QuantizeMpuAngle(angle_deg));
    return (uint16_t)(payload << 6U);
}

/** Convert the board switch state into the DBUS two-bit switch encoding. */
static DbusSwitchPosition_t App_MapSwitchPosition(Switch3PosPosition_t position)
{
    if (position == SWITCH3POS_POSITION_HIGH)
    {
        return DBUS_SWITCH_UP;
    }
    if (position == SWITCH3POS_POSITION_LOW)
    {
        return DBUS_SWITCH_DOWN;
    }

    return DBUS_SWITCH_MIDDLE;
}

/** Pack and launch one non-blocking DBUS transmission when the period expires. */
static void App_TransmitDbus(uint32_t now_ms)
{
    const UartPortState_t *port_state = UartPort_GetState(&g_dbus_port);

    if ((g_dbus_ready == 0U) ||
        ((uint32_t)(now_ms - g_dbus_last_tx_ms) < APP_DBUS_TX_PERIOD_MS) ||
        ((port_state != NULL) && (port_state->tx_busy != 0U)))
    {
        return;
    }

    g_dbus_fields.ch1 =
        App_MapControlRawToDbus(joystick1.state.raw_x,
                                joystick1.state.center_x,
                                joystick1.config.deadzone,
                                1U);
    g_dbus_fields.ch2 =
        App_MapControlRawToDbus(joystick1.state.raw_y,
                                joystick1.state.center_y,
                                joystick1.config.deadzone,
                                0U);
    g_dbus_fields.ch3 =
        App_MapControlRawToDbus(joystick2.state.raw_x,
                                joystick2.state.center_x,
                                joystick2.config.deadzone,
                                1U);
    g_dbus_fields.ch4 =
        App_MapControlRawToDbus(joystick2.state.raw_y,
                                joystick2.state.center_y,
                                joystick2.config.deadzone,
                                0U);
    g_dbus_fields.sw1 = App_MapSwitchPosition(switch1.state.position);
    g_dbus_fields.sw2 = App_MapSwitchPosition(switch2.state.position);
    g_dbus_fields.wheel =
        App_MapControlRawToDbus(lever1.state.raw,
                                lever1.state.center,
                                lever1.config.deadzone,
                                0U);
    g_dbus_fields.mouse_x =
        (int16_t)g_dbus_fields.wheel -
        (int16_t)DBUS_PROTOCOL_CHANNEL_CENTER;
    g_dbus_fields.mouse_y =
        (int16_t)App_MapControlRawToDbus(lever2.state.raw,
                                         lever2.state.center,
                                         lever2.config.deadzone,
                                         0U) -
        (int16_t)DBUS_PROTOCOL_CHANNEL_CENTER;
    DbusFrame_SetMouseZFromEncoderDelta(&g_dbus_fields, encoder1.state.delta);
    g_dbus_fields.mouse_l = joystick1.state.pressed;
    g_dbus_fields.mouse_r = joystick2.state.pressed;
    g_dbus_fields.key_code = 0U;
    DbusFrame_SetKey(&g_dbus_fields.key_code, DBUS_KEY_W, button1.state.pressed);
    DbusFrame_SetKey(&g_dbus_fields.key_code, DBUS_KEY_S, button2.state.pressed);
    DbusFrame_SetKey(&g_dbus_fields.key_code, DBUS_KEY_A, button3.state.pressed);
    DbusFrame_SetKey(&g_dbus_fields.key_code, DBUS_KEY_D, button4.state.pressed);
    g_dbus_fields.key_code |= App_EncodeMpuAux(g_mpu_tx_axis);

    if (DbusFrame_Pack(&g_dbus_fields, g_dbus_tx_frame) != HAL_OK)
    {
        g_runtime_error_mask |= (1UL << 10);
        return;
    }

    UartPort_ClearTxComplete(&g_dbus_port);
    if (UartPort_Transmit(&g_dbus_port,
                          g_dbus_tx_frame,
                          DBUS_PROTOCOL_FRAME_LENGTH) == HAL_OK)
    {
        g_dbus_last_tx_ms = now_ms;
        g_dbus_tx_count++;
        if (g_mpu_data_valid != 0U)
        {
            g_mpu_tx_axis = (AppMpuAuxAxis_t)(((uint8_t)g_mpu_tx_axis + 1U) % 3U);
        }
    }
    else
    {
        g_runtime_error_mask |= (1UL << 11);
    }
}

/** Drain available MPU6050 DMP packets after an interrupt or fallback poll. */
static void App_UpdateMpu(uint32_t now_ms)
{
    uint8_t read_count = 0U;
    uint8_t packet_more = 0U;
    uint8_t have_quaternion = 0U;
    long latest_quaternion[4] = {0};

    if (g_mpu_init_error != 0U)
    {
        return;
    }
    if ((g_mpu_data_ready == 0U) &&
        ((uint32_t)(now_ms - g_mpu_last_poll_ms) < APP_MPU_FALLBACK_POLL_MS))
    {
        return;
    }

    g_mpu_data_ready = 0U;
    g_mpu_last_poll_ms = now_ms;
    for (read_count = 0U; read_count < 4U; read_count++)
    {
        if (mpu_dmp_read_quaternion(latest_quaternion, &packet_more) != 0U)
        {
            break;
        }
        have_quaternion = 1U;
        if (packet_more == 0U)
        {
            break;
        }
    }

    /* Drain stale packets first, then pay for trigonometry only once. */
    if ((have_quaternion != 0U) &&
        (mpu_dmp_quaternion_to_euler(latest_quaternion,
                                     &g_mpu_pitch,
                                     &g_mpu_roll,
                                     &g_mpu_yaw) == 0U))
    {
        g_mpu_data_valid = 1U;
    }
}

/** Copy the parser-owned latest frame into a stable rendering snapshot. */
static uint8_t App_CopyLatestDebugFrame(void)
{
    const DbgFrame_t *source = Dbg_Get(&g_debug);

    if (source == NULL)
    {
        return 0U;
    }

    g_debug_pending_frame.flags = source->flags;
    g_debug_pending_frame.count = source->count;
    memcpy(g_debug_pending_objects,
           source->objects,
           (size_t)source->count * sizeof(g_debug_pending_objects[0]));
    Dbg_Done(&g_debug);
    return 1U;
}

/** Append an unsigned integer without pulling floating-point printf support. */
static size_t App_AppendUnsigned(char *text,
                                 size_t capacity,
                                 size_t offset,
                                 uint32_t value,
                                 uint8_t minimum_digits)
{
    char reversed[10];
    uint8_t digits = 0U;

    do
    {
        reversed[digits++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while ((value != 0U) && (digits < sizeof(reversed)));
    while ((digits < minimum_digits) && (digits < sizeof(reversed)))
    {
        reversed[digits++] = '0';
    }
    while ((digits != 0U) && (offset + 1U < capacity))
    {
        text[offset++] = reversed[--digits];
    }
    text[offset] = '\0';
    return offset;
}

/** Format one debug float as a bounded fixed-point value. */
static void App_FormatDebugObject(const DbgObj_t *object,
                                  char *text,
                                  size_t capacity)
{
    uint32_t bits = 0U;
    uint32_t scale = 1U;
    uint32_t magnitude = 0U;
    int32_t scaled = 0;
    size_t offset = 0U;
    uint8_t decimal = 0U;

    if ((object == NULL) || (text == NULL) || (capacity == 0U))
    {
        return;
    }

    while ((object->name[offset] != '\0') &&
           (offset < DBG_NAME_MAX) &&
           (offset + 1U < capacity))
    {
        text[offset] = object->name[offset];
        offset++;
    }
    if (offset + 1U < capacity)
    {
        text[offset++] = ':';
    }
    text[offset] = '\0';

    memcpy(&bits, &object->val, sizeof(bits));
    if ((bits & 0x7F800000UL) == 0x7F800000UL)
    {
        const char *special = ((bits & 0x007FFFFFUL) != 0U) ? "NAN" : "INF";
        if ((bits & 0x80000000UL) != 0U && (offset + 1U < capacity))
        {
            text[offset++] = '-';
        }
        while ((*special != '\0') && (offset + 1U < capacity))
        {
            text[offset++] = *special++;
        }
        text[offset] = '\0';
        return;
    }

    for (decimal = 0U; decimal < DBG_DECIMALS; decimal++)
    {
        scale *= 10U;
    }
    if (object->val > 2147483.0f || object->val < -2147483.0f)
    {
        const char overflow[] = "OVF";
        for (decimal = 0U; (decimal < 3U) && (offset + 1U < capacity); decimal++)
        {
            text[offset++] = overflow[decimal];
        }
        text[offset] = '\0';
        return;
    }

    scaled = (object->val >= 0.0f)
                 ? (int32_t)(object->val * (float)scale + 0.5f)
                 : (int32_t)(object->val * (float)scale - 0.5f);
    if (scaled < 0)
    {
        if (offset + 1U < capacity)
        {
            text[offset++] = '-';
        }
        magnitude = (uint32_t)(-scaled);
    }
    else
    {
        magnitude = (uint32_t)scaled;
    }

    offset = App_AppendUnsigned(text, capacity, offset, magnitude / scale, 1U);
    if ((DBG_DECIMALS != 0U) && (offset + 1U < capacity))
    {
        text[offset++] = '.';
        text[offset] = '\0';
        (void)App_AppendUnsigned(text,
                                 capacity,
                                 offset,
                                 magnitude % scale,
                                 DBG_DECIMALS);
    }
}

/** Format and clip one debug object to its remaining horizontal field. */
static size_t App_PrepareDebugText(const DbgObj_t *object,
                                   char *text,
                                   size_t capacity)
{
    size_t max_chars;
    size_t length;

    if ((text == NULL) || (capacity == 0U))
    {
        return 0U;
    }
    text[0] = '\0';
    if ((object == NULL) ||
        (Font_7x10.width == 0U) ||
        ((uint32_t)object->x + Font_7x10.width > DBG_W) ||
        ((uint32_t)object->y + Font_7x10.height > DBG_H))
    {
        return 0U;
    }

    App_FormatDebugObject(object, text, capacity);
    max_chars = (size_t)((DBG_W - object->x) / Font_7x10.width);
    if (max_chars >= capacity)
    {
        max_chars = capacity - 1U;
    }
    length = strlen(text);
    if (length > max_chars)
    {
        text[max_chars] = '\0';
        length = max_chars;
    }
    return length;
}

/** Replace one object in a single background-and-foreground transaction. */
static HAL_StatusTypeDef App_RenderDebugTransition(const DbgObj_t *previous,
                                                   const DbgObj_t *current)
{
    const DbgObj_t *anchor = (current != NULL) ? current : previous;
    char previous_text[40];
    char current_text[40];
    const size_t previous_length =
        App_PrepareDebugText(previous, previous_text, sizeof(previous_text));
    const size_t current_length =
        App_PrepareDebugText(current, current_text, sizeof(current_text));
    const size_t field_chars =
        (previous_length > current_length) ? previous_length : current_length;

    if ((anchor == NULL) || (field_chars == 0U))
    {
        return HAL_OK;
    }
    return ST7789_QueueTextArea(anchor->x,
                               anchor->y,
                               (uint16_t)(field_chars * Font_7x10.width),
                               current_text,
                               Font_7x10,
                               WHITE,
                               BLACK);
}

/** Find an unmatched new object at the same display origin. */
static int16_t App_FindPendingDebugObject(const DbgObj_t *previous)
{
    uint8_t index;

    if (previous == NULL)
    {
        return -1;
    }
    for (index = 0U; index < g_debug_pending_frame.count; index++)
    {
        if (((g_debug_matched_mask & (uint16_t)(1U << index)) == 0U) &&
            (g_debug_pending_objects[index].x == previous->x) &&
            (g_debug_pending_objects[index].y == previous->y))
        {
            return (int16_t)index;
        }
    }
    return -1;
}

/** Incrementally replace the previous snapshot with the latest one. */
static void App_UpdateDebugDisplay(void)
{
    if (g_debug_render_phase == APP_DEBUG_RENDER_IDLE)
    {
        if (App_CopyLatestDebugFrame() == 0U)
        {
            return;
        }

        if ((g_debug_pending_frame.flags & DBG_FLAG_CLEAR) != 0U)
        {
            g_debug_render_phase = APP_DEBUG_RENDER_CLEAR_SCREEN;
        }
        else
        {
            g_debug_render_phase = (g_debug_drawn_count == 0U)
                                       ? APP_DEBUG_RENDER_DRAW_NEW
                                       : APP_DEBUG_RENDER_UPDATE_OLD;
        }

        g_debug_render_index = 0U;
        g_debug_matched_mask = 0U;
    }

    if (g_debug_render_phase == APP_DEBUG_RENDER_CLEAR_SCREEN)
    {
        if (ST7789_QueueFillColor(BLACK) != HAL_OK)
        {
            return;
        }
        g_debug_drawn_count = 0U;
        g_debug_render_phase = APP_DEBUG_RENDER_DRAW_NEW;
    }

    if (g_debug_render_phase == APP_DEBUG_RENDER_UPDATE_OLD)
    {
        if (g_debug_render_index < g_debug_drawn_count)
        {
            const DbgObj_t *previous =
                &g_debug_drawn_objects[g_debug_render_index];
            const int16_t match_index = App_FindPendingDebugObject(previous);
            const DbgObj_t *current =
                (match_index >= 0) ? &g_debug_pending_objects[match_index] : NULL;

            if (App_RenderDebugTransition(previous, current) != HAL_OK)
            {
                return;
            }
            if (match_index >= 0)
            {
                g_debug_matched_mask |= (uint16_t)(1U << match_index);
            }
            g_debug_render_index++;
            return;
        }

        g_debug_render_index = 0U;
        g_debug_render_phase = APP_DEBUG_RENDER_DRAW_NEW;
    }

    if (g_debug_render_phase == APP_DEBUG_RENDER_DRAW_NEW)
    {
        while ((g_debug_render_index < g_debug_pending_frame.count) &&
               ((g_debug_matched_mask &
                 (uint16_t)(1U << g_debug_render_index)) != 0U))
        {
            g_debug_render_index++;
        }
        if (g_debug_render_index < g_debug_pending_frame.count)
        {
            if (App_RenderDebugTransition(
                    NULL,
                    &g_debug_pending_objects[g_debug_render_index]) != HAL_OK)
            {
                return;
            }
            g_debug_render_index++;
            return;
        }

        memcpy(g_debug_drawn_objects,
               g_debug_pending_objects,
               (size_t)g_debug_pending_frame.count * sizeof(g_debug_drawn_objects[0]));
        g_debug_drawn_count = g_debug_pending_frame.count;
        g_debug_render_index = 0U;
        g_debug_matched_mask = 0U;
        g_debug_render_phase = APP_DEBUG_RENDER_IDLE;
    }
}

/** Submit one current status field; unchanged fields are suppressed by the driver. */
static void App_UpdateDisplay(void)
{
    HAL_StatusTypeDef queue_status = HAL_BUSY;

    switch (g_display_line)
    {
    case 0U:
        snprintf(display_buf, sizeof(display_buf), "J1:%d,%d", joystick1.state.x, joystick1.state.y);
        queue_status = ST7789_QueueTextArea(0, 0, ST7789_WIDTH, display_buf, Font_11x18, YELLOW, BLACK);
        break;
    case 1U:
        snprintf(display_buf, sizeof(display_buf), "J2:%d,%d", joystick2.state.x, joystick2.state.y);
        queue_status = ST7789_QueueTextArea(0, 18, ST7789_WIDTH, display_buf, Font_11x18, YELLOW, BLACK);
        break;
    case 2U:
        snprintf(display_buf, sizeof(display_buf), "L:%d,%d", lever1.state.value, lever2.state.value);
        queue_status = ST7789_QueueTextArea(0, 36, ST7789_WIDTH, display_buf, Font_11x18, CYAN, BLACK);
        break;
    case 3U:
        snprintf(display_buf, sizeof(display_buf), "S:%u,%u B:%X",
                 (unsigned int)switch1.state.position,
                 (unsigned int)switch2.state.position,
                 (unsigned int)g_dbus_fields.key_code);
        queue_status = ST7789_QueueTextArea(0, 54, ST7789_WIDTH, display_buf, Font_11x18, CYAN, BLACK);
        break;
    case 4U:
        snprintf(display_buf, sizeof(display_buf), "JP:%u,%u E:%d",
                 (unsigned int)joystick1.state.pressed,
                 (unsigned int)joystick2.state.pressed,
                 encoder1.state.delta);
        queue_status = ST7789_QueueTextArea(0, 72, ST7789_WIDTH, display_buf, Font_11x18, GREEN, BLACK);
        break;
    case 5U:
        snprintf(display_buf, sizeof(display_buf), "P:%ld TX:%lu",
                 encoder1.state.position,
                 (unsigned long)g_dbus_tx_count);
        queue_status = ST7789_QueueTextArea(0, 90, ST7789_WIDTH, display_buf, Font_11x18, GREEN, BLACK);
        break;
    case 6U:
        if (g_mpu_data_valid != 0U)
        {
            snprintf(display_buf, sizeof(display_buf), "M:%d,%d,%d",
                     (int)g_mpu_pitch,
                     (int)g_mpu_roll,
                     (int)g_mpu_yaw);
        }
        else
        {
            snprintf(display_buf, sizeof(display_buf), "MPU ERR:%u",
                     (unsigned int)g_mpu_init_error);
        }
        queue_status = ST7789_QueueTextArea(0, 108, ST7789_WIDTH, display_buf, Font_11x18, WHITE, BLACK);
        break;
    case 7U:
        snprintf(display_buf, sizeof(display_buf), "ERR:%lX/%lX",
                 (unsigned long)g_init_error_mask,
                 (unsigned long)g_runtime_error_mask);
        queue_status = ST7789_QueueTextArea(0, 126, ST7789_WIDTH, display_buf, Font_11x18, WHITE, BLACK);
        break;
    default:
        if (g_settings.calibrated != 0U)
        {
            queue_status = ST7789_QueueTextArea(0, 144, ST7789_WIDTH, "CAL: OK", Font_11x18, GREEN, BLACK);
        }
        else
        {
            queue_status = ST7789_QueueTextArea(0, 144, ST7789_WIDTH, "CAL REQUIRED", Font_11x18, RED, BLACK);
        }
        break;
    }

    if (queue_status != HAL_OK)
    {
        return;
    }

    g_display_line++;
    if (g_display_line >= APP_DISPLAY_LINE_COUNT)
    {
        g_display_line = 0U;
    }
}

void App::init()
{
    SettingsResult_t settings_result = SETTINGS_RESULT_DEFAULTS;

    ST7789_Init();

    App_RecordStatus(Ads1115_Init(&g_ads1115), 1UL << 21, &g_init_error_mask);
    App_RecordStatus(Joystick_Init(&joystick1), 1UL << 0, &g_init_error_mask);
    App_RecordStatus(Joystick_Init(&joystick2), 1UL << 1, &g_init_error_mask);
    App_RecordStatus(EncoderEC11_Init(&encoder1), 1UL << 2, &g_init_error_mask);
    App_RecordStatus(Lever_Init(&lever1), 1UL << 3, &g_init_error_mask);
    App_RecordStatus(Lever_Init(&lever2), 1UL << 4, &g_init_error_mask);
    App_RecordStatus(Switch3Pos_Init(&switch1), 1UL << 5, &g_init_error_mask);
    App_RecordStatus(Switch3Pos_Init(&switch2), 1UL << 6, &g_init_error_mask);
    App_RecordStatus(Button_Init(&button1), 1UL << 7, &g_init_error_mask);
    App_RecordStatus(Button_Init(&button2), 1UL << 8, &g_init_error_mask);
    App_RecordStatus(Button_Init(&button3), 1UL << 9, &g_init_error_mask);
    App_RecordStatus(Button_Init(&button4), 1UL << 10, &g_init_error_mask);
    App_RecordStatus(Joystick_StartAdcDma(&joystick1), 1UL << 11, &g_init_error_mask);
    App_RecordStatus(HAL_TIM_OC_Start(&htim2, TIM_CHANNEL_2), 1UL << 23, &g_init_error_mask);
    App_RecordStatus(EncoderEC11_Start(&encoder1), 1UL << 12, &g_init_error_mask);

    settings_result = Settings_Load(&g_settings);
    if ((settings_result != SETTINGS_RESULT_OK) &&
        (settings_result != SETTINGS_RESULT_DEFAULTS))
    {
        Settings_Defaults(&g_settings);
        g_init_error_mask |= (1UL << 13);
    }
    if (g_settings.calibrated != 0U)
    {
        joystick1.state.center_x = g_settings.joystick1_center_x;
        joystick1.state.center_y = g_settings.joystick1_center_y;
        joystick1.state.is_calibrated = 1U;
        joystick2.state.center_x = g_settings.joystick2_center_x;
        joystick2.state.center_y = g_settings.joystick2_center_y;
        joystick2.state.is_calibrated = 1U;
        lever1.state.center = g_settings.lever1_center;
        lever1.state.is_calibrated = 1U;
        lever2.state.center = g_settings.lever2_center;
        lever2.state.is_calibrated = 1U;
    }
    SettingsMenu_Init(&g_settings_menu, &g_settings);

    if ((UartPort_Init(&g_dbus_port) == HAL_OK) &&
        (DbusFrame_InitFields(&g_dbus_fields) == HAL_OK))
    {
        g_dbus_ready = 1U;
    }
    else
    {
        g_init_error_mask |= (1UL << 17);
    }

    if ((g_settings.display == (uint8_t)SETTINGS_DISPLAY_DEBUG) &&
        (Dbg_StartRx(&g_debug) != DBG_OK))
    {
        g_init_error_mask |= (1UL << 20);
    }

    g_mpu_init_error = mpu_dmp_init();
    if (g_mpu_init_error != 0U)
    {
        g_init_error_mask |= (1UL << 18);
    }

    MiniMP3_ResetRuntime(&g_mp3);
    HAL_Delay(1500);
    if (MiniMP3_SetDevice(&g_mp3, MINI_MP3_DEVICE_TF_CARD) != MINI_MP3_RESULT_OK)
    {
        g_init_error_mask |= (1UL << 14);
    }
    if ((MiniMP3_SetVolume(&g_mp3, g_settings.volume) != MINI_MP3_RESULT_OK) ||
        (MiniMP3_SetEq(&g_mp3, (MiniMP3_Eq_t)g_settings.eq) != MINI_MP3_RESULT_OK))
    {
        g_init_error_mask |= (1UL << 15);
    }
    if ((g_settings.audio_enabled == 0U) &&
        (MiniMP3_Pause(&g_mp3) != MINI_MP3_RESULT_OK))
    {
        g_init_error_mask |= (1UL << 16);
    }
    App_RecordStatus(HAL_UART_Receive_IT(&huart3, &g_mp3_rx_byte, 1U),
                     1UL << 19,
                     &g_init_error_mask);
}

void App::loop()
{
    const uint32_t now_ms = HAL_GetTick();
    SettingsMenuAction_t menu_action = SETTINGS_MENU_ACTION_NONE;
    HAL_StatusTypeDef ads_status = HAL_OK;

    ST7789_Process();

    /* Button owns debounce and long-press timing; the app only consumes states. */
    App_RecordStatus(Button_Update(&button1, now_ms), 1UL << 7, &g_runtime_error_mask);
    App_RecordStatus(Button_Update(&button2, now_ms), 1UL << 8, &g_runtime_error_mask);
    App_RecordStatus(Button_Update(&button3, now_ms), 1UL << 9, &g_runtime_error_mask);
    App_RecordStatus(Button_Update(&button4, now_ms), 1UL << 12, &g_runtime_error_mask);
    ads_status = Ads1115_Update(&g_ads1115, now_ms);
    if ((ads_status != HAL_OK) && (ads_status != HAL_BUSY))
    {
        g_runtime_error_mask |= (1UL << 21);
    }
    menu_action = SettingsMenu_Update(&g_settings_menu,
                                      &g_settings,
                                      &button1.state,
                                      &button2.state,
                                      &button3.state,
                                      &button4.state);

    if (menu_action == SETTINGS_MENU_ACTION_ENTER)
    {
        const HAL_StatusTypeDef dbus_stop_status =
            UartPort_StopTransmit(&g_dbus_port);
        const DbgRet debug_stop_status = Dbg_StopRx(&g_debug);
        if ((dbus_stop_status != HAL_OK) ||
            (debug_stop_status != DBG_OK))
        {
            g_runtime_error_mask |= (1UL << 15);
        }
        if (ST7789_Flush(250U) != HAL_OK)
        {
            g_runtime_error_mask |= (1UL << 22);
        }
        SettingsMenu_Report(&g_settings_menu,
                            SETTINGS_MENU_NOTICE_NONE,
                            &g_settings);
        return;
    }

    if (menu_action == SETTINGS_MENU_ACTION_EXIT)
    {
        if ((g_settings.display == (uint8_t)SETTINGS_DISPLAY_DEBUG) &&
            (Dbg_StartRx(&g_debug) != DBG_OK))
        {
            g_runtime_error_mask |= (1UL << 16);
        }
        g_dbus_last_tx_ms = now_ms - APP_DBUS_TX_PERIOD_MS;
        g_display_line = 0U;
        g_debug_pending_frame.count = 0U;
        g_debug_drawn_count = 0U;
        g_debug_render_phase = APP_DEBUG_RENDER_IDLE;
        g_debug_render_index = 0U;
        g_debug_matched_mask = 0U;
        if (ST7789_QueueFillColor(BLACK) != HAL_OK)
        {
            g_runtime_error_mask |= (1UL << 22);
        }
        return;
    }

    if (menu_action == SETTINGS_MENU_ACTION_SAVE)
    {
        const SettingsData_t *candidate = SettingsMenu_GetData(&g_settings_menu);
        const SettingsData_t previous = g_settings;

        if ((candidate != NULL) && (Settings_Save(candidate) == SETTINGS_RESULT_OK))
        {
            g_settings = *candidate;

            /* Persist first; only accepted audio values are sent to USART3. */
            if ((g_settings.audio_enabled == 0U) &&
                (previous.audio_enabled != 0U) &&
                (MiniMP3_Pause(&g_mp3) != MINI_MP3_RESULT_OK))
            {
                g_runtime_error_mask |= (1UL << 13);
            }
            if (((g_settings.volume != previous.volume) ||
                 ((previous.audio_enabled == 0U) && (g_settings.audio_enabled != 0U))) &&
                (MiniMP3_SetVolume(&g_mp3, g_settings.volume) != MINI_MP3_RESULT_OK))
            {
                g_runtime_error_mask |= (1UL << 13);
            }
            if (((g_settings.eq != previous.eq) ||
                 ((previous.audio_enabled == 0U) && (g_settings.audio_enabled != 0U))) &&
                (MiniMP3_SetEq(&g_mp3, (MiniMP3_Eq_t)g_settings.eq) != MINI_MP3_RESULT_OK))
            {
                g_runtime_error_mask |= (1UL << 13);
            }

            SettingsMenu_Report(&g_settings_menu,
                                SETTINGS_MENU_NOTICE_SAVED,
                                &g_settings);
        }
        else
        {
            g_runtime_error_mask |= (1UL << 14);
            SettingsMenu_Report(&g_settings_menu,
                                SETTINGS_MENU_NOTICE_SAVE_ERROR,
                                &g_settings);
        }
        return;
    }

    if (menu_action == SETTINGS_MENU_ACTION_CALIBRATE)
    {
        const JoystickState_t previous_joystick1 = joystick1.state;
        const JoystickState_t previous_joystick2 = joystick2.state;
        const LeverState_t previous_lever1 = lever1.state;
        const LeverState_t previous_lever2 = lever2.state;
        const HAL_StatusTypeDef joystick1_status = Joystick_Calibrate(&joystick1);
        const HAL_StatusTypeDef joystick2_status = Joystick_Calibrate(&joystick2);
        const HAL_StatusTypeDef lever1_status = Lever_Calibrate(&lever1);
        const HAL_StatusTypeDef lever2_status = Lever_Calibrate(&lever2);
        SettingsData_t candidate = g_settings;

        if ((joystick1_status != HAL_OK) ||
            (joystick2_status != HAL_OK) ||
            (lever1_status != HAL_OK) ||
            (lever2_status != HAL_OK) ||
            (joystick1.state.center_x == 0U) ||
            (joystick1.state.center_y == 0U) ||
            (joystick2.state.center_x == 0U) ||
            (joystick2.state.center_y == 0U) ||
            (lever1.state.center == 0U) ||
            (lever2.state.center == 0U))
        {
            joystick1.state = previous_joystick1;
            joystick2.state = previous_joystick2;
            lever1.state = previous_lever1;
            lever2.state = previous_lever2;
            SettingsMenu_Report(&g_settings_menu,
                                SETTINGS_MENU_NOTICE_CAL_FAILED,
                                &g_settings);
        }
        else
        {
            candidate.calibrated = 1U;
            candidate.joystick1_center_x = joystick1.state.center_x;
            candidate.joystick1_center_y = joystick1.state.center_y;
            candidate.joystick2_center_x = joystick2.state.center_x;
            candidate.joystick2_center_y = joystick2.state.center_y;
            candidate.lever1_center = lever1.state.center;
            candidate.lever2_center = lever2.state.center;

            if (Settings_Save(&candidate) == SETTINGS_RESULT_OK)
            {
                g_settings = candidate;
                SettingsMenu_Report(&g_settings_menu,
                                    SETTINGS_MENU_NOTICE_CAL_OK,
                                    &g_settings);
            }
            else
            {
                joystick1.state = previous_joystick1;
                joystick2.state = previous_joystick2;
                lever1.state = previous_lever1;
                lever2.state = previous_lever2;
                g_runtime_error_mask |= (1UL << 14);
                SettingsMenu_Report(&g_settings_menu,
                                    SETTINGS_MENU_NOTICE_SAVE_ERROR,
                                    &g_settings);
            }
        }
        return;
    }

    if (menu_action == SETTINGS_MENU_ACTION_RESET_DEFAULTS)
    {
        SettingsData_t defaults;

        Settings_Defaults(&defaults);
        if (Settings_Save(&defaults) == SETTINGS_RESULT_OK)
        {
            g_settings = defaults;
            joystick1.state.center_x = 0U;
            joystick1.state.center_y = 0U;
            joystick1.state.x = 0;
            joystick1.state.y = 0;
            joystick1.state.is_calibrated = 0U;
            joystick2.state.center_x = 0U;
            joystick2.state.center_y = 0U;
            joystick2.state.x = 0;
            joystick2.state.y = 0;
            joystick2.state.is_calibrated = 0U;
            lever1.state.center = 0U;
            lever1.state.value = 0;
            lever1.state.is_calibrated = 0U;
            lever2.state.center = 0U;
            lever2.state.value = 0;
            lever2.state.is_calibrated = 0U;
            if ((MiniMP3_SetVolume(&g_mp3, g_settings.volume) != MINI_MP3_RESULT_OK) ||
                (MiniMP3_SetEq(&g_mp3, (MiniMP3_Eq_t)g_settings.eq) != MINI_MP3_RESULT_OK))
            {
                g_runtime_error_mask |= (1UL << 13);
            }
            SettingsMenu_Report(&g_settings_menu,
                                SETTINGS_MENU_NOTICE_SAVED,
                                &g_settings);
        }
        else
        {
            g_runtime_error_mask |= (1UL << 14);
            SettingsMenu_Report(&g_settings_menu,
                                SETTINGS_MENU_NOTICE_SAVE_ERROR,
                                &g_settings);
        }
        return;
    }

    if (SettingsMenu_IsOpen(&g_settings_menu) != 0U)
    {
        return;
    }

    App_RecordStatus(Joystick_Update(&joystick1), 1UL << 0, &g_runtime_error_mask);
    if (g_ads1115.valid_mask == (uint8_t)((1U << ADS1115_CHANNEL_COUNT) - 1U))
    {
        App_RecordStatus(Joystick_Update(&joystick2), 1UL << 1, &g_runtime_error_mask);
        App_RecordStatus(Lever_Update(&lever1), 1UL << 2, &g_runtime_error_mask);
        App_RecordStatus(Lever_Update(&lever2), 1UL << 3, &g_runtime_error_mask);
    }
    App_RecordStatus(EncoderEC11_Update(&encoder1), 1UL << 4, &g_runtime_error_mask);
    App_RecordStatus(Switch3Pos_Update(&switch1), 1UL << 5, &g_runtime_error_mask);
    App_RecordStatus(Switch3Pos_Update(&switch2), 1UL << 6, &g_runtime_error_mask);
    App_UpdateMpu(HAL_GetTick());
    App_TransmitDbus(HAL_GetTick());

    if (g_settings.display == (uint8_t)SETTINGS_DISPLAY_DEBUG)
    {
        (void)Dbg_ProcessRx(&g_debug);
        App_UpdateDebugDisplay();
    }
    else
    {
        App_UpdateDisplay();
    }

    /* Preserve rising-edge behavior; a held joystick must not retrigger audio. */
    static uint8_t previous_pressed = 0U;
    if ((g_settings.audio_enabled != 0U) &&
        (joystick1.state.pressed != 0U) &&
        (previous_pressed == 0U))
    {
        if (MiniMP3_GetBusyState(&g_mp3) == MINI_MP3_BUSY_STATE_ACTIVE)
        {
            (void)MiniMP3_Pause(&g_mp3);
        }
        else
        {
            (void)MiniMP3_Play(&g_mp3);
        }
    }
    previous_pressed = joystick1.state.pressed;
    ST7789_Process();
}

extern "C" void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart3)
    {
        MiniMP3_ConsumeByte(&g_mp3, g_mp3_rx_byte);
        HAL_UART_Receive_IT(&huart3, &g_mp3_rx_byte, 1);
    }
}

extern "C" void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    UartPort_NotifyTxCplt(&g_dbus_port, huart);
    Dbg_TxDone(&g_debug, huart);
    Mp3_TxCplt(&g_mp3_port, huart);
}

extern "C" void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t size)
{
    if ((huart == &huart1) &&
        (SettingsMenu_IsOpen(&g_settings_menu) == 0U) &&
        (g_settings.display == (uint8_t)SETTINGS_DISPLAY_DEBUG))
    {
        (void)Dbg_RxEvent(&g_debug, huart, size);
    }
}

extern "C" void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    UartPort_NotifyError(&g_dbus_port, huart);
    Dbg_TxDone(&g_debug, huart);
    Mp3_TxError(&g_mp3_port, huart);
    if ((huart == &huart1) &&
        (SettingsMenu_IsOpen(&g_settings_menu) == 0U) &&
        (g_settings.display == (uint8_t)SETTINGS_DISPLAY_DEBUG))
    {
        Dbg_RxError(&g_debug, huart);
    }
}

extern "C" void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    const uint32_t now_ms = HAL_GetTick();

    if (GPIO_Pin == BIN1_Pin)
    {
        Button_NotifyInterrupt(&button1, now_ms);
    }
    else if (GPIO_Pin == BIN2_Pin)
    {
        Button_NotifyInterrupt(&button2, now_ms);
    }
    else if (GPIO_Pin == BIN3_Pin)
    {
        Button_NotifyInterrupt(&button3, now_ms);
    }
    else if (GPIO_Pin == BIN4_Pin)
    {
        Button_NotifyInterrupt(&button4, now_ms);
    }
    else if (GPIO_Pin == MPU_INT_Pin)
    {
        g_mpu_data_ready = 1U;
    }
}

void App_Init(void)
{
    app.init();
}

void App_Loop(void)
{
    app.loop();
}
