/**
 * @file    boot_meta.c
 * @brief   FlexNVM 双备份启动元数据 / Ymodem 断点
 */
#include "boot_meta.h"
#include "flash.h"
#include "uart.h"
#include <string.h>

static uint32_t Meta_Crc32(const uint8_t *data, uint32_t len)
{
	uint32_t crc = 0xFFFFFFFFu;
	uint32_t i;
	uint32_t b;

	for (i = 0u; i < len; i++)
	{
		crc ^= data[i];
		for (b = 0u; b < 8u; b++)
		{
			if ((crc & 1u) != 0u)
			{
				crc = (crc >> 1) ^ 0xEDB88320u;
			}
			else
			{
				crc >>= 1;
			}
		}
	}
	return ~crc;
}

static uint32_t Meta_CalcCrc(const boot_meta_t *meta)
{
	return Meta_Crc32((const uint8_t *)meta,
					  (uint32_t)(sizeof(boot_meta_t) - sizeof(uint32_t)));
}

static uint32_t Resume_CalcCrc(const boot_resume_t *resume)
{
	return Meta_Crc32((const uint8_t *)resume,
					  (uint32_t)(sizeof(boot_resume_t) - sizeof(uint32_t)));
}

static uint8_t Meta_IsValid(const boot_meta_t *meta)
{
	if (meta->magic != BOOT_META_MAGIC)
	{
		return 0u;
	}
	if (meta->crc32 != Meta_CalcCrc(meta))
	{
		return 0u;
	}
	if ((meta->active_slot != APP_SLOT_A_INDEX) &&
		(meta->active_slot != APP_SLOT_B_INDEX))
	{
		return 0u;
	}
	return 1u;
}

static status_t Flash_WriteStruct(uint32_t addr, const void *src, uint32_t size)
{
	uint8_t buf[128];
	uint32_t padded;
	uint32_t i;

	if ((src == NULL) || (size == 0u) || (size > sizeof(buf)))
	{
		return STATUS_ERROR;
	}

	padded = (size + 7u) & ~7u;
	memset(buf, 0xFFu, padded);
	memcpy(buf, src, size);

	if (Flash_EraseSector(addr, FLEXNVM_SECTOR_SIZE) != STATUS_SUCCESS)
	{
		return STATUS_ERROR;
	}
	return Flash_Write(addr, buf, padded);
}

void BootMeta_SetDefault(boot_meta_t *meta)
{
	if (meta == NULL)
	{
		return;
	}
	memset(meta, 0, sizeof(*meta));
	meta->magic = BOOT_META_MAGIC;
	meta->active_slot = APP_SLOT_A_INDEX;
	meta->a_valid = 1u;
	meta->b_valid = 0u;
	meta->a_version = 1u;
	meta->b_version = 0u;
	meta->seq = 1u;
	meta->crc32 = Meta_CalcCrc(meta);
}

status_t BootMeta_Load(boot_meta_t *meta)
{
	boot_meta_t c0;
	boot_meta_t c1;
	uint8_t v0;
	uint8_t v1;

	if (meta == NULL)
	{
		return STATUS_ERROR;
	}

	Flash_Read(META_COPY0_ADDR, (uint8_t *)&c0, sizeof(c0));
	Flash_Read(META_COPY1_ADDR, (uint8_t *)&c1, sizeof(c1));
	v0 = Meta_IsValid(&c0);
	v1 = Meta_IsValid(&c1);

	if ((v0 != 0u) && (v1 != 0u))
	{
		*meta = (c0.seq >= c1.seq) ? c0 : c1;
		return STATUS_SUCCESS;
	}
	if (v0 != 0u)
	{
		*meta = c0;
		return STATUS_SUCCESS;
	}
	if (v1 != 0u)
	{
		*meta = c1;
		return STATUS_SUCCESS;
	}

	return STATUS_ERROR;
}

status_t BootMeta_Save(const boot_meta_t *meta)
{
	boot_meta_t tmp;
	boot_meta_t c0;
	boot_meta_t c1;
	uint32_t seq = 0u;
	uint32_t target;

	if (meta == NULL)
	{
		return STATUS_ERROR;
	}

	tmp = *meta;
	tmp.magic = BOOT_META_MAGIC;

	Flash_Read(META_COPY0_ADDR, (uint8_t *)&c0, sizeof(c0));
	Flash_Read(META_COPY1_ADDR, (uint8_t *)&c1, sizeof(c1));
	if (Meta_IsValid(&c0) != 0u)
	{
		seq = c0.seq;
	}
	if ((Meta_IsValid(&c1) != 0u) && (c1.seq > seq))
	{
		seq = c1.seq;
	}

	tmp.seq = seq + 1u;
	target = ((tmp.seq & 1u) != 0u) ? META_COPY0_ADDR : META_COPY1_ADDR;
	tmp.crc32 = Meta_CalcCrc(&tmp);
	return Flash_WriteStruct(target, &tmp, sizeof(tmp));
}

