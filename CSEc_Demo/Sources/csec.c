/**
 * @file    csec.c
 * @brief   通过 CSE_PRAM + FTFC 启动 CSEc 命令
 *
 * 参考 S32K1xx RM FTFC/CSEc 章节。
 * 约定：Copy Format = 0、First Call 等控制字段在本 demo 中均按 0 编码。
 */
#include "csec.h"

#include "Cpu.h"
#include "osif.h"

/* CSEc 命令码与 PRAM 字索引（手册编码） */
enum {
    CSEC_CMD_AES_ECB = 0x01,       /* ENC_ECB */
    CSEC_CMD_GENERATE_MAC = 0x05,  /* GENERATE_MAC */
    CSEC_CMD_VERIFY_MAC = 0x06,    /* VERIFY_MAC */
    CSEC_CMD_LOAD_PLAIN_KEY = 0x08,/* LOAD_PLAIN_KEY */
    CSEC_RAM_KEY = 0x0F,           /* 临时密钥槽号 */
    CSEC_LENGTH_WORD = 3,          /* PRAM[3]：长度参数 */
    CSEC_MAC_LENGTH_WORD = 2,      /* PRAM[2]：校验时 MAC 有效位数相关 */
    CSEC_VERIFY_STATUS_WORD = 5,   /* PRAM[5]：校验结果位 */
    CSEC_PAGE_WORDS = 4,           /* 一页 = 4 个 32-bit 字 = 16 字节 */
    CSEC_TIMEOUT_MS = 100,         /* 等待 CCIF 超时 */
    CSEC_TIMEOUT = 0xFFFE,         /* 本驱动自定义：超时 */
    CSEC_FTFC_ERROR = 0xFFFF       /* 本驱动自定义：FTFC 状态错误 */
};

#define CSEC_FEATURE_MASK       (1u << 7)  /* SIM_SDID 中 CSEc 存在标志 */
#define CSEC_FLASH_ERROR_MASK   (FTFC_FSTAT_ACCERR_MASK | FTFC_FSTAT_FPVIOL_MASK | \
                                 FTFC_FSTAT_RDCOLERR_MASK | FTFC_FSTAT_MGSTAT0_MASK)

/**
 * 等待 FTFC 命令完成（CCIF=1）
 * @return true=空闲；false=超时
 */
static bool WaitForIdle(void)
{
    const uint32_t started = OSIF_GetMilliseconds();
    while ((FTFC->FSTAT & FTFC_FSTAT_CCIF_MASK) == 0u)
    {
        if ((uint32_t)(OSIF_GetMilliseconds() - started) >= CSEC_TIMEOUT_MS)
        {
            return false;
        }
    }
    return true;
}

/**
 * 把 16 字节大端序写入 CSE_PRAM 某一页
 * 每字：字节0 在 bit31:24，字节3 在 bit7:0
 */
static void WriteBlock(uint32_t page, const uint8_t data[CSEC_BLOCK_BYTES])
{
    for (uint32_t i = 0; i < CSEC_PAGE_WORDS; ++i)
    {
        const uint8_t *bytes = data + i * 4u;
        /* 页内第 i 个字：大端拼进 DATA_32 */
        CSE_PRAM->RAMn[page * CSEC_PAGE_WORDS + i].DATA_32 =
            ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
            ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3];
    }
}

/** 从 CSE_PRAM 某一页读回 16 字节（同样按大端拆字） */
static void ReadBlock(uint32_t page, uint8_t data[CSEC_BLOCK_BYTES])
{
    for (uint32_t i = 0; i < CSEC_PAGE_WORDS; ++i)
    {
        uint8_t *bytes = data + i * 4u;
        const uint32_t word = CSE_PRAM->RAMn[page * CSEC_PAGE_WORDS + i].DATA_32;
        bytes[0] = (uint8_t)(word >> 24);
        bytes[1] = (uint8_t)(word >> 16);
        bytes[2] = (uint8_t)(word >> 8);
        bytes[3] = (uint8_t)word;
    }
}

/**
 * 启动一条 CSEc 命令
 * 1. 清 FTFC 错误标志
 * 2. 写 PRAM[0]：高字节=命令，低侧带 RAM_KEY 等（参数页须先填好）
 * 3. 等 CCIF，检查 FSTAT，再读 PRAM[1] 高 16 位作为命令结果
 */
