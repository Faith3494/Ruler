#define _MAIN_C_

#include "main.h"
#include "platform.h"
#include "slcd_basic.h"
#include "uart.h"
#include "power.h"

int main(void)
{
    /* 配置断码 LCD 模块
       用于显示：测量值（5位数字）、单位（MM/IN）、电池电量（W1-W5）、
       各种工作模式指示灯（ABS、REL、MAX/MIN、误差范围等）。 */
    SLCD_Configure();
    
    /* 配置电源和电池管理
       初始化 PA3 ADC 用于采集电池电压，并设置相关的中断和保护机制。 */
    Power_Configure();
    
    /* 配置容栅尺接口（CPLD 芯片驱动）
       初始化用于与 SN7750A01 容栅尺芯片通信的 GPIO 引脚（CLK、REQ、DATA）。 */
    CPLD_Configure();
    
    /* 配置按键输入
       初始化三个按键（ABS/REL、FUNC、HOLD）的 GPIO 和外部中断。 */
    Key_Configure();
    PA0_Key_EXTI_Init();
    
    /* UART1 调试串口暂时关闭。
       当前阶段优先保证系统采样、显示、休眠和唤醒稳定；后期需要串口调试时再恢复初始化。 */
    // UART1_Debug_Init(115200U);
    
    /* 进入主采样循环
       该函数永不返回，持续采集数据、处理按键、管理显示和电源。 */
    SLCD_Basic_Sample();

    while (1) {
    }
}
