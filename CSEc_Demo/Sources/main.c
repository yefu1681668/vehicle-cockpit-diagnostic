/**
 * @file    main.c
 * @brief   CSEc_Demo 入口：时钟 / 引脚 / LPUART1，然后跑演示
 *
 * 串口：LPUART1，115200（与 README 一致）
 * 构建配置建议：Debug_RAM（见 README 的 J-Link 步骤）
 */
#include "Cpu.h"
#include "csec_demo.h"

#include <stdint.h>
#include <string.h>

/** 演示层打印回调：阻塞发完整字符串 */
static void UartWrite(const char *text)
{
    LPUART_DRV_SendDataPolling(INST_LPUART1, (const uint8_t *)text,
                               (uint32_t)strlen(text));
}

int main(void)
{
    /* 1. 时钟树 */
    CLOCK_SYS_Init(g_clockManConfigsArr, CLOCK_MANAGER_CONFIG_CNT,
                   g_clockManCallbacksArr, CLOCK_MANAGER_CALLBACK_CNT);
    CLOCK_SYS_UpdateConfiguration(0u, CLOCK_MANAGER_POLICY_AGREEMENT);

    /* 2. 引脚复用（含 LPUART1 PTC6/PTC7） */
    PINS_DRV_Init(NUM_OF_CONFIGURED_PINS, g_pin_mux_InitConfigArr);

    /* 3. 串口就绪后跑 CSEc 已知答案演示 */
    if (LPUART_DRV_Init(INST_LPUART1, &lpuart1_State, &lpuart1_InitConfig0)
        == STATUS_SUCCESS)
    {
        CsecDemo_Run(UartWrite);
    }

    /* 4. 演示结束后空转（可用调试器停住看寄存器/串口 log） */
    for (;;)
    {
    }
}
