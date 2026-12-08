/**
 * @file    boot_jump.c
 * @brief   设置 VTOR 并跳转到 App
 */
#include "boot_jump.h"
#include "boot_partition.h"
#include "Cpu.h"
#include "interrupt_manager.h"

status_t BootJump_IsImageValid(uint32_t app_base)
{
	uint32_t sp;
	uint32_t reset;

	if ((app_base < APP_SLOT_A_BASE) || (app_base >= PFLASH_END))
	{
		return STATUS_ERROR;
	}

	sp = *(volatile uint32_t *)app_base;
	reset = *(volatile uint32_t *)(app_base + 4u);

	/* SP 应落在 SRAM；Reset 应落在对应 App 槽内且为 Thumb */
	if ((sp < 0x1FFF8000u) || (sp > 0x20007000u))
	{
		return STATUS_ERROR;
	}
	if ((reset & 1u) == 0u)
	{
		return STATUS_ERROR;
	}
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

	INT_SYS_DisableIRQGlobal();

	/* 关外设中断，避免 Boot 的 IRQ 跑到 App 向量 */
	INT_SYS_DisableIRQ(LPUART1_RxTx_IRQn);

	S32_SCB->VTOR = app_base;
	__asm volatile("msr msp, %0" : : "r"(sp) : );
	app_entry();

	return STATUS_ERROR; /* 不会返回 */
}
