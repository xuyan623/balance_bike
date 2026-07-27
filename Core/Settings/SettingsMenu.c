/**
 * @file SettingsMenu.c
 * @brief Text-only portrait settings navigation and rendering.
 */

#include "SettingsMenu.h"

#include "st7789.h"
#include <stdio.h>
#include <string.h>

#define SETTINGS_MENU_ROW_X       24U
#define SETTINGS_MENU_BOX_X1      10U
#define SETTINGS_MENU_BOX_X2      229U
#define SETTINGS_MENU_ROOT_COUNT  3U
#define SETTINGS_MENU_AUDIO_COUNT 3U
#define SETTINGS_MENU_SYS_COUNT   2U

static const char *const g_settings_eq_names[] = {
    "NORMAL",
    "POP",
    "ROCK",
    "JAZZ",
    "CLASSIC",
    "BASS",
};

static uint8_t SettingsMenu_AllReleased(const ButtonState_t *mk1,
                                        const ButtonState_t *mk2,
                                        const ButtonState_t *mk3,
                                        const ButtonState_t *mk4)
{
    return ((mk1->pressed == 0U) &&
            (mk2->pressed == 0U) &&
            (mk3->pressed == 0U) &&
            (mk4->pressed == 0U))
               ? 1U
               : 0U;
}

static uint8_t SettingsMenu_AllLongPressed(const ButtonState_t *mk1,
                                           const ButtonState_t *mk2,
                                           const ButtonState_t *mk3,
                                           const ButtonState_t *mk4)
{
    return ((mk1->long_pressed != 0U) &&
            (mk2->long_pressed != 0U) &&
            (mk3->long_pressed != 0U) &&
            (mk4->long_pressed != 0U))
               ? 1U
               : 0U;
}

static void SettingsMenu_DrawRow(uint16_t y, const char *text, uint8_t selected)
{
    if (selected != 0U)
    {
        ST7789_DrawRectangle(SETTINGS_MENU_BOX_X1,
                             (uint16_t)(y - 8U),
                             SETTINGS_MENU_BOX_X2,
                             (uint16_t)(y + 27U),
                             YELLOW);
    }
    ST7789_WriteString(SETTINGS_MENU_ROW_X,
                       y,
                       text,
                       Font_11x18,
                       WHITE,
                       BLACK);
}

static void SettingsMenu_DrawFrame(const char *title)
{
    ST7789_Fill_Color(BLACK);
    ST7789_WriteString(12U, 16U, title, Font_11x18, CYAN, BLACK);
    ST7789_WriteString(8U, 280U, "MK1 BACK   MK2 OK", Font_7x10, LGRAY, BLACK);
    ST7789_WriteString(8U, 296U, "MK3 <      MK4 >", Font_7x10, LGRAY, BLACK);
}

static void SettingsMenu_DrawNotice(SettingsMenuNotice_t notice)
{
    const char *text = NULL;
    uint16_t color = GREEN;

    switch (notice)
    {
        case SETTINGS_MENU_NOTICE_SAVED:
            text = "SAVED";
            break;
        case SETTINGS_MENU_NOTICE_SAVE_ERROR:
            text = "SAVE ERROR";
            color = RED;
            break;
        case SETTINGS_MENU_NOTICE_CAL_OK:
            text = "CAL OK";
            break;
        case SETTINGS_MENU_NOTICE_CAL_FAILED:
            text = "CAL FAILED";
            color = RED;
            break;
        default:
            break;
    }

    if (text != NULL)
    {
        ST7789_WriteString(24U, 246U, text, Font_11x18, color, BLACK);
    }
}

