/**
 * @file    boot_uart.c
 * @brief   Boot 串口环形缓冲：中断收、主循环取，供菜单与 Ymodem
 */
#include "boot_uart.h"
#include "Cpu.h"
#include "osif.h"

#define BOOT_RX_BUFFER_SIZE 2048U
#define BOOT_RX_BUFFER_MASK (BOOT_RX_BUFFER_SIZE - 1U)

/* 写指针由 IRQ 维护，读指针由主循环维护 */
static uint8_t s_rx_buffer[BOOT_RX_BUFFER_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static volatile bool s_rx_restart;
static uint8_t s_rx_byte;

static void BootUart_RxCallback(void *state, uart_event_t event, void *context)
{
    (void)state;
    (void)context;

    if (event == UART_EVENT_RX_FULL)
    {
        uint16_t head = s_rx_head;
        uint16_t next = (uint16_t)((head + 1U) & BOOT_RX_BUFFER_MASK);

        if (next != s_rx_tail)
        {
            s_rx_buffer[head] = s_rx_byte;
            s_rx_head = next;
        }

        /* Refill inside RX_FULL so the SDK leaves the receiver enabled. */
        LPUART_DRV_SetRxBuffer(INST_LPUART1, &s_rx_byte, 1U);
    }
    else if (event == UART_EVENT_ERROR)
    {
        s_rx_restart = true;
    }
}

status_t BootUart_StartRx(void)
{
    OSIF_TimeDelay(0U);
    LPUART_DRV_InstallRxCallback(INST_LPUART1, BootUart_RxCallback, NULL);
    return LPUART_DRV_ReceiveData(INST_LPUART1, &s_rx_byte, 1U);
}

status_t BootUart_GetByte(uint8_t *out, uint32_t timeout_ms)
{
    uint32_t start = OSIF_GetMilliseconds();

    if (out == NULL)
    {
        return STATUS_ERROR;
    }

    do
    {
        uint16_t tail = s_rx_tail;

        if (s_rx_restart)
        {
            s_rx_restart = false;
            s_rx_tail = s_rx_head;
            if (LPUART_DRV_ReceiveData(INST_LPUART1, &s_rx_byte, 1U) != STATUS_SUCCESS)
            {
                s_rx_restart = true;
            }
            return STATUS_ERROR;
        }
        if (tail != s_rx_head)
        {
            *out = s_rx_buffer[tail];
            s_rx_tail = (uint16_t)((tail + 1U) & BOOT_RX_BUFFER_MASK);
            return STATUS_SUCCESS;
        }
    } while ((uint32_t)(OSIF_GetMilliseconds() - start) < timeout_ms);

    return STATUS_TIMEOUT;
}

status_t BootUart_PutByte(uint8_t b)
{
    uint32_t left = 0u;
    status_t status = LPUART_DRV_SendData(INST_LPUART1, &b, 1u);

    if (status != STATUS_SUCCESS)
    {
        return status;
    }

    do
    {
        status = LPUART_DRV_GetTransmitStatus(INST_LPUART1, &left);
    } while (status == STATUS_BUSY);

    return status;
}

void BootUart_FlushRx(void)
{
    uint8_t b;
    while (BootUart_GetByte(&b, 2U) == STATUS_SUCCESS)
    {
    }
}