static uint16_t Launch(uint8_t command)
{
    /* 1. 清访问/保护等错误位，否则可能拒绝新命令 */
    FTFC->FSTAT = FTFC_FSTAT_ACCERR_MASK | FTFC_FSTAT_FPVIOL_MASK | FTFC_FSTAT_RDCOLERR_MASK;

    /* 2. 写 PRAM word0 触发命令；其它参数页必须已写完 */
    CSE_PRAM->RAMn[0].DATA_32 = ((uint32_t)command << 24) | CSEC_RAM_KEY;

    /* 3. 等待硬件完成 */
    if (!WaitForIdle())
    {
        return CSEC_TIMEOUT;
    }
    if ((FTFC->FSTAT & CSEC_FLASH_ERROR_MASK) != 0u)
    {
        return CSEC_FTFC_ERROR;
    }

    /* 4. 返回 CSEc 错误码字段 */
    return (uint16_t)(CSE_PRAM->RAMn[1].DATA_32 >> 16);
}

bool Csec_IsReady(void)
{
    /* DEPART：FlexNVM 分区；0xF 表示未按 CSEc 需求配好 */
    const uint32_t depart = (SIM->FCFG1 & SIM_FCFG1_DEPART_MASK) >> SIM_FCFG1_DEPART_SHIFT;

    /* 触发一次 OSIF 时间基准，避免首次读毫秒为 0 的边界 */
    OSIF_TimeDelay(0u);

    return (SIM->SDID & CSEC_FEATURE_MASK) != 0u
        && depart != 0x0Fu
        && (FTFC->FCNFG & FTFC_FCNFG_EEERDY_MASK) != 0u
        && WaitForIdle();
}

uint16_t Csec_LoadRamKey(const uint8_t key[CSEC_BLOCK_BYTES])
{
    /* 密钥放在 PRAM 第 1 页，再发 LOAD_PLAIN_KEY */
    WriteBlock(1u, key);
    return Launch(CSEC_CMD_LOAD_PLAIN_KEY);
}

uint16_t Csec_EncryptBlock(const uint8_t plaintext[CSEC_BLOCK_BYTES],
                           uint8_t ciphertext[CSEC_BLOCK_BYTES])
{
    /* ECB 长度单位：16 字节页数，单块 = 1 */
    CSE_PRAM->RAMn[CSEC_LENGTH_WORD].DATA_32 = 1u;
    WriteBlock(1u, plaintext);

    const uint16_t result = Launch(CSEC_CMD_AES_ECB);
    if (result == CSEC_SUCCESS)
    {
        /* 密文回写在同一页 */
        ReadBlock(1u, ciphertext);
    }
    return result;
}

uint16_t Csec_GenerateMac(const uint8_t message[CSEC_BLOCK_BYTES],
                          uint8_t tag[CSEC_BLOCK_BYTES])
{
    /* CMAC 长度单位：比特；16 字节 = 128 bit */
    CSE_PRAM->RAMn[CSEC_LENGTH_WORD].DATA_32 = CSEC_BLOCK_BYTES * 8u;
    WriteBlock(1u, message);

    const uint16_t result = Launch(CSEC_CMD_GENERATE_MAC);
    if (result == CSEC_SUCCESS)
    {
        /* MAC 标签在第 2 页 */
        ReadBlock(2u, tag);
    }
    return result;
}

uint16_t Csec_VerifyMac(const uint8_t message[CSEC_BLOCK_BYTES],
                        const uint8_t tag[CSEC_BLOCK_BYTES],
                        bool *matches)
{
    /* MAC 长度参数 0：校验全部 128 bit */
    CSE_PRAM->RAMn[CSEC_MAC_LENGTH_WORD].DATA_32 = 0u;
    CSE_PRAM->RAMn[CSEC_LENGTH_WORD].DATA_32 = CSEC_BLOCK_BYTES * 8u;

    /* 第 1 页报文，第 2 页标签 */
    WriteBlock(1u, message);
    WriteBlock(2u, tag);

    const uint16_t result = Launch(CSEC_CMD_VERIFY_MAC);
    if (result == CSEC_SUCCESS)
    {
        /* 状态字高半字 bit0：0=匹配接受，1=不匹配 */
        *matches = ((CSE_PRAM->RAMn[CSEC_VERIFY_STATUS_WORD].DATA_32 >> 16) & 1u) == 0u;
    }
    return result;
}
