/**
 * @file    csec.h
 * @brief   S32K144 CSEc 寄存器驱动接口
 *
 * 通过 CSE_PRAM 提交命令，由片内 CSEc 执行 AES-128 / CMAC。
 * 本驱动仅使用临时 RAM_KEY，不写安全密钥槽。
 */
#ifndef DEMO_CSEC_H
#define DEMO_CSEC_H

#include <stdbool.h>
#include <stdint.h>

/** AES-128 一块 = 16 字节 */
#define CSEC_BLOCK_BYTES 16u

/** CSEc 命令成功时，PRAM 返回的错误码（低 16 位语义按手册） */
#define CSEC_SUCCESS 0x0001u

/**
 * 检查芯片是否具备可用的 CSEc：
 * - SDID 带 CSEc feature
 * - DEPART 已配置（非全 EEPROM / 未分区 0xF）
 * - FlexNVM EEERDY
 * - FTFC 空闲
 */
bool Csec_IsReady(void);

/** LOAD_PLAIN_KEY：把 16 字节明文密钥装入临时 RAM_KEY */
uint16_t Csec_LoadRamKey(const uint8_t key[CSEC_BLOCK_BYTES]);

/** ENC_ECB：用当前 RAM_KEY 对单块明文做 AES-128-ECB */
uint16_t Csec_EncryptBlock(const uint8_t plaintext[CSEC_BLOCK_BYTES],
                           uint8_t ciphertext[CSEC_BLOCK_BYTES]);

/** GENERATE_MAC：对单块报文生成 16 字节 AES-CMAC 标签 */
uint16_t Csec_GenerateMac(const uint8_t message[CSEC_BLOCK_BYTES],
                          uint8_t tag[CSEC_BLOCK_BYTES]);

/**
 * VERIFY_MAC：用当前 RAM_KEY 校验报文与标签是否匹配
 * @param matches  成功时输出：true=接受，false=拒绝
 */
uint16_t Csec_VerifyMac(const uint8_t message[CSEC_BLOCK_BYTES],
                        const uint8_t tag[CSEC_BLOCK_BYTES],
                        bool *matches);

#endif /* DEMO_CSEC_H */
