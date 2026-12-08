/**
 * @file    boot_jump.h
 * @brief   校验并跳转到 App 槽
 */
#ifndef BOOT_JUMP_H_
#define BOOT_JUMP_H_

#include <stdint.h>
#include "status.h"

status_t BootJump_IsImageValid(uint32_t app_base);
status_t BootJump_ToApp(uint32_t app_base);

#endif /* BOOT_JUMP_H_ */
