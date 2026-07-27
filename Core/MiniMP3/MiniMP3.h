#ifndef MINI_MP3_H
#define MINI_MP3_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @file MiniMP3.h
 * @brief MP3-TF-16P / YX5200 串口模块纯 C 回调式驱动。
 *
 * @details
 * 设计目标：
 * 1. 只依赖调用方提供的发送、延时、Busy 读取回调，不直接依赖当前工程的 UART 外设文件。
 * 2. 使用结构体 + CREATE 宏完成静态初始化，不强制要求单独的 init 函数。
 * 3. 对外覆盖说明书与参考资料中的全部主要串口控制能力，并提供返回帧解析与状态缓存。
 *
 * 协议与资料约束：
 * - 模块默认串口波特率为 9600。
 * - 发送帧标准格式为：0x7E + payload + checksum + 0xEF。
 * - payload 的标准 6 字节格式为：VER、LEN、CMD、Feedback、DH、DL。
 * - payload 的标准版本字节固定为 0xFF，常规命令 LEN 固定为 0x06。
 * - 校验算法为“从 VER 到最后一个参数字节的逐字节累加和取二补数”。
 * - 资料说明模块支持“带校验”和“不带校验”的发送兼容，驱动默认启用校验。
 * - 模块上电后通常需要等待初始化返回帧，或等待约 1~1.5 秒后再发送控制命令。
 * - 切换播放设备后，资料要求等待约 200ms 再发送选曲类命令。
 * - Busy 引脚在多数资料中为“有音频输出低电平、无音频输出高电平”，因此本驱动默认建议配置为低有效。
 *
 * 文件命名规则摘要：
 * - 0x0F 指定文件夹曲目：文件夹默认命名为 "01"~"99"，单文件夹默认最多 255 首。
 * - 0x12 指定 MP3 文件夹曲目：固定目录名为 "MP3"，文件名前缀为四位数字。
 * - 0x13 插播广告：固定目录名为 "ADVERT"，文件名前缀为四位数字。
 * - 0x14 扩展文件夹曲目：参数高 4 位表示文件夹编号，低 12 位表示曲目前缀。
 *
 * 资料冲突说明：
 * - 0x09 选择播放设备在不同资料里存在冲突。
 *   本头文件的 typed API 采用官方 SDK / 例程口径：
 *   1=U 盘，2=TF 卡，3=PC，4=FLASH，5=SLEEP。
 *   如果你的模块固件遵循其它表格，请使用 MiniMP3_SetDeviceRaw()。
 * - 0x18 随机播放的参数在不同资料里分别出现过 0x0000 和 0x0002。
 *   本驱动的 MiniMP3_PlayRandom() 使用 0x0000。
 *   如果你的模块需要另一参数，请改用 MiniMP3_SendRawCommand()。
 */

#define MINI_MP3_START_BYTE                0x7EU
#define MINI_MP3_END_BYTE                  0xEFU
#define MINI_MP3_PROTOCOL_VERSION          0xFFU
#define MINI_MP3_STANDARD_PAYLOAD_LENGTH   0x06U
#define MINI_MP3_MAX_FRAME_SIZE            20U
#define MINI_MP3_TX_QUEUE_DEPTH             4U
#define MINI_MP3_COMBO_SEQUENCE_LENGTH     5U
#define MINI_MP3_DEVICE_SWITCH_DELAY_MS    200U
#define MINI_MP3_RESET_DELAY_MS            1500U

#define USE_HAL
#ifdef USE_HAL
#include "stm32f1xx_hal.h"

typedef struct
{
    UART_HandleTypeDef *huart;
    GPIO_TypeDef *tx_port;
    uint16_t tx_pin;
    GPIO_TypeDef *rx_port;
    uint16_t rx_pin;
    GPIO_TypeDef *busy_port;
    uint16_t busy_pin;
    uint8_t tx_frames[MINI_MP3_TX_QUEUE_DEPTH][MINI_MP3_MAX_FRAME_SIZE];
    uint16_t tx_lengths[MINI_MP3_TX_QUEUE_DEPTH];
    volatile uint8_t tx_head;
    volatile uint8_t tx_count;
    volatile uint8_t tx_active;
    uint32_t tx_error_count;
} Mp3Port_t;

