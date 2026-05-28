#include "uart.h"

#include <stdio.h>

#include "RAWdata.h"

/* 串口接收缓存，调试时可以在 Keil 里观察最近收到的字符。 */
volatile uint8_t g_uart1_rx_data = 0U;

/* 串口接收计数，每收到 1 个字节加 1。 */
volatile uint32_t g_uart1_rx_count = 0U;

/* UART 发送等待超时。
   调试串口不是核心测量功能，异常时应丢弃当前字节，而不是让主循环或唤醒流程卡死。 */
#define UART1_TX_TIMEOUT_COUNT       50000U

/* 等待发送寄存器空，再发送 1 个字节。 */
static void UART1_SendByte(uint8_t data)
{
    uint32_t timeout = UART1_TX_TIMEOUT_COUNT;

    while ((UART_GetFlagStatus(UART1, UART_FLAG_TXEPT) == RESET) && (timeout != 0U)) {
        timeout--;
    }

    if (timeout == 0U) {
        return;
    }

    UART_SendData(UART1, data);
}

/* 初始化 UART1 调试串口。
   当前硬件连接：
   PD0 作为 UART1_TX；
   PD1 作为 UART1_RX；
   默认使用 8 位数据位、1 位停止位、无校验、无硬件流控。 */
void UART1_Debug_Init(uint32_t baudrate)
{
    GPIO_InitTypeDef gpio;
    UART_InitTypeDef uart;
    NVIC_InitTypeDef nvic;

    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_GPIOD, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_UART1, ENABLE);

    GPIO_PinAFConfig(GPIOD, GPIO_PinSource0, GPIO_AF_3);
    GPIO_PinAFConfig(GPIOD, GPIO_PinSource1, GPIO_AF_3);

    GPIO_StructInit(&gpio);
    gpio.GPIO_Pin = GPIO_Pin_0;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_High;
    GPIO_Init(GPIOD, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_1;
    gpio.GPIO_Mode = GPIO_Mode_FLOATING;
    GPIO_Init(GPIOD, &gpio);

    UART_StructInit(&uart);
    uart.BaudRate = baudrate;
    uart.WordLength = UART_WordLength_8b;
    uart.StopBits = UART_StopBits_1;
    uart.Parity = UART_Parity_No;
    uart.Mode = UART_Mode_Rx | UART_Mode_Tx;
    uart.HWFlowControl = UART_HWFlowControl_None;
    UART_Init(UART1, &uart);

    UART_ITConfig(UART1, UART_IT_RX, ENABLE);
    UART_Cmd(UART1, ENABLE);

    nvic.NVIC_IRQChannel = UART1_IRQn;
    nvic.NVIC_IRQChannelPriority = 1U;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);

    UART1_SendString("UART1 start\r\n");
}

/* 发送字符串。 */
void UART1_SendString(const char *str)
{
    while (*str != '\0') {
        UART1_SendByte((uint8_t)(*str));
        str++;
    }
}

/* 打印当前容栅尺原始数据。
   原始数据包含三部分：
   RAW24 是未符号扩展的 24 位原始码；
   SIGNED 是按 24 位补码扩展后的有符号值；
   N 是 6 个时钟分别读到的 4 位数据。 */
void UART1_PrintRawData(void)
{
    char buf[96];

    sprintf(buf,
            "RAW24=0x%06lX SIGNED=%ld V=%u ERR=%lu N=%X,%X,%X,%X,%X,%X\r\n",
            (uint32_t)g_sn7750_raw24,
            (int32_t)g_sn7750_signed_raw,
            g_sn7750_frame_valid,
            (uint32_t)g_sn7750_frame_error_count,
            g_sn7750_nibble[0],
            g_sn7750_nibble[1],
            g_sn7750_nibble[2],
            g_sn7750_nibble[3],
            g_sn7750_nibble[4],
            g_sn7750_nibble[5]);
    UART1_SendString(buf);
}

/* UART1 接收中断：收到电脑发来的字节后立即回显，便于确认串口收发正常。 */
void UART1_IRQHandler(void)
{
    if (UART_GetITStatus(UART1, UART_IT_RX) != RESET) {
        g_uart1_rx_data = UART_ReceiveData(UART1);
        g_uart1_rx_count++;

        UART1_SendString("RX=");
        UART1_SendByte(g_uart1_rx_data);
        UART1_SendString("\r\n");

        UART_ClearITPendingBit(UART1, UART_IT_RX);
    }
}
