/**
 * @file    secure_image.c
 * @brief   Secure Boot：Boot 认证状态 + App 槽 CMAC 校验
 *
 * App 镜像布局（槽末 32 字节 footer）：
 *   magic / slot_base / image_size / format / tag[16]
 * CMAC 覆盖：槽内除末尾 16 字节 tag 以外的数据（按 copy 格式分批送 PRAM）
 * 密钥：CSEc KEY_1（槽号 0x04），非 RAM_KEY
 */
#include "secure_image.h"
#include "boot_partition.h"
#include "boot_jump.h"
#include "Cpu.h"
#include "uart.h"

#define SECURE_MAGIC          0x31434553u /* 小端 "SEC1" */
#define SECURE_FORMAT         1u
#define SECURE_TAG_SIZE       16u
#define SECURE_FOOTER_SIZE    32u
#define SECURE_KEY_ID         0x04u       /* CSEc KEY_1 */
#define CSEC_VERIFY_COPY      (0x06000000u | SECURE_KEY_ID) /* VERIFY_MAC + KEY_1 */
#define CSEC_BOOT_OK          0x0F000000u /* 通知 CSEc：Boot 流程确认 OK */
#define CSEC_CONTINUE         (1u << 8)   /* 多段 VERIFY 续传标志 */
#define CSEC_DATA_PAGES       7u          /* 每轮最多塞 7 页数据到 PRAM */
#define CSEC_PAGE_SIZE        16u
#define CSEC_SUCCESS          0x0001u
#define CSEC_TIMEOUT          0xFFFEu
#define CSEC_FLASH_ERROR      0xFFFFu
#define FTFC_ERRORS           (FTFC_FSTAT_ACCERR_MASK | FTFC_FSTAT_FPVIOL_MASK | \
                               FTFC_FSTAT_RDCOLERR_MASK | FTFC_FSTAT_MGSTAT0_MASK)

/** 槽尾安全脚注：描述镜像并携带 CMAC 标签 */
typedef struct {
    uint32_t magic;
    uint32_t slot_base;
    uint32_t image_size;
    uint32_t format;
    uint8_t tag[SECURE_TAG_SIZE];
} secure_footer_t;

typedef char secure_footer_size_check[(sizeof(secure_footer_t) == SECURE_FOOTER_SIZE) ? 1 : -1];

/**
 * 在 SRAM 中关中断启动 CSEc 命令并轮询完成
 * （避免校验大镜像时 Flash 读边界/中断干扰）
 */
__attribute__((section(".code_ram"), noinline))
static uint16_t LaunchFromRam(uint32_t command)
{
    uint32_t primask;
    uint32_t timeout = 12000000u;
    uint16_t result = CSEC_TIMEOUT;

    /* 1. 关总中断并保存 PRIMASK */
    __asm volatile("mrs %0, primask\n cpsid i" : "=r"(primask) : : "memory");

    /* 2. 清 FTFC 错误位 */
    FTFC->FSTAT = FTFC_FSTAT_ACCERR_MASK | FTFC_FSTAT_FPVIOL_MASK | FTFC_FSTAT_RDCOLERR_MASK;

    /* 3. 写 PRAM[0] 触发命令（参数页须已填好） */
    CSE_PRAM->RAMn[0].DATA_32 = command;

    /* 4. 忙等 CCIF */
    while ((FTFC->FSTAT & FTFC_FSTAT_CCIF_MASK) == 0u && timeout != 0u)
    {
        --timeout;
    }

    if (timeout != 0u)
    {
        result = CSEC_FLASH_ERROR;
        if ((FTFC->FSTAT & FTFC_ERRORS) == 0u)
        {
            /* 5. 取 CSEc 错误码 */
            result = (uint16_t)(CSE_PRAM->RAMn[1].DATA_32 >> 16);
        }
    }

    /* 6. 恢复中断屏蔽状态 */
    __asm volatile("msr primask, %0" : : "r"(primask) : "memory");
    return result;
}

bool SecureBoot_IsBootloaderAuthenticated(void)
{
    /* SB：安全启动相关状态；BOK：Boot 侧认证 OK */
    const uint8_t required = FTFC_FCSESTAT_SB_MASK | FTFC_FCSESTAT_BOK_MASK;
    const uint8_t status = FTFC->FCSESTAT;
    return (status & required) == required;
}

bool SecureBoot_Confirm(void)
{
    /* 1. Boot 自身必须已认证 */
    if (!SecureBoot_IsBootloaderAuthenticated())
    {
        return false;
    }

    /* 2. BFN 已置位则无需再发 BOOT_OK */
    if ((FTFC->FCSESTAT & FTFC_FCSESTAT_BFN_MASK) != 0u)
    {
        return true;
    }

    /* 3. 发 BOOT_OK，并确认 BFN 置起 */
    return LaunchFromRam(CSEC_BOOT_OK) == CSEC_SUCCESS &&
           (FTFC->FCSESTAT & FTFC_FCSESTAT_BFN_MASK) != 0u;
}

