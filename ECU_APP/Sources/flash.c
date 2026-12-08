/*
 * 技术探索者所有
 * 为 Bootloader 镜像和 FlexNVM 启动记录提供共用的擦写与读取接口。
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

	/* 读取驱动配置与可用的 D-Flash 容量，供元数据存储检查。 */
	ret = FLASH_DRV_Init(&Flash1_InitConfig0, &s_flashSSDConfig);
	if (ret == STATUS_SUCCESS)
	{
		s_flashInited = 1u;
	}
	return ret;
}

bool Flash_HasDataSpace(uint32_t size)
{
	return (s_flashInited != 0u) && (s_flashSSDConfig.DFlashSize >= size);
}

status_t Flash_EraseSector(uint32_t addr, uint32_t size)
{
	status_t ret;

	if (s_flashInited == 0u)
	{
		return STATUS_ERROR;
	}

	/* 执行 Flash 擦除命令期间暂停全局中断，结束后重新开启。 */
	INT_SYS_DisableIRQGlobal();
	ret = FLASH_DRV_EraseSector(&s_flashSSDConfig, addr, size);
	INT_SYS_EnableIRQGlobal();
	return ret;
}

status_t Flash_Write(uint32_t addr, const uint8_t *data, uint32_t size)
{
	status_t ret;

	/* 调用方准备按 8 字节对齐的写入地址和缓冲区。这里检查操作长度。 */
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

	/* Flash 映射在地址空间，从指定地址逐字节读取。 */
	for (i = 0u; i < size; i++)
	{
		buf[i] = *((volatile uint8_t *)(addr + i));
	}
}
