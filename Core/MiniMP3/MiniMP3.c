#include "MiniMP3.h"

#include <string.h>

#define MINI_MP3_COMMAND_NEXT_TRACK             0x01U
#define MINI_MP3_COMMAND_PREV_TRACK             0x02U
#define MINI_MP3_COMMAND_PLAY_TRACK             0x03U
#define MINI_MP3_COMMAND_VOLUME_UP              0x04U
#define MINI_MP3_COMMAND_VOLUME_DOWN            0x05U
#define MINI_MP3_COMMAND_SET_VOLUME             0x06U
#define MINI_MP3_COMMAND_SET_EQ                 0x07U
#define MINI_MP3_COMMAND_LOOP_TRACK             0x08U
#define MINI_MP3_COMMAND_SET_DEVICE             0x09U
#define MINI_MP3_COMMAND_SLEEP                  0x0AU
#define MINI_MP3_COMMAND_RESET                  0x0CU
#define MINI_MP3_COMMAND_PLAY                   0x0DU
#define MINI_MP3_COMMAND_PAUSE                  0x0EU
#define MINI_MP3_COMMAND_PLAY_FOLDER_TRACK      0x0FU
#define MINI_MP3_COMMAND_SET_AMPLIFIER          0x10U
#define MINI_MP3_COMMAND_PLAY_ALL_LOOP          0x11U
#define MINI_MP3_COMMAND_PLAY_MP3_TRACK         0x12U
#define MINI_MP3_COMMAND_PLAY_ADVERT_TRACK      0x13U
#define MINI_MP3_COMMAND_PLAY_FOLDER_TRACK_1000 0x14U
#define MINI_MP3_COMMAND_STOP_ADVERT            0x15U
#define MINI_MP3_COMMAND_STOP                   0x16U
#define MINI_MP3_COMMAND_SET_FOLDER_LOOP        0x17U
#define MINI_MP3_COMMAND_RANDOM_PLAY            0x18U
#define MINI_MP3_COMMAND_SET_CURRENT_REPEAT     0x19U
#define MINI_MP3_COMMAND_SET_DAC                0x1AU
#define MINI_MP3_COMMAND_COMBO_SEQUENCE         0x21U

#define MINI_MP3_REPLY_DEVICE_INSERTED          0x3AU
#define MINI_MP3_REPLY_DEVICE_REMOVED           0x3BU
#define MINI_MP3_REPLY_UDISK_TRACK_FINISHED     0x3CU
#define MINI_MP3_REPLY_TF_TRACK_FINISHED        0x3DU
#define MINI_MP3_REPLY_FLASH_TRACK_FINISHED     0x3EU
#define MINI_MP3_REPLY_INIT                     0x3FU
#define MINI_MP3_REPLY_ERROR                    0x40U
#define MINI_MP3_REPLY_ACK                      0x41U
#define MINI_MP3_REPLY_STATUS                   0x42U
#define MINI_MP3_REPLY_VOLUME                   0x43U
#define MINI_MP3_REPLY_EQ                       0x44U
#define MINI_MP3_REPLY_PLAY_MODE                0x45U
#define MINI_MP3_REPLY_VERSION                  0x46U
#define MINI_MP3_REPLY_UDISK_TOTAL              0x47U
#define MINI_MP3_REPLY_TF_TOTAL                 0x48U
#define MINI_MP3_REPLY_FLASH_TOTAL              0x49U
#define MINI_MP3_REPLY_UDISK_CURRENT            0x4BU
#define MINI_MP3_REPLY_TF_CURRENT               0x4CU
#define MINI_MP3_REPLY_FLASH_CURRENT            0x4DU
#define MINI_MP3_REPLY_FOLDER_TRACK_COUNT       0x4EU
#define MINI_MP3_REPLY_FOLDER_COUNT             0x4FU

static const MiniMP3_Runtime_t mini_mp3_default_runtime = MINI_MP3_RUNTIME_CREATE();

static uint8_t MiniMP3_IsNonZero(uint8_t value)
{
    return (value != 0U) ? 1U : 0U;
}

static void MiniMP3_InternalDelay(const MiniMP3_t *player, uint32_t milliseconds)
{
    if ((player != NULL) && (player->config.delay_ms != NULL))
    {
        player->config.delay_ms(player->config.context, milliseconds);
    }
}

