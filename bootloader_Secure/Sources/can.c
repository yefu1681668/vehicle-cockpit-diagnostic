/*
 * CAN1 收发封装（FlexCAN1 + can_pal1）
 */
#include "Cpu.h"
#include "can_pal1.h"
#include "can_pal.h"
#include "can.h"

static can_message_t s_rxMsg;
static volatile uint8_t s_rxFlag = 0u;
static uint8_t s_inited = 0u;

/* 接收完成回调：数据已在 s_rxMsg，置位后再重新挂接接收 */
static void CAN1_Callback(uint32_t instance, can_event_t event, uint32_t buffIdx, void *flexcanState)
{
	(void)instance;
	(void)buffIdx;
	(void)flexcanState;

	if (event == CAN_EVENT_RX_COMPLETE)
	{
		s_rxFlag = 1u;
		CAN_Receive(&can_pal1_instance, CAN1_RX_MAILBOX, &s_rxMsg);
	}
}

status_t CAN1_AppInit(void)
{
	status_t ret;
	can_buff_config_t rxCfg = {
		.enableFD = false,
		.enableBRS = false,
		.fdPadding = 0U,
		.idType = CAN_MSG_ID_STD,
		.isRemote = false
	};
	can_buff_config_t txCfg = {
		.enableFD = false,
		.enableBRS = false,
		.fdPadding = 0U,
		.idType = CAN_MSG_ID_STD,
		.isRemote = false
	};

	ret = CAN_Init(&can_pal1_instance, &can_pal1_Config0);
	if (ret != STATUS_SUCCESS)
	{
		return ret;
	}

	/* 过滤器 ID=0，掩码=0：接收全部标准帧 */
	ret = CAN_ConfigRxBuff(&can_pal1_instance, CAN1_RX_MAILBOX, &rxCfg, 0U);
	if (ret != STATUS_SUCCESS)
	{
		return ret;
	}
	ret = CAN_ConfigTxBuff(&can_pal1_instance, CAN1_TX_MAILBOX, &txCfg);
	if (ret != STATUS_SUCCESS)
	{
		return ret;
	}
	ret = CAN_SetRxFilter(&can_pal1_instance, CAN_MSG_ID_STD, CAN1_RX_MAILBOX, 0U);
	if (ret != STATUS_SUCCESS)
	{
		return ret;
	}

	CAN_InstallEventCallback(&can_pal1_instance, &CAN1_Callback, (void *)0);
	/* 启动首次接收，同时续订回调 */
	CAN_Receive(&can_pal1_instance, CAN1_RX_MAILBOX, &s_rxMsg);

	s_inited = 1u;
	return STATUS_SUCCESS;
}

status_t CAN1_SendStd(uint32_t id, const uint8_t *data, uint8_t len)
{
	can_message_t txMsg;
	uint8_t i;

	if ((s_inited == 0u) || (data == NULL) || (len == 0u) || (len > 8u))
	{
		return STATUS_ERROR;
	}

	txMsg.cs = 0U;
	txMsg.id = id;
	txMsg.length = len;
	for (i = 0u; i < 8u; i++)
	{
		txMsg.data[i] = (i < len) ? data[i] : 0u;
	}

	return CAN_Send(&can_pal1_instance, CAN1_TX_MAILBOX, &txMsg);
}

uint8_t CAN1_PollRx(can_message_t *msg)
{
	uint8_t i;

	if ((msg == NULL) || (s_rxFlag == 0u))
	{
		return 0u;
	}

	msg->cs = s_rxMsg.cs;
	msg->id = s_rxMsg.id;
	msg->length = s_rxMsg.length;
	for (i = 0u; i < 8u; i++)
	{
		msg->data[i] = s_rxMsg.data[i];
	}
	s_rxFlag = 0u;
	return 1u;
}
