#ifndef SETTINGS_MENU_H
#define SETTINGS_MENU_H

/**
 * @file SettingsMenu.h
 * @brief Four-button text settings menu for the portrait ST7789 display.
 */

#include "Button.h"
#include "Settings.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    SETTINGS_MENU_CLOSED = 0,
    SETTINGS_MENU_ROOT,
    SETTINGS_MENU_DISPLAY,
    SETTINGS_MENU_AUDIO,
    SETTINGS_MENU_SYSTEM,
    SETTINGS_MENU_VOLUME_EDIT,
    SETTINGS_MENU_EQ_EDIT,
    SETTINGS_MENU_CAL_CONFIRM,
    SETTINGS_MENU_RESET_CONFIRM,
} SettingsMenuPage_t;

typedef enum
{
    SETTINGS_MENU_ACTION_NONE = 0,
    SETTINGS_MENU_ACTION_ENTER,
    SETTINGS_MENU_ACTION_EXIT,
    SETTINGS_MENU_ACTION_SAVE,
    SETTINGS_MENU_ACTION_CALIBRATE,
    SETTINGS_MENU_ACTION_RESET_DEFAULTS,
} SettingsMenuAction_t;

typedef enum
{
    SETTINGS_MENU_NOTICE_NONE = 0,
    SETTINGS_MENU_NOTICE_SAVED,
    SETTINGS_MENU_NOTICE_SAVE_ERROR,
    SETTINGS_MENU_NOTICE_CAL_OK,
    SETTINGS_MENU_NOTICE_CAL_FAILED,
} SettingsMenuNotice_t;

/** Complete navigation state; the application owns one instance. */
typedef struct
{
    SettingsData_t draft;
    SettingsMenuPage_t page;
    uint8_t input_armed;
    uint8_t root_selection;
    uint8_t audio_selection;
    uint8_t system_selection;
    uint8_t edit_value;
    uint8_t confirm_yes;
    SettingsMenuNotice_t notice;
} SettingsMenu_t;

/** Initialize a closed menu and seed its candidate data. */
void SettingsMenu_Init(SettingsMenu_t *menu, const SettingsData_t *current);

/**
 * Advance the menu from Button module states and return a hardware action.
 * Entry occurs only when all four buttons report long_pressed. After entry,
 * every button must be released before pressed_edge events are accepted.
 */
SettingsMenuAction_t SettingsMenu_Update(SettingsMenu_t *menu,
                                         const SettingsData_t *current,
                                         const ButtonState_t *mk1,
                                         const ButtonState_t *mk2,
                                         const ButtonState_t *mk3,
                                         const ButtonState_t *mk4);

/** Return the current candidate settings for a SAVE action. */
const SettingsData_t *SettingsMenu_GetData(const SettingsMenu_t *menu);

/** Return nonzero while normal control/USART1 work must remain suspended. */
uint8_t SettingsMenu_IsOpen(const SettingsMenu_t *menu);

/**
 * Synchronize the candidate with the accepted runtime settings, show the
 * operation result, and redraw the current page.
 */
void SettingsMenu_Report(SettingsMenu_t *menu,
                         SettingsMenuNotice_t notice,
                         const SettingsData_t *accepted);

#ifdef __cplusplus
}
#endif

#endif
