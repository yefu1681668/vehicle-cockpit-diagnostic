/*
 * 技术探索者所有
 * APP 与 Bootloader 共用的启动记录、槽位确认及镜像校验。
 */

#include "boot_meta.h"
#include "flash.h"

#include <stddef.h>
#include <string.h>

/* 使用反射形式的 CRC32。镜像按真实长度计算，元数据只覆盖末尾校验字段之前的字节。 */
uint32_t Boot_Crc32(const volatile uint8_t *data, uint32_t size)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < size; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0u; bit < 8u; ++bit) {
            crc = (crc >> 1u) ^ (((crc & 1u) != 0u) ? 0xEDB88320u : 0u);
        }
    }
    return ~crc;
}

bool Boot_ImageValid(uint32_t base, uint32_t size)
{
    if (((base != APP_SLOT_A_BASE) && (base != APP_SLOT_B_BASE)) ||
        (size < 8u) || (size > APP_SLOT_SIZE)) {
        return false;
    }
    const volatile uint32_t *vectors = (const volatile uint32_t *)(uintptr_t)base;
    uint32_t sp = vectors[0];
    uint32_t reset = vectors[1];
    /* 复位向量最低位标记 Thumb 状态，去掉该位后再检查入口地址。 */
    uint32_t entry = reset & ~1u;
    /* 初始栈顶需位于工程使用的 SRAM 范围且按 8 字节对齐。入口须落在实际镜像内。 */
    return (sp > 0x1FFF8000u) && (sp <= 0x20007000u) && ((sp & 7u) == 0u)
        && ((reset & 1u) != 0u) && (entry >= base + 8u) && (entry < base + size);
}

static uint32_t Meta_Crc(const boot_meta_t *meta)
{
    return Boot_Crc32((const uint8_t *)meta, offsetof(boot_meta_t, crc32));
}

/* 记录只有通过魔数、槽号范围和 CRC 检查后才能参与新旧比较。 */
static bool Meta_Read(uint32_t addr, boot_meta_t *meta)
{
    Flash_Read(addr, (uint8_t *)meta, sizeof(*meta));
    return (meta->magic == BOOT_META_MAGIC) && (meta->active_slot <= APP_SLOT_B_INDEX)
        && (meta->crc32 == Meta_Crc(meta));
}

static uint32_t Meta_ReadNewest(boot_meta_t *meta)
{
    if (!Flash_HasDataSpace(2u * FLEXNVM_SECTOR_SIZE)) {
        return 0u;
    }
    boot_meta_t copy0;
    boot_meta_t copy1;
    bool valid0 = Meta_Read(META_COPY0_ADDR, &copy0);
    bool valid1 = Meta_Read(META_COPY1_ADDR, &copy1);
    /* 用有符号序号差判断新旧，兼顾递增序号的常规回绕。 */
    if (valid0 && (!valid1 || ((int32_t)(copy0.seq - copy1.seq) >= 0))) {
        *meta = copy0;
        return META_COPY0_ADDR;
    }
    if (valid1) {
        *meta = copy1;
        return META_COPY1_ADDR;
    }
    return 0u;
}

void BootMeta_Load(boot_meta_t *meta)
{
    if (Meta_ReadNewest(meta) != 0u) {
        return;
    }

    /* 调试器直接烧入的镜像可能没有元数据，先根据向量表判断哪个槽可用。 */
    memset(meta, 0, sizeof(*meta));
    meta->a_valid = Boot_ImageValid(APP_SLOT_A_BASE, APP_SLOT_SIZE);
    meta->b_valid = Boot_ImageValid(APP_SLOT_B_BASE, APP_SLOT_SIZE);
    meta->active_slot = (!meta->a_valid && meta->b_valid) ? APP_SLOT_B_INDEX : APP_SLOT_A_INDEX;
}

