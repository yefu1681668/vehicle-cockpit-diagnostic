/*
 * P-Flash 擦写读封装
 */
#include "Cpu.h"
#include "Flash1.h"
#include "flash_driver.h"
#include "flash.h"

static flash_ssd_config_t s_flashSSDConfig;
static uint8_t s_flashInited = 0u;

status_t Flash_Init(void)
{
	status_t ret;

	ret = FLASH_DRV_Init(&Flash1_InitConfig0, &s_flashSSDConfig);
	if (ret == STATUS_SUCCESS)
	{
		s_flashInited = 1u;
	}
	return ret;
}

status_t Flash_EraseSector(uint32_t addr, uint32_t size)
{
	status_t ret;

	if (s_flashInited == 0u)
	{
		return STATUS_ERROR;
	}

	/* 擦写期间关总中断，避免取指/中断踩到正在操作的 Flash */
	INT_SYS_DisableIRQGlobal();
	ret = FLASH_DRV_EraseSector(&s_flashSSDConfig, addr, size);
	INT_SYS_EnableIRQGlobal();
	return ret;
}

status_t Flash_Write(uint32_t addr, const uint8_t *data, uint32_t size)
{
	status_t ret;

	if ((s_flashInited == 0u) || (data == NULL) || (size == 0u))
	{
		return STATUS_ERROR;
	}
	/* P-Flash 编程单位 8 字节，长度必须 8 对齐 */
	if ((size % FLASH_WRITE_UNIT_SIZE) != 0u)
	{
		return STATUS_ERROR;
	}

	INT_SYS_DisableIRQGlobal();
	ret = FLASH_DRV_Program(&s_flashSSDConfig, addr, size, data);
	INT_SYS_EnableIRQGlobal();
	return ret;
}

void Flash_Read(uint32_t addr, uint8_t *buf, uint32_t size)
{
	uint32_t i;

	if ((buf == NULL) || (size == 0u))
	{
		return;
	}

	/* P-Flash 映射在地址空间，直接按指针读 */
	for (i = 0u; i < size; i++)
	{
		buf[i] = *((volatile uint8_t *)(addr + i));
	}
}
