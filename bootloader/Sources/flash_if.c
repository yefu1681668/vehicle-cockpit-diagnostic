#include "flash_if.h"
#include "flash.h"
#include <stddef.h>

static uint32_t s_target = APP_SLOT_A_BASE;

void FLASH_If_Init(void)
{
	Flash_Init();
	s_target = APP_SLOT_A_BASE;
}

void FLASH_If_SetTarget(uint32_t slot_base)
{
	s_target = slot_base;
}

uint32_t FLASH_If_GetTarget(void)
{
	return s_target;
}

status_t FLASH_If_Erase(uint32_t start_addr, uint32_t erase_len)
{
	uint32_t len;

	if ((start_addr != APP_SLOT_A_BASE) && (start_addr != APP_SLOT_B_BASE))
	{
		return STATUS_ERROR;
	}
	if (erase_len == 0u)
	{
		return STATUS_ERROR;
	}

	/* 扇区 4KB 向上对齐，且不超过槽大小 */
	len = (erase_len + (PFLASH_SECTOR_SIZE - 1u)) & ~(PFLASH_SECTOR_SIZE - 1u);
	if (len > APP_SLOT_SIZE)
	{
		len = APP_SLOT_SIZE;
	}
	return Flash_EraseSector(start_addr, len);
}

status_t FLASH_If_Write(uint32_t dest, const uint8_t *data, uint32_t length)
{
	uint8_t pad[8];
	uint32_t aligned;
	uint32_t rem;
	uint32_t i;

	if ((data == NULL) || (length == 0u))
	{
		return STATUS_ERROR;
	}
	if ((dest < s_target) || ((dest + length) > (s_target + APP_SLOT_SIZE)))
	{
		return STATUS_ERROR;
	}

	aligned = length & ~7u;
	if (aligned > 0u)
	{
		if (Flash_Write(dest, data, aligned) != STATUS_SUCCESS)
		{
			return STATUS_ERROR;
		}
	}

	rem = length - aligned;
	if (rem > 0u)
	{
		for (i = 0u; i < 8u; i++)
		{
			pad[i] = (i < rem) ? data[aligned + i] : 0xFFu;
		}
		if (Flash_Write(dest + aligned, pad, 8u) != STATUS_SUCCESS)
		{
			return STATUS_ERROR;
		}
	}
	return STATUS_SUCCESS;
}
