/*
 * 技术探索者所有
 * 处理编程会话、空闲槽擦除、UDS 分块下载和镜像校验。
 */

#include "ecu_prog.h"
#include "boot_meta.h"
#include "can.h"
#include "flash.h"

#include <string.h>

#define NRC_SERVICE          0x11u
#define NRC_SUBFUNCTION      0x12u
#define NRC_FORMAT           0x13u
#define NRC_CONDITIONS       0x22u
#define NRC_SEQUENCE         0x24u
#define NRC_RANGE            0x31u
#define NRC_FLASH            0x72u
#define NRC_BLOCK_SEQUENCE   0x73u

#define PROGRAMMING_SESSION  0x02u
#define ERASE_ROUTINE        0x01u

/* 握手和数据传输必须按擦除、下载、传完、校验的顺序推进。 */
typedef enum {
    PROGRAM_IDLE,
    PROGRAM_ERASED,
    PROGRAM_DOWNLOADING,
    PROGRAM_TRANSFERRED,
    PROGRAM_VERIFIED
} prog_stage_t;

static prog_stage_t s_stage;
static uint8_t s_session = 0x01u;
static uint8_t s_slot;
static uint8_t s_next_block;
static uint32_t s_image_size;
static uint32_t s_received;
/* 缓存尚不足一个 Flash 写入单位的尾部数据，并记录上一块用于重发检查。 */
static uint8_t s_tail[FLASH_WRITE_UNIT_SIZE];
static uint8_t s_last_data[ECU_TRANSFER_DATA];
static size_t s_last_len;

static size_t Prog_Negative(uint8_t *resp, uint8_t sid, uint8_t nrc)
{
    resp[0] = 0x7Fu;
    resp[1] = sid;
    resp[2] = nrc;
    return 3u;
}

/* 下载地址、固件字节数、校验值和版本字段均按大端读取。 */
static uint32_t Prog_ReadBe32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24u) | ((uint32_t)data[1] << 16u)
        | ((uint32_t)data[2] << 8u) | data[3];
}

static bool Prog_Erase(void)
{
    boot_meta_t meta;
    BootMeta_Load(&meta);
    s_stage = PROGRAM_IDLE;
    s_slot = Boot_InactiveSlot(meta.active_slot);

    /* 擦除前先保存目标槽无效标记。中途复位时，半写入的镜像不能被选为启动目标。 */
    meta.flags = BOOT_FLAG_PROGRAMMING;
    BootMeta_SetImage(&meta, s_slot, false, 0u, 0u, 0u);
    if (BootMeta_Save(&meta) != STATUS_SUCCESS) {
        return false;
    }

    /* 擦除前先发 ISO-TP 单帧 03 7F 31 78，让上位机继续等待最终响应。 */
    const uint8_t pending[8] = { 0x03u, 0x7Fu, 0x31u, 0x78u };
    (void)CAN1_SendStd(ECU_DIAG_CAN_RESP_ID, pending, sizeof(pending));
    if (Flash_EraseSector(Boot_SlotBase(s_slot), APP_SLOT_SIZE) != STATUS_SUCCESS) {
        return false;
    }

    s_stage = PROGRAM_ERASED;
    return true;
}

static size_t Prog_Routine(const uint8_t *req, size_t len, uint8_t *resp)
{
    const uint8_t sid = 0x31u;
    if (len < 4u) {
        return Prog_Negative(resp, sid, NRC_FORMAT);
    }
    if (req[1] != ERASE_ROUTINE) {
        return Prog_Negative(resp, sid, NRC_SUBFUNCTION);
    }

    /* 按项目定义的例程号分派，FF00 用于擦除，0202 用于校验。 */
    uint16_t routine = (uint16_t)(((uint16_t)req[2] << 8u) | req[3]);
    if (routine == ECU_RID_ERASE) {
        if (len != 4u) {
            return Prog_Negative(resp, sid, NRC_FORMAT);
        }
        if (!Prog_Erase()) {
            return Prog_Negative(resp, sid, NRC_FLASH);
        }
    } else if (routine == ECU_RID_VERIFY) {
        if ((len != 8u) && (len != 12u)) {
            return Prog_Negative(resp, sid, NRC_FORMAT);
        }
        if ((s_stage != PROGRAM_TRANSFERRED) && (s_stage != PROGRAM_VERIFIED)) {
            return Prog_Negative(resp, sid, NRC_SEQUENCE);
        }

        uint32_t base = Boot_SlotBase(s_slot);
        /* 校验从 Flash 读取申报长度的字节，最后对齐填入的 0xFF 不参与 CRC。 */
        uint32_t crc = Prog_ReadBe32(&req[4]);
        uint32_t version = (len == 12u) ? Prog_ReadBe32(&req[8]) : 0u;
        if (!Boot_ImageValid(base, s_image_size) ||
            (Boot_Crc32((const volatile uint8_t *)(uintptr_t)base, s_image_size) != crc)) {
            return Prog_Negative(resp, sid, NRC_FLASH);
        }

        boot_meta_t meta;
        BootMeta_Load(&meta);
        uint32_t saved_version = (s_slot == APP_SLOT_A_INDEX) ? meta.a_version : meta.b_version;
        if ((s_stage != PROGRAM_VERIFIED) || (version != saved_version)) {
            BootMeta_SetImage(&meta, s_slot, true, s_image_size, crc, version);
            /* 镜像通过校验后标记为待试启动，已生效槽仍然保留。 */
            meta.flags = BOOT_FLAG_PENDING;
            if (BootMeta_Save(&meta) != STATUS_SUCCESS) {
                return Prog_Negative(resp, sid, NRC_FLASH);
            }
        }
        s_stage = PROGRAM_VERIFIED;
    } else {
        return Prog_Negative(resp, sid, NRC_RANGE);
    }

    resp[0] = 0x71u;
    memcpy(resp + 1u, req + 1u, 3u);
    return 4u;
}