#define MP3_PORT_CREATE(huart_, tx_port_, tx_pin_, rx_port_, rx_pin_, busy_port_, busy_pin_) \
    {                                                                                         \
        (huart_),                                                                             \
        (tx_port_),                                                                           \
        (uint16_t)(tx_pin_),                                                                  \
        (rx_port_),                                                                           \
        (uint16_t)(rx_pin_),                                                                  \
        (busy_port_),                                                                         \
        (uint16_t)(busy_pin_),                                                                \
        {{0U}},                                                                               \
        {0U},                                                                                 \
        0U,                                                                                   \
        0U,                                                                                   \
        0U,                                                                                   \
        0U,                                                                                   \
    }

#endif

/**
 * @brief 驱动公开的统一返回值。
 */
typedef enum
{
    MINI_MP3_RESULT_OK = 0,
    MINI_MP3_RESULT_MORE_DATA = 1,
    MINI_MP3_RESULT_INVALID_ARGUMENT = 2,
    MINI_MP3_RESULT_NOT_CONFIGURED = 3,
    MINI_MP3_RESULT_TRANSPORT_ERROR = 4,
    MINI_MP3_RESULT_FRAME_ERROR = 5,
    MINI_MP3_RESULT_CHECKSUM_ERROR = 6,
    MINI_MP3_RESULT_BUFFER_OVERFLOW = 7
} MiniMP3_Result_t;

/**
 * @brief 0x09 设备选择命令的 typed 设备值。
 *
 * @note 这里采用官方 SDK / 例程口径，不采用使用说明书里带 AUX 的冲突表格。
 */
typedef enum
{
    MINI_MP3_DEVICE_UNKNOWN = 0,
    MINI_MP3_DEVICE_UDISK = 1,
    MINI_MP3_DEVICE_TF_CARD = 2,
    MINI_MP3_DEVICE_PC = 3,
    MINI_MP3_DEVICE_FLASH = 4,
    MINI_MP3_DEVICE_SLEEP = 5
} MiniMP3_Device_t;

/**
 * @brief 模块上电初始化、设备插拔消息里使用的在线设备位图。
 */
enum
{
    MINI_MP3_ONLINE_DEVICE_NONE = 0x00U,
    MINI_MP3_ONLINE_DEVICE_UDISK = 0x01U,
    MINI_MP3_ONLINE_DEVICE_TF_CARD = 0x02U,
    MINI_MP3_ONLINE_DEVICE_PC = 0x04U,
    MINI_MP3_ONLINE_DEVICE_FLASH = 0x08U
};

/**
 * @brief EQ 模式。
 */
typedef enum
{
    MINI_MP3_EQ_NORMAL = 0,
    MINI_MP3_EQ_POP = 1,
    MINI_MP3_EQ_ROCK = 2,
    MINI_MP3_EQ_JAZZ = 3,
    MINI_MP3_EQ_CLASSIC = 4,
    MINI_MP3_EQ_BASS = 5
} MiniMP3_Eq_t;

/**
 * @brief 0x42 查询播放状态时的状态值。
 */
typedef enum
{
    MINI_MP3_PLAY_STATUS_STOPPED = 0x00,
    MINI_MP3_PLAY_STATUS_PLAYING = 0x01,
    MINI_MP3_PLAY_STATUS_PAUSED = 0x02,
    MINI_MP3_PLAY_STATUS_SLEEP = 0x08,
    MINI_MP3_PLAY_STATUS_UNKNOWN = 0xFF
} MiniMP3_PlayStatus_t;

/**
 * @brief 模块通过 0x40 返回的错误码。
 */
typedef enum
{
    MINI_MP3_ERROR_NONE = 0,
    MINI_MP3_ERROR_BUSY = 1,
    MINI_MP3_ERROR_SLEEP = 2,
    MINI_MP3_ERROR_RECEIVE_ERROR = 3,
    MINI_MP3_ERROR_CHECKSUM_ERROR = 4,
    MINI_MP3_ERROR_TRACK_OUT_OF_RANGE = 5,
    MINI_MP3_ERROR_TRACK_NOT_FOUND = 6,
    MINI_MP3_ERROR_ADVERT_ERROR = 7
} MiniMP3_ErrorCode_t;

