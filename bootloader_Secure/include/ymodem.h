/**
 * @file    ymodem.h
 * @brief   Ymodem 接收（对齐 H:\\bootloader\\QT_APP）
 */
#ifndef YMODEM_H_
#define YMODEM_H_

#include <stdint.h>

typedef enum
{
	COM_OK = 0,
	COM_ERROR,
	COM_ABORT,
	COM_TIMEOUT,
	COM_DATA,
	COM_LIMIT
} COM_StatusTypeDef;

#define FILE_NAME_LENGTH   (64u)

extern uint8_t aFileName[FILE_NAME_LENGTH];

COM_StatusTypeDef Ymodem_Receive(uint32_t *p_size);

#endif /* YMODEM_H_ */
