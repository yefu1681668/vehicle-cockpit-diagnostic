/**
 * @file    boot_jump.c
 * @brief   校验 App 向量表并跳转（Secure 路径在跳转前已做 CMAC）
 */
#include "boot_jump.h"
#include "boot_partition.h"
#include "Cpu.h"
#include "interrupt_manager.h"

status_t BootJump_IsImageValid(uint32_t app_base)
{
	uint32_t sp;
	uint32_t reset;

	/* 1. 基址必须落在 App 槽范围 */
	if ((app_base < APP_SLOT_A_BASE) || (app_base >= PFLASH_END))
	{
		return STATUS_ERROR;
	}

	sp = *(volatile uint32_t *)app_base;
	reset = *(volatile uint32_t *)(app_base + 4u);

	/* 2. SP 落在 SRAM */
	if ((sp < 0x1FFF8000u) || (sp > 0x20007000u))
	{
		return STATUS_ERROR;
	}
	/* 3. Reset 必须是 Thumb */
	if ((reset & 1u) == 0u)
	{
		return STATUS_ERROR;
	}
	/* 4. Reset 落点在本槽内 */
	if ((reset < app_base) || (reset >= (app_base + APP_SLOT_SIZE)))
	{
		return STATUS_ERROR;
	}
	return STATUS_SUCCESS;
}

status_t BootJump_ToApp(uint32_t app_base)
{
	uint32_t sp;
	uint32_t reset;
	void (*app_entry)(void);

	if (BootJump_IsImageValid(app_base) != STATUS_SUCCESS)
	{
		return STATUS_ERROR;
	}

	sp = *(volatile uint32_t *)app_base;
	reset = *(volatile uint32_t *)(app_base + 4u);
	app_entry = (void (*)(void))reset;

	/* 1. 关总中断 */
	INT_SYS_DisableIRQGlobal();

	/* 2. 关 Boot 侧外设中断，避免 IRQ 跑到 App 向量 */
	INT_SYS_DisableIRQ(LPUART1_RxTx_IRQn);

	/* 3. 重定向向量表 */
	S32_SCB->VTOR = app_base;

	/* 4. 切换主栈 */
	__asm volatile("msr msp, %0" : : "r"(sp) : );

	/* 5. 进入 App Reset_Handler */
	app_entry();

	return STATUS_ERROR; /* 正常不会返回 */
}