/**
 * @brief Busy 引脚读取后的语义化状态。
 */
typedef enum
{
    MINI_MP3_BUSY_STATE_UNKNOWN = 0,
    MINI_MP3_BUSY_STATE_INACTIVE = 1,
    MINI_MP3_BUSY_STATE_ACTIVE = 2
} MiniMP3_BusyState_t;

/**
 * @brief 事件位图类型。
 */
typedef uint32_t MiniMP3_EventFlags_t;

enum
{
    MINI_MP3_EVENT_NONE = 0x00000000UL,
    MINI_MP3_EVENT_FRAME_RECEIVED = 0x00000001UL,
    MINI_MP3_EVENT_ACK = 0x00000002UL,
    MINI_MP3_EVENT_INIT = 0x00000004UL,
    MINI_MP3_EVENT_DEVICE_INSERTED = 0x00000008UL,
    MINI_MP3_EVENT_DEVICE_REMOVED = 0x00000010UL,
    MINI_MP3_EVENT_TRACK_FINISHED = 0x00000020UL,
    MINI_MP3_EVENT_ERROR = 0x00000040UL,
    MINI_MP3_EVENT_STATUS_UPDATED = 0x00000080UL,
    MINI_MP3_EVENT_VOLUME_UPDATED = 0x00000100UL,
    MINI_MP3_EVENT_EQ_UPDATED = 0x00000200UL,
    MINI_MP3_EVENT_PLAY_MODE_UPDATED = 0x00000400UL,
    MINI_MP3_EVENT_VERSION_UPDATED = 0x00000800UL,
    MINI_MP3_EVENT_DEVICE_FILE_COUNT_UPDATED = 0x00001000UL,
    MINI_MP3_EVENT_CURRENT_TRACK_UPDATED = 0x00002000UL,
    MINI_MP3_EVENT_FOLDER_TRACK_COUNT_UPDATED = 0x00004000UL,
    MINI_MP3_EVENT_FOLDER_COUNT_UPDATED = 0x00008000UL
};

/**
 * @brief 发送完整帧数据的回调。
 *
 * @param context 由调用方提供的私有上下文。
 * @param data    待发送的完整串口帧。
 * @param length  待发送字节数。
 * @return 成功时返回 MINI_MP3_RESULT_OK，否则返回 transport 类错误。
 */
typedef MiniMP3_Result_t (*MiniMP3_WriteBytesCallback_t)(void *context,
                                                         const uint8_t *data,
                                                         uint16_t length);

/**
 * @brief 延时回调。
 *
 * @note 纯发送/解析本身不依赖该回调，但切换设备与复位后会用它执行资料建议的等待时间。
 */
typedef void (*MiniMP3_DelayMsCallback_t)(void *context, uint32_t milliseconds);

/**
 * @brief 读取 Busy 引脚原始电平的回调。
 *
 * @param context 由调用方提供的私有上下文。
 * @param level   输出的 GPIO 原始电平，通常为 0 或 1。
 * @return 成功时返回 MINI_MP3_RESULT_OK，否则返回错误。
 */
typedef MiniMP3_Result_t (*MiniMP3_ReadBusyLevelCallback_t)(void *context, uint8_t *level);

/**
 * @brief 最近一次成功解析的模块返回帧快照。
 */
typedef struct
{
    uint8_t is_valid;
    uint8_t frame_length;
    uint8_t start_byte;
    uint8_t version;
    uint8_t payload_length;
    uint8_t command;
    uint8_t feedback;
    uint16_t parameter;
    uint16_t checksum;
    uint8_t end_byte;
    uint8_t raw_frame[MINI_MP3_MAX_FRAME_SIZE];
} MiniMP3_LastReply_t;

/**
 * @brief 驱动静态配置。
 */
