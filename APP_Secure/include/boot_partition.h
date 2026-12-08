/**
 * @file    boot_partition.h
 * @brief   Secure App 侧分区常量（与 bootloader_Secure 对齐）
 *
 * P-Flash：
 *   Boot 0x00000000 / 64KB
 *   AppA 0x00010000 / 224KB
 *   AppB 0x00048000 / 224KB
 * 镜像需带槽尾 CMAC footer，才能被 Secure Boot 校验通过。
 */
#ifndef BOOT_PARTITION_H_
#define BOOT_PARTITION_H_

#include <stdint.h>

/* ---------- P-Flash ---------- */
#define BOOT_FLASH_BASE           (0x00000000u)
#define BOOT_FLASH_SIZE           (0x00010000u)   /* 64KB */

#define APP_SLOT_A_BASE           (0x00010000u)
#define APP_SLOT_B_BASE           (0x00048000u)
#define APP_SLOT_SIZE             (0x00038000u)   /* 224KB，与 STM32 侧 QT 流程一致 */

#define APP_SLOT_A_INDEX          (0u)
#define APP_SLOT_B_INDEX          (1u)

#define PFLASH_SECTOR_SIZE        (4096u)
#define PFLASH_END                (0x00080000u)   /* 512KB */

/* ---------- FlexNVM 模拟 EEPROM ---------- */
#define FLEXNVM_BASE              (0x10000000u)
#define FLEXNVM_SECTOR_SIZE       (2048u)

#define META_COPY0_ADDR           (FLEXNVM_BASE + 0x0000u)
#define META_COPY1_ADDR           (FLEXNVM_BASE + 0x0800u)
#define RESUME_ADDR               (FLEXNVM_BASE + 0x1000u)

/* 串口菜单（对齐 QT_APP） */
#define BOOT_CMD_UPGRADE          ('1')  /* 进入 Ymodem */
#define BOOT_CMD_JUMP             ('3')  /* 跳当前 active App */
#define BOOT_CMD_CLEAR_RESUME     ('c')  /* 清除断点 */
#define BOOT_CMD_VERSION          ('v')  /* 打印 VER 行 */

static inline uint32_t Boot_SlotBase(uint8_t slot)
{
  return (slot == APP_SLOT_B_INDEX) ? APP_SLOT_B_BASE : APP_SLOT_A_BASE;
}

static inline uint8_t Boot_InactiveSlot(uint8_t active)
{
  return (active == APP_SLOT_A_INDEX) ? APP_SLOT_B_INDEX : APP_SLOT_A_INDEX;
}

#endif /* BOOT_PARTITION_H_ */