static void MiniMP3_ResetReceiveState(MiniMP3_t *player)
{
    if (player == NULL)
    {
        return;
    }

    player->runtime.rx_index = 0U;
    player->runtime.rx_expected_length = 0U;
    memset(player->runtime.rx_buffer, 0, sizeof(player->runtime.rx_buffer));
}

static uint16_t MiniMP3_ComputeChecksum(const uint8_t *payload, uint8_t payload_length)
{
    uint16_t checksum = 0U;
    uint8_t index = 0U;

    for (index = 0U; index < payload_length; ++index)
    {
        checksum = (uint16_t)(checksum + payload[index]);
    }

    return (uint16_t)(0U - checksum);
}

static MiniMP3_Result_t MiniMP3_WriteFrame(MiniMP3_t *player, const uint8_t *frame, uint16_t length)
{
    if ((player == NULL) || (frame == NULL) || (length == 0U))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    if (player->config.write_bytes == NULL)
    {
        return MINI_MP3_RESULT_NOT_CONFIGURED;
    }

    return player->config.write_bytes(player->config.context, frame, length);
}

static MiniMP3_Result_t MiniMP3_SendPayload(MiniMP3_t *player,
                                            const uint8_t *payload,
                                            uint8_t payload_length)
{
    uint8_t frame[MINI_MP3_MAX_FRAME_SIZE] = {0U};
    uint16_t frame_length = 0U;

    if ((player == NULL) || (payload == NULL) || (payload_length < 4U))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    if (MiniMP3_IsNonZero(player->config.checksum_enabled) != 0U)
    {
        uint16_t checksum = MiniMP3_ComputeChecksum(payload, payload_length);

        frame_length = (uint16_t)(payload_length + 4U);
        if (frame_length > MINI_MP3_MAX_FRAME_SIZE)
        {
            return MINI_MP3_RESULT_BUFFER_OVERFLOW;
        }

        frame[0] = MINI_MP3_START_BYTE;
        memcpy(&frame[1], payload, payload_length);
        frame[1U + payload_length] = (uint8_t)(checksum >> 8);
        frame[2U + payload_length] = (uint8_t)(checksum & 0xFFU);
        frame[3U + payload_length] = MINI_MP3_END_BYTE;
    }
    else
    {
        frame_length = (uint16_t)(payload_length + 2U);
        if (frame_length > MINI_MP3_MAX_FRAME_SIZE)
        {
            return MINI_MP3_RESULT_BUFFER_OVERFLOW;
        }

        frame[0] = MINI_MP3_START_BYTE;
        memcpy(&frame[1], payload, payload_length);
        frame[1U + payload_length] = MINI_MP3_END_BYTE;
    }

    return MiniMP3_WriteFrame(player, frame, frame_length);
}

static MiniMP3_Result_t MiniMP3_SendStandardCommand(MiniMP3_t *player,
                                                    uint8_t command,
                                                    uint8_t feedback,
                                                    uint16_t parameter)
{
    uint8_t payload[MINI_MP3_STANDARD_PAYLOAD_LENGTH] = {0U};

    payload[0] = MINI_MP3_PROTOCOL_VERSION;
    payload[1] = MINI_MP3_STANDARD_PAYLOAD_LENGTH;
    payload[2] = command;
    payload[3] = feedback;
    payload[4] = (uint8_t)(parameter >> 8);
    payload[5] = (uint8_t)(parameter & 0xFFU);

    return MiniMP3_SendPayload(player, payload, MINI_MP3_STANDARD_PAYLOAD_LENGTH);
}

static void MiniMP3_RecordLastReply(MiniMP3_t *player, const uint8_t *frame, uint8_t frame_length)
{
    uint16_t checksum = 0U;

    if ((player == NULL) || (frame == NULL) || (frame_length < 10U))
    {
        return;
    }

    checksum = (uint16_t)(((uint16_t)frame[7] << 8) | frame[8]);

    player->runtime.last_reply.is_valid = 1U;
    player->runtime.last_reply.frame_length = frame_length;
    player->runtime.last_reply.start_byte = frame[0];
    player->runtime.last_reply.version = frame[1];
    player->runtime.last_reply.payload_length = frame[2];
    player->runtime.last_reply.command = frame[3];
    player->runtime.last_reply.feedback = frame[4];
    player->runtime.last_reply.parameter = (uint16_t)(((uint16_t)frame[5] << 8) | frame[6]);
    player->runtime.last_reply.checksum = checksum;
    player->runtime.last_reply.end_byte = frame[frame_length - 1U];
    memset(player->runtime.last_reply.raw_frame, 0, sizeof(player->runtime.last_reply.raw_frame));
    memcpy(player->runtime.last_reply.raw_frame, frame, frame_length);
}

