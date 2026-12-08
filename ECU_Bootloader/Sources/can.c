/*
 * 技术探索者所有
 * FlexCAN1 诊断接收、帧队列和标准帧发送。
 */

#include "can.h"
#include "can_pal1.h"
#include "ecu_diag.h"

#include <string.h>

#define CAN_RX_DEPTH       48u
#define CAN_TX_TIMEOUT_MS  15u

/* CAN PAL 会保留邮箱配置的指针，配置对象需在邮箱整个使用期间有效。 */
static const can_buff_config_t s_classic_std = {
    .idType = CAN_MSG_ID_STD
};
static can_message_t s_mailbox;
static can_message_t s_rx_queue[CAN_RX_DEPTH];
static volatile uint8_t s_rx_head;
static volatile uint8_t s_rx_tail;
static bool s_initialized;

/* 接收完成回调只把合法的诊断帧放入队列，ISO-TP 组包交给主循环。 */
static void CAN1_Callback(uint32_t instance, can_event_t event, uint32_t mailbox, void *state)
{
    (void)instance;
    (void)state;
    if ((event != CAN_EVENT_RX_COMPLETE) || (mailbox != CAN1_RX_MAILBOX)) {
        return;
    }

    uint8_t head = s_rx_head;
    /* 保留一个空位置区分队列满与空。队列满时丢弃本次新帧。 */
    uint8_t next = (uint8_t)((head + 1u) % CAN_RX_DEPTH);
    if ((next != s_rx_tail) && (s_mailbox.id == ECU_DIAG_CAN_REQ_ID) &&
        (s_mailbox.length <= 8u) && ((s_mailbox.cs & (CAN_WMBn_CS_IDE_MASK | CAN_WMBn_CS_RTR_MASK)) == 0u)) {
        s_rx_queue[head] = s_mailbox;
        /* 先写完整帧，再发布新的写位置，避免主循环先读到尚未写完的槽。 */
        __asm volatile("dmb" ::: "memory");
        s_rx_head = next;
    }
    /* 当前接收已完成。重新启动邮箱接收，等待下一帧。 */
    (void)CAN_Receive(&can_pal1_instance, CAN1_RX_MAILBOX, &s_mailbox);
}

status_t CAN1_AppInit(void)
{
    status_t status = CAN_Init(&can_pal1_instance, &can_pal1_Config0);
    if (status != STATUS_SUCCESS) {
        return status;
    }
    /* 用标准帧精确过滤 0x7E0。APP 的 0x301 用于主动发送。 */
    status = CAN_ConfigRxBuff(&can_pal1_instance, CAN1_RX_MAILBOX, &s_classic_std, ECU_DIAG_CAN_REQ_ID);
    if (status == STATUS_SUCCESS) {
        status = CAN_SetRxFilter(&can_pal1_instance, CAN_MSG_ID_STD, CAN1_RX_MAILBOX, 0x7FFu);
    }
    if (status == STATUS_SUCCESS) {
        status = CAN_ConfigTxBuff(&can_pal1_instance, CAN1_TX_MAILBOX, &s_classic_std);
    }
    if (status == STATUS_SUCCESS) {
        CAN_InstallEventCallback(&can_pal1_instance, CAN1_Callback, NULL);
        status = CAN_Receive(&can_pal1_instance, CAN1_RX_MAILBOX, &s_mailbox);
    }
    if (status != STATUS_SUCCESS) {
        (void)CAN_Deinit(&can_pal1_instance);
    }
    s_initialized = status == STATUS_SUCCESS;
    return status;
}

status_t CAN1_SendStd(uint32_t id, const uint8_t *data, uint8_t len)
{
    if (!s_initialized || (id > 0x7FFu) || (data == NULL) || (len == 0u) || (len > 8u)) {
        return STATUS_ERROR;
    }
    can_message_t frame = { .id = id, .length = len };
    memcpy(frame.data, data, len);
    /* 发送结果交给调用方。诊断层用它决定是否已成功发出复位前的响应。 */
    return CAN_SendBlocking(&can_pal1_instance, CAN1_TX_MAILBOX, &frame, CAN_TX_TIMEOUT_MS);
}

uint8_t CAN1_PollRx(can_message_t *msg)
{
    uint8_t tail = s_rx_tail;
    if (tail == s_rx_head) {
        return 0u;
    }
    __asm volatile("dmb" ::: "memory");
    /* 读完这一帧再推进读位置，防止回调提前复用该位置。 */
    *msg = s_rx_queue[tail];
    __asm volatile("dmb" ::: "memory");
    s_rx_tail = (uint8_t)((tail + 1u) % CAN_RX_DEPTH);
    return 1u;
}
