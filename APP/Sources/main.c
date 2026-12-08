/*
 * S32K144 App（默认链接 Slot A @ 0x00010000）
 * 由 Bootloader Ymodem 升级；串口心跳证明 App 在跑
 */
#include "Cpu.h"
#include "uart.h"
#include "delay.h"
#include "boot_partition.h"

volatile int exit_code = 0;

int main(void)
{
	uint32_t cnt = 0u;
	int mcu_freq;
	uint32_t vtor;

#ifdef PEX_RTOS_INIT
	PEX_RTOS_INIT();
#endif

	CLOCK_SYS_Init(g_clockManConfigsArr, CLOCK_MANAGER_CONFIG_CNT,
				   g_clockManCallbacksArr, CLOCK_MANAGER_CALLBACK_CNT);
	CLOCK_SYS_UpdateConfiguration(0U, CLOCK_MANAGER_POLICY_AGREEMENT);

	mcu_freq = delay_init();
	PINS_DRV_Init(NUM_OF_CONFIGURED_PINS, g_pin_mux_InitConfigArr);
	LPUART_DRV_Init(INST_LPUART1, &lpuart1_State, &lpuart1_InitConfig0);

	vtor = S32_SCB->VTOR;
	u1_printf("\r\n==== S32K144 APP ====\r\n");
	u1_printf("MCU=%d MHz VTOR=0x%08lX\r\n", mcu_freq, (unsigned long)vtor);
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
		u1_printf("VTOR unexpected\r\n");
	}

	while (1)
	{
		cnt++;
		u1_printf("APP heartbeat %lu\r\n", (unsigned long)cnt);
		/* LED 翻转 */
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
