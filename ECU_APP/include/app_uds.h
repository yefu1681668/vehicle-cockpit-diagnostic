/*
 * 技术探索者所有
 * APP 的 UDS 入口和运行数据更新接口。
 */

#ifndef APP_UDS_H_
#define APP_UDS_H_

#include "ecu_diag.h"

/* 保存当前运行基址，供查询槽位和请求进入编程会话时使用。 */
void app_uds_init(uint32_t running_base);
/* 更新 DID 0x0200 的转速原始值，每单位为 100 RPM。 */
void app_uds_set_rpm_x10(uint16_t rpm_x10);
size_t app_uds_handle(const uint8_t *req, size_t req_len, uint8_t *resp, bool *reset);

#endif
