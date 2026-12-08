/*
 * 技术探索者所有
 * 保存于 FlexNVM 的记录布局和 APP／Bootloader 共用接口。
 */

#ifndef BOOT_META_H_
#define BOOT_META_H_

#include "boot_partition.h"
#include "status.h"
#include <stdbool.h>

#define BOOT_META_MAGIC       0x4D455441u
/* flags 的 bit0 表示驻留请求，bit1 表示待试启动，bit2 及以上保存尝试次数。 */
#define BOOT_TRIAL_LIMIT      3u
#define BOOT_FLAG_PROGRAMMING 0x01u
#define BOOT_FLAG_PENDING     0x02u
#define BOOT_TRIAL_STEP       0x04u

/* 保持 Flash 上的记录布局。原预留字节用于标志和试启动计数，待启动镜像位于非生效槽。 */
typedef struct
{
    uint32_t magic;
    uint8_t active_slot;
    uint8_t a_valid;
    uint8_t b_valid;
    uint8_t flags;
    uint32_t a_version;
    uint32_t b_version;
    uint32_t a_size;
    uint32_t b_size;
    uint32_t a_crc32;
    uint32_t b_crc32;
    uint32_t seq;
    uint32_t crc32;        /* 启动记录自身的校验值，与 a_crc32 / b_crc32 独立。 */
} boot_meta_t;

void BootMeta_Load(boot_meta_t *meta);
status_t BootMeta_Save(const boot_meta_t *meta);
void BootMeta_SetImage(boot_meta_t *meta, uint8_t slot, bool valid,
                       uint32_t size, uint32_t crc, uint32_t version);
bool BootMeta_ImageUsable(const boot_meta_t *meta, uint8_t slot);
/* 仅当 APP 正运行在待试启动槽时，将其登记为新的生效槽。 */
status_t BootMeta_Confirm(uint32_t running_base);
/* 当前 APP 必须已生效，保存请求后由诊断层在应答成功后复位。 */
status_t BootMeta_RequestProgramming(uint32_t running_base);
uint32_t Boot_Crc32(const volatile uint8_t *data, uint32_t size);
bool Boot_ImageValid(uint32_t base, uint32_t size);

#endif
