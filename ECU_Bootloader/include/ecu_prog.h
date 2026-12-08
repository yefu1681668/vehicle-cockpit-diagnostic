/*
 * 技术探索者所有
 * Bootloader 编程会话的 UDS 入口。
 */

#ifndef ECU_PROG_H_
#define ECU_PROG_H_

#include "ecu_diag.h"

/* 分发编程诊断请求，返回响应长度，需要应答后复位时置位 reset。 */
size_t EcuProg_Handle(const uint8_t *req, size_t len, uint8_t *resp, bool *reset);

#endif
