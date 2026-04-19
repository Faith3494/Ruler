
#define _MAIN_C_


#include "main.h"
#include "platform.h"
#include "hal_uart.h"
#include "hal_gpio.h"
#include "hal_rcc.h"
#include "slcd_basic.h"
#include <stdio.h>


/*---------------- 主函数 ----------------*/
int main(void)
{
    PLATFORM_InitDelay();   // 初始化系统时钟和延时函数
    CPLD_Configure();       // 配置 CPLD 通信引脚
    Key_Configure();        // 配置按键输入引脚
    PA0_Key_EXTI_Init();    // 配置 PA0 的外部唤醒中断
    UART1_Debug_Init(9600); // 初始化调试串口
    SLCD_Basic_Sample();    // 进入 SLCD 基本功能演示
    
    while(1)
    {
    }
}

