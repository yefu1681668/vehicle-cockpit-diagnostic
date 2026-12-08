/*
 * 技术探索者所有
 * 处理运行期 UDS 请求，返回诊断数据或安排复位进入 Bootloader。
 */

#include "app_uds.h"

#include "boot_meta.h"
#include "app_isotp.h"

#include <string.h>

#define UDS_SID_DSC                 0x10U
#define UDS_SID_ECURESET            0x11U
#define UDS_SID_RDBI                0x22U
#define UDS_SID_RDTCI               0x19U
#define UDS_SID_TP                  0x3EU
#define UDS_SID_NEG                 0x7FU

#define UDS_NRC_SNS                 0x11U
#define UDS_NRC_SFNS                0x12U
#define UDS_NRC_IMLOIF              0x13U
#define UDS_NRC_ROOR                0x31U
#define UDS_NRC_GPF                 0x72U

/* 这些 DID 对应项目联调所需的数据，包括设备标识、转速、会话和槽位。 */
#define UDS_DID_DEVICE_NAME         0x0100U
#define UDS_DID_ROLE                0x0101U
#define UDS_DID_RPM_X10             0x0200U
#define UDS_DID_ACTIVE_SESSION      0xF186U
#define UDS_DID_VIN                 0xF190U
#define UDS_DID_HW_VER              0xF191U
#define UDS_DID_SW_VER              0xF195U
#define UDS_DID_SERIAL              0xF18CU

static uint8_t s_session = 0x01U;
static uint16_t s_rpm_x10;
static uint32_t s_running_base;

void app_uds_set_rpm_x10(uint16_t rpm_x10)
{
  s_rpm_x10 = rpm_x10;
}

void app_uds_init(uint32_t running_base)
{
  s_running_base = running_base;
}

/* 否定响应的三个字节依次是 0x7F、原服务号和原因码。 */
static size_t uds_neg(uint8_t *resp, uint8_t sid, uint8_t nrc)
{
  resp[0] = UDS_SID_NEG;
  resp[1] = sid;
  resp[2] = nrc;
  return 3U;
}

static size_t uds_put_ascii(uint8_t *dst, const char *s)
{
  size_t n = strlen(s);
  memcpy(dst, s, n);
  return n;
}

static size_t uds_read_did(uint16_t did, uint8_t *out)
{
  switch (did) {
  case UDS_DID_DEVICE_NAME:
    return uds_put_ascii(out, "NEXUS-S32K144");
  case UDS_DID_ROLE:
    return uds_put_ascii(out, "BODY-ECU");
  /* 转速数据沿用 0x301 的两字节小端格式，方便上位机与仪表统一解析。 */
  case UDS_DID_RPM_X10:
    out[0] = (uint8_t)(s_rpm_x10 & 0xFFU);
    out[1] = (uint8_t)((s_rpm_x10 >> 8) & 0xFFU);
    return 2U;
  case UDS_DID_ACTIVE_SESSION:
    out[0] = s_session;
    return 1U;
  case UDS_DID_VIN:
    return uds_put_ascii(out, "NEXUSSK14DEMO0001");
  case UDS_DID_HW_VER:
    return uds_put_ascii(out, "S32K144-CAN");
  case UDS_DID_SW_VER:
    return uds_put_ascii(out, "V1.0.0");
  case UDS_DID_SERIAL:
    return uds_put_ascii(out, "S32K144-001");
  /* 由实际运行地址计算当前槽，回答上位机应写入哪个空闲槽。 */
  case ECU_DID_SLOT:
    return EcuDiag_SlotData(out, APP_ISOTP_MAX_PAYLOAD - 3U, s_running_base);
  default:
    return 0U;
  }
}

