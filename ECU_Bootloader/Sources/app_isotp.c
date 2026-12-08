/**
 * 技术探索者所有
 * @file    app_isotp.c
 * @brief   ISO-TP 最小实现：SF/FF/CF/FC，BS=0，STmin 按对端 FC
 */
#include "app_isotp.h"

#include <string.h>

#define ISOTP_N_TIMEOUT_MS   1000U
#define ISOTP_FC_CTS         0x30U

static void isotp_pad(uint8_t frame[8], uint8_t used)
{
  uint8_t i;
  for (i = used; i < 8U; i++) {
    frame[i] = 0x00U;
  }
}

static int isotp_tx_frame(app_isotp_t *link, const uint8_t frame[8], uint8_t len)
{
  if ((link == NULL) || (link->can_tx == NULL)) {
    return -1;
  }
  return link->can_tx(link->tx_id, frame, len, link->user);
}

static void isotp_send_fc(app_isotp_t *link)
{
  uint8_t frame[8];
  memset(frame, 0, sizeof(frame));
  frame[0] = ISOTP_FC_CTS; /* 允许发送连续帧，下一字节是块大小。 */
  frame[1] = 0x00U;       /* BS=0，接收完剩余数据前无需再次请求流控。 */
  frame[2] = 0x00U;       /* STmin=0，不要求额外的帧间隔。 */
  (void)isotp_tx_frame(link, frame, 8U);
}

void app_isotp_init(app_isotp_t *link, uint16_t tx_id, uint16_t rx_id,
                    app_isotp_can_tx_fn can_tx, void *user)
{
  if (link == NULL) {
    return;
  }
  memset(link, 0, sizeof(*link));
  link->tx_id = tx_id;
  link->rx_id = rx_id;
  link->can_tx = can_tx;
  link->user = user;
}

uint8_t app_isotp_tx_busy(const app_isotp_t *link)
{
  return ((link != NULL) && (link->tx_active != 0U)) ? 1U : 0U;
}

uint8_t app_isotp_rx_ready(const app_isotp_t *link)
{
  return ((link != NULL) && (link->rx_done != 0U)) ? 1U : 0U;
}

void app_isotp_rx_clear(app_isotp_t *link)
{
  if (link == NULL) {
    return;
  }
  link->rx_done = 0U;
  link->rx_active = 0U;
  link->rx_len = 0U;
  link->rx_expected = 0U;
}

void app_isotp_abort(app_isotp_t *link)
{
  if (link == NULL) {
    return;
  }
  link->tx_active = 0U;
  link->tx_wait_fc = 0U;
  app_isotp_rx_clear(link);
}

uint16_t app_isotp_rx_copy(app_isotp_t *link, uint8_t *out, uint16_t cap)
{
  uint16_t n;
  if ((link == NULL) || (out == NULL) || (link->rx_done == 0U)) {
    return 0U;
  }
  n = link->rx_len;
  if (n > cap) {
    n = cap;
  }
  memcpy(out, link->rx_buf, n);
  app_isotp_rx_clear(link);
  return n;
}