static void MiniMP3_ApplyReply(MiniMP3_t *player)
{
    uint8_t command = 0U;
    uint16_t parameter = 0U;
    uint8_t parameter_low = 0U;

    if (player == NULL)
    {
        return;
    }

    command = player->runtime.last_reply.command;
    parameter = player->runtime.last_reply.parameter;
    parameter_low = (uint8_t)(parameter & 0x00FFU);

    player->runtime.events |= MINI_MP3_EVENT_FRAME_RECEIVED;

    switch (command)
    {
    case MINI_MP3_REPLY_DEVICE_INSERTED:
        player->runtime.last_inserted_device_mask = parameter_low;
        player->runtime.online_devices_mask =
            (uint8_t)(player->runtime.online_devices_mask | parameter_low);
        player->runtime.events |= MINI_MP3_EVENT_DEVICE_INSERTED;
        break;

    case MINI_MP3_REPLY_DEVICE_REMOVED:
        player->runtime.last_removed_device_mask = parameter_low;
        player->runtime.online_devices_mask =
            (uint8_t)(player->runtime.online_devices_mask & (uint8_t)(~parameter_low));
        player->runtime.events |= MINI_MP3_EVENT_DEVICE_REMOVED;
        break;

    case MINI_MP3_REPLY_UDISK_TRACK_FINISHED:
        player->runtime.udisk_current_track = parameter;
        player->runtime.last_finished_device = MINI_MP3_DEVICE_UDISK;
        player->runtime.play_status = MINI_MP3_PLAY_STATUS_STOPPED;
        player->runtime.events |= MINI_MP3_EVENT_TRACK_FINISHED;
        break;

    case MINI_MP3_REPLY_TF_TRACK_FINISHED:
        player->runtime.tf_current_track = parameter;
        player->runtime.last_finished_device = MINI_MP3_DEVICE_TF_CARD;
        player->runtime.play_status = MINI_MP3_PLAY_STATUS_STOPPED;
        player->runtime.events |= MINI_MP3_EVENT_TRACK_FINISHED;
        break;

    case MINI_MP3_REPLY_FLASH_TRACK_FINISHED:
        player->runtime.flash_current_track = parameter;
        player->runtime.last_finished_device = MINI_MP3_DEVICE_FLASH;
        player->runtime.play_status = MINI_MP3_PLAY_STATUS_STOPPED;
        player->runtime.events |= MINI_MP3_EVENT_TRACK_FINISHED;
        break;

    case MINI_MP3_REPLY_INIT:
        player->runtime.online_devices_mask = parameter_low;
        player->runtime.events |= MINI_MP3_EVENT_INIT;
        break;

    case MINI_MP3_REPLY_ERROR:
        player->runtime.last_error = (MiniMP3_ErrorCode_t)parameter_low;
        player->runtime.events |= MINI_MP3_EVENT_ERROR;
        break;

    case MINI_MP3_REPLY_ACK:
        player->runtime.events |= MINI_MP3_EVENT_ACK;
        break;

    case MINI_MP3_REPLY_STATUS:
        player->runtime.play_status = (MiniMP3_PlayStatus_t)parameter_low;
        player->runtime.events |= MINI_MP3_EVENT_STATUS_UPDATED;
        break;

    case MINI_MP3_REPLY_VOLUME:
        player->runtime.volume = parameter_low;
        player->runtime.events |= MINI_MP3_EVENT_VOLUME_UPDATED;
        break;

    case MINI_MP3_REPLY_EQ:
        player->runtime.eq = parameter_low;
        player->runtime.events |= MINI_MP3_EVENT_EQ_UPDATED;
        break;

    case MINI_MP3_REPLY_PLAY_MODE:
        player->runtime.play_mode = parameter_low;
        player->runtime.events |= MINI_MP3_EVENT_PLAY_MODE_UPDATED;
        break;

    case MINI_MP3_REPLY_VERSION:
        player->runtime.software_version = parameter;
        player->runtime.events |= MINI_MP3_EVENT_VERSION_UPDATED;
        break;

    case MINI_MP3_REPLY_UDISK_TOTAL:
        player->runtime.udisk_total_tracks = parameter;
        player->runtime.events |= MINI_MP3_EVENT_DEVICE_FILE_COUNT_UPDATED;
        break;

    case MINI_MP3_REPLY_TF_TOTAL:
        player->runtime.tf_total_tracks = parameter;
        player->runtime.events |= MINI_MP3_EVENT_DEVICE_FILE_COUNT_UPDATED;
        break;

    case MINI_MP3_REPLY_FLASH_TOTAL:
        player->runtime.flash_total_tracks = parameter;
        player->runtime.events |= MINI_MP3_EVENT_DEVICE_FILE_COUNT_UPDATED;
        break;

    case MINI_MP3_REPLY_UDISK_CURRENT:
        player->runtime.udisk_current_track = parameter;
        player->runtime.events |= MINI_MP3_EVENT_CURRENT_TRACK_UPDATED;
        break;

    case MINI_MP3_REPLY_TF_CURRENT:
        player->runtime.tf_current_track = parameter;
        player->runtime.events |= MINI_MP3_EVENT_CURRENT_TRACK_UPDATED;
        break;

    case MINI_MP3_REPLY_FLASH_CURRENT:
        player->runtime.flash_current_track = parameter;
        player->runtime.events |= MINI_MP3_EVENT_CURRENT_TRACK_UPDATED;
        break;

    case MINI_MP3_REPLY_FOLDER_TRACK_COUNT:
        player->runtime.last_folder_track_count = parameter;
        player->runtime.events |= MINI_MP3_EVENT_FOLDER_TRACK_COUNT_UPDATED;
        break;

    case MINI_MP3_REPLY_FOLDER_COUNT:
        player->runtime.last_folder_count = parameter;
        player->runtime.events |= MINI_MP3_EVENT_FOLDER_COUNT_UPDATED;
        break;

    default:
        break;
    }
}

