#ifndef UART_PORT_H
#define UART_PORT_H

#include "stm32f1xx_hal.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    UART_TX_INT = 0,
    UART_TX_DMA = 1,
} UartPortTxMode_t;

typedef enum
{
    UART_RX_INT = 0,
    UART_RX_DMA_NORMAL = 1,
    UART_RX_DMA_CIRCULAR = 2,
} UartPortRxMode_t;

typedef enum
{
    UART_RX_EVENT_NONE = 0,
    UART_RX_EVENT_TC = 1,
    UART_RX_EVENT_HT = 2,
    UART_RX_EVENT_IDLE = 3,
} UartPortRxEventType_t;

typedef struct
{
    UART_HandleTypeDef *huart;
    UartPortTxMode_t tx_mode;
    UartPortRxMode_t rx_mode;
    uint8_t *rx_buffer;
    uint16_t rx_buffer_size;
} UartPortConfig_t;

typedef struct
{
    uint8_t *data_1;
    uint16_t size_1;
    uint8_t *data_2;
    uint16_t size_2;
    uint16_t total_size;
} UartPortRxSpan_t;

typedef struct
{
    uint8_t tx_busy;
    uint8_t tx_complete;
    uint8_t rx_started;
    uint8_t rx_event_pending;
    uint8_t error_pending;

    UartPortRxEventType_t rx_event_type;
    UartPortRxSpan_t rx_span;

    uint32_t error_code;
    uint16_t rx_last_pos;
} UartPortState_t;


#define UART_PORT_CREATE(huart_ptr, tx_mode_value, rx_mode_value, rx_buffer_ptr, rx_buffer_len) \
        {                                                                                       \
            {                                                                                   \
                huart_ptr,                                                                      \
                tx_mode_value,                                                                  \
                rx_mode_value,                                                                  \
                rx_buffer_ptr,                                                                  \
                rx_buffer_len,                                                                  \
            },                                                                                  \
            {0},                                                                                \
        }


typedef struct
{
    UartPortConfig_t config;
    UartPortState_t state;
} UartPort_t;

/**
 * @brief 初始化串口模块对象。
 *
 * @param port 串口模块对象指针。
 * @retval HAL_OK 初始化成功。
 * @retval HAL_ERROR 对象为空，或配置不合法。
 *
 * @note
 * - 只做对象状态清零和配置合法性检查。
 * - 不会自动启动接收，也不会自动发起发送。
 * - 这里应当把 rx_event_type 复位为 UART_RX_EVENT_NONE。
 */
HAL_StatusTypeDef UartPort_Init(UartPort_t *port);

/**
 * @brief 启动接收。
 *
 * @param port 串口模块对象指针。
 * @retval HAL_OK 启动成功。
 * @retval HAL_ERROR 参数非法，或底层 HAL 启动失败。
 * @retval HAL_BUSY 当前已处于接收中。
 *
 * @note
 * - 当 rx_mode == UART_RX_INT 时，内部应走中断接收接口。
 * - 当 rx_mode == UART_RX_DMA_NORMAL 时，内部应走普通 DMA 接收接口。
 * - 当 rx_mode == UART_RX_DMA_CIRCULAR 时，内部应走环形 DMA 接收接口。
 * - 本模块不直接实现 HAL 回调；接收事件仍由用户在自己的 HAL 回调里转发进来。
 */
HAL_StatusTypeDef UartPort_StartReceive(UartPort_t *port);

/**
 * @brief 停止接收。
 *
 * @param port 串口模块对象指针。
 * @retval HAL_OK 停止成功。
 * @retval HAL_ERROR 参数非法，或底层 HAL 停止失败。
 *
 * @note
 * - 停止后，state.rx_started 应清零。
 * - 停止后不会自动重启接收。
 * - 对于 DMA 环形模式，这里也应结束当前持续接收状态。
 */
HAL_StatusTypeDef UartPort_StopReceive(UartPort_t *port);