size_t app_uds_handle(const uint8_t *req, size_t req_len, uint8_t *resp, bool *reset)
{
  uint8_t sid;
  size_t n = 0U;

  if (req_len == 0U) {
    return 0U;
  }

  sid = req[0];

  switch (sid) {
  case UDS_SID_DSC: {
    uint8_t sub;
    if (req_len != 2U) {
      n = uds_neg(resp, sid, UDS_NRC_IMLOIF);
      break;
    }
    /* 用低 7 位解析会话号，支持默认、编程和扩展会话。 */
    sub = (uint8_t)(req[1] & 0x7FU);
    if ((sub != 0x01U) && (sub != 0x02U) && (sub != 0x03U)) {
      n = uds_neg(resp, sid, UDS_NRC_SFNS);
      break;
    }
    /* 10 02 先持久化编程请求。保存失败立即拒绝，成功后由诊断层应答并复位。 */
    if (sub == 0x02U) {
      if (BootMeta_RequestProgramming(s_running_base) != STATUS_SUCCESS) {
        n = uds_neg(resp, sid, UDS_NRC_GPF);
        break;
      }
      *reset = true;
    }
    s_session = sub;
    resp[0] = (uint8_t)(sid + 0x40U);
    resp[1] = sub;
    resp[2] = 0x00U;
    resp[3] = 0x32U;
    resp[4] = 0x01U;
    resp[5] = 0xF4U;
    n = 6U;
    break;
  }

  case UDS_SID_TP: {
    uint8_t sub;
    if (req_len != 2U) {
      n = uds_neg(resp, sid, UDS_NRC_IMLOIF);
      break;
    }
    sub = (uint8_t)(req[1] & 0x7FU);
    if (sub != 0x00U) {
      n = uds_neg(resp, sid, UDS_NRC_SFNS);
      break;
    }
    /* 3E 80 请求抑制正响应，返回 0 表示诊断层没有数据要发送。 */
    if ((req[1] & 0x80U) != 0U) {
      return 0U;
    }
    resp[0] = (uint8_t)(sid + 0x40U);
    resp[1] = 0x00U;
    n = 2U;
    break;
  }

  /* 先从请求的大端字段读 DID，再按该 DID 自己的数据格式生成响应。 */
  case UDS_SID_RDBI: {
    uint16_t did;
    size_t data_n;
    if (req_len != 3U) {
      n = uds_neg(resp, sid, UDS_NRC_IMLOIF);
      break;
    }
    did = (uint16_t)(((uint16_t)req[1] << 8) | req[2]);
    data_n = uds_read_did(did, resp + 3U);
    if (data_n == 0U) {
      n = uds_neg(resp, sid, UDS_NRC_ROOR);
      break;
    }
    resp[0] = (uint8_t)(sid + 0x40U);
    resp[1] = req[1];
    resp[2] = req[2];
    n = 3U + data_n;
    break;
  }

  /* 当前只提供 19 01 的联调响应，故障数量固定返回 0。 */
  case UDS_SID_RDTCI: {
    if (req_len != 3U) {
      n = uds_neg(resp, sid, UDS_NRC_IMLOIF);
      break;
    }
    if (req[1] != 0x01U) {
      n = uds_neg(resp, sid, UDS_NRC_SFNS);
      break;
    }
    resp[0] = (uint8_t)(sid + 0x40U);
    resp[1] = 0x01U;
    resp[2] = 0xFFU;
    resp[3] = 0x00U;
    resp[4] = 0x00U;
    resp[5] = 0x00U;
    n = 6U;
    break;
  }

  /* 此分支只支持复位响应格式，实际切换到 Bootloader 由 10 02 触发。 */
  case UDS_SID_ECURESET: {
    if (req_len != 2U) {
      n = uds_neg(resp, sid, UDS_NRC_IMLOIF);
      break;
    }
    if ((req[1] & 0x7FU) != 0x01U) {
      n = uds_neg(resp, sid, UDS_NRC_SFNS);
      break;
    }
    if ((req[1] & 0x80U) != 0U) {
      return 0U;
    }
    resp[0] = (uint8_t)(sid + 0x40U);
    resp[1] = 0x01U;
    n = 2U;
    break;
  }

  default:
    n = uds_neg(resp, sid, UDS_NRC_SNS);
    break;
  }

  return n;
}
