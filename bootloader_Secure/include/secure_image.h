/**
 * @file    secure_image.h
 * @brief   Secure Boot / 安全镜像校验接口
 *
 * - Boot 自身：读 FCSESTAT，确认片内对 Bootloader 的 CMAC 结果
 * - App 槽：校验槽尾 footer + 用 CSEc KEY_1 做整槽 CMAC VERIFY
 */
#ifndef SECURE_IMAGE_H_
#define SECURE_IMAGE_H_

#include <stdbool.h>
#include <stdint.h>

/**
 * Bootloader 是否已通过片内自主安全启动认证
 * （FCSESTAT 中 SB + BOK 均置位）
 */
bool SecureBoot_IsBootloaderAuthenticated(void);

/**
 * 在 App 认证通过后收尾：必要时发 BOOT_OK，置 BFN
 * @return true=允许跳转 App
 */
bool SecureBoot_Confirm(void);

/**
 * 校验指定 App 槽镜像（格式 + CSEc CMAC）
 * @param base        槽基址 APP_SLOT_A_BASE / APP_SLOT_B_BASE
 * @param image_size  非 NULL 时返回 footer 中的原始镜像长度
 * @return true=CMAC 通过且格式合法
 */
bool SecureImage_Verify(uint32_t base, uint32_t *image_size);

#endif /* SECURE_IMAGE_H_ */
