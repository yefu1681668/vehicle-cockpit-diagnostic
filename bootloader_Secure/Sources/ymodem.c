/**
 * @file    ymodem.c
 * @brief   Ymodem 接收端，对齐 QT_APP YmodemSender
 *
 * 流程：发'C'握手 → 包0(文件名/大小) → 擦槽或续传 → 数据包写 Flash → EOT → 空包0
 * 失败时保存 Resume，供下次 '1' 断点续传
 */
#include "ymodem.h"
#include "flash_if.h"
#include "boot_uart.h"
#include "boot_meta.h"
#include "uart.h"
#include <string.h>

uint8_t aFileName[FILE_NAME_LENGTH];

#define SOH   (0x01u)
#define STX   (0x02u)
#define EOT   (0x04u)
#define ACK   (0x06u)
#define NAK   (0x15u)
#define CA    (0x18u)
#define CRC16 (0x43u) /* 'C' */

#define PACKET_SIZE      (128u)
#define PACKET_1K_SIZE   (1024u)

static uint8_t s_pkt[PACKET_1K_SIZE + 16u];

static uint16_t Ymodem_Crc16(const uint8_t *data, uint32_t len)
{
	uint16_t crc = 0u;
	uint32_t i;
	uint8_t j;

	for (i = 0u; i < len; i++)
	{
		crc ^= (uint16_t)data[i] << 8;
		for (j = 0u; j < 8u; j++)
		{
			if ((crc & 0x8000u) != 0u)
			{
				crc = (uint16_t)((crc << 1) ^ 0x1021u);
			}
			else
			{
				crc <<= 1;
			}
		}
	}
	return crc;
}

static status_t Ymodem_SendByte(uint8_t b)
{
	return BootUart_PutByte(b);
}

static COM_StatusTypeDef Ymodem_RecvPacket(uint8_t *buf, uint32_t *len, uint32_t timeout_ms)
{
	uint8_t ch;
	uint32_t packet_size = 0u;
	uint32_t i;
	uint16_t crc_rx;
	uint16_t crc_calc;

	*len = 0u;
	if (BootUart_GetByte(&ch, timeout_ms) != STATUS_SUCCESS)
	{
		return COM_TIMEOUT;
	}

	switch (ch)
	{
	case SOH:
		packet_size = PACKET_SIZE;
		break;
	case STX:
		packet_size = PACKET_1K_SIZE;
		break;
	case EOT:
		return COM_OK;
	case CA:
		if ((BootUart_GetByte(&ch, 100u) == STATUS_SUCCESS) && (ch == CA))
		{
			return COM_ABORT;
		}
		return COM_ERROR;
	default:
		return COM_ERROR;
	}

	buf[0] = ch;
	for (i = 1u; i < (packet_size + 5u); i++)
	{
		if (BootUart_GetByte(&buf[i], timeout_ms) != STATUS_SUCCESS)
		{
			return COM_TIMEOUT;
		}
	}

	if (buf[1] != (uint8_t)(~buf[2]))
	{
		return COM_ERROR;
	}

	crc_rx = ((uint16_t)buf[packet_size + 3u] << 8) | buf[packet_size + 4u];
	crc_calc = Ymodem_Crc16(&buf[3], packet_size);
	if (crc_rx != crc_calc)
	{
		return COM_ERROR;
	}

	*len = packet_size;
	return COM_DATA;
}