uint32_t BootMeta_GetActiveAddr(const boot_meta_t *meta)
{
	if (meta == NULL)
	{
		return APP_SLOT_A_BASE;
	}
	return Boot_SlotBase(meta->active_slot);
}

uint8_t BootMeta_IsSlotValid(const boot_meta_t *meta, uint8_t slot)
{
	if (meta == NULL)
	{
		return 0u;
	}
	if (slot == APP_SLOT_A_INDEX)
	{
		return meta->a_valid;
	}
	if (slot == APP_SLOT_B_INDEX)
	{
		return meta->b_valid;
	}
	return 0u;
}

status_t BootMeta_ActivateSlot(boot_meta_t *meta, uint8_t slot,
							   uint32_t version, uint32_t size, uint32_t crc32)
{
	if ((meta == NULL) ||
		((slot != APP_SLOT_A_INDEX) && (slot != APP_SLOT_B_INDEX)))
	{
		return STATUS_ERROR;
	}

	meta->active_slot = slot;
	if (slot == APP_SLOT_A_INDEX)
	{
		meta->a_valid = 1u;
		meta->a_version = version;
		meta->a_size = size;
		meta->a_crc32 = crc32;
	}
	else
	{
		meta->b_valid = 1u;
		meta->b_version = version;
		meta->b_size = size;
		meta->b_crc32 = crc32;
	}
	return BootMeta_Save(meta);
}

status_t BootResume_Load(boot_resume_t *resume)
{
	boot_resume_t tmp;

	if (resume == NULL)
	{
		return STATUS_ERROR;
	}

	Flash_Read(RESUME_ADDR, (uint8_t *)&tmp, sizeof(tmp));
	if ((tmp.magic != BOOT_RESUME_MAGIC) || (tmp.crc32 != Resume_CalcCrc(&tmp)))
	{
		memset(resume, 0, sizeof(*resume));
		return STATUS_ERROR;
	}
	*resume = tmp;
	return STATUS_SUCCESS;
}

status_t BootResume_Save(const boot_resume_t *resume)
{
	boot_resume_t tmp;

	if (resume == NULL)
	{
		return STATUS_ERROR;
	}

	tmp = *resume;
	tmp.magic = BOOT_RESUME_MAGIC;
	tmp.crc32 = Resume_CalcCrc(&tmp);
	return Flash_WriteStruct(RESUME_ADDR, &tmp, sizeof(tmp));
}

status_t BootResume_Clear(void)
{
	boot_resume_t tmp;

	memset(&tmp, 0, sizeof(tmp));
	tmp.magic = BOOT_RESUME_MAGIC;
	tmp.valid = 0u;
	tmp.crc32 = Resume_CalcCrc(&tmp);
	return Flash_WriteStruct(RESUME_ADDR, &tmp, sizeof(tmp));
}

void BootMeta_PrintVer(const boot_meta_t *meta)
{
	if (meta == NULL)
	{
		return;
	}
	/* 对齐 QT_APP：VER:slot=0,A=1,B=0,A_valid=1,B_valid=0 */
	u1_printf("VER:slot=%u,A=%lu,B=%lu,A_valid=%u,B_valid=%u\r\n",
			  (unsigned)meta->active_slot,
			  (unsigned long)meta->a_version,
			  (unsigned long)meta->b_version,
			  (unsigned)meta->a_valid,
			  (unsigned)meta->b_valid);
}

void BootResume_Print(const boot_resume_t *resume)
{
	if ((resume == NULL) || (resume->valid == 0u) || (resume->bytes_done == 0u))
	{
		u1_printf("RESUME:none\r\n");
		return;
	}
	u1_printf("RESUME:slot=%u,off=%lu,size=%lu,seq=%u,name=%s\r\n",
			  (unsigned)resume->slot,
			  (unsigned long)resume->bytes_done,
			  (unsigned long)resume->file_size,
			  (unsigned)resume->next_seq,
			  resume->name);
}