app_isotp_status_t app_isotp_send(app_isotp_t *link, const uint8_t *data, uint16_t len,
                                  uint32_t now_ms)
{
  uint8_t frame[8];

  if ((link == NULL) || (data == NULL) || (len == 0U) || (len > APP_ISOTP_MAX_PAYLOAD)) {
    return APP_ISOTP_ERROR;
  }
  if (link->tx_active != 0U) {
    return APP_ISOTP_BUSY;
  }

  /* 经典 CAN 单帧留 1 字节存长度，最多携带 7 字节 UDS 数据。 */
  if (len <= 7U) {
    memset(frame, 0, sizeof(frame));
    frame[0] = (uint8_t)(0x00U | (len & 0x0FU));
    memcpy(&frame[1], data, len);
    isotp_pad(frame, (uint8_t)(1U + len));
    if (isotp_tx_frame(link, frame, 8U) != 0) {
      return APP_ISOTP_ERROR;
    }
    return APP_ISOTP_OK;
  }

  /* 首帧携带总长度，后面放 6 字节 UDS 数据。 */
  memset(frame, 0, sizeof(frame));
  frame[0] = (uint8_t)(0x10U | ((len >> 8) & 0x0FU));
  frame[1] = (uint8_t)(len & 0xFFU);
  memcpy(&frame[2], data, 6U);
  if (isotp_tx_frame(link, frame, 8U) != 0) {
    return APP_ISOTP_ERROR;
  }

  /* 多帧发送保留调用方数据指针，等流控到来后由轮询函数继续发送。 */
  link->tx_ptr = data;
  link->tx_len = len;
  link->tx_index = 6U;
  link->tx_seq = 1U;
  link->tx_active = 1U;
  link->tx_wait_fc = 1U;
  link->tx_bs = 0U;
  link->tx_stmin = 0U;
  link->tx_deadline_ms = now_ms + ISOTP_N_TIMEOUT_MS;
  link->tx_next_cf_ms = now_ms;
  return APP_ISOTP_OK;
}

static void isotp_send_cf(app_isotp_t *link, uint32_t now_ms)
{
  uint8_t frame[8];
  uint16_t remain;
  uint8_t ncopy;

  if ((link->tx_active == 0U) || (link->tx_wait_fc != 0U)) {
    return;
  }
  /* 使用相对时间差判断是否到达下一帧的发送时间。 */
  if ((int32_t)(now_ms - link->tx_next_cf_ms) < 0) {
    return;
  }

  remain = (uint16_t)(link->tx_len - link->tx_index);
  ncopy = (remain > 7U) ? 7U : (uint8_t)remain;

  memset(frame, 0, sizeof(frame));
  frame[0] = (uint8_t)(0x20U | (link->tx_seq & 0x0FU));
  memcpy(&frame[1], &link->tx_ptr[link->tx_index], ncopy);
  isotp_pad(frame, (uint8_t)(1U + ncopy));
  if (isotp_tx_frame(link, frame, 8U) != 0) {
    link->tx_active = 0U;
    return;
  }

  link->tx_index = (uint16_t)(link->tx_index + ncopy);
  link->tx_seq = (uint8_t)((link->tx_seq + 1U) & 0x0FU);
  link->tx_deadline_ms = now_ms + ISOTP_N_TIMEOUT_MS;
  link->tx_next_cf_ms = now_ms + (uint32_t)link->tx_stmin;

  if (link->tx_index >= link->tx_len) {
    link->tx_active = 0U;
    return;
  }

  /* 接收方规定了块大小时，发完本批连续帧后等待下一条流控。 */
  if (link->tx_bs != 0U) {
    link->tx_bs--;
    if (link->tx_bs == 0U) {
      link->tx_wait_fc = 1U;
      link->tx_deadline_ms = now_ms + ISOTP_N_TIMEOUT_MS;
    }
  }
}

void app_isotp_poll(app_isotp_t *link, uint32_t now_ms)
{
  if (link == NULL) {
    return;
  }

  if ((link->tx_active != 0U) &&
      ((int32_t)(now_ms - link->tx_deadline_ms) >= 0)) {
    link->tx_active = 0U;
    link->tx_wait_fc = 0U;
  }

  if ((link->rx_active != 0U) &&
      ((int32_t)(now_ms - link->rx_deadline_ms) >= 0)) {
    link->rx_active = 0U;
    link->rx_len = 0U;
  }

  if ((link->tx_active != 0U) && (link->tx_wait_fc == 0U)) {
    isotp_send_cf(link, now_ms);
  }
}