COM_StatusTypeDef Ymodem_Receive(uint32_t *p_size)
{
	uint32_t filesize = 0u;
	uint32_t written = 0u;
	uint32_t target;
	uint32_t pkt_len = 0u;
	uint8_t seq = 0u;
	uint8_t errors = 0u;
	COM_StatusTypeDef st;
	boot_resume_t resume;
	uint32_t i;
	char size_str[16];
	uint8_t size_i;

	if (p_size == NULL)
	{
		return COM_ERROR;
	}

	target = FLASH_If_GetTarget();
	memset(aFileName, 0, sizeof(aFileName));
	*p_size = 0u;

	/* 1. 发 'C' 握手 */
	for (i = 0u; i < 20u; i++)
	{
		Ymodem_SendByte(CRC16);
		st = Ymodem_RecvPacket(s_pkt, &pkt_len, 1000u);
		if (st == COM_DATA)
		{
			break;
		}
		if (st == COM_ABORT)
		{
			return COM_ABORT;
		}
	}
	if (st != COM_DATA)
	{
		return COM_TIMEOUT;
	}

	/* 2. 包0：文件名 + 大小 */
	if (s_pkt[1] != 0u)
	{
		return COM_ERROR;
	}

	{
		uint8_t *p = &s_pkt[3];
		uint32_t n = 0u;
		while ((n < (FILE_NAME_LENGTH - 1u)) && (p[n] != 0u))
		{
			aFileName[n] = p[n];
			n++;
		}
		aFileName[n] = 0u;
		p += n + 1u;
		size_i = 0u;
		while ((size_i < 15u) && (p[size_i] != 0u) && (p[size_i] != ' '))
		{
			size_str[size_i] = (char)p[size_i];
			size_i++;
		}
		size_str[size_i] = '\0';
		filesize = 0u;
		for (i = 0u; size_str[i] != '\0'; i++)
		{
			if ((size_str[i] < '0') || (size_str[i] > '9') || (filesize > APP_SLOT_SIZE / 10u))
			{
				break;
			}
			filesize = filesize * 10u + (uint32_t)(size_str[i] - '0');
		}
	}

	if ((filesize != APP_SLOT_SIZE) || (size_str[i] != '\0'))
	{
		Ymodem_SendByte(CA);
		Ymodem_SendByte(CA);
		return COM_LIMIT;
	}

	/* 先 ACK 包0，再擦目标分区（A 或 B 整槽 224KB），擦完发 'C' 收数据 */
	Ymodem_SendByte(ACK);

	/* 断点：同名同 size 则续传；否则擦除整个目标槽再整包下载 */
	if ((BootResume_Load(&resume) == STATUS_SUCCESS) &&
		(resume.valid != 0u) &&
		(resume.file_size == filesize) &&
		(resume.slot == ((target == APP_SLOT_B_BASE) ? 1u : 0u)) &&
		(strncmp(resume.name, (char *)aFileName, FILE_NAME_LENGTH) == 0) &&
		(resume.bytes_done > 0u) && (resume.bytes_done < filesize))
	{
		written = resume.bytes_done;
		seq = resume.next_seq;
	}
	else
	{
		if (FLASH_If_Erase(target, APP_SLOT_SIZE) != STATUS_SUCCESS)
		{
			Ymodem_SendByte(CA);
			Ymodem_SendByte(CA);
			return COM_ERROR;
		}
		written = 0u;
		seq = 1u;
		BootResume_Clear();
	}

	Ymodem_SendByte(CRC16);

	/* 3. 数据包 */
	errors = 0u;
	while (written < filesize)
	{
		st = Ymodem_RecvPacket(s_pkt, &pkt_len, 3000u);
		if (st == COM_TIMEOUT)
		{
			errors++;
			if (errors > 10u)
			{
				goto fail_save_resume;
			}
			Ymodem_SendByte(NAK);
			continue;
		}
		if (st == COM_ABORT)
		{
			goto fail_save_resume;
		}
		if (st != COM_DATA)
		{
			errors++;
			Ymodem_SendByte(NAK);
			continue;
		}

		if (s_pkt[1] != seq)
		{
			/* 重复包：ACK 丢弃；错序：NAK */
			if (s_pkt[1] == (uint8_t)(seq - 1u))
			{
				Ymodem_SendByte(ACK);
				continue;
			}
			errors++;
			Ymodem_SendByte(NAK);
			continue;
		}

		{
			uint32_t chunk = pkt_len;
			if ((written + chunk) > filesize)
			{
				chunk = filesize - written;
			}
			if (FLASH_If_Write(target + written, &s_pkt[3], chunk) != STATUS_SUCCESS)
			{
				goto fail_save_resume;
			}
			written += chunk;
			seq++;
			errors = 0u;

			/* 周期性记断点 */
			if ((written & 0xFFFu) == 0u)
			{
				memset(&resume, 0, sizeof(resume));
				resume.valid = 1u;
				resume.slot = (target == APP_SLOT_B_BASE) ? 1u : 0u;
				resume.next_seq = seq;
				resume.bytes_done = written;
				resume.file_size = filesize;
				strncpy(resume.name, (char *)aFileName, BOOT_RESUME_NAME_LEN - 1u);
				BootResume_Save(&resume);
			}
			/* ACK only when ready to receive the next packet. */
			Ymodem_SendByte(ACK);
		}
	}

	/* 4. EOT */
	for (i = 0u; i < 3u; ++i)
	{
		st = Ymodem_RecvPacket(s_pkt, &pkt_len, 3000u);
		if (st == COM_OK) /* EOT */
		{
			Ymodem_SendByte(ACK);
			break;
		}
		if (st == COM_ABORT)
		{
			return COM_ABORT;
		}
		Ymodem_SendByte(NAK);
	}

	/* 5. 空包0 */
	if (i == 3u)
	{
		return COM_TIMEOUT;
	}
	Ymodem_SendByte(CRC16);
	st = Ymodem_RecvPacket(s_pkt, &pkt_len, 3000u);
	if ((st != COM_DATA) || (s_pkt[1] != 0u) || (s_pkt[3] != 0u))
	{
		return COM_ERROR;
	}
	Ymodem_SendByte(ACK);

	BootResume_Clear();
	*p_size = filesize;
	return COM_OK;

fail_save_resume:
	memset(&resume, 0, sizeof(resume));
	resume.valid = 1u;
	resume.slot = (target == APP_SLOT_B_BASE) ? 1u : 0u;
	resume.next_seq = seq;
	resume.bytes_done = written;
	resume.file_size = filesize;
	strncpy(resume.name, (char *)aFileName, BOOT_RESUME_NAME_LEN - 1u);
	BootResume_Save(&resume);
	Ymodem_SendByte(CA);
	Ymodem_SendByte(CA);
	return COM_ERROR;
}
