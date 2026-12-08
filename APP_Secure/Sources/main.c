/**
 * @file    main.c
 * @brief   Secure App 入口（默认链接 Slot A @ 0x00010000）
 *
 * 由 bootloader_Secure 经 Ymodem 升级；镜像需带 CMAC footer 才能被 Boot 接受。
 * 本文件只做运行指示：打印所在槽 + 心跳，证明已从 Boot 安全跳入。
 */
#include "Cpu.h"
#include "uart.h"
#include "delay.h"
#include "boot_partition.h"

extern const uint32_t __VECTOR_TABLE[];

volatile int exit_code = 0;

int main(void)
{
	uint32_t cnt = 0u;
	int mcu_freq;
	uint32_t vtor;

#ifdef PEX_RTOS_INIT
	PEX_RTOS_INIT();
#endif

	/* 1. 时钟 / 引脚 / 串口（与 Boot 同口 115200） */
	CLOCK_SYS_Init(g_clockManConfigsArr, CLOCK_MANAGER_CONFIG_CNT,
				   g_clockManCallbacksArr, CLOCK_MANAGER_CALLBACK_CNT);
	CLOCK_SYS_UpdateConfiguration(0U, CLOCK_MANAGER_POLICY_AGREEMENT);

	mcu_freq = delay_init();
	PINS_DRV_Init(NUM_OF_CONFIGURED_PINS, g_pin_mux_InitConfigArr);
	LPUART_DRV_Init(INST_LPUART1, &lpuart1_State, &lpuart1_InitConfig0);

	/* 2. 用向量表链接地址判断当前跑在 A 还是 B */
	vtor = (uint32_t)(uintptr_t)__VECTOR_TABLE;
	u1_printf("\r\n==== S32K144 APP Secure ====\r\n");
	u1_printf("MCU=%d MHz image=0x%08lX\r\n", mcu_freq, (unsigned long)vtor);
	if (vtor == APP_SLOT_A_BASE)
	{
		u1_printf("running Slot A\r\n");
	}
	else if (vtor == APP_SLOT_B_BASE)
	{
		u1_printf("running Slot B\r\n");
	}
	else
	{
		u1_printf("image address unexpected\r\n");
	}

	/* 3. 心跳 + LED，证明 App 在跑 */
	while (1)
	{
		cnt++;
		u1_printf("APP Secure heartbeat %lu\r\n", (unsigned long)cnt);
		PINS_DRV_TogglePins(PTD, (1u << 15) | (1u << 16));
		delay_ms(500);
	}

#ifdef PEX_RTOS_START
	PEX_RTOS_START();
#endif
	for (;;)
	{
		if (exit_code != 0)
		{
			break;
		}
	}
	return exit_code;
}