static void SettingsMenu_Draw(const SettingsMenu_t *menu)
{
    char line[32];

    if ((menu == NULL) || (menu->page == SETTINGS_MENU_CLOSED))
    {
        return;
    }

    switch (menu->page)
    {
        case SETTINGS_MENU_ROOT:
            SettingsMenu_DrawFrame("SETTINGS");
            SettingsMenu_DrawRow(72U, "DISPLAY", menu->root_selection == 0U);
            SettingsMenu_DrawRow(126U, "AUDIO", menu->root_selection == 1U);
            SettingsMenu_DrawRow(180U, "SYSTEM", menu->root_selection == 2U);
            break;

        case SETTINGS_MENU_DISPLAY:
            SettingsMenu_DrawFrame("DISPLAY");
            (void)snprintf(line,
                           sizeof(line),
                           "PAGE: %s",
                           (menu->draft.display == (uint8_t)SETTINGS_DISPLAY_DEBUG)
                               ? "DEBUG"
                               : "STATUS");
            SettingsMenu_DrawRow(96U, line, 1U);
            break;

        case SETTINGS_MENU_AUDIO:
            SettingsMenu_DrawFrame("AUDIO");
            (void)snprintf(line,
                           sizeof(line),
                           "ENABLE: %s",
                           (menu->draft.audio_enabled != 0U) ? "ON" : "OFF");
            SettingsMenu_DrawRow(72U, line, menu->audio_selection == 0U);
            (void)snprintf(line, sizeof(line), "VOLUME: %u", menu->draft.volume);
            SettingsMenu_DrawRow(126U, line, menu->audio_selection == 1U);
            (void)snprintf(line,
                           sizeof(line),
                           "EQ: %s",
                           g_settings_eq_names[menu->draft.eq]);
            SettingsMenu_DrawRow(180U, line, menu->audio_selection == 2U);
            break;

        case SETTINGS_MENU_SYSTEM:
            SettingsMenu_DrawFrame("SYSTEM");
            SettingsMenu_DrawRow(92U, "CALIBRATE", menu->system_selection == 0U);
            SettingsMenu_DrawRow(154U, "RESET DEFAULTS", menu->system_selection == 1U);
            break;

        case SETTINGS_MENU_VOLUME_EDIT:
            SettingsMenu_DrawFrame("VOLUME");
            (void)snprintf(line, sizeof(line), "VALUE: %u", menu->edit_value);
            SettingsMenu_DrawRow(116U, line, 1U);
            break;

        case SETTINGS_MENU_EQ_EDIT:
            SettingsMenu_DrawFrame("EQ");
            (void)snprintf(line,
                           sizeof(line),
                           "VALUE: %s",
                           g_settings_eq_names[menu->edit_value]);
            SettingsMenu_DrawRow(116U, line, 1U);
            break;

        case SETTINGS_MENU_CAL_CONFIRM:
        case SETTINGS_MENU_RESET_CONFIRM:
            SettingsMenu_DrawFrame((menu->page == SETTINGS_MENU_CAL_CONFIRM)
                                       ? "CALIBRATE?"
                                       : "RESET?");
            SettingsMenu_DrawRow(104U, "NO", menu->confirm_yes == 0U);
            SettingsMenu_DrawRow(160U, "YES", menu->confirm_yes != 0U);
            break;

        default:
            break;
    }

    SettingsMenu_DrawNotice(menu->notice);
}

static uint8_t SettingsMenu_Move(uint8_t current, uint8_t count, uint8_t move_right)
{
    if (move_right != 0U)
    {
        return (uint8_t)((current + 1U) % count);
    }
    return (current == 0U) ? (uint8_t)(count - 1U) : (uint8_t)(current - 1U);
}

void SettingsMenu_Init(SettingsMenu_t *menu, const SettingsData_t *current)
{
    if ((menu == NULL) || (current == NULL))
    {
        return;
    }

    memset(menu, 0, sizeof(*menu));
    menu->draft = *current;
    menu->page = SETTINGS_MENU_CLOSED;
}