typedef struct
{
    void *context;
    MiniMP3_WriteBytesCallback_t write_bytes;
    MiniMP3_DelayMsCallback_t delay_ms;
    MiniMP3_ReadBusyLevelCallback_t read_busy_level;
    uint8_t checksum_enabled;
    uint8_t busy_active_level;
} MiniMP3_Config_t;

/**
 * @brief 驱动运行时缓存。
 *
 * @note
 * 该结构体对外公开，调用方可以直接读取缓存状态，不需要额外 getter。
 */
typedef struct
{
    MiniMP3_LastReply_t last_reply;
    MiniMP3_PlayStatus_t play_status;
    MiniMP3_ErrorCode_t last_error;
    uint8_t online_devices_mask;
    uint8_t volume;
    uint8_t eq;
    uint8_t play_mode;
    MiniMP3_Device_t last_finished_device;
    uint8_t last_inserted_device_mask;
    uint8_t last_removed_device_mask;
    uint16_t software_version;
    uint16_t udisk_total_tracks;
    uint16_t tf_total_tracks;
    uint16_t flash_total_tracks;
    uint16_t udisk_current_track;
    uint16_t tf_current_track;
    uint16_t flash_current_track;
    uint16_t last_folder_track_count;
    uint16_t last_folder_count;
    MiniMP3_EventFlags_t events;
    uint8_t rx_buffer[MINI_MP3_MAX_FRAME_SIZE];
    uint8_t rx_index;
    uint8_t rx_expected_length;
} MiniMP3_Runtime_t;

/**
 * @brief 顶层驱动句柄。
 */
typedef struct
{
    MiniMP3_Config_t config;
    MiniMP3_Runtime_t runtime;
} MiniMP3_t;

#define MINI_MP3_CONFIG_CREATE(context_value, write_bytes_callback, delay_ms_callback, read_busy_level_callback, checksum_enabled_value, busy_active_level_value) \
    {                                                                                                                                                         \
        (context_value),                                                                                                                                       \
        (write_bytes_callback),                                                                                                                                \
        (delay_ms_callback),                                                                                                                                   \
        (read_busy_level_callback),                                                                                                                            \
        (checksum_enabled_value),                                                                                                                              \
        (busy_active_level_value)                                                                                                                              \
    }

#define MINI_MP3_LAST_REPLY_CREATE()         \
    {                                        \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        {0U}                                \
    }

#define MINI_MP3_RUNTIME_CREATE()            \
    {                                        \
        MINI_MP3_LAST_REPLY_CREATE(),        \
        MINI_MP3_PLAY_STATUS_UNKNOWN,        \
        MINI_MP3_ERROR_NONE,                 \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        MINI_MP3_DEVICE_UNKNOWN,             \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        0U,                                  \
        MINI_MP3_EVENT_NONE,                 \
        {0U},                                \
        0U,                                  \
        0U                                   \
    }

#define MINI_MP3_CREATE(context_value, write_bytes_callback, delay_ms_callback, read_busy_level_callback, checksum_enabled_value, busy_active_level_value) \
    {                                                                                                                                                       \
        MINI_MP3_CONFIG_CREATE((context_value),                                                                                                            \
                               (write_bytes_callback),                                                                                                      \
                               (delay_ms_callback),                                                                                                         \
                               (read_busy_level_callback),                                                                                                  \
                               (checksum_enabled_value),                                                                                                    \
                               (busy_active_level_value)),                                                                                                  \
        MINI_MP3_RUNTIME_CREATE()                                                                                                                           \
    }

/**
 * @brief 校验句柄配置是否满足最小可用条件。
 */
MiniMP3_Result_t MiniMP3_Validate(const MiniMP3_t *player);

/**
 * @brief 将运行时缓存重置为默认状态，不修改 config。
 */
void MiniMP3_ResetRuntime(MiniMP3_t *player);

/**
 * @brief 仅清空事件位图，不清空最后一次回复快照和各类缓存值。
 */
void MiniMP3_ClearEvents(MiniMP3_t *player);

/**
 * @brief 获取最近一次成功解析的返回帧快照。
 */
const MiniMP3_LastReply_t *MiniMP3_GetLastReply(const MiniMP3_t *player);

