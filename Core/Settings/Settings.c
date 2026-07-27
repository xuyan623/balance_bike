/**
 * @file Settings.c
 * @brief Power-loss-safe, dual-page append journal for remote settings.
 */

#include "Settings.h"

#include <string.h>

#define SETTINGS_RECORD_MAGIC       0x53455431UL
#define SETTINGS_RECORD_VERSION     1U
#define SETTINGS_RECORD_COMMIT      0xA55AU
#define SETTINGS_RECORD_HEADER_SIZE 12U
#define SETTINGS_RECORD_DATA_SIZE   18U
#define SETTINGS_RECORD_CRC_OFFSET  30U
#define SETTINGS_RECORD_COMMIT_OFF  32U
#define SETTINGS_RECORD_SIZE        34U
#define SETTINGS_RECORDS_PER_PAGE   (SETTINGS_FLASH_PAGE_SIZE / SETTINGS_RECORD_SIZE)
#define SETTINGS_CRC_INIT           0xFFFFU
#define SETTINGS_CRC_POLY           0x1021U

typedef struct
{
    uint8_t valid;
    uint8_t page;
    uint32_t address;
    uint32_t sequence;
    SettingsData_t data;
} SettingsRecordInfo_t;

static uint16_t Settings_ReadU16(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8U));
}

static uint32_t Settings_ReadU32(const uint8_t *data)
{
    return (uint32_t)data[0] |
           ((uint32_t)data[1] << 8U) |
           ((uint32_t)data[2] << 16U) |
           ((uint32_t)data[3] << 24U);
}

static void Settings_WriteU16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8U);
}

static void Settings_WriteU32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8U);
    data[2] = (uint8_t)(value >> 16U);
    data[3] = (uint8_t)(value >> 24U);
}

/** Compute CRC-16/CCITT-FALSE over the record before its CRC field. */
static uint16_t Settings_Crc16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = SETTINGS_CRC_INIT;
    uint16_t index = 0U;

    for (index = 0U; index < length; index++)
    {
        uint8_t bit = 0U;

        crc ^= (uint16_t)((uint16_t)data[index] << 8U);
        for (bit = 0U; bit < 8U; bit++)
        {
            crc = ((crc & 0x8000U) != 0U)
                      ? (uint16_t)((crc << 1U) ^ SETTINGS_CRC_POLY)
                      : (uint16_t)(crc << 1U);
        }
    }

    return crc;
}

/** Reject records whose enum ranges or calibration invariants are impossible. */
static uint8_t Settings_DataValid(const SettingsData_t *data)
{
    if ((data == NULL) ||
        (data->display > (uint8_t)SETTINGS_DISPLAY_DEBUG) ||
        (data->audio_enabled > 1U) ||
        (data->volume > 30U) ||
        (data->eq > (uint8_t)SETTINGS_EQ_BASS) ||
        (data->calibrated > 1U))
    {
        return 0U;
    }

    if ((data->calibrated != 0U) &&
        ((data->joystick1_center_x == 0U) ||
         (data->joystick1_center_y == 0U) ||
         (data->joystick2_center_x == 0U) ||
         (data->joystick2_center_y == 0U) ||
         (data->lever1_center == 0U) ||
         (data->lever2_center == 0U)))
    {
        return 0U;
    }

    return 1U;
}

static void Settings_EncodeData(uint8_t *target, const SettingsData_t *data)
{
    target[0] = data->display;
    target[1] = data->audio_enabled;
    target[2] = data->volume;
    target[3] = data->eq;
    target[4] = data->calibrated;
    target[5] = 0U;
    Settings_WriteU16(&target[6], data->joystick1_center_x);
    Settings_WriteU16(&target[8], data->joystick1_center_y);
    Settings_WriteU16(&target[10], data->joystick2_center_x);
    Settings_WriteU16(&target[12], data->joystick2_center_y);
    /* Flash offsets remain tied to the PCB ADC channels for compatibility with
     * records written before the lever1/lever2 code names were exchanged.
     */
    Settings_WriteU16(&target[14], data->lever2_center); /* AIN2 */
    Settings_WriteU16(&target[16], data->lever1_center); /* AIN3 */
}