static MiniMP3_Result_t MiniMP3_FinalizeFrame(MiniMP3_t *player)
{
    uint8_t frame_length = 0U;
    uint16_t checksum_sum = 0U;
    uint8_t index = 0U;

    if (player == NULL)
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    frame_length = player->runtime.rx_expected_length;
    if (frame_length < 10U)
    {
        return MINI_MP3_RESULT_FRAME_ERROR;
    }

    if (player->runtime.rx_buffer[0] != MINI_MP3_START_BYTE)
    {
        return MINI_MP3_RESULT_FRAME_ERROR;
    }

    if (player->runtime.rx_buffer[frame_length - 1U] != MINI_MP3_END_BYTE)
    {
        return MINI_MP3_RESULT_FRAME_ERROR;
    }

    if ((uint8_t)(player->runtime.rx_buffer[2] + 4U) != frame_length)
    {
        return MINI_MP3_RESULT_FRAME_ERROR;
    }

    for (index = 1U; index < (frame_length - 1U); ++index)
    {
        checksum_sum = (uint16_t)(checksum_sum + player->runtime.rx_buffer[index]);
    }

    if (checksum_sum != 0U)
    {
        return MINI_MP3_RESULT_CHECKSUM_ERROR;
    }

    MiniMP3_RecordLastReply(player, player->runtime.rx_buffer, frame_length);
    MiniMP3_ApplyReply(player);
    return MINI_MP3_RESULT_OK;
}

MiniMP3_Result_t MiniMP3_Validate(const MiniMP3_t *player)
{
    if (player == NULL)
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    if (player->config.write_bytes == NULL)
    {
        return MINI_MP3_RESULT_NOT_CONFIGURED;
    }

    return MINI_MP3_RESULT_OK;
}

void MiniMP3_ResetRuntime(MiniMP3_t *player)
{
    if (player == NULL)
    {
        return;
    }

    player->runtime = mini_mp3_default_runtime;
}

