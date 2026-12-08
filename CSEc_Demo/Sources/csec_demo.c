/**
 * @file    csec_demo.c
 * @brief   CSEc 硬件 AES-128 / CMAC 已知答案演示
 *
 * 向量来源：
 * - AES：FIPS 197 (2001) Appendix C.1
 * - CMAC：NIST AES-CMAC 示例（16 字节报文）
 */
#include "csec_demo.h"
#include "csec.h"

#include <stddef.h>
#include <string.h>

typedef void (*WriteText)(const char *text);

/* ---------- AES-128 已知答案（FIPS 197 C.1）---------- */
static const uint8_t s_aes_key[CSEC_BLOCK_BYTES] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
};
static const uint8_t s_plaintext[CSEC_BLOCK_BYTES] = {
    0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
    0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff
};
static const uint8_t s_expected_ciphertext[CSEC_BLOCK_BYTES] = {
    0x69, 0xc4, 0xe0, 0xd8, 0x6a, 0x7b, 0x04, 0x30,
    0xd8, 0xcd, 0xb7, 0x80, 0x70, 0xb4, 0xc5, 0x5a
};

/* ---------- AES-CMAC 已知答案（NIST 16 字节例）---------- */
static const uint8_t s_mac_key[CSEC_BLOCK_BYTES] = {
    0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
    0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
};
static const uint8_t s_message[CSEC_BLOCK_BYTES] = {
    0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96,
    0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a
};
static const uint8_t s_expected_tag[CSEC_BLOCK_BYTES] = {
    0x07, 0x0a, 0x16, 0xb4, 0x6b, 0x4d, 0x41, 0x44,
    0xf7, 0x9b, 0xdd, 0x9d, 0xd0, 0x4a, 0x28, 0x7c
};

/** 打印 label + 十六进制数据 + CRLF */
static void PrintHex(WriteText write_text, const char *label,
                     const uint8_t *data, size_t size)
{
    static const char digits[] = "0123456789abcdef";
    char line[2 * CSEC_BLOCK_BYTES + 3];
    size_t i;

    for (i = 0; i < size; ++i)
    {
        line[2 * i] = digits[data[i] >> 4];
        line[2 * i + 1] = digits[data[i] & 0x0f];
    }
    line[2 * size] = '\r';
    line[2 * size + 1] = '\n';
    line[2 * size + 2] = '\0';

    write_text(label);
    write_text(line);
}

/**
 * 检查 CSEc 命令返回码；失败则打印错误并返回 false
 * @param command  命令名字符串，便于串口对照
 */
static bool CheckCommand(WriteText write_text, const char *command, uint16_t result)
{
    if (result == CSEC_SUCCESS)
    {
        return true;
    }

    {
        const uint8_t bytes[] = {
            (uint8_t)(result >> 8),
            (uint8_t)result
        };
        write_text(command);
        PrintHex(write_text, " error = 0x", bytes, sizeof(bytes));
        write_text("Result = FAIL\r\n");
    }
    return false;
}

bool CsecDemo_Run(WriteText write_text)
{
    uint8_t ciphertext[CSEC_BLOCK_BYTES];
    uint8_t tag[CSEC_BLOCK_BYTES];
    uint8_t changed[CSEC_BLOCK_BYTES];
    bool valid;
    bool changed_valid;
    bool aes_ok;
    bool mac_ok;
    bool passed;

    write_text("\r\n=== S32K144 CSEc AES-128 + CMAC Demo ===\r\n");

    /* 1. 板级：CSEc / FlexNVM 未配好则直接 BLOCKED */
    if (!Csec_IsReady())
    {
        write_text("CSEc/FlexNVM configuration required\r\nResult = BLOCKED\r\n");
        return false;
    }

    /* 2. 装 AES 测试钥 → ECB 加密 → 对比 FIPS 向量 */
    if (!CheckCommand(write_text, "LOAD_PLAIN_KEY", Csec_LoadRamKey(s_aes_key))
        || !CheckCommand(write_text, "ENC_ECB",
                         Csec_EncryptBlock(s_plaintext, ciphertext)))
    {
        return false;
    }
    PrintHex(write_text, "AES ciphertext = ", ciphertext, sizeof(ciphertext));
    aes_ok = (memcmp(ciphertext, s_expected_ciphertext, sizeof(ciphertext)) == 0);
    write_text(aes_ok ? "AES known answer = PASS\r\n" : "AES known answer = FAIL\r\n");

    /* 3. 换 CMAC 钥 → 生成标签 → 对比 NIST 向量 */
    if (!CheckCommand(write_text, "LOAD_PLAIN_KEY", Csec_LoadRamKey(s_mac_key))
        || !CheckCommand(write_text, "GENERATE_MAC",
                         Csec_GenerateMac(s_message, tag)))
    {
        return false;
    }
    PrintHex(write_text, "CMAC tag = ", tag, sizeof(tag));
    mac_ok = (memcmp(tag, s_expected_tag, sizeof(tag)) == 0);
    write_text(mac_ok ? "CMAC known answer = PASS\r\n" : "CMAC known answer = FAIL\r\n");

    /* 4. 原文应 ACCEPT；翻转 1 bit 后应用原标签应 REJECT */
    memcpy(changed, s_message, sizeof(changed));
    changed[0] ^= 1u;

    if (!CheckCommand(write_text, "VERIFY_MAC original",
                      Csec_VerifyMac(s_message, tag, &valid))
        || !CheckCommand(write_text, "VERIFY_MAC changed",
                         Csec_VerifyMac(changed, tag, &changed_valid)))
    {
        return false;
    }
    write_text(valid ? "CMAC original = ACCEPT\r\n" : "CMAC original = REJECT\r\n");
    write_text(changed_valid ? "CMAC changed message = ACCEPT\r\n"
                             : "CMAC changed message = REJECT\r\n");

    /* 5. 四项都对才算 PASS */
    passed = aes_ok && mac_ok && valid && !changed_valid;
    write_text(passed ? "Result = PASS\r\n" : "Result = FAIL\r\n");
    return passed;
}
