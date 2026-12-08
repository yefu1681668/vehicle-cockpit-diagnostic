/*
 * 技术探索者所有
 * 在 CAN 队列、ISO-TP 收发和 UDS 业务回调之间传递数据。
 */

#include "ecu_diag.h"
#include "app_isotp.h"
#include "boot_meta.h"
#include "can.h"
#include "osif.h"
#include "system_S32K144.h"

static app_isotp_t s_link;
static uint8_t s_req[APP_ISOTP_MAX_PAYLOAD];
/* 多帧发送期间，ISO-TP 持有响应缓冲的指针。发送结束前不能覆盖该缓冲。 */
static uint8_t s_resp[APP_ISOTP_MAX_PAYLOAD];
static ecu_uds_handler_t s_handler;

static int Diag_Send(uint16_t id, const uint8_t *data, uint8_t len, void *user)
{
    (void)user;
    return (CAN1_SendStd(id, data, len) == STATUS_SUCCESS) ? 0 : -1;
}

void EcuDiag_Init(ecu_uds_handler_t handler)
{
    /* 两个工程复用传输层。APP 注册普通诊断服务，Bootloader 注册编程处理函数。 */
    s_handler = handler;
    app_isotp_init(&s_link, ECU_DIAG_CAN_RESP_ID, ECU_DIAG_CAN_REQ_ID, Diag_Send, NULL);
}

void EcuDiag_Poll(void)
{
    can_message_t frame;
    uint32_t now = OSIF_GetMilliseconds();
    /* 先推进连续帧发送和超时处理，再从 CAN 队列取新收到的帧。 */
    app_isotp_poll(&s_link, now);
    while (!app_isotp_rx_ready(&s_link) && CAN1_PollRx(&frame)) {
        if (frame.id == ECU_DIAG_CAN_REQ_ID) {
            app_isotp_on_can(&s_link, frame.data, frame.length, now);
        }
    }
    /* 已有响应在发送或请求还未组完整时，等下一轮主循环。 */
    if (app_isotp_tx_busy(&s_link) || !app_isotp_rx_ready(&s_link)) {
        return;
    }

    bool reset = false;
    uint16_t len = app_isotp_rx_copy(&s_link, s_req, sizeof(s_req));
    /* 回调返回响应长度，需要复位的分支同时置位 reset。 */
    size_t reply = s_handler(s_req, len, s_resp, &reset);
    if ((reply != 0u) &&
        (app_isotp_send(&s_link, s_resp, (uint16_t)reply, now) == APP_ISOTP_OK) && reset) {
        /* 两个复位响应都能装进 CAN 单帧。阻塞发送成功后给网关 80 ms 转发，再复位。 */
        OSIF_TimeDelay(80u);
        SystemSoftwareReset();
    }
}

void EcuDiag_WriteBe32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)(value >> 24u);
    data[1] = (uint8_t)(value >> 16u);
    data[2] = (uint8_t)(value >> 8u);
    data[3] = (uint8_t)value;
}

size_t EcuDiag_SlotData(uint8_t *out, size_t capacity, uint32_t running_base)
{
    if (capacity < 10u) {
        return 0u;
    }
    boot_meta_t meta;
    BootMeta_Load(&meta);
    /* Bootloader 以生效记录为准，APP 以实际运行地址为准。 */
    uint8_t active = meta.active_slot;
    if (running_base == APP_SLOT_A_BASE) {
        active = APP_SLOT_A_INDEX;
    } else if (running_base == APP_SLOT_B_BASE) {
        active = APP_SLOT_B_INDEX;
    }

    uint8_t inactive = Boot_InactiveSlot(active);
    /* DID F010 的数据依次为 1 字节空闲槽、4 字节基址、4 字节容量、1 字节当前槽。 */
    out[0] = inactive;
    EcuDiag_WriteBe32(&out[1], Boot_SlotBase(inactive));
    EcuDiag_WriteBe32(&out[5], APP_SLOT_SIZE);
    out[9] = active;
    return 10u;
}