void app_isotp_on_can(app_isotp_t *link, const uint8_t *data, uint8_t dlc, uint32_t now_ms)
{
  uint8_t pci;
  uint8_t type;

  if ((link == NULL) || (data == NULL) || (dlc == 0U)) {
    return;
  }

  /* PCI 高四位表示帧类型，低四位按类型表示长度、序号或流控状态。 */
  pci = data[0];
  type = (uint8_t)(pci >> 4);

  if (type == 0x0U) {
    /* 单帧，按 PCI 指明的长度提取完整数据。 */
    uint8_t sf_len = (uint8_t)(pci & 0x0FU);
    if ((sf_len == 0U) || (sf_len > 7U) || (dlc < (uint8_t)(1U + sf_len))) {
      return;
    }
    memcpy(link->rx_buf, &data[1], sf_len);
    link->rx_len = sf_len;
    link->rx_expected = sf_len;
    link->rx_active = 0U;
    link->rx_done = 1U;
    return;
  }

  if (type == 0x1U) {
    /* 首帧，记录总长度并开始收集后续连续帧。 */
    uint16_t ff_len;
    if (dlc < 8U) {
      return;
    }
    ff_len = (uint16_t)(((uint16_t)(pci & 0x0FU) << 8) | data[1]);
    if ((ff_len < 8U) || (ff_len > APP_ISOTP_MAX_PAYLOAD)) {
      return;
    }
    memcpy(link->rx_buf, &data[2], 6U);
    link->rx_len = 6U;
    link->rx_expected = ff_len;
    link->rx_seq = 1U;
    link->rx_active = 1U;
    link->rx_done = 0U;
    link->rx_deadline_ms = now_ms + ISOTP_N_TIMEOUT_MS;
    /* 接收首帧后回流控帧，给对方发送后续连续帧的许可。 */
    isotp_send_fc(link);
    return;
  }

  if (type == 0x2U) {
    /* 连续帧，校验序号并接到已有数据后面。 */
    uint8_t seq = (uint8_t)(pci & 0x0FU);
    uint16_t remain;
    uint8_t ncopy;
    if (link->rx_active == 0U) {
      return;
    }
    /* 序号不连续时终止本次组包，防止把错误数据交给 UDS。 */
    if (seq != link->rx_seq) {
      link->rx_active = 0U;
      return;
    }
    remain = (uint16_t)(link->rx_expected - link->rx_len);
    ncopy = (remain > 7U) ? 7U : (uint8_t)remain;
    if (dlc < (uint8_t)(1U + ncopy)) {
      link->rx_active = 0U;
      return;
    }
    memcpy(&link->rx_buf[link->rx_len], &data[1], ncopy);
    link->rx_len = (uint16_t)(link->rx_len + ncopy);
    link->rx_seq = (uint8_t)((link->rx_seq + 1U) & 0x0FU);
    link->rx_deadline_ms = now_ms + ISOTP_N_TIMEOUT_MS;
    if (link->rx_len >= link->rx_expected) {
      link->rx_len = link->rx_expected;
      link->rx_active = 0U;
      /* 收到首帧声明长度后才允许诊断层取出完整请求。 */
      link->rx_done = 1U;
    }
    return;
  }

  if (type == 0x3U) {
    /* 流控帧，为本端多帧发送设置块大小和间隔。 */
    uint8_t fs = (uint8_t)(pci & 0x0FU);
    if ((link->tx_active == 0U) || (link->tx_wait_fc == 0U)) {
      return;
    }
    if (fs != 0x0U) {
      /* 当前实现收到等待或溢出通知时结束本次发送。 */
      link->tx_active = 0U;
      link->tx_wait_fc = 0U;
      return;
    }
    link->tx_bs = (dlc >= 2U) ? data[1] : 0U;
    link->tx_stmin = (dlc >= 3U) ? data[2] : 0U;
    if (link->tx_stmin > 0x7FU) {
      /* 对 0xF1～0xF9 等大于 0x7F 的值，当前实现统一按 1 ms 处理。 */
      link->tx_stmin = 1U;
    }
    link->tx_wait_fc = 0U;
    link->tx_deadline_ms = now_ms + ISOTP_N_TIMEOUT_MS;
    link->tx_next_cf_ms = now_ms;
    return;
  }
}
