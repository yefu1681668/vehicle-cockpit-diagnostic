/*
 * 技术探索者所有
 * CAN1 收发封装
 * MCU: PTA12=CAN1_RX, PTA13=CAN1_TX
 * 外接收发器: TXD<->PTA13, RXD<->PTA12, CANH/CANL 接总线
 */
#ifndef CAN_H_
#define CAN_H_

#include <stdint.h>
#include "status.h"
#include "can_pal.h"

#define CAN1_RX_MAILBOX   (0UL)
#define CAN1_TX_MAILBOX   (1UL)

status_t CAN1_AppInit(void);
status_t CAN1_SendStd(uint32_t id, const uint8_t *data, uint8_t len);
/* 取出一条已排队的诊断帧，返回 1 表示有帧，0 表示队列为空。 */
uint8_t CAN1_PollRx(can_message_t *msg);

#endif /* CAN_H_ */
