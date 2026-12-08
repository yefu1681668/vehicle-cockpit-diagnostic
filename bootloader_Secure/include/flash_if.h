/**
 * @file    flash_if.h
 * @brief   App 槽擦写接口（Ymodem 写入目标）
 */
#ifndef FLASH_IF_H_
#define FLASH_IF_H_

#include <stdint.h>
#include "status.h"
#include "boot_partition.h"

void     FLASH_If_Init(void);
void     FLASH_If_SetTarget(uint32_t slot_base);
/* erase_len：按扇区向上对齐；建议传实际镜像大小，避免整槽 224KB 擦太久导致 Ymodem ACK 超时 */
status_t FLASH_If_Erase(uint32_t start_addr, uint32_t erase_len);
status_t FLASH_If_Write(uint32_t dest, const uint8_t *data, uint32_t length);

uint32_t FLASH_If_GetTarget(void);

#endif /* FLASH_IF_H_ */