static size_t Prog_Download(const uint8_t *req, size_t len, uint8_t *resp)
{
    const uint8_t sid = 0x34u;
    /* 本项目的 34 请求按 00 44 定义格式，地址和长度各用 4 字节。 */
    if ((len != 11u) || (req[1] != 0u) || (req[2] != 0x44u)) {
        return Prog_Negative(resp, sid, NRC_FORMAT);
    }
    if (s_stage != PROGRAM_ERASED) {
        return Prog_Negative(resp, sid, NRC_SEQUENCE);
    }
    /* 只接受刚擦除槽的基址，镜像长度必须在向量表和槽容量允许的范围内。 */
    uint32_t size = Prog_ReadBe32(&req[7]);
    if ((Prog_ReadBe32(&req[3]) != Boot_SlotBase(s_slot)) ||
        (size < 8u) || (size > APP_SLOT_SIZE)) {
        return Prog_Negative(resp, sid, NRC_RANGE);
    }

    s_image_size = size;
    s_received = 0u;
    s_next_block = 1u;
    s_last_len = 0u;
    s_stage = PROGRAM_DOWNLOADING;
    resp[0] = 0x74u;
    resp[1] = 0x20u;
    /* 最大块长度包含服务号与块号，240 字节固件对应 242 字节请求。 */
    resp[2] = (uint8_t)((ECU_TRANSFER_DATA + 2u) >> 8u);
    resp[3] = (uint8_t)(ECU_TRANSFER_DATA + 2u);
    return 4u;
}

static bool Prog_WriteBlock(const uint8_t *data, size_t len)
{
    uint8_t bytes[ECU_TRANSFER_DATA + FLASH_WRITE_UNIT_SIZE];
    /* 累计接收长度的低 3 位是上一块暂存在 RAM 的字节数。 */
    uint32_t carry = s_received % FLASH_WRITE_UNIT_SIZE;
    size_t filled = carry + len;
    size_t aligned = filled & ~(size_t)(FLASH_WRITE_UNIT_SIZE - 1u);
    memcpy(bytes, s_tail, carry);
    memcpy(bytes + carry, data, len);

    /* 只有最后一块才用 0xFF 补齐剩余位置，避免在镜像中间插入填充。 */
    if (((s_received + len) == s_image_size) && (filled != aligned)) {
        aligned += FLASH_WRITE_UNIT_SIZE;
        memset(bytes + filled, 0xFF, aligned - filled);
        filled = aligned;
    }

    /* 回退至已经写完的 8 字节边界，从之前的尾部数据接着写。 */
    uint32_t write_at = Boot_SlotBase(s_slot) + s_received - carry;
    if ((aligned != 0u) && (Flash_Write(write_at, bytes, aligned) != STATUS_SUCCESS)) {
        return false;
    }

    memcpy(s_tail, bytes + aligned, filled - aligned);
    return true;
}

