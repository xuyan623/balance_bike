#include "UartPort.h"

#include <string.h>

/**
 * @file UartPort.c
 * @brief UART interrupt/DMA transport state management.
 *
 * HAL callbacks remain owned by the application. The application forwards
 * completion, receive, and error events through the Notify functions below.
 */

static HAL_StatusTypeDef UartPort_Validate(const UartPort_t *port)
{
    if ((port == NULL) || (port->config.huart == NULL))
    {
        return HAL_ERROR;
    }

    if ((port->config.tx_mode != UART_TX_INT) &&
        (port->config.tx_mode != UART_TX_DMA))
    {
        return HAL_ERROR;
    }

    if ((port->config.rx_mode != UART_RX_INT) &&
        (port->config.rx_mode != UART_RX_DMA_NORMAL) &&
        (port->config.rx_mode != UART_RX_DMA_CIRCULAR))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

static void UartPort_ResetRxSpan(UartPortRxSpan_t *span)
{
    if (span != NULL)
    {
        memset(span, 0, sizeof(*span));
    }
}

static UartPortRxEventType_t UartPort_GetRxEventType(const UartPort_t *port)
{
    HAL_UART_RxEventTypeTypeDef hal_event = HAL_UART_RXEVENT_TC;

    if ((port == NULL) || (port->config.rx_mode == UART_RX_INT))
    {
        return UART_RX_EVENT_TC;
    }

    hal_event = HAL_UARTEx_GetRxEventType(port->config.huart);
    if (hal_event == HAL_UART_RXEVENT_HT)
    {
        return UART_RX_EVENT_HT;
    }
    if (hal_event == HAL_UART_RXEVENT_IDLE)
    {
        return UART_RX_EVENT_IDLE;
    }

    return UART_RX_EVENT_TC;
}

HAL_StatusTypeDef UartPort_Init(UartPort_t *port)
{
    if (UartPort_Validate(port) != HAL_OK)
    {
        return HAL_ERROR;
    }

    memset(&port->state, 0, sizeof(port->state));
    port->state.rx_event_type = UART_RX_EVENT_NONE;
    return HAL_OK;
}

HAL_StatusTypeDef UartPort_StartReceive(UartPort_t *port)
{
    HAL_StatusTypeDef status = HAL_ERROR;

    if ((UartPort_Validate(port) != HAL_OK) ||
        (port->config.rx_buffer == NULL) ||
        (port->config.rx_buffer_size == 0U))
    {
        return HAL_ERROR;
    }
    if (port->state.rx_started != 0U)
    {
        return HAL_BUSY;
    }

    UartPort_ClearRxEvent(port);
    port->state.rx_last_pos = 0U;
    if (port->config.rx_mode == UART_RX_INT)
    {
        status = HAL_UART_Receive_IT(port->config.huart,
                                     port->config.rx_buffer,
                                     port->config.rx_buffer_size);
    }
    else
    {
        status = HAL_UARTEx_ReceiveToIdle_DMA(port->config.huart,
                                              port->config.rx_buffer,
                                              port->config.rx_buffer_size);
    }

    if (status == HAL_OK)
    {
        port->state.rx_started = 1U;
    }
    return status;
}

HAL_StatusTypeDef UartPort_StopReceive(UartPort_t *port)
{
    HAL_StatusTypeDef status = HAL_OK;

    if (UartPort_Validate(port) != HAL_OK)
    {
        return HAL_ERROR;
    }
    if (port->state.rx_started != 0U)
    {
        status = HAL_UART_AbortReceive(port->config.huart);
        if (status != HAL_OK)
        {
            return status;
        }
    }

    port->state.rx_started = 0U;
    port->state.rx_last_pos = 0U;
    UartPort_ClearRxEvent(port);
    return HAL_OK;
}

HAL_StatusTypeDef UartPort_Transmit(UartPort_t *port, const uint8_t *data, uint16_t length)
{
    HAL_StatusTypeDef status = HAL_ERROR;

    if ((UartPort_Validate(port) != HAL_OK) || (data == NULL) || (length == 0U))
    {
        return HAL_ERROR;
    }
    if (port->state.tx_busy != 0U)
    {
        return HAL_BUSY;
    }

    port->state.tx_busy = 1U;
    port->state.tx_complete = 0U;
    if (port->config.tx_mode == UART_TX_DMA)
    {
        status = HAL_UART_Transmit_DMA(port->config.huart, (uint8_t *)data, length);
    }
    else
    {
        status = HAL_UART_Transmit_IT(port->config.huart, (uint8_t *)data, length);
    }

    if (status != HAL_OK)
    {
        port->state.tx_busy = 0U;
    }
    return status;
}

HAL_StatusTypeDef UartPort_StopTransmit(UartPort_t *port)
{
    HAL_StatusTypeDef status = HAL_OK;

    if (UartPort_Validate(port) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (port->state.tx_busy != 0U)
    {
        /* Clear first so an abort callback cannot publish a false completion. */
        port->state.tx_busy = 0U;
        status = HAL_UART_AbortTransmit(port->config.huart);
    }
    port->state.tx_complete = 0U;
    return status;
}

void UartPort_ClearTxComplete(UartPort_t *port)
{
    if (port != NULL)
    {
        port->state.tx_complete = 0U;
    }
}

void UartPort_ClearRxEvent(UartPort_t *port)
{
    if (port != NULL)
    {
        port->state.rx_event_pending = 0U;
        port->state.rx_event_type = UART_RX_EVENT_NONE;
        UartPort_ResetRxSpan(&port->state.rx_span);
    }
}

void UartPort_ClearError(UartPort_t *port)
{
    if (port != NULL)
    {
        port->state.error_pending = 0U;
        port->state.error_code = HAL_UART_ERROR_NONE;
    }
}

const UartPortState_t *UartPort_GetState(const UartPort_t *port)
{
    return (port != NULL) ? &port->state : NULL;
}

void UartPort_NotifyTxCplt(UartPort_t *port, UART_HandleTypeDef *huart)
{
    if ((port != NULL) && (huart == port->config.huart))
    {
        port->state.tx_busy = 0U;
        port->state.tx_complete = 1U;
    }
}

void UartPort_NotifyRxEvent(UartPort_t *port, UART_HandleTypeDef *huart, uint16_t size)
{
    UartPortRxSpan_t *span = NULL;
    uint16_t last_pos = 0U;

    if ((port == NULL) || (huart != port->config.huart) ||
        (port->state.rx_started == 0U) ||
        (port->config.rx_buffer == NULL) ||
        (size > port->config.rx_buffer_size))
    {
        return;
    }

    span = &port->state.rx_span;
    last_pos = port->state.rx_last_pos;
    UartPort_ResetRxSpan(span);
    port->state.rx_event_type = UartPort_GetRxEventType(port);

    if (port->config.rx_mode == UART_RX_DMA_CIRCULAR)
    {
        /* A circular DMA event may expose one tail span and one wrapped head span. */
        if (size > last_pos)
        {
            span->data_1 = &port->config.rx_buffer[last_pos];
            span->size_1 = (uint16_t)(size - last_pos);
        }
        else if (size < last_pos)
        {
            span->data_1 = &port->config.rx_buffer[last_pos];
            span->size_1 = (uint16_t)(port->config.rx_buffer_size - last_pos);
            span->data_2 = port->config.rx_buffer;
            span->size_2 = size;
        }
        port->state.rx_last_pos = size;
    }
    else
    {
        span->data_1 = port->config.rx_buffer;
        span->size_1 = size;
        if (port->state.rx_event_type != UART_RX_EVENT_HT)
        {
            port->state.rx_started = 0U;
        }
    }

    span->total_size = (uint16_t)(span->size_1 + span->size_2);
    port->state.rx_event_pending = (span->total_size > 0U) ? 1U : 0U;
}

void UartPort_NotifyError(UartPort_t *port, UART_HandleTypeDef *huart)
{
    if ((port != NULL) && (huart == port->config.huart))
    {
        port->state.error_code = HAL_UART_GetError(huart);
        port->state.error_pending = 1U;
        port->state.tx_busy = 0U;
        port->state.rx_started = 0U;
    }
}
