#ifndef _PLATFORM_H_
#define _PLATFORM_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "hal_conf.h"

/* --- 全局变量定义宏 (确保变量只在 platform.c 中定义一次) --- */
#undef EXTERN
#ifdef _PLATFORM_C_
  #define EXTERN
#else
  #define EXTERN extern
#endif

/* --- 1. 硬件基础层 (延时/系统/串口) --- */
EXTERN volatile uint32_t PLATFORM_DelayTick; 

void PLATFORM_InitDelay(void);              // 初始化系统滴答定时器
void PLATFORM_DelayMS(uint32_t Millisecond); // 毫秒级延时函数
void UART1_Debug_Init(uint32_t baudrate);    // 调试串口初始化
void Enter_Deep_Sleep(void);                 // 进入低功耗休眠模式

/* --- 2. 外部驱动接口 (SLCD 屏幕驱动) --- */
extern void SLCD_Configure(void);            // 配置屏幕硬件引脚
extern void SLCD_Clear(uint8_t Mode);        // 清空全屏或特定模式
extern void SLCD_DisplayNumber2(uint8_t Index, char ch, uint8_t Point); // 显示数字与小数点
extern void SLCD_WriteBit(uint8_t COMn, uint32_t SEGn, uint32_t Group, uint8_t State); // 点亮/熄灭单个段码
extern void SLCD_SearchName(const char *str, uint8_t *COMn, uint8_t *SEGn); // 根据丝印名称查找坐标

/* --- 3. 数据结构定义 (校准与硬件映射) --- */
typedef struct
{
    GPIO_TypeDef *GPIOn;
    uint16_t PINn;
    uint32_t Line;
    uint8_t LineGroup;
    uint8_t Mode;
} SLCD_IO_TypeDef;

typedef struct {
    int32_t std; // 标准量块值
    int32_t raw; // 传感器原始内码
} CalPoint_t;

#define MAX_CAL_POINTS 10 // 最大校准点数

/* --- 4. 应用逻辑层 (滤波/补偿/校准) --- */
void Init_Calibration_System(void);          // 初始化校准表(加载大数据底座)
int32_t Filter_Process(int32_t new_raw);     // 传感器数据滤波
int32_t Get_Compensated_Value(int32_t raw);  // 执行分段线性补偿计算
int32_t Get_Stable_Raw(void);                // 获取当前稳定的原始内码
void Dump_Calibration_Data(void);            // 串口导出当前校准表数据
void Quick_Shift_Calibration(int32_t std_target, int32_t current_raw); // 单点平移校准
void Process_Serial_Cal_Command(char* cmd);  // 解析并执行串口校准指令

/* --- 5. UI 与交互层 (按键/显示更新) --- */
void Key_Configure(void);                    // 扫描按键初始化
void PA0_Key_EXTI_Init(void);                // ABS 按键中断初始化
void Check_Buttons(int32_t true_raw);        // 状态机: 处理按键长短按逻辑
int32_t Get_Physical_Value(int32_t true_raw);// 换算最终物理尺寸
void Update_LCD(int32_t val);                // 渲染屏幕: 数值/图标/闪烁

#ifdef __cplusplus
}
#endif

#endif /* _PLATFORM_H_ */