/**
 * @brief 读取 Busy 引脚的语义状态。
 *
 * @return
 * - MINI_MP3_BUSY_STATE_ACTIVE: Busy 有效。
 * - MINI_MP3_BUSY_STATE_INACTIVE: Busy 无效。
 * - MINI_MP3_BUSY_STATE_UNKNOWN: 未配置 Busy 回调或回调读取失败。
 */
MiniMP3_BusyState_t MiniMP3_GetBusyState(const MiniMP3_t *player);

/**
 * @brief 向解析器喂入单个接收字节。
 *
 * @return
 * - MINI_MP3_RESULT_MORE_DATA: 当前帧尚未接收完整。
 * - MINI_MP3_RESULT_OK: 成功解析出一帧合法返回数据。
 * - 其它错误：收到的帧已被丢弃，解析器已自动复位到等待下一帧起始位。
 */
MiniMP3_Result_t MiniMP3_ConsumeByte(MiniMP3_t *player, uint8_t byte_value);

/**
 * @brief 连续喂入多个接收字节。
 */
MiniMP3_Result_t MiniMP3_ConsumeBytes(MiniMP3_t *player, const uint8_t *data, uint16_t length);

/**
 * @brief 直接发送一整帧原始数据。
 *
 * @note 此接口不做协议字段检查，适合调用方已经自行构造好完整帧的场景。
 */
MiniMP3_Result_t MiniMP3_SendRawFrame(MiniMP3_t *player, const uint8_t *frame, uint16_t length);

/**
 * @brief 发送标准 6 字节 payload 的原始命令。
 *
 * @param command  模块命令字。
 * @param feedback 是否请求 ACK，0 表示不请求，1 表示请求。
 * @param parameter 16 位参数，高字节先发。
 */
MiniMP3_Result_t MiniMP3_SendRawCommand(MiniMP3_t *player,
                                        uint8_t command,
                                        uint8_t feedback,
                                        uint16_t parameter);

/**
 * @brief 发送“下一曲”命令。
 */
MiniMP3_Result_t MiniMP3_PlayNext(MiniMP3_t *player);

/**
 * @brief 发送“上一曲”命令。
 */
MiniMP3_Result_t MiniMP3_PlayPrev(MiniMP3_t *player);

/**
 * @brief 按物理顺序播放指定曲目。
 *
 * @param track_index 曲目序号，资料口径通常为 1~2999。
 */
MiniMP3_Result_t MiniMP3_PlayTrack(MiniMP3_t *player, uint16_t track_index);

/**
 * @brief 播放并循环指定的物理顺序曲目。
 *
 * @param track_index 曲目序号，资料口径通常为 1~2999。
 */
MiniMP3_Result_t MiniMP3_PlayTrackLoop(MiniMP3_t *player, uint16_t track_index);

/**
 * @brief 直接设置音量。
 *
 * @param volume_level 音量等级，范围为 0~30。
 */
MiniMP3_Result_t MiniMP3_SetVolume(MiniMP3_t *player, uint8_t volume_level);

/**
 * @brief 音量加一档。
 */
MiniMP3_Result_t MiniMP3_VolumeUp(MiniMP3_t *player);

/**
 * @brief 音量减一档。
 */
MiniMP3_Result_t MiniMP3_VolumeDown(MiniMP3_t *player);

/**
 * @brief 设置 EQ 模式。
 *
 * @param equalizer EQ 枚举值，见 MiniMP3_Eq_t。
 */
MiniMP3_Result_t MiniMP3_SetEq(MiniMP3_t *player, MiniMP3_Eq_t equalizer);

/**
 * @brief 使用 typed 设备枚举切换播放设备。
 *
 * @note 该接口内部会调用 delay 回调等待约 200ms，以符合资料要求。
 */
MiniMP3_Result_t MiniMP3_SetDevice(MiniMP3_t *player, MiniMP3_Device_t device);

/**
 * @brief 使用原始设备码切换播放设备。
 *
 * @param raw_device_code 原始 0x09 命令参数值。
 *
 * @note 当模块固件与本头文件的 typed 设备值口径不一致时，使用此接口。
 */
