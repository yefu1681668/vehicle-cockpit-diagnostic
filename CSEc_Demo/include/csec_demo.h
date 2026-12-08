/**
 * @file    csec_demo.h
 * @brief   CSEc 演示流程入口
 *
 * 顺序：装 AES 测试钥 → ENC_ECB 对标准向量 →
 *       换 CMAC 钥 → GENERATE_MAC → VERIFY_MAC（原文/改文）
 */
#ifndef CSEC_DEMO_H
#define CSEC_DEMO_H

#include <stdbool.h>

/**
 * 跑完整演示并通过串口回调打印结果
 * @param write_text  输出字符串（含 \\r\\n），由 main 提供 UART 实现
 * @return true=全部已知答案通过；false=命令失败或向量不匹配 / CSEc 未就绪
 */
bool CsecDemo_Run(void (*write_text)(const char *text));

#endif /* CSEC_DEMO_H */