/**
 * @brief 发起一次发送。
 *
 * @param port 串口模块对象指针。
 * @param data 待发送数据首地址。
 * @param length 待发送长度，单位字节。
 * @retval HAL_OK 发送已成功启动。
 * @retval HAL_ERROR 参数非法，或底层 HAL 启动失败。
 * @retval HAL_BUSY 当前已有发送尚未完成。
 *
 * @note
 * - 当 tx_mode == UART_TX_INT 时，内部应走 HAL_UART_Transmit_IT。
 * - 当 tx_mode == UART_TX_DMA 时，内部应走 HAL_UART_Transmit_DMA。
 * - 发送完成前，调用者必须保证 data 指向的缓冲区保持有效。
 */
HAL_StatusTypeDef UartPort_Transmit(UartPort_t *port, const uint8_t *data, uint16_t length);

/**
 * @brief Abort an active IT/DMA transmission and clear its completion state.
 *
 * @note Transmission remains stopped until UartPort_Transmit() is called again.
 */
HAL_StatusTypeDef UartPort_StopTransmit(UartPort_t *port);

/**
 * @brief 清除发送完成标志。
 *
 * @param port 串口模块对象指针。
 *
 * @note
 * - 只清除 state.tx_complete。
 * - 不应影响 state.tx_busy。
 */
void UartPort_ClearTxComplete(UartPort_t *port);

/**
 * @brief 清除接收事件标志和本次接收片段信息。
 *
 * @param port 串口模块对象指针。
 *
 * @note
 * - 应清除 state.rx_event_pending。
 * - 应清除 state.rx_span。
 * - 应把 state.rx_event_type 复位为 UART_RX_EVENT_NONE。
 * - 不应修改 state.rx_last_pos。
 */
void UartPort_ClearRxEvent(UartPort_t *port);

/**
 * @brief 清除错误标志和错误码。
 *
 * @param port 串口模块对象指针。
 *
 * @note
 * - 应清除 state.error_pending。
 * - 应清除 state.error_code。
 */
void UartPort_ClearError(UartPort_t *port);

/**
 * @brief 获取当前状态只读指针。
 *
 * @param port 串口模块对象指针。
 * @return 状态结构体只读指针；若 port 为空则返回 NULL。
 */
const UartPortState_t *UartPort_GetState(const UartPort_t *port);

/**
 * @brief 通知模块“发送完成”事件。
 *
 * @param port 串口模块对象指针。
 * @param huart HAL 串口句柄。
 *
 * @note
 * - 用户应在自己的 HAL_UART_TxCpltCallback() 中调用本函数。
 * - 只有当 huart 与 port->config.huart 匹配时才处理。
 * - 应在这里清除 state.tx_busy，并置位 state.tx_complete。
 */
void UartPort_NotifyTxCplt(UartPort_t *port, UART_HandleTypeDef *huart);

/**
 * @brief 通知模块“接收事件”。
 *
 * @param port 串口模块对象指针。
 * @param huart HAL 串口句柄。
 * @param size HAL 回调给出的接收位置或本次有效长度。
 *
 * @note
 * - 用户应在自己的 HAL_UARTEx_RxEventCallback() 中调用本函数。
 * - 对于 UART_RX_INT 和 UART_RX_DMA_NORMAL，size 可直接看作本次有效接收长度。
 * - 对于 UART_RX_DMA_CIRCULAR，size 应视为当前 DMA 写位置，模块内部再结合
 *   state.rx_last_pos 计算出本次新增数据，并整理到 state.rx_span。
 * - 本函数应负责更新 state.rx_event_type、state.rx_span、state.rx_event_pending。
 */
void UartPort_NotifyRxEvent(UartPort_t *port, UART_HandleTypeDef *huart, uint16_t size);

/**
 * @brief 通知模块“串口错误”事件。
 *
 * @param port 串口模块对象指针。
 * @param huart HAL 串口句柄。
 *
 * @note
 * - 用户应在自己的 HAL_UART_ErrorCallback() 中调用本函数。
 * - 只有当 huart 与 port->config.huart 匹配时才处理。
 * - 本函数应记录 HAL_UART_GetError(huart) 到 state.error_code，
 *   并置位 state.error_pending。
 */
void UartPort_NotifyError(UartPort_t *port, UART_HandleTypeDef *huart);

#ifdef __cplusplus
}
#endif

#endif