MiniMP3_Result_t MiniMP3_SetDeviceRaw(MiniMP3_t *player, uint8_t raw_device_code);

/**
 * @brief 让模块进入睡眠模式。
 */
MiniMP3_Result_t MiniMP3_EnterSleep(MiniMP3_t *player);

/**
 * @brief 复位模块。
 *
 * @note 该接口内部会调用 delay 回调等待资料建议的复位后稳定时间。
 */
MiniMP3_Result_t MiniMP3_ResetModule(MiniMP3_t *player);

/**
 * @brief 发送“继续播放”命令。
 */
MiniMP3_Result_t MiniMP3_Play(MiniMP3_t *player);

/**
 * @brief 发送“暂停播放”命令。
 */
MiniMP3_Result_t MiniMP3_Pause(MiniMP3_t *player);

/**
 * @brief 播放指定文件夹中的指定曲目。
 *
 * @param folder_index 文件夹编号，默认命名规则为 1~99 对应 "01"~"99"。
 * @param track_index 文件夹内曲目编号，默认命名/索引范围通常为 1~255。
 */
MiniMP3_Result_t MiniMP3_PlayFolderTrack(MiniMP3_t *player, uint8_t folder_index, uint8_t track_index);

/**
 * @brief 设置扩音功能和增益。
 *
 * @param enabled 非 0 表示开启扩音，0 表示关闭。
 * @param gain_level 增益等级，范围为 0~31。
 */
MiniMP3_Result_t MiniMP3_SetAmplifier(MiniMP3_t *player, uint8_t enabled, uint8_t gain_level);

/**
 * @brief 开启或关闭全部循环播放。
 *
 * @param enabled 非 0 表示开启全部循环，0 表示关闭。
 */
MiniMP3_Result_t MiniMP3_SetPlayAllLoop(MiniMP3_t *player, uint8_t enabled);

/**
 * @brief 播放 MP3 文件夹中的指定曲目。
 *
 * @param track_index MP3 文件夹中的四位前缀曲目号。
 */
MiniMP3_Result_t MiniMP3_PlayMp3Track(MiniMP3_t *player, uint16_t track_index);

/**
 * @brief 插播 ADVERT 文件夹中的指定广告曲目。
 *
 * @param track_index ADVERT 文件夹中的四位前缀曲目号。
 */
MiniMP3_Result_t MiniMP3_PlayAdvertTrack(MiniMP3_t *player, uint16_t track_index);

/**
 * @brief 停止当前插播广告并恢复背景音乐。
 */
MiniMP3_Result_t MiniMP3_StopAdvertAndResume(MiniMP3_t *player);

/**
 * @brief 停止当前全部播放任务。
 */
MiniMP3_Result_t MiniMP3_Stop(MiniMP3_t *player);

/**
 * @brief 使用扩展编码方式播放“单文件夹最多 4095 曲目”模式下的曲目。
 *
 * @param folder_index 文件夹编号，编码在参数高 4 位，范围为 1~15。
 * @param track_index 曲目前缀编号，编码在参数低 12 位，范围为 1~4095。
 */
MiniMP3_Result_t MiniMP3_PlayFolderTrack1000(MiniMP3_t *player,
                                             uint8_t folder_index,
                                             uint16_t track_index);

/**
 * @brief 指定某个文件夹内部循环播放。
 *
 * @param folder_index 文件夹编号，默认命名规则为 1~99 对应 "01"~"99"。
 */
MiniMP3_Result_t MiniMP3_SetFolderLoop(MiniMP3_t *player, uint8_t folder_index);

/**
 * @brief 随机播放当前设备中的语音文件。
 */
MiniMP3_Result_t MiniMP3_PlayRandom(MiniMP3_t *player);

/**
 * @brief 设置当前曲目单曲循环开关。
 *
 * @param enabled 非 0 表示开启单曲循环，0 表示关闭。
 */
MiniMP3_Result_t MiniMP3_SetCurrentTrackRepeat(MiniMP3_t *player, uint8_t enabled);

