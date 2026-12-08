/*
 * 技术探索者所有
 * Bootloader 到 APP 的跳转接口。
 */

#ifndef BOOT_JUMP_H_
#define BOOT_JUMP_H_

#include <stdint.h>

/* 调用前先验证槽位镜像。根据槽首向量表切换栈和入口，调用后不返回。 */
void BootJump_ToApp(uint32_t base) __attribute__((noreturn));

#endif
