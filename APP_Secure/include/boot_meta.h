/**
 * @file    boot_meta.h
 * @brief   启动元数据（存 FlexNVM 双备份）
 *
 * 打印约定（QT_APP 解析）：
 *   VER:slot=0,A=1,B=0,A_valid=1,B_valid=0
 *   RESUME:none
 *   RESUME:slot=1,off=2048,size=50000,seq=3,name=app.bin
 */
#ifndef BOOT_META_H_
#define BOOT_META_H_

#include <stdint.h>
#include "status.h"
#include "boot_partition.h"

#define BOOT_META_MAGIC           (0x4D455441u) /* 'META' */
#define BOOT_RESUME_MAGIC         (0x52534D45u) /* 'RSME' */
#define BOOT_RESUME_NAME_LEN      (64u)

typedef struct
{
  uint32_t magic;
  uint8_t  active_slot;   /* 0=A, 1=B */
  uint8_t  a_valid;
  uint8_t  b_valid;
  uint8_t  reserved;
  uint32_t a_version;
  uint32_t b_version;
  uint32_t a_size;
  uint32_t b_size;
  uint32_t a_crc32;
  uint32_t b_crc32;
  uint32_t seq;           /* 写次数，双备份选新 */
  uint32_t crc32;         /* 不含本字段 */
} boot_meta_t;

typedef struct
{
  uint32_t magic;
  uint8_t  valid;         /* 1=有断点 */
  uint8_t  slot;
  uint8_t  next_seq;      /* Ymodem 下一包序号 */
  uint8_t  reserved;
  uint32_t bytes_done;    /* 已写入字节 */
  uint32_t file_size;
  char     name[BOOT_RESUME_NAME_LEN];
  uint32_t crc32;
} boot_resume_t;

void              BootMeta_SetDefault(boot_meta_t *meta);
status_t          BootMeta_Load(boot_meta_t *meta);
status_t          BootMeta_Save(const boot_meta_t *meta);
uint32_t          BootMeta_GetActiveAddr(const boot_meta_t *meta);
uint8_t           BootMeta_IsSlotValid(const boot_meta_t *meta, uint8_t slot);
status_t          BootMeta_ActivateSlot(boot_meta_t *meta, uint8_t slot,
                                        uint32_t version, uint32_t size, uint32_t crc32);

status_t          BootResume_Load(boot_resume_t *resume);
status_t          BootResume_Save(const boot_resume_t *resume);
status_t          BootResume_Clear(void);

void              BootMeta_PrintVer(const boot_meta_t *meta);
void              BootResume_Print(const boot_resume_t *resume);

#endif /* BOOT_META_H_ */
