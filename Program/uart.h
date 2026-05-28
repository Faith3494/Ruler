#ifndef __UART_H
#define __UART_H

#include "hal_conf.h"

extern volatile uint8_t g_uart1_rx_data;
extern volatile uint32_t g_uart1_rx_count;

void UART1_Debug_Init(uint32_t baudrate);
void UART1_SendString(const char *str);
void UART1_PrintRawData(void);
void UART1_IRQHandler(void);

#endif