static void Settings_DecodeData(SettingsData_t *data, const uint8_t *source)
{
    data->display = source[0];
    data->audio_enabled = source[1];
    data->volume = source[2];
    data->eq = source[3];
    data->calibrated = source[4];
    data->reserved = 0U;
    data->joystick1_center_x = Settings_ReadU16(&source[6]);
    data->joystick1_center_y = Settings_ReadU16(&source[8]);
    data->joystick2_center_x = Settings_ReadU16(&source[10]);
    data->joystick2_center_y = Settings_ReadU16(&source[12]);
    data->lever2_center = Settings_ReadU16(&source[14]); /* AIN2 */
    data->lever1_center = Settings_ReadU16(&source[16]); /* AIN3 */
}

static uint32_t Settings_PageAddress(uint8_t page)
{
    return (page == 0U) ? SETTINGS_FLASH_PAGE_0_ADDRESS : SETTINGS_FLASH_PAGE_1_ADDRESS;
}

static uint8_t Settings_SequenceNewer(uint32_t candidate, uint32_t current)
{
    return ((int32_t)(candidate - current) > 0) ? 1U : 0U;
}

/** Decode only fully committed records whose CRC and payload are valid. */
static uint8_t Settings_ReadRecord(uint32_t address, SettingsRecordInfo_t *record)
{
    const uint8_t *raw = (const uint8_t *)address;
    SettingsData_t decoded;

    if ((Settings_ReadU32(&raw[0]) != SETTINGS_RECORD_MAGIC) ||
        (Settings_ReadU16(&raw[4]) != SETTINGS_RECORD_VERSION) ||
        (Settings_ReadU16(&raw[6]) != SETTINGS_RECORD_DATA_SIZE) ||
        (Settings_ReadU16(&raw[SETTINGS_RECORD_COMMIT_OFF]) != SETTINGS_RECORD_COMMIT) ||
        (Settings_ReadU16(&raw[SETTINGS_RECORD_CRC_OFFSET]) !=
         Settings_Crc16(raw, SETTINGS_RECORD_CRC_OFFSET)))
    {
        return 0U;
    }

    Settings_DecodeData(&decoded, &raw[SETTINGS_RECORD_HEADER_SIZE]);
    if (Settings_DataValid(&decoded) == 0U)
    {
        return 0U;
    }

    if (record != NULL)
    {
        record->valid = 1U;
        record->address = address;
        record->sequence = Settings_ReadU32(&raw[8]);
        record->data = decoded;
    }
    return 1U;
}

static void Settings_FindLatest(SettingsRecordInfo_t *latest)
{
    uint8_t page = 0U;

    memset(latest, 0, sizeof(*latest));
    for (page = 0U; page < 2U; page++)
    {
        uint32_t slot = 0U;
        const uint32_t page_address = Settings_PageAddress(page);

        for (slot = 0U; slot < SETTINGS_RECORDS_PER_PAGE; slot++)
        {
            SettingsRecordInfo_t candidate;
            const uint32_t address = page_address + (slot * SETTINGS_RECORD_SIZE);

            memset(&candidate, 0, sizeof(candidate));
            if (Settings_ReadRecord(address, &candidate) == 0U)
            {
                continue;
            }
            candidate.page = page;
            if ((latest->valid == 0U) ||
                (Settings_SequenceNewer(candidate.sequence, latest->sequence) != 0U))
            {
                *latest = candidate;
            }
        }
    }
}

/** Find an entirely erased slot; partially written slots are never reused. */
static uint32_t Settings_FindBlank(uint8_t page)
{
    uint32_t slot = 0U;
    const uint32_t page_address = Settings_PageAddress(page);

    for (slot = 0U; slot < SETTINGS_RECORDS_PER_PAGE; slot++)
    {
        uint16_t offset = 0U;
        uint8_t blank = 1U;
        const uint8_t *raw =
            (const uint8_t *)(page_address + (slot * SETTINGS_RECORD_SIZE));

        for (offset = 0U; offset < SETTINGS_RECORD_SIZE; offset++)
        {
            if (raw[offset] != 0xFFU)
            {
                blank = 0U;
                break;
            }
        }
        if (blank != 0U)
        {
            return page_address + (slot * SETTINGS_RECORD_SIZE);
        }
    }

    return 0U;
}

static HAL_StatusTypeDef Settings_ErasePage(uint8_t page)
{
    FLASH_EraseInitTypeDef erase;
    uint32_t page_error = 0U;

    memset(&erase, 0, sizeof(erase));
    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.PageAddress = Settings_PageAddress(page);
    erase.NbPages = 1U;
    return HAL_FLASHEx_Erase(&erase, &page_error);
}

