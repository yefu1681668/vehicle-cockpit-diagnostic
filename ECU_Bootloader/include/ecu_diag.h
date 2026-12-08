/*
 * 技术探索者所有
 * CAN 诊断 ID、项目 DID／例程号和 UDS 回调。
 */

#ifndef ECU_DIAG_H_
#define ECU_DIAG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* 从 0x7E0 接收诊断请求，通过 0x7E8 发送响应。 */
#define ECU_DIAG_CAN_REQ_ID  0x7E0u
#define ECU_DIAG_CAN_RESP_ID 0x7E8u
/* F010 查询槽位，FF00 擦除空闲槽，0202 校验已下载镜像。 */
#define ECU_DID_SLOT         0xF010u
#define ECU_RID_ERASE        0xFF00u
#define ECU_RID_VERIFY       0x0202u
/* 每个 36 请求最多带 240 字节固件，另有服务号和块序号。 */
#define ECU_TRANSFER_DATA    240u

/* 返回 UDS 响应的字节数。返回 0 时不发送，reset 置位时在成功应答后复位。 */
typedef size_t (*ecu_uds_handler_t)(const uint8_t *req, size_t len, uint8_t *resp, bool *reset);

void EcuDiag_Init(ecu_uds_handler_t handler);
void EcuDiag_Poll(void);
void EcuDiag_WriteBe32(uint8_t *data, uint32_t value);
size_t EcuDiag_SlotData(uint8_t *out, size_t capacity, uint32_t running_base);

#endif