void MiniMP3_ClearEvents(MiniMP3_t *player)
{
    if (player == NULL)
    {
        return;
    }

    player->runtime.events = MINI_MP3_EVENT_NONE;
}

const MiniMP3_LastReply_t *MiniMP3_GetLastReply(const MiniMP3_t *player)
{
    if (player == NULL)
    {
        return NULL;
    }

    return &player->runtime.last_reply;
}

MiniMP3_BusyState_t MiniMP3_GetBusyState(const MiniMP3_t *player)
{
    uint8_t raw_level = 0U;

    if ((player == NULL) || (player->config.read_busy_level == NULL))
    {
        return MINI_MP3_BUSY_STATE_UNKNOWN;
    }

    if (player->config.read_busy_level(player->config.context, &raw_level) != MINI_MP3_RESULT_OK)
    {
        return MINI_MP3_BUSY_STATE_UNKNOWN;
    }

    if (raw_level == MiniMP3_IsNonZero(player->config.busy_active_level))
    {
        return MINI_MP3_BUSY_STATE_ACTIVE;
    }

    return MINI_MP3_BUSY_STATE_INACTIVE;
}

MiniMP3_Result_t MiniMP3_ConsumeByte(MiniMP3_t *player, uint8_t byte_value)
{
    MiniMP3_Result_t result = MINI_MP3_RESULT_MORE_DATA;

    if (player == NULL)
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    if (player->runtime.rx_index == 0U)
    {
        if (byte_value != MINI_MP3_START_BYTE)
        {
            return MINI_MP3_RESULT_MORE_DATA;
        }

        player->runtime.rx_buffer[0] = byte_value;
        player->runtime.rx_index = 1U;
        return MINI_MP3_RESULT_MORE_DATA;
    }

    if (player->runtime.rx_index >= MINI_MP3_MAX_FRAME_SIZE)
    {
        MiniMP3_ResetReceiveState(player);
        return MINI_MP3_RESULT_BUFFER_OVERFLOW;
    }

    player->runtime.rx_buffer[player->runtime.rx_index] = byte_value;
    player->runtime.rx_index++;

    if (player->runtime.rx_index == 3U)
    {
        uint8_t expected_length = (uint8_t)(player->runtime.rx_buffer[2] + 4U);

        if ((expected_length > MINI_MP3_MAX_FRAME_SIZE) || (expected_length < 10U))
        {
            MiniMP3_ResetReceiveState(player);
            return MINI_MP3_RESULT_BUFFER_OVERFLOW;
        }

        player->runtime.rx_expected_length = expected_length;
    }

    if ((player->runtime.rx_expected_length != 0U) &&
        (player->runtime.rx_index >= player->runtime.rx_expected_length))
    {
        result = MiniMP3_FinalizeFrame(player);
        MiniMP3_ResetReceiveState(player);
        return result;
    }

    return MINI_MP3_RESULT_MORE_DATA;
}

MiniMP3_Result_t MiniMP3_ConsumeBytes(MiniMP3_t *player, const uint8_t *data, uint16_t length)
{
    MiniMP3_Result_t result = MINI_MP3_RESULT_MORE_DATA;
    uint16_t index = 0U;

    if ((player == NULL) || ((data == NULL) && (length > 0U)))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    for (index = 0U; index < length; ++index)
    {
        MiniMP3_Result_t current = MiniMP3_ConsumeByte(player, data[index]);

        if (current != MINI_MP3_RESULT_MORE_DATA)
        {
            result = current;
        }
    }

    return result;
}

MiniMP3_Result_t MiniMP3_SendRawFrame(MiniMP3_t *player, const uint8_t *frame, uint16_t length)
{
    return MiniMP3_WriteFrame(player, frame, length);
}

MiniMP3_Result_t MiniMP3_SendRawCommand(MiniMP3_t *player,
                                        uint8_t command,
                                        uint8_t feedback,
                                        uint16_t parameter)
{
    MiniMP3_Result_t validation = MiniMP3_Validate(player);

    if (validation != MINI_MP3_RESULT_OK)
    {
        return validation;
    }

    return MiniMP3_SendStandardCommand(player, command, feedback, parameter);
}