/**
 * @brief 设置 DAC 输出开关。
 *
 * @param enabled 非 0 表示开启 DAC，0 表示关闭 DAC 并进入高阻输出。
 */
MiniMP3_Result_t MiniMP3_SetDacEnabled(MiniMP3_t *player, uint8_t enabled);

/**
 * @brief 发送辅助说明书里的 0x21 五曲组合播放命令。
 *
 * @param sequence 长度固定为 5 的单字节曲目序列。
 */
MiniMP3_Result_t MiniMP3_PlayComboSequence5(MiniMP3_t *player,
                                            const uint8_t sequence[MINI_MP3_COMBO_SEQUENCE_LENGTH]);

/**
 * @brief 查询模块当前播放状态。
 */
MiniMP3_Result_t MiniMP3_QueryStatus(MiniMP3_t *player);

/**
 * @brief 查询模块当前音量。
 */
MiniMP3_Result_t MiniMP3_QueryVolume(MiniMP3_t *player);

/**
 * @brief 查询模块当前 EQ。
 */
MiniMP3_Result_t MiniMP3_QueryEq(MiniMP3_t *player);

/**
 * @brief 查询模块当前播放模式。
 *
 * @note 某些固件版本可能保留此功能，返回值是否有效取决于模块固件。
 */
MiniMP3_Result_t MiniMP3_QueryPlayMode(MiniMP3_t *player);

/**
 * @brief 查询模块软件版本。
 *
 * @note 某些固件版本可能保留此功能，返回值是否有效取决于模块固件。
 */
MiniMP3_Result_t MiniMP3_QueryVersion(MiniMP3_t *player);

/**
 * @brief 查询指定设备的总文件数。
 *
 * @param device 仅支持 U 盘、TF 卡、FLASH。
 */
MiniMP3_Result_t MiniMP3_QueryDeviceFileCount(MiniMP3_t *player, MiniMP3_Device_t device);

/**
 * @brief 查询指定设备当前正在播放的曲目号。
 *
 * @param device 仅支持 U 盘、TF 卡、FLASH。
 */
MiniMP3_Result_t MiniMP3_QueryCurrentTrack(MiniMP3_t *player, MiniMP3_Device_t device);

/**
 * @brief 查询某个文件夹中的曲目总数。
 *
 * @param folder_index 文件夹编号，默认命名规则为 1~99 对应 "01"~"99"。
 */
MiniMP3_Result_t MiniMP3_QueryFolderTrackCount(MiniMP3_t *player, uint8_t folder_index);

/**
 * @brief 查询当前设备根目录下的文件夹总数。
 */
MiniMP3_Result_t MiniMP3_QueryFolderCount(MiniMP3_t *player);

#ifdef USE_HAL

/**
 * @brief HAL 风格的默认发送回调声明。
 *
 * @note 该函数通常需要调用方配套提供包含 UART 句柄和 Busy 引脚的上下文结构。
 */
MiniMP3_Result_t Mp3_WriteBytes(void *context, const uint8_t *data, uint16_t length);

/**
 * @brief Advance the queued interrupt-driven UART sender after HAL completion.
 * Call from HAL_UART_TxCpltCallback(); unrelated UART handles are ignored.
 */
void Mp3_TxCplt(Mp3Port_t *port, UART_HandleTypeDef *huart);

/**
 * @brief Drop the failed frame and continue the queue after a HAL UART error.
 * Call from HAL_UART_ErrorCallback(); unrelated UART handles are ignored.
 */
void Mp3_TxError(Mp3Port_t *port, UART_HandleTypeDef *huart);

/**
 * @brief HAL 风格的默认毫秒延时回调声明。
 */
void Mp3_DelayMs(void *context, uint32_t milliseconds);

/**
 * @brief HAL 风格的默认 Busy 引脚读取回调声明。
 *
 * @param context 调用方提供的上下文，通常包含 Busy 引脚所在的 GPIO 端口和引脚号。
 * @param level 输出读取到的原始 GPIO 电平值。
 */
MiniMP3_Result_t Mp3_ReadBusy(void *context, uint8_t *level);

#endif

#ifdef __cplusplus
}
#endif

#endif