status_t BootMeta_Save(const boot_meta_t *meta)
{
    if (!Flash_HasDataSpace(2u * FLEXNVM_SECTOR_SIZE)) {
        return STATUS_ERROR;
    }

    boot_meta_t current;
    uint32_t newest = Meta_ReadNewest(&current);
    /* 擦写当前记录的另一个扇区，保留上一份有效记录以便掉电恢复。 */
    uint32_t target = (newest == META_COPY0_ADDR) ? META_COPY1_ADDR : META_COPY0_ADDR;
    boot_meta_t next = *meta;
    uint8_t bytes[(sizeof(next) + FLASH_WRITE_UNIT_SIZE - 1u) & ~(FLASH_WRITE_UNIT_SIZE - 1u)];

    /* 填入新序号并重新计算记录 CRC，缓冲区多出的对齐字节保留为 0xFF。 */
    next.magic = BOOT_META_MAGIC;
    next.seq = (newest == 0u) ? 1u : current.seq + 1u;
    next.crc32 = Meta_Crc(&next);
    memset(bytes, 0xFF, sizeof(bytes));
    memcpy(bytes, &next, sizeof(next));

    /* 最后读回并核对所有字段，通过才视为保存成功。 */
    if ((Flash_EraseSector(target, FLEXNVM_SECTOR_SIZE) != STATUS_SUCCESS) ||
        (Flash_Write(target, bytes, sizeof(bytes)) != STATUS_SUCCESS) ||
        !Meta_Read(target, &current) || (memcmp(&current, &next, sizeof(next)) != 0)) {
        return STATUS_ERROR;
    }
    return STATUS_SUCCESS;
}

void BootMeta_SetImage(boot_meta_t *meta, uint8_t slot, bool valid,
                       uint32_t size, uint32_t crc, uint32_t version)
{
    if (slot == APP_SLOT_A_INDEX) {
        meta->a_valid = valid;
        meta->a_size = size;
        meta->a_crc32 = crc;
        meta->a_version = version;
    } else {
        meta->b_valid = valid;
        meta->b_size = size;
        meta->b_crc32 = crc;
        meta->b_version = version;
    }
}

bool BootMeta_ImageUsable(const boot_meta_t *meta, uint8_t slot)
{
    bool a = slot == APP_SLOT_A_INDEX;
    uint32_t base = Boot_SlotBase(slot);
    uint32_t size = a ? meta->a_size : meta->b_size;
    uint32_t crc = a ? meta->a_crc32 : meta->b_crc32;
    if (!(a ? meta->a_valid : meta->b_valid) ||
        !Boot_ImageValid(base, (size == 0u) ? APP_SLOT_SIZE : size)) {
        return false;
    }
    /* 兼容早期串口升级未保存镜像 CRC 的记录。有长度的待启动镜像会按记录的 CRC 校验。 */
    bool pending = ((meta->flags & BOOT_FLAG_PENDING) != 0u) && (slot != meta->active_slot);
    return (size == 0u) || ((crc == 0u) && !pending) || (Boot_Crc32((const volatile uint8_t *)(uintptr_t)base, size) == crc);
}

status_t BootMeta_Confirm(uint32_t running_base)
{
    boot_meta_t meta;
    BootMeta_Load(&meta);
    uint8_t pending = Boot_InactiveSlot(meta.active_slot);
    if (((meta.flags & BOOT_FLAG_PENDING) == 0u) || (running_base != Boot_SlotBase(pending))) {
        return STATUS_SUCCESS;
    }
    /* 确认后把当前 APP 登记为生效镜像，并清除待启动标志和尝试次数。 */
    meta.active_slot = pending;
    meta.flags = 0u;
    return BootMeta_Save(&meta);
}

status_t BootMeta_RequestProgramming(uint32_t running_base)
{
    if ((running_base != APP_SLOT_A_BASE) && (running_base != APP_SLOT_B_BASE)) {
        return STATUS_ERROR;
    }

    boot_meta_t meta;
    BootMeta_Load(&meta);
    if (running_base != Boot_SlotBase(meta.active_slot)) {
        /* 运行槽尚未成为生效槽时拒绝新的编程请求，保留上一轮回退路径。 */
        return STATUS_ERROR;
    }
    if ((meta.flags & BOOT_FLAG_PROGRAMMING) != 0u) {
        return STATUS_SUCCESS;
    }
    /* 跨复位传递驻留请求，使 Bootloader 重新上电或复位后等待刷写。 */
    meta.flags |= BOOT_FLAG_PROGRAMMING;
    return BootMeta_Save(&meta);
}
