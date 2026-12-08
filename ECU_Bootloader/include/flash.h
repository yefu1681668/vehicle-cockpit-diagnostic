/*
 * 技术探索者所有
 * Flash 擦写读封装（P-Flash / FlexNVM 共用驱动）
 */
#ifndef FLASH_H_
#define FLASH_H_

#include <stdint.h>
#include <stdbool.h>
#include "status.h"

/* Flash 的编程单位为 8 字节，擦除按相应区域的扇区边界进行。 */
#define FLASH_WRITE_UNIT_SIZE    (8u)

status_t Flash_Init(void);
/* 检查初始化是否成功，以及 D-Flash 容量是否至少为指定字节数。 */
bool Flash_HasDataSpace(uint32_t size);
status_t Flash_EraseSector(uint32_t addr, uint32_t size);
status_t Flash_Write(uint32_t addr, const uint8_t *data, uint32_t size);
void Flash_Read(uint32_t addr, uint8_t *buf, uint32_t size);

#endif /* FLASH_H_ */