MiniMP3_Result_t MiniMP3_PlayNext(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_NEXT_TRACK, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_PlayPrev(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_PREV_TRACK, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_PlayTrack(MiniMP3_t *player, uint16_t track_index)
{
    if ((track_index == 0U) || (track_index > 2999U))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_PLAY_TRACK, 0U, track_index);
}

MiniMP3_Result_t MiniMP3_PlayTrackLoop(MiniMP3_t *player, uint16_t track_index)
{
    if ((track_index == 0U) || (track_index > 2999U))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_LOOP_TRACK, 0U, track_index);
}

MiniMP3_Result_t MiniMP3_SetVolume(MiniMP3_t *player, uint8_t volume_level)
{
    if (volume_level > 30U)
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_SET_VOLUME, 0U, volume_level);
}

MiniMP3_Result_t MiniMP3_VolumeUp(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_VOLUME_UP, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_VolumeDown(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_VOLUME_DOWN, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_SetEq(MiniMP3_t *player, MiniMP3_Eq_t equalizer)
{
    if (equalizer > MINI_MP3_EQ_BASS)
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_SET_EQ, 0U, (uint16_t)equalizer);
}

MiniMP3_Result_t MiniMP3_SetDevice(MiniMP3_t *player, MiniMP3_Device_t device)
{
    switch (device)
    {
    case MINI_MP3_DEVICE_UDISK:
    case MINI_MP3_DEVICE_TF_CARD:
    case MINI_MP3_DEVICE_PC:
    case MINI_MP3_DEVICE_FLASH:
    case MINI_MP3_DEVICE_SLEEP:
        return MiniMP3_SetDeviceRaw(player, (uint8_t)device);

    default:
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }
}

MiniMP3_Result_t MiniMP3_SetDeviceRaw(MiniMP3_t *player, uint8_t raw_device_code)
{
    MiniMP3_Result_t result =
        MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_SET_DEVICE, 0U, raw_device_code);

    if (result == MINI_MP3_RESULT_OK)
    {
        MiniMP3_InternalDelay(player, MINI_MP3_DEVICE_SWITCH_DELAY_MS);
    }

    return result;
}

MiniMP3_Result_t MiniMP3_EnterSleep(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_SLEEP, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_ResetModule(MiniMP3_t *player)
{
    MiniMP3_Result_t result = MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_RESET, 0U, 0U);

    if (result == MINI_MP3_RESULT_OK)
    {
        MiniMP3_InternalDelay(player, MINI_MP3_RESET_DELAY_MS);
    }

    return result;
}

MiniMP3_Result_t MiniMP3_Play(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_PLAY, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_Pause(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_PAUSE, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_PlayFolderTrack(MiniMP3_t *player, uint8_t folder_index, uint8_t track_index)
{
    uint16_t parameter = 0U;

    if ((folder_index == 0U) || (folder_index > 99U) || (track_index == 0U))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    parameter = (uint16_t)(((uint16_t)folder_index << 8) | track_index);
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_PLAY_FOLDER_TRACK, 0U, parameter);
}

MiniMP3_Result_t MiniMP3_SetAmplifier(MiniMP3_t *player, uint8_t enabled, uint8_t gain_level)
{
    uint16_t parameter = 0U;

    if (gain_level > 31U)
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    parameter = (uint16_t)(((uint16_t)MiniMP3_IsNonZero(enabled) << 8) | gain_level);
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_SET_AMPLIFIER, 0U, parameter);
}

MiniMP3_Result_t MiniMP3_SetPlayAllLoop(MiniMP3_t *player, uint8_t enabled)
{
    return MiniMP3_SendRawCommand(player,
                                  MINI_MP3_COMMAND_PLAY_ALL_LOOP,
                                  0U,
                                  MiniMP3_IsNonZero(enabled));
}

MiniMP3_Result_t MiniMP3_PlayMp3Track(MiniMP3_t *player, uint16_t track_index)
{
    if (track_index == 0U)
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_PLAY_MP3_TRACK, 0U, track_index);
}

MiniMP3_Result_t MiniMP3_PlayAdvertTrack(MiniMP3_t *player, uint16_t track_index)
{
    if (track_index == 0U)
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_PLAY_ADVERT_TRACK, 0U, track_index);
}

