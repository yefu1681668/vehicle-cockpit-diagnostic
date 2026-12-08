/*
 * Flash 擦写读封装（P-Flash / FlexNVM 共用驱动）
 */
#ifndef FLASH_H_
#define FLASH_H_

#include <stdint.h>
#include "status.h"

#define FLASH_WRITE_UNIT_SIZE    (8u)

status_t Flash_Init(void);
status_t Flash_EraseSector(uint32_t addr, uint32_t size);
status_t Flash_Write(uint32_t addr, const uint8_t *data, uint32_t size);
void Flash_Read(uint32_t addr, uint8_t *buf, uint32_t size);

#endif /* FLASH_H_ */