/** 把 16 字节按大端写入 CSE_PRAM 指定页 */
static void WritePage(uint32_t page, const uint8_t *bytes)
{
    for (uint32_t word = 0u; word < 4u; ++word, bytes += 4)
    {
        CSE_PRAM->RAMn[page * 4u + word].DATA_32 =
            ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
            ((uint32_t)bytes[2] << 8) | bytes[3];
    }
}

/**
 * 对槽内数据做 CSEc VERIFY_MAC（copy 格式，可跨 PFlash 读分区边界）
 * 数据按最多 7 页一批送入 PRAM，最后一批后附带 tag 页
 */
static uint16_t VerifyCmac(const uint8_t *data, const uint8_t *tag)
{
    /* 参与 MAC 的长度：整槽去掉末尾 16B tag */
    uint32_t pages = (APP_SLOT_SIZE - SECURE_TAG_SIZE) / CSEC_PAGE_SIZE;
    uint32_t command = CSEC_VERIFY_COPY;

    /* MAC 长度 0 = 校验全部 128 bit；报文长度按 bit */
    CSE_PRAM->RAMn[2].DATA_32 = 0u;
    CSE_PRAM->RAMn[3].DATA_32 = pages * CSEC_PAGE_SIZE * 8u;

    /* 1. 满 7 页就发一轮 VERIFY（后续轮带 CONTINUE） */
    while (pages >= CSEC_DATA_PAGES)
    {
        for (uint32_t page = 1u; page <= CSEC_DATA_PAGES; ++page)
        {
            WritePage(page, data);
            data += CSEC_PAGE_SIZE;
        }

        const uint16_t result = LaunchFromRam(command);
        if (result != CSEC_SUCCESS)
        {
            return result;
        }
        command |= CSEC_CONTINUE;
        pages -= CSEC_DATA_PAGES;
    }

    /* 2. 尾部不足 7 页的数据 + tag 页，再发最后一次 */
    for (uint32_t page = 1u; page <= pages; ++page)
    {
        WritePage(page, data);
        data += CSEC_PAGE_SIZE;
    }
    WritePage(pages + 1u, tag);
    return LaunchFromRam(command);
}

bool SecureImage_Verify(uint32_t base, uint32_t *image_size)
{
    /* 1. 只允许 A/B 槽基址 */
    if (base != APP_SLOT_A_BASE && base != APP_SLOT_B_BASE)
    {
        return false;
    }

    /* 2. 解析槽尾 footer，做格式与向量表粗检 */
    const secure_footer_t *footer =
        (const secure_footer_t *)(base + APP_SLOT_SIZE - SECURE_FOOTER_SIZE);

    if (footer->magic != SECURE_MAGIC || footer->format != SECURE_FORMAT ||
        footer->slot_base != base || footer->image_size < 8u ||
        footer->image_size > APP_SLOT_SIZE - SECURE_FOOTER_SIZE ||
        BootJump_IsImageValid(base) != STATUS_SUCCESS ||
        (*(const uint32_t *)(base + 4u) & ~1u) >= base + footer->image_size)
    {
        u1_printf("SECURE 0x%08lX: invalid image format\r\n", (unsigned long)base);
        return false;
    }

    /* 3. CSEc / EEPROM / FTFC 必须可用且空闲 */
    if ((SIM->SDID & (1u << 7)) == 0u ||
        (FTFC->FCNFG & FTFC_FCNFG_EEERDY_MASK) == 0u ||
        (FTFC->FSTAT & FTFC_FSTAT_CCIF_MASK) == 0u ||
        (FTFC->FCSESTAT & FTFC_FCSESTAT_BSY_MASK) != 0u)
    {
        u1_printf("SECURE 0x%08lX: CSEc unavailable\r\n", (unsigned long)base);
        return false;
    }

    /* 4. 硬件 VERIFY_MAC */
    const uint16_t result = VerifyCmac((const uint8_t *)base, footer->tag);
    if (result != CSEC_SUCCESS)
    {
        u1_printf("SECURE 0x%08lX: CSEc error 0x%04X\r\n",
                  (unsigned long)base, (unsigned)result);
        return false;
    }

    /* 5. 读比较结果：bit0==0 表示匹配 */
    const bool matches = ((CSE_PRAM->RAMn[5].DATA_32 >> 16) & 1u) == 0u;
    u1_printf("SECURE 0x%08lX: CMAC %s\r\n",
              (unsigned long)base, matches ? "PASS" : "FAIL");

    if (matches && image_size != NULL)
    {
        *image_size = footer->image_size;
    }
    return matches;
}
