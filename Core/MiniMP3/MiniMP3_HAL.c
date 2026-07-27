#include "MiniMP3.h"

#include <string.h>

/** Start the frame at the queue head; caller must provide ISR exclusion. */
static HAL_StatusTypeDef Mp3_StartHead(Mp3Port_t *port)
{
    if ((port == NULL) || (port->huart == NULL) ||
        (port->tx_count == 0U) ||
        (port->tx_head >= MINI_MP3_TX_QUEUE_DEPTH))
    {
        return HAL_ERROR;
    }

    port->tx_active = 1U;
    if (HAL_UART_Transmit_IT(port->huart,
                             port->tx_frames[port->tx_head],
                             port->tx_lengths[port->tx_head]) != HAL_OK)
    {
        port->tx_active = 0U;
        port->tx_error_count++;
        return HAL_ERROR;
    }

    return HAL_OK;
}

/** Remove the current frame and start the next queued frame, if any. */
static void Mp3_CompleteHead(Mp3Port_t *port)
{
    if (port->tx_count != 0U)
    {
        port->tx_head = (uint8_t)((port->tx_head + 1U) % MINI_MP3_TX_QUEUE_DEPTH);
        port->tx_count--;
    }
    port->tx_active = 0U;
    while ((port->tx_count != 0U) && (Mp3_StartHead(port) != HAL_OK))
    {
        /* A failed restart is dropped so one bad frame cannot wedge the queue. */
        port->tx_head = (uint8_t)((port->tx_head + 1U) % MINI_MP3_TX_QUEUE_DEPTH);
        port->tx_count--;
    }
}

MiniMP3_Result_t Mp3_WriteBytes(void *context, const uint8_t *data, uint16_t length)
{
    Mp3Port_t *port = (Mp3Port_t *)context;
    uint32_t primask = 0U;
    uint8_t slot = 0U;

    if ((port == NULL) || (port->huart == NULL) || (data == NULL) ||
        (length == 0U) || (length > MINI_MP3_MAX_FRAME_SIZE))
    {
        return MINI_MP3_RESULT_INVALID_ARGUMENT;
    }

    primask = __get_PRIMASK();
    __disable_irq();
    if (port->tx_count >= MINI_MP3_TX_QUEUE_DEPTH)
    {
        if (primask == 0U)
        {
            __enable_irq();
        }
        return MINI_MP3_RESULT_BUFFER_OVERFLOW;
    }

    slot = (uint8_t)((port->tx_head + port->tx_count) % MINI_MP3_TX_QUEUE_DEPTH);
    memcpy(port->tx_frames[slot], data, length);
    port->tx_lengths[slot] = length;
    port->tx_count++;

    if ((port->tx_active == 0U) && (Mp3_StartHead(port) != HAL_OK))
    {
        port->tx_count--;
        if (primask == 0U)
        {
            __enable_irq();
        }
        return MINI_MP3_RESULT_TRANSPORT_ERROR;
    }
    if (primask == 0U)
    {
        __enable_irq();
    }
    return MINI_MP3_RESULT_OK;
}

void Mp3_TxCplt(Mp3Port_t *port, UART_HandleTypeDef *huart)
{
    if ((port != NULL) && (huart == port->huart) && (port->tx_active != 0U))
    {
        Mp3_CompleteHead(port);
    }
}

void Mp3_TxError(Mp3Port_t *port, UART_HandleTypeDef *huart)
{
    if ((port != NULL) && (huart == port->huart) && (port->tx_active != 0U))
    {
        port->tx_error_count++;
        Mp3_CompleteHead(port);
    }
}

void Mp3_DelayMs(void *context, uint32_t milliseconds)
{
    (void)context;
    HAL_Delay(milliseconds);
}

MiniMP3_Result_t Mp3_ReadBusy(void *context, uint8_t *level)
{
    Mp3Port_t *port = (Mp3Port_t *)context;
    *level = (uint8_t)HAL_GPIO_ReadPin(port->busy_port, port->busy_pin);
    return MINI_MP3_RESULT_OK;
}