SettingsMenuAction_t SettingsMenu_Update(SettingsMenu_t *menu,
                                         const SettingsData_t *current,
                                         const ButtonState_t *mk1,
                                         const ButtonState_t *mk2,
                                         const ButtonState_t *mk3,
                                         const ButtonState_t *mk4)
{
    uint8_t redraw = 0U;

    if ((menu == NULL) || (current == NULL) ||
        (mk1 == NULL) || (mk2 == NULL) || (mk3 == NULL) || (mk4 == NULL))
    {
        return SETTINGS_MENU_ACTION_NONE;
    }

    if (menu->page == SETTINGS_MENU_CLOSED)
    {
        if (SettingsMenu_AllLongPressed(mk1, mk2, mk3, mk4) == 0U)
        {
            return SETTINGS_MENU_ACTION_NONE;
        }

        menu->draft = *current;
        menu->page = SETTINGS_MENU_ROOT;
        menu->input_armed = 0U;
        menu->notice = SETTINGS_MENU_NOTICE_NONE;
        return SETTINGS_MENU_ACTION_ENTER;
    }

    /* Release gating prevents the entry chord from activating a menu item. */
    if (menu->input_armed == 0U)
    {
        if (SettingsMenu_AllReleased(mk1, mk2, mk3, mk4) != 0U)
        {
            menu->input_armed = 1U;
        }
        return SETTINGS_MENU_ACTION_NONE;
    }

    if (mk1->pressed_edge != 0U)
    {
        menu->notice = SETTINGS_MENU_NOTICE_NONE;
        if (menu->page == SETTINGS_MENU_ROOT)
        {
            menu->page = SETTINGS_MENU_CLOSED;
            return SETTINGS_MENU_ACTION_EXIT;
        }
        if ((menu->page == SETTINGS_MENU_VOLUME_EDIT) ||
            (menu->page == SETTINGS_MENU_EQ_EDIT))
        {
            menu->page = SETTINGS_MENU_AUDIO;
        }
        else if ((menu->page == SETTINGS_MENU_CAL_CONFIRM) ||
                 (menu->page == SETTINGS_MENU_RESET_CONFIRM))
        {
            menu->page = SETTINGS_MENU_SYSTEM;
        }
        else
        {
            menu->page = SETTINGS_MENU_ROOT;
        }
        SettingsMenu_Draw(menu);
        return SETTINGS_MENU_ACTION_NONE;
    }

    if ((mk3->pressed_edge != 0U) || (mk4->pressed_edge != 0U))
    {
        const uint8_t right = (mk4->pressed_edge != 0U) ? 1U : 0U;

        menu->notice = SETTINGS_MENU_NOTICE_NONE;
        switch (menu->page)
        {
            case SETTINGS_MENU_ROOT:
                menu->root_selection =
                    SettingsMenu_Move(menu->root_selection, SETTINGS_MENU_ROOT_COUNT, right);
                redraw = 1U;
                break;
            case SETTINGS_MENU_AUDIO:
                menu->audio_selection =
                    SettingsMenu_Move(menu->audio_selection, SETTINGS_MENU_AUDIO_COUNT, right);
                redraw = 1U;
                break;
            case SETTINGS_MENU_SYSTEM:
                menu->system_selection =
                    SettingsMenu_Move(menu->system_selection, SETTINGS_MENU_SYS_COUNT, right);
                redraw = 1U;
                break;
            case SETTINGS_MENU_VOLUME_EDIT:
                if ((right != 0U) && (menu->edit_value < 30U))
                {
                    menu->edit_value++;
                    redraw = 1U;
                }
                else if ((right == 0U) && (menu->edit_value > 0U))
                {
                    menu->edit_value--;
                    redraw = 1U;
                }
                break;
            case SETTINGS_MENU_EQ_EDIT:
                menu->edit_value = SettingsMenu_Move(menu->edit_value, 6U, right);
                redraw = 1U;
                break;
            case SETTINGS_MENU_CAL_CONFIRM:
            case SETTINGS_MENU_RESET_CONFIRM:
                menu->confirm_yes ^= 1U;
                redraw = 1U;
                break;
            default:
                break;
        }
    }

    if (redraw != 0U)
    {
        SettingsMenu_Draw(menu);
    }

    if (mk2->pressed_edge == 0U)
    {
        return SETTINGS_MENU_ACTION_NONE;
    }

    menu->notice = SETTINGS_MENU_NOTICE_NONE;
    switch (menu->page)
    {
        case SETTINGS_MENU_ROOT:
            menu->page = (menu->root_selection == 0U)
                             ? SETTINGS_MENU_DISPLAY
                             : ((menu->root_selection == 1U)
                                    ? SETTINGS_MENU_AUDIO
                                    : SETTINGS_MENU_SYSTEM);
            break;

        case SETTINGS_MENU_DISPLAY:
            menu->draft.display =
                (menu->draft.display == (uint8_t)SETTINGS_DISPLAY_STATUS)
                    ? (uint8_t)SETTINGS_DISPLAY_DEBUG
                    : (uint8_t)SETTINGS_DISPLAY_STATUS;
            SettingsMenu_Draw(menu);
            return SETTINGS_MENU_ACTION_SAVE;

        case SETTINGS_MENU_AUDIO:
            if (menu->audio_selection == 0U)
            {
                menu->draft.audio_enabled ^= 1U;
                SettingsMenu_Draw(menu);
                return SETTINGS_MENU_ACTION_SAVE;
            }
            if (menu->audio_selection == 1U)
            {
                menu->edit_value = menu->draft.volume;
                menu->page = SETTINGS_MENU_VOLUME_EDIT;
            }
            else
            {
                menu->edit_value = menu->draft.eq;
                menu->page = SETTINGS_MENU_EQ_EDIT;
            }
            break;

        case SETTINGS_MENU_VOLUME_EDIT:
            menu->draft.volume = menu->edit_value;
            menu->page = SETTINGS_MENU_AUDIO;
            SettingsMenu_Draw(menu);
            return SETTINGS_MENU_ACTION_SAVE;

        case SETTINGS_MENU_EQ_EDIT:
            menu->draft.eq = menu->edit_value;
            menu->page = SETTINGS_MENU_AUDIO;
            SettingsMenu_Draw(menu);
            return SETTINGS_MENU_ACTION_SAVE;

        case SETTINGS_MENU_SYSTEM:
            menu->confirm_yes = 0U;
            menu->page = (menu->system_selection == 0U)
                             ? SETTINGS_MENU_CAL_CONFIRM
                             : SETTINGS_MENU_RESET_CONFIRM;
            break;

        case SETTINGS_MENU_CAL_CONFIRM:
            menu->page = SETTINGS_MENU_SYSTEM;
            if (menu->confirm_yes != 0U)
            {
                SettingsMenu_Draw(menu);
                return SETTINGS_MENU_ACTION_CALIBRATE;
            }
            break;

        case SETTINGS_MENU_RESET_CONFIRM:
            menu->page = SETTINGS_MENU_SYSTEM;
            if (menu->confirm_yes != 0U)
            {
                SettingsMenu_Draw(menu);
                return SETTINGS_MENU_ACTION_RESET_DEFAULTS;
            }
            break;

        default:
            break;
    }

    SettingsMenu_Draw(menu);
    return SETTINGS_MENU_ACTION_NONE;
}

const SettingsData_t *SettingsMenu_GetData(const SettingsMenu_t *menu)
{
    return (menu == NULL) ? NULL : &menu->draft;
}

uint8_t SettingsMenu_IsOpen(const SettingsMenu_t *menu)
{
    return ((menu != NULL) && (menu->page != SETTINGS_MENU_CLOSED)) ? 1U : 0U;
}

void SettingsMenu_Report(SettingsMenu_t *menu,
                         SettingsMenuNotice_t notice,
                         const SettingsData_t *accepted)
{
    if (menu == NULL)
    {
        return;
    }

    if (accepted != NULL)
    {
        menu->draft = *accepted;
    }
    menu->notice = notice;
    SettingsMenu_Draw(menu);
}