static size_t Prog_Transfer(const uint8_t *req, size_t len, uint8_t *resp)
{
    const uint8_t sid = 0x36u;
    if ((len < 3u) || (len > ECU_TRANSFER_DATA + 2u)) {
        return Prog_Negative(resp, sid, NRC_FORMAT);
    }
    if (s_stage != PROGRAM_DOWNLOADING) {
        return Prog_Negative(resp, sid, NRC_SEQUENCE);
    }

    /* 首块号为 1，后续按 uint8_t 递增并回绕。 */
    uint8_t block = req[1];
    size_t length = len - 2u;
    /* 新块正常写入。上一块原样重发时只回确认，避免重复编程。 */
    if (block == s_next_block) {
        if (length > s_image_size - s_received) {
            return Prog_Negative(resp, sid, NRC_RANGE);
        }
        if (!Prog_WriteBlock(req + 2u, length)) {
            /* 编程失败可能已经改动部分 Flash。回到空闲状态，下次先重新擦除。 */
            s_stage = PROGRAM_IDLE;
            return Prog_Negative(resp, sid, NRC_FLASH);
        }
        s_received += length;
        ++s_next_block;
        s_last_len = length;
        memcpy(s_last_data, req + 2u, length);
    } else if ((block != (uint8_t)(s_next_block - 1u)) || (length != s_last_len) ||
               (memcmp(s_last_data, req + 2u, length) != 0)) {
        return Prog_Negative(resp, sid, NRC_BLOCK_SEQUENCE);
    }

    resp[0] = 0x76u;
    resp[1] = block;
    return 2u;
}

size_t EcuProg_Handle(const uint8_t *req, size_t len, uint8_t *resp, bool *reset)
{
    if (len == 0u) {
        return 0u;
    }
    uint8_t sid = req[0];
    /* 擦除、请求下载、传输数据和结束传输只在编程会话中接受。 */
    if (((sid == 0x31u) || (sid == 0x34u) || (sid == 0x36u) || (sid == 0x37u)) &&
        (s_session != PROGRAMMING_SESSION)) {
        return Prog_Negative(resp, sid, NRC_CONDITIONS);
    }

    switch (sid) {
    case 0x10u: {
        if (len != 2u) {
            return Prog_Negative(resp, sid, NRC_FORMAT);
        }
        uint8_t sub = req[1] & 0x7Fu;
        if ((sub < 1u) || (sub > 3u)) {
            return Prog_Negative(resp, sid, NRC_SUBFUNCTION);
        }
        if (sub != s_session) {
            s_stage = PROGRAM_IDLE;
        }
        s_session = sub;
        const uint8_t response[] = { 0x50u, sub, 0u, 0x32u, 0x01u, 0xF4u };
        memcpy(resp, response, sizeof(response));
        return sizeof(response);
    }
    case 0x11u: {
        if (len != 2u) {
            return Prog_Negative(resp, sid, NRC_FORMAT);
        }
        if (req[1] != 0x01u) {
            return Prog_Negative(resp, sid, NRC_SUBFUNCTION);
        }
        /* 复位前清除驻留请求，让下次启动重新选槽。待试启动标志保持原值。 */
        boot_meta_t meta;
        BootMeta_Load(&meta);
        if ((meta.flags & BOOT_FLAG_PROGRAMMING) != 0u) {
            meta.flags &= (uint8_t)~BOOT_FLAG_PROGRAMMING;
            if (BootMeta_Save(&meta) != STATUS_SUCCESS) {
                return Prog_Negative(resp, sid, NRC_FLASH);
            }
        }
        resp[0] = 0x51u;
        resp[1] = 0x01u;
        *reset = true;
        return 2u;
    }
    case 0x22u:
        if (len != 3u) {
            return Prog_Negative(resp, sid, NRC_FORMAT);
        }
        if ((((uint16_t)req[1] << 8u) | req[2]) != ECU_DID_SLOT) {
            return Prog_Negative(resp, sid, NRC_RANGE);
        }
        resp[0] = 0x62u;
        resp[1] = req[1];
        resp[2] = req[2];
        return 3u + EcuDiag_SlotData(resp + 3u, 10u, BOOT_FLASH_BASE);
    case 0x31u:
        return Prog_Routine(req, len, resp);
    case 0x34u:
        return Prog_Download(req, len, resp);
    case 0x36u:
        return Prog_Transfer(req, len, resp);
    case 0x37u:
        if (len != 1u) {
            return Prog_Negative(resp, sid, NRC_FORMAT);
        }
        /* 结束传输只确认接收长度，镜像校验由 0202 例程完成。 */
        if (s_stage != PROGRAM_TRANSFERRED) {
            if ((s_stage != PROGRAM_DOWNLOADING) || (s_received != s_image_size)) {
                return Prog_Negative(resp, sid, NRC_SEQUENCE);
            }
            s_stage = PROGRAM_TRANSFERRED;
        }
        resp[0] = 0x77u;
        return 1u;
    case 0x3Eu:
        if (len != 2u) {
            return Prog_Negative(resp, sid, NRC_FORMAT);
        }
        if ((req[1] & 0x7Fu) != 0u) {
            return Prog_Negative(resp, sid, NRC_SUBFUNCTION);
        }
        if ((req[1] & 0x80u) != 0u) {
            return 0u;
        }
        resp[0] = 0x7Eu;
        resp[1] = 0u;
        return 2u;
    default:
        return Prog_Negative(resp, sid, NRC_SERVICE);
    }
}
