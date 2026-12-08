/*
 * 技术探索者所有
 * P-Flash A/B 分区和 FlexNVM 双副本布局。
 */

#ifndef BOOT_PARTITION_H_
#define BOOT_PARTITION_H_

#include <stdint.h>

/* P-Flash 前 64 KiB 用于 Bootloader，余下空间平分成两个 224 KiB 应用槽。 */
#define BOOT_FLASH_BASE      0x00000000u
#define BOOT_FLASH_SIZE      0x00010000u
#define APP_SLOT_A_BASE      0x00010000u
#define APP_SLOT_B_BASE      0x00048000u
#define APP_SLOT_SIZE        0x00038000u
#define APP_SLOT_A_INDEX     0u
#define APP_SLOT_B_INDEX     1u

/* FlexNVM 的前两个 2 KiB 扇区轮换保存启动记录。 */
#define FLEXNVM_BASE         0x10000000u
#define FLEXNVM_SECTOR_SIZE  2048u
#define META_COPY0_ADDR      FLEXNVM_BASE
#define META_COPY1_ADDR      (FLEXNVM_BASE + FLEXNVM_SECTOR_SIZE)

static inline uint32_t Boot_SlotBase(uint8_t slot)
{
    return (slot == APP_SLOT_B_INDEX) ? APP_SLOT_B_BASE : APP_SLOT_A_BASE;
}

/* 当前生效槽的另一槽用于刷写，新槽校验完成后也会在这里试启动。 */
static inline uint8_t Boot_InactiveSlot(uint8_t active)
{
    return (active == APP_SLOT_A_INDEX) ? APP_SLOT_B_INDEX : APP_SLOT_A_INDEX;
}

#endif
