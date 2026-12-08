#ifndef BOOT_UART_H_
#define BOOT_UART_H_

#include <stdint.h>
#include "status.h"

status_t BootUart_StartRx(void);
status_t BootUart_GetByte(uint8_t *out, uint32_t timeout_ms);
status_t BootUart_PutByte(uint8_t b);
void     BootUart_FlushRx(void);

#endif /* BOOT_UART_H_ */