static void Settings_BuildRecord(uint8_t *raw,
                                 const SettingsData_t *data,
                                 uint32_t sequence)
{
    memset(raw, 0xFF, SETTINGS_RECORD_SIZE);
    Settings_WriteU32(&raw[0], SETTINGS_RECORD_MAGIC);
    Settings_WriteU16(&raw[4], SETTINGS_RECORD_VERSION);
    Settings_WriteU16(&raw[6], SETTINGS_RECORD_DATA_SIZE);
    Settings_WriteU32(&raw[8], sequence);
    Settings_EncodeData(&raw[SETTINGS_RECORD_HEADER_SIZE], data);
    Settings_WriteU16(&raw[SETTINGS_RECORD_CRC_OFFSET],
                      Settings_Crc16(raw, SETTINGS_RECORD_CRC_OFFSET));
}

/** Program the body first and the commit halfword only after every body write. */
static HAL_StatusTypeDef Settings_ProgramRecord(uint32_t address, const uint8_t *raw)
{
    uint16_t offset = 0U;

    for (offset = 0U; offset < SETTINGS_RECORD_COMMIT_OFF; offset += 2U)
    {
        const uint16_t halfword = Settings_ReadU16(&raw[offset]);

        if ((halfword != 0xFFFFU) &&
            (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,
                               address + offset,
                               halfword) != HAL_OK))
        {
            return HAL_ERROR;
        }
    }

    return HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,
                             address + SETTINGS_RECORD_COMMIT_OFF,
                             SETTINGS_RECORD_COMMIT);
}

void Settings_Defaults(SettingsData_t *data)
{
    if (data == NULL)
    {
        return;
    }

    memset(data, 0, sizeof(*data));
    data->display = (uint8_t)SETTINGS_DISPLAY_STATUS;
    data->audio_enabled = 1U;
    data->volume = 20U;
    data->eq = (uint8_t)SETTINGS_EQ_NORMAL;
}

SettingsResult_t Settings_Load(SettingsData_t *data)
{
    SettingsRecordInfo_t latest;

    if (data == NULL)
    {
        return SETTINGS_RESULT_BAD_ARGUMENT;
    }

    Settings_FindLatest(&latest);
    if (latest.valid == 0U)
    {
        Settings_Defaults(data);
        return SETTINGS_RESULT_DEFAULTS;
    }

    *data = latest.data;
    return SETTINGS_RESULT_OK;
}

SettingsResult_t Settings_Save(const SettingsData_t *data)
{
    SettingsRecordInfo_t latest;
    SettingsRecordInfo_t verify;
    uint8_t target_page = 0U;
    uint32_t target_address = 0U;
    uint32_t sequence = 1U;
    uint8_t raw[SETTINGS_RECORD_SIZE];
    HAL_StatusTypeDef flash_status = HAL_ERROR;

    if (data == NULL)
    {
        return SETTINGS_RESULT_BAD_ARGUMENT;
    }
    if (Settings_DataValid(data) == 0U)
    {
        return SETTINGS_RESULT_INVALID_DATA;
    }

    Settings_FindLatest(&latest);
    if (latest.valid != 0U)
    {
        sequence = latest.sequence + 1U;
        target_page = latest.page;
        target_address = Settings_FindBlank(target_page);
    }
    else
    {
        target_address = Settings_FindBlank(0U);
        if (target_address == 0U)
        {
            target_page = 1U;
            target_address = Settings_FindBlank(target_page);
        }
    }

    Settings_BuildRecord(raw, data, sequence);
    if (HAL_FLASH_Unlock() != HAL_OK)
    {
        return SETTINGS_RESULT_FLASH_ERROR;
    }

    if (target_address == 0U)
    {
        target_page = (latest.valid != 0U) ? (uint8_t)(latest.page ^ 1U) : 0U;
        flash_status = Settings_ErasePage(target_page);
        if (flash_status == HAL_OK)
        {
            target_address = Settings_PageAddress(target_page);
        }
    }
    else
    {
        flash_status = HAL_OK;
    }

    if (flash_status == HAL_OK)
    {
        flash_status = Settings_ProgramRecord(target_address, raw);
    }
    (void)HAL_FLASH_Lock();

    if (flash_status != HAL_OK)
    {
        return SETTINGS_RESULT_FLASH_ERROR;
    }

    memset(&verify, 0, sizeof(verify));
    if ((Settings_ReadRecord(target_address, &verify) == 0U) ||
        (verify.sequence != sequence) ||
        (memcmp(&verify.data, data, sizeof(*data)) != 0))
    {
        return SETTINGS_RESULT_VERIFY_ERROR;
    }

    return SETTINGS_RESULT_OK;
}
