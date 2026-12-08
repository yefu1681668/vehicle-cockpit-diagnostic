/**
 * 技术探索者所有
 * @file    app_isotp.h
 * @brief   精简 ISO-TP (ISO 15765-2) 经典 CAN，供诊断网关 / ECU 使用
 */
#ifndef APP_ISOTP_H
#define APP_ISOTP_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

#define APP_ISOTP_MAX_PAYLOAD   256U

typedef enum {
  APP_ISOTP_OK = 0,
  APP_ISOTP_BUSY = 1,
  APP_ISOTP_TIMEOUT = -1,
  APP_ISOTP_OVERFLOW = -2,
  APP_ISOTP_ERROR = -3
} app_isotp_status_t;

typedef int (*app_isotp_can_tx_fn)(uint16_t std_id, const uint8_t *data, uint8_t len,
                                   void *user);

typedef struct {
  uint16_t tx_id;               /* 本端发送的 CAN ID */
  uint16_t rx_id;               /* 本端接收的 CAN ID */
  app_isotp_can_tx_fn can_tx;
  void *user;

  /* 接收状态，保存组包缓冲、预期长度和超时。 */
  uint8_t  rx_buf[APP_ISOTP_MAX_PAYLOAD];
  uint16_t rx_len;
  uint16_t rx_expected;
  uint8_t  rx_seq;
  uint8_t  rx_active;
  uint8_t  rx_done;
  uint32_t rx_deadline_ms;

  /* 发送状态，记录等待流控、当前偏移、连续帧序号和超时。 */
  const uint8_t *tx_ptr;
  uint16_t tx_len;
  uint16_t tx_index;
  uint8_t  tx_seq;
  uint8_t  tx_active;
  uint8_t  tx_wait_fc;
  uint8_t  tx_bs;               /* 当前流控允许发送的剩余帧数。0 表示不限制。 */
  uint8_t  tx_stmin;
  uint32_t tx_next_cf_ms;
  uint32_t tx_deadline_ms;
} app_isotp_t;

void app_isotp_init(app_isotp_t *link, uint16_t tx_id, uint16_t rx_id,
                    app_isotp_can_tx_fn can_tx, void *user);

/** 启动发送。多帧时持续调用 app_isotp_poll，发送结束前保持 data 有效。 */
app_isotp_status_t app_isotp_send(app_isotp_t *link, const uint8_t *data, uint16_t len,
                                  uint32_t now_ms);

/** 喂入匹配 rx_id 的 CAN 数据帧（仅 data[0..dlc)） */
void app_isotp_on_can(app_isotp_t *link, const uint8_t *data, uint8_t dlc, uint32_t now_ms);

/** 推进 TX 状态机 / 超时 */
void app_isotp_poll(app_isotp_t *link, uint32_t now_ms);

uint8_t app_isotp_tx_busy(const app_isotp_t *link);
uint8_t app_isotp_rx_ready(const app_isotp_t *link);
uint16_t app_isotp_rx_copy(app_isotp_t *link, uint8_t *out, uint16_t cap);
void app_isotp_rx_clear(app_isotp_t *link);
/** 中止进行中的 TX/RX（超时清理） */
void app_isotp_abort(app_isotp_t *link);

#ifdef __cplusplus
}
#endif

#endif /* APP_ISOTP_H */