MiniMP3_Result_t MiniMP3_StopAdvertAndResume(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_STOP_ADVERT, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_Stop(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_STOP, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_PlayFolderTrack1000(MiniMP3_t *player,
                                             uint8_t folder_index,
                                             uint16_t track_index)
{
    uint16_t parameter = 0U;

    if ((folder_index == 0U) || (folder_index > 15U) || (track_index == 0U) ||
        (track_index > 0x0FFFU))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    parameter = (uint16_t)(((uint16_t)(folder_index & 0x0FU) << 12) | (track_index & 0x0FFFU));
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_PLAY_FOLDER_TRACK_1000, 0U, parameter);
}

MiniMP3_Result_t MiniMP3_SetFolderLoop(MiniMP3_t *player, uint8_t folder_index)
{
    if ((folder_index == 0U) || (folder_index > 99U))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_SET_FOLDER_LOOP, 0U, folder_index);
}

MiniMP3_Result_t MiniMP3_PlayRandom(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_COMMAND_RANDOM_PLAY, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_SetCurrentTrackRepeat(MiniMP3_t *player, uint8_t enabled)
{
    return MiniMP3_SendRawCommand(player,
                                  MINI_MP3_COMMAND_SET_CURRENT_REPEAT,
                                  0U,
                                  (MiniMP3_IsNonZero(enabled) != 0U) ? 0U : 1U);
}

MiniMP3_Result_t MiniMP3_SetDacEnabled(MiniMP3_t *player, uint8_t enabled)
{
    return MiniMP3_SendRawCommand(player,
                                  MINI_MP3_COMMAND_SET_DAC,
                                  0U,
                                  (MiniMP3_IsNonZero(enabled) != 0U) ? 0U : 1U);
}

MiniMP3_Result_t MiniMP3_PlayComboSequence5(MiniMP3_t *player,
                                            const uint8_t sequence[MINI_MP3_COMBO_SEQUENCE_LENGTH])
{
    uint8_t payload[9] = {0U};

    if (sequence == NULL)
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    payload[0] = MINI_MP3_PROTOCOL_VERSION;
    payload[1] = 0x09U;
    payload[2] = MINI_MP3_COMMAND_COMBO_SEQUENCE;
    payload[3] = 0x00U;
    memcpy(&payload[4], sequence, MINI_MP3_COMBO_SEQUENCE_LENGTH);

    return MiniMP3_SendPayload(player, payload, (uint8_t)sizeof(payload));
}

MiniMP3_Result_t MiniMP3_QueryStatus(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_STATUS, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_QueryVolume(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_VOLUME, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_QueryEq(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_EQ, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_QueryPlayMode(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_PLAY_MODE, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_QueryVersion(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_VERSION, 0U, 0U);
}

MiniMP3_Result_t MiniMP3_QueryDeviceFileCount(MiniMP3_t *player, MiniMP3_Device_t device)
{
    switch (device)
    {
    case MINI_MP3_DEVICE_UDISK:
        return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_UDISK_TOTAL, 0U, 0U);
    case MINI_MP3_DEVICE_TF_CARD:
        return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_TF_TOTAL, 0U, 0U);
    case MINI_MP3_DEVICE_FLASH:
        return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_FLASH_TOTAL, 0U, 0U);
    default:
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }
}

MiniMP3_Result_t MiniMP3_QueryCurrentTrack(MiniMP3_t *player, MiniMP3_Device_t device)
{
    switch (device)
    {
    case MINI_MP3_DEVICE_UDISK:
        return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_UDISK_CURRENT, 0U, 0U);
    case MINI_MP3_DEVICE_TF_CARD:
        return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_TF_CURRENT, 0U, 0U);
    case MINI_MP3_DEVICE_FLASH:
        return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_FLASH_CURRENT, 0U, 0U);
    default:
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }
}

MiniMP3_Result_t MiniMP3_QueryFolderTrackCount(MiniMP3_t *player, uint8_t folder_index)
{
    if ((folder_index == 0U) || (folder_index > 99U))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_FOLDER_TRACK_COUNT, 0U, folder_index);
}

MiniMP3_Result_t MiniMP3_QueryFolderCount(MiniMP3_t *player)
{
    return MiniMP3_SendRawCommand(player, MINI_MP3_REPLY_FOLDER_COUNT, 0U, 0U);
}
