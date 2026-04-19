#define _PLATFORM_C_
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* --- 硬件与系统驱动头文件 --- */
#include "hal_pwr.h"
#include "user.h"
#include "slcd_basic.h"
#include "platform.h"

/* ======================== 生产与校准预设 ======================== */

/* 大数据默认底座：存储各批次平均误差曲线 */
static const CalPoint_t FACTORY_DEFAULT_TABLE[5] = {
    {0,      0},
    {5000,   5021},
    {10000,  10045},
    {50000,  50210},
    {100000, 100430}
};

/* 线性补偿运行时表：最大支持 10 个校准点 */
static CalPoint_t s_cal_table[MAX_CAL_POINTS];
static uint8_t s_point_count = 5; 

/* ======================== 外部接口引用 (Extern) ======================== */

extern SLCD_IO_TypeDef SLCD_SCH[];     // 屏幕段码映射表
extern volatile double display[];      // CPLD 原始数据缓冲区
extern void READ_DATA_OUT(void);       // 底层读取传感器函数
extern void CPLD_Configure(void);      // CPLD 硬件配置

/* ======================== 测量系统核心状态 ======================== */

static int32_t s_zero_offset = 0;      // 相对测量(INC) 零点偏移
static int32_t s_abs_offset = 0;       // 绝对测量(ABS) 模式偏移
static int32_t s_last_display = -999999; // 上一次显示的数值，用于刷屏防抖
static uint8_t s_abs_mode = 0;         // 模式切换: 0-相对(INC), 1-绝对(ABS)
static uint8_t s_unit_mode = 0;        // 单位切换: 0-毫米(mm), 1-英寸(in)
static uint8_t s_is_first_run = 1;     // 上电首次运行保护标志
static int8_t  s_direction_sign = 1;   // 测量方向: 1-正向(UP), -1-反向(DOWN)

/* ======================== 极值追踪 (MAX/MIN/TIR) ======================== */

static uint8_t s_measure_mode = 0;     // 0-正常, 1-最大值, 2-最小值, 3-极差(跳动量)
static int32_t s_max_val = -9999999;   // 历史最高记录
static int32_t s_min_val = 9999999;    // 历史最低记录

/* ======================== 公差判定与设置 (TOL/SET) ======================== */

static uint8_t  s_tol_mode = 0;        // 0-关闭, 1-判定模式(TOL), 2-设置模式(SET)
static int32_t  s_limit_up = 10000;    // 公差上限(预设 10.000)
static int32_t  s_limit_down = 5000;   // 公差下限(预设 5.000)
static uint8_t  s_edit_target = 0;     // SET 模式下编辑目标: 0-上限, 1-下限
static uint8_t  s_edit_digit = 0;      // SET 模式下闪烁的光标位 (0~4)
static uint8_t  s_blink_flag = 0;      // 屏幕闪烁状态位
static uint16_t s_blink_timer = 0;     // 闪烁频率计时器

/* ======================== 中断与同步全局变量 ======================== */

volatile uint8_t g_pa0_abs_trigger = 0; // ABS 模式中断触发信号
volatile uint8_t g_pa0_press = 0;       // PA0 物理按键当前状态
volatile uint32_t g_pa0_tick = 0;       // PA0 按键计时滴答
int32_t g_last_true_raw = 0;            // 全局同步：最新滤波后的传感器内码
static int32_t s_stable_step = 0;       // 稳定计步器：连续稳定读数达到一定次数才更新显示，防止抖动

/* ======================== 串口使用变量 ======================== */
#define RX_BUF_SIZE 64
char g_rx_buffer[RX_BUF_SIZE];
uint8_t g_rx_index = 0;
volatile uint8_t g_rx_completed = 0;  // 标志：串口接收完成，主循环可处理

/* ======================== 硬件底层配置 ======================== */

// 初始化函数：配置系统时钟、SLCD、调试串口和按键
void PLATFORM_InitDelay(void)
{
    RCC_ClocksTypeDef RCC_Clocks;
    RCC_GetClocksFreq(&RCC_Clocks);
    if (SysTick_Config(RCC_Clocks.HCLK_Frequency / 1000))
    {
        while (1) ;
    }
    NVIC_SetPriority(SysTick_IRQn, 0x0);
}

void PLATFORM_DelayMS(uint32_t Millisecond)
{
    PLATFORM_DelayTick = Millisecond;
    while (0 != PLATFORM_DelayTick);
}


// 调试串口初始化函数
void UART1_Debug_Init(uint32_t baudrate)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    UART_InitTypeDef UART_InitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;


    RCC_APB2PeriphClockCmd(RCC_APB2Periph_UART1, ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_GPIOD, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_SYSCFG, ENABLE);

    GPIO_PinAFConfig(GPIOD, GPIO_PinSource0, GPIO_AF_3); 
    GPIO_PinAFConfig(GPIOD, GPIO_PinSource1, GPIO_AF_3);

    GPIO_StructInit(&GPIO_InitStructure);
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_High;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP; 
    GPIO_Init(GPIOD, &GPIO_InitStructure); 

    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_1;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_FLOATING; 
    GPIO_Init(GPIOD, &GPIO_InitStructure); 

    UART_StructInit(&UART_InitStructure);
    UART_InitStructure.BaudRate      = baudrate;
    UART_InitStructure.WordLength    = UART_WordLength_8b;
    UART_InitStructure.StopBits      = UART_StopBits_1;
    UART_InitStructure.Parity        = UART_Parity_No;
    UART_InitStructure.HWFlowControl = UART_HWFlowControl_None;
    UART_InitStructure.Mode          = UART_Mode_Rx | UART_Mode_Tx;
    UART_Init(UART1, &UART_InitStructure);

    UART_Cmd(UART1, ENABLE);
    UART_ITConfig(UART1, UART_IT_RX, ENABLE);

    // 2. 配置 NVIC（嵌套向量中断控制器）
    NVIC_InitStructure.NVIC_IRQChannel = UART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPriority = 1; // 优先级
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
}

// --- printf 重定向 ---
#if defined(__CC_ARM) || defined(__ARMCC_VERSION) 
int fputc(int ch, FILE *f) {
    // 等待发送寄存器为空
    while (UART_GetFlagStatus(UART1, UART_FLAG_TXEPT) == RESET);
    UART_SendData(UART1, (uint8_t)ch);
    return ch;
}
#endif


// 中断服务函数：处理接收数据中断，存入缓冲区，并在遇到回车时标记完成
void UART1_IRQHandler(void)
{
    // 检查是否是“收到数据”中断
    if (UART_GetITStatus(UART1, UART_IT_RX) != RESET)
    {
        char res = (char)UART_ReceiveData(UART1);
        
        if (res == '\r' || res == '\n') {
            if (g_rx_index > 0) {
                g_rx_buffer[g_rx_index] = '\0'; // 强制封口
                g_rx_completed = 1; 
                // 注意：这里不要在中断里 printf，会拖慢时序导致丢包
            }
        } 
        else {
            // 只有在没满且没在处理时才存数据
            if (g_rx_index < 63 && g_rx_completed == 0) {
                g_rx_buffer[g_rx_index++] = res;
            }
        }
        UART_ClearITPendingBit(UART1, UART_IT_RX);
    }
} 

// 按键外部中断配置函数：配置 PA0 为外部中断输入，触发时更新 g_pa0_press 状态
void PA0_Key_EXTI_Init(void)
{
    GPIO_InitTypeDef gpio;
    EXTI_InitTypeDef exti;
    NVIC_InitTypeDef nvic;

    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_GPIOA, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_SYSCFG, ENABLE);

    gpio.GPIO_Pin  = GPIO_Pin_0;
    gpio.GPIO_Mode = GPIO_Mode_FLOATING; 
    GPIO_Init(GPIOA, &gpio);

    SYSCFG_EXTILineConfig(EXTI_PortSourceGPIOA, EXTI_PinSource0);

    exti.EXTI_Line    = EXTI_Line0;
    exti.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti.EXTI_Trigger = EXTI_Trigger_Rising; /* 捕捉电容带来的瞬间高电平 */
    exti.EXTI_LineCmd = ENABLE;
    EXTI_Init(&exti);

    nvic.NVIC_IRQChannel = EXTI0_1_IRQn;
    nvic.NVIC_IRQChannelPriority = 0; 
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);
}

/*---------------- 中断函数 ----------------*/
void EXTI0_1_IRQHandler(void)
{
    if(EXTI_GetITStatus(EXTI_Line0) != RESET)
    {
        g_pa0_abs_trigger = 1;
        EXTI_ClearITPendingBit(EXTI_Line0);
    }
}

void Enter_Deep_Sleep(void)
{
    SLCD_Clear(0);
    SLCD_Cmd(DISABLE);

    /* 睡觉前，清空可能存在的按键标志，防止秒醒或醒来乱切 ABS */
    g_pa0_abs_trigger = 0; 
    EXTI_ClearITPendingBit(EXTI_Line0);
    /* --- 停机睡觉 --- */
    PWR_EnterSTOPMode(PWR_Regulator_LowPower, PWR_STOPEntry_WFI);
    /* --- 苏醒 --- */
    SystemInit(); 
    PLATFORM_InitDelay(); 

    SLCD_Configure();
    s_last_display = -999999; 
    
    /* 醒来后，把唤醒时产生的那个脉冲标志位吃掉，不作为 ABS 切换 */
    g_pa0_abs_trigger = 0;
}


// 配置按钮输入引脚和外部中断
void Key_Configure(void){
   GPIO_InitTypeDef GPIO_InitStruct;
    
    // 开启时钟
    RCC_AHBPeriphClockCmd( RCC_AHBPeriph_GPIOC | RCC_AHBPeriph_GPIOD, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_SYSCFG, ENABLE);

    // 配置其他按键为上拉输入 (平时为高，按下为低)
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU; 
    // K2(PA12), K3(PA11)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_12 | GPIO_Pin_11;
    GPIO_Init(GPIOA, &GPIO_InitStruct);
    // K4(PD7)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_7;
    GPIO_Init(GPIOD, &GPIO_InitStruct);
    // K5(PC13)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_13;
    GPIO_Init(GPIOC, &GPIO_InitStruct);
}

/* ======================== 算法子模块 ======================== */
// 简单的滑动窗口中值滤波，窗口大小为5
static int32_t Filter_Process(int32_t new_raw)
{
    static int32_t buf[5] = {0};
    static uint8_t init = 0;
    int32_t max, min, sum;
    uint8_t i;

    if (!init)
    {
        for (i = 0; i < 5; i++)
            buf[i] = new_raw;
        init = 1;
    }
    else
    {
        for (i = 4; i > 0; i--)
            buf[i] = buf[i - 1];
        buf[0] = new_raw;
    }

    max = min = sum = buf[0];
    for (i = 1; i < 5; i++)
    {
        if (buf[i] > max)
            max = buf[i];
        if (buf[i] < min)
            min = buf[i];
        sum += buf[i];
    }
    return (sum - max - min) / 3;
}

/* 根据插值算法获取补偿后的物理值 */
static int32_t Get_Compensated_Value(int32_t current_raw)
{
    uint8_t i;
    int32_t std0, std1, raw0, raw1;
    int64_t result; // 使用64位防止乘法溢出

    // 1. 边界处理：如果读数小于最小值或大于最大值，按首尾斜率外推
    if (current_raw <= s_cal_table[0].raw) i = 0;
    else if (current_raw >= s_cal_table[s_point_count-1].raw) i = s_point_count - 2;
    else {
        // 2. 查表：寻找当前 raw 落在哪个区间 [i, i+1]
        for (i = 0; i < s_point_count - 1; i++) {
            if (current_raw >= s_cal_table[i].raw && current_raw < s_cal_table[i+1].raw) {
                break;
            }
        }
    }

    std0 = s_cal_table[i].std;
    raw0 = s_cal_table[i].raw;
    std1 = s_cal_table[i+1].std;
    raw1 = s_cal_table[i+1].raw;

    // 3. 核心数学公式：两点式线性插值
    // y = y0 + (x - x0) * (y1 - y0) / (x1 - x0)
    if (raw1 == raw0) return std0; // 防止除以0
    
    result = (int64_t)std0 + (int64_t)(current_raw - raw0) * (std1 - std0) / (raw1 - raw0);

    return (int32_t)result;
}

/* 接口 A: 串口导出当前机器的专属曲线数据 (用于大数据分析) */
void Dump_Calibration_Data(void)
{
    uint8_t i;
    printf("CAL_DATA_START\r\n");
    for(i = 0; i < s_point_count; i++) {
        printf("P%d:%ld,%ld\r\n", i, s_cal_table[i].std, s_cal_table[i].raw);
    }
    printf("CAL_DATA_END\r\n");
}

/* 接口 B: 5秒快速单点对齐 (整体平移曲线) */
// 当工人塞入一个标准量块(std_target)，但屏幕显示不准时调用
void Quick_Shift_Calibration(int32_t std_target, int32_t current_raw)
{
    int32_t measured_std;
    int32_t error_offset;
    uint8_t i;

    // 1. 计算在当前曲线下，这个内码算出来的物理值是多少
    measured_std = Get_Compensated_Value(current_raw);

    // 2. 计算误差偏置
    error_offset = std_target - measured_std;

    // 3. 整体平移：把所有校准点的标准值都加上这个偏置
    // 这样曲线形状没变，但位置对齐了
    for(i = 0; i < s_point_count; i++) {
        s_cal_table[i].std += error_offset;
    }
    
    // 4. 保存到 Flash (伪代码)
    // Flash_Save_Table(s_cal_table);
    printf("Quick shift done. Offset: %ld\r\n", error_offset);
}

// 接口 C: 生产线或维修时的全新点录入，更新校准表
void Init_Calibration_System(void)
{
    uint8_t i;
    for (i = 0; i < 5; i++) {
        // 确保这里是用 FACTORY_DEFAULT_TABLE 赋值给 s_cal_table
        s_cal_table[i].std = FACTORY_DEFAULT_TABLE[i].std;
        s_cal_table[i].raw = FACTORY_DEFAULT_TABLE[i].raw;
    }
    s_point_count = 5;
    printf("Init Done! Points: %d\r\n", s_point_count);
}

void Process_Serial_Cal_Command(char* cmd)
{
    int32_t std_val, raw_val;
    // 假设命令格式为 "CAL:500" 代表 0.5mm
    if (strncmp(cmd, "CAL:", 4) == 0) {
        std_val = atoi(cmd + 4);
        raw_val = Get_Stable_Raw(); // 获取当前稳定的内码
        
        // 录入新点（实际应包含排序逻辑，此处简化）
        s_cal_table[s_point_count].std = std_val;
        s_cal_table[s_point_count].raw = raw_val;
        s_point_count++;
        
        printf("Point Recorded: STD=%ld, RAW=%ld\r\n", std_val, raw_val);
    }
    else if (strcmp(cmd, "DUMP") == 0) {
        Dump_Calibration_Data();
    }
}

// 检查按键状态，更新 ABS/INC 模式、单位模式和零点偏移等状态变量
static void Check_Buttons(int32_t true_raw)
{
   uint8_t com, seg;
    int32_t *target_limit;
    int32_t pow10[5] = {10000, 1000, 100, 10, 1};
    int32_t val, p_val, d_val;

    static uint32_t idle_timer = 0;          
    static int32_t  last_true_raw = 0;       
    const uint32_t  SLEEP_THRESHOLD = 1000; 

    static uint16_t k2_press_timer = 0; static uint8_t k2_was_pressed = 0; // 清零/休眠
    static uint16_t k3_press_timer = 0; static uint8_t k3_was_pressed = 0; // 单位/方向/数字加
    static uint16_t k5_press_timer = 0; static uint8_t k5_was_pressed = 0; // 公差设置切换

    // 智能休眠检测
    if ((true_raw - last_true_raw > 1) || (true_raw - last_true_raw < -1)) {
        idle_timer = 0; 
        last_true_raw = true_raw;
    } else {
        idle_timer++; 
    }
    if (idle_timer >= SLEEP_THRESHOLD) {   
        Enter_Deep_Sleep();
        idle_timer = 0; 
        return; 
    }

    // PA0 中断触发 ABS 切换
    if (g_pa0_abs_trigger == 1) {
        g_pa0_abs_trigger = 0; 
        idle_timer = 0;        
        s_abs_mode = !s_abs_mode;
        s_last_display = -999999;
        SLCD_SearchName("W6 ", &com, &seg);
        if(com != 0xFF) SLCD_WriteBit(com, SLCD_SCH[seg].Line, SLCD_SCH[seg].LineGroup, s_abs_mode);
    }

    // K2 (PA12): 长按休眠 / 短按清零或清极值
    if (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_12) == Bit_RESET) {
        k2_press_timer++; k2_was_pressed = 1; idle_timer = 0;      
        if (k2_press_timer >= 50) {
            Enter_Deep_Sleep();
            k2_press_timer = 0; k2_was_pressed = 0;
            return; 
        }
    } else {
        if (k2_was_pressed) {
            if (k2_press_timer > 2 && k2_press_timer < 100) {
                if (s_tol_mode != 2) { 
                    if (s_measure_mode != 0) {
                        s_max_val = -9999999; s_min_val = 9999999; s_last_display = -999999; 
                    } else if (s_abs_mode == 0) {
                        s_zero_offset = true_raw; s_stable_step = 0; s_last_display = -999999; 
                        s_max_val = -9999999; s_min_val = 9999999;
                    }
                }
            }
            k2_press_timer = 0; k2_was_pressed = 0;
        }
    }

    // K4 (PD7): 短按测量模式切换 / 设置模式下移位
    if (GPIO_ReadInputDataBit(GPIOD, GPIO_Pin_7) == Bit_RESET) {
        PLATFORM_DelayMS(15); 
        if (GPIO_ReadInputDataBit(GPIOD, GPIO_Pin_7) == Bit_RESET) {
            idle_timer = 0; 
            if (s_tol_mode == 2) {
                s_edit_digit = (s_edit_digit + 1) % 5; 
            } else {
                s_measure_mode = (s_measure_mode + 1) % 4;
                if (s_measure_mode == 1) { s_max_val = -9999999; s_min_val = 9999999; }
            }
            s_last_display = -999999; 
            while (GPIO_ReadInputDataBit(GPIOD, GPIO_Pin_7) == Bit_RESET) PLATFORM_DelayMS(10);
        }
    }

    // K3 (PA11): 长按翻转方向 / 短按切换单位或编辑数字
    if (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_11) == Bit_RESET) {
        k3_press_timer++; k3_was_pressed = 1; idle_timer = 0;
        if (k3_press_timer == 50) {
            s_direction_sign = -s_direction_sign; 
            s_last_display = -999999;
            s_max_val = -9999999; s_min_val = 9999999;
        }
    } else {
        if (k3_was_pressed) {
            if (k3_press_timer > 2 && k3_press_timer < 50) {
                if (s_tol_mode == 2) {
                    target_limit = (s_edit_target == 0) ? &s_limit_up : &s_limit_down;
                    val = *target_limit;
                    p_val = pow10[s_edit_digit];
                    d_val = (val / p_val) % 10;
                    val -= d_val * p_val;
                    d_val = (d_val + 1) % 10;
                    val += d_val * p_val;
                    *target_limit = val;
                } else {
                    s_unit_mode = !s_unit_mode;
                    s_max_val = -9999999; s_min_val = 9999999;
                }
                s_last_display = -999999; 
            }
            k3_press_timer = 0; k3_was_pressed = 0;
        }
    }

    // K5 (PC13): 长按进入SET / 短按切换上下限或打开TOL
    if (GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_13) == Bit_RESET) {
        k5_press_timer++; k5_was_pressed = 1; idle_timer = 0;
        if (k5_press_timer == 50) {
            if (s_tol_mode == 2) {
                s_tol_mode = 0; 
            } else {
                s_tol_mode = 2; s_edit_target = 0; s_edit_digit = 0;
            }
            s_last_display = -999999;
        }
    } else {
        if (k5_was_pressed) {
            if (k5_press_timer > 2 && k5_press_timer < 50) {
                if (s_tol_mode == 2) {
                    s_edit_target = !s_edit_target; 
                } else {
                    s_tol_mode = (s_tol_mode == 0) ? 1 : 0; 
                }
                s_last_display = -999999; 
            }
            k5_press_timer = 0; k5_was_pressed = 0;
        }
    }

    // 开机捕捉初始零点
    if (s_is_first_run && true_raw != 0) {
        s_zero_offset = true_raw; s_abs_offset = true_raw; s_is_first_run = 0;
    }
}


// 根据原始数据计算物理值，包含零点校正、稳定步进、单位换算等
static int32_t Get_Physical_Value(int32_t true_raw)
{
    int32_t show_num;
    double final_val;
    int32_t current_offset;
    int32_t result;
    
    /* 根据跨度计算出的终极斜率系数 */
    const double COEF_MM = 0.99469; 
    const double COEF_IN = 0.39161; 
    
    /* 固定的机械起始误差补偿 (22微米) */
    const double MECH_OFFSET_MM = 22.0; 

    current_offset = (s_abs_mode) ? s_abs_offset : s_zero_offset;
    show_num = true_raw - current_offset;

    if (s_unit_mode == 1) { 
        /* 英制换算 (暂不加固定补偿，如需要可按比例转换为英寸) */
        final_val = (double)show_num * COEF_IN;
    } else { 
        /* 公制换算：原始数值 * 斜率 */
        final_val = (double)show_num * COEF_MM;
        
        /* 消除 22 微米的固定机械误差 
           (只有在拉开距离产生正向读数时才补偿，防止在 0 点显示负数) */
        if (final_val > MECH_OFFSET_MM) {
            final_val -= MECH_OFFSET_MM;
        } else if (final_val < -MECH_OFFSET_MM) {
            final_val += MECH_OFFSET_MM;
        }
    }
    
    /* 四舍五入取整 */
    result = (final_val >= 0) ? (int32_t)(final_val + 0.5) : (int32_t)(final_val - 0.5);

    /* 串口打印调试信息 */
    // if (s_unit_mode == 0) {
    //     /* Real 应该是 14.277 mm 左右 */
    //     printf("Mode: mm | RawDiff: %ld | Scaled: %ld | Real: %.3f mm\r\n", 
    //             show_num, result, (double)result / 1000.0);
    // } else {
    //     printf("Mode: in | RawDiff: %ld | Scaled: %ld | Real: %.4f in\r\n", 
    //             show_num, result, (double)result / 10000.0);
    // }

    return result;
}

/* 获取当前稳定的原始内码 (用于校准指令) */
int32_t Get_Stable_Raw(void){
    /* 直接返回我们之前定义的全局最新滤波值 */
    return g_last_true_raw;
}

// 更新 LCD 显示函数：根据当前数值、单位模式和 ABS/INC 模式，更新屏幕显示
static void Update_LCD(int32_t val){
   char buf[16]; char char_to_show;
    int8_t i, len, start, pos;
    int32_t abs_v;
    uint8_t is_neg = 0, COMn, SEGn, small5_on = 0, has_point = 0;
    uint8_t show_w9 = 0, show_l2 = 0, show_l1 = 0;

    if (val == s_last_display) return;
    s_last_display = val;

    abs_v = (val < 0) ? (is_neg = 1, -val) : val;

    // 格式化
   if (s_tol_mode == 2) {
        // 【新增】：设置模式下，强制补齐 5 位（如 05000），确保最高位的 0 始终可见并参与闪烁
        small5_on = 0;
        sprintf(buf, "%05ld", abs_v); 
    } 
    else if (s_unit_mode == 0) { 
        // 正常测量模式下的公制 (mm)
        if (abs_v % 10 >= 5) small5_on = 1;
        sprintf(buf, "%04ld", abs_v); 
    } 
    else {
        // 正常测量模式下的英制 (inch)
        small5_on = 0;
        sprintf(buf, "%05ld", abs_v); 
    }
    for (i = 0; i < 5; i++) SLCD_DisplayNumber2(i, ' ', 0);

    len = (int8_t)strlen(buf);
    start = 5 - len; 

    // 逐位写入，整合闪烁逻辑
    for (i = 0; i < len; i++) {
        pos = start + i;
        if (pos >= 0 && pos <= 4) {
            char_to_show = buf[i];
            
            // 如果处于 SET 模式，且到了编辑位，且闪烁标志为灭，则填入空格
            if (s_tol_mode == 2 && pos == s_edit_digit && s_blink_flag == 0) {
                char_to_show = ' '; 
            }
            
            has_point = 0;
            if (s_unit_mode == 0) { if (i == len - 3) has_point = 1; } 
            else { if (pos == 1) has_point = 1; }
            
            SLCD_DisplayNumber2(pos, char_to_show, has_point);
        }
    }

    // 负号双保险逻辑
    if (s_tol_mode != 2 && is_neg) {
        if (start > 0) {
            SLCD_DisplayNumber2(start - 1, '-', 0);
            SLCD_SearchName("1G ", &COMn, &SEGn);
            if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, 0);
        } else {
            SLCD_SearchName("1G ", &COMn, &SEGn);
            if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, 1);
        }
    } else {
        SLCD_SearchName("1G ", &COMn, &SEGn);
        if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, 0);
    }

    SLCD_WriteBit(3, SLCD_SCH[9].Line, SLCD_SCH[9].LineGroup, small5_on);

    // 单位图标
    SLCD_SearchName("MM ", &COMn, &SEGn);
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, !s_unit_mode);
    SLCD_SearchName("IN ", &COMn, &SEGn);
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, s_unit_mode);

    // 测量方向箭头
    SLCD_SearchName("L5 ", &COMn, &SEGn); // UP
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, (s_direction_sign == 1));
    SLCD_SearchName("L4 ", &COMn, &SEGn); // DOWN
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, (s_direction_sign == -1));

    // 模式基础图标
    SLCD_SearchName("L3 ", &COMn, &SEGn); // RAN
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, (s_measure_mode != 0));
    SLCD_SearchName("W7 ", &COMn, &SEGn); // TOL
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, (s_tol_mode == 1));
    SLCD_SearchName("W8 ", &COMn, &SEGn); // SET
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, (s_tol_mode == 2));

    /* ================== 图标复用判定逻辑 ================== */
    if (s_tol_mode == 1) { 
        // 质检判定模式
        if (val > s_limit_up) show_l2 = 1;       // 大于上限亮 |< 
        else if (val < s_limit_down) show_w9 = 1;// 小于下限亮 >|
        else show_l1 = 1;                        // 合格亮 OK
    } else if (s_tol_mode == 2) {
        // 设置模式：用箭头提示当前正在设什么
        if (s_edit_target == 0) show_l2 = 1;     // 设上限亮 |<
        else show_w9 = 1;                        // 设下限亮 >|
    } else {
        // 极值擂台模式
        if (s_measure_mode == 1) show_w9 = 1;    // 模式1亮 >| (代表MAX)
        if (s_measure_mode == 2) show_l2 = 1;    // 模式2亮 |< (代表MIN)
    }

    SLCD_SearchName("W9 ", &COMn, &SEGn); // >|
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, show_w9);
    SLCD_SearchName("L2 ", &COMn, &SEGn); // |<
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, show_l2);
    SLCD_SearchName("L1 ", &COMn, &SEGn); // OK
    if (COMn != 0xFF) SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, show_l1);
}

/* ======================== 应用任务入口 ======================== */

void SLCD_Basic_Sample(void)
{
    int32_t raw_data, true_raw, val_display, final_show; 

    SLCD_Configure();
    Key_Configure();

    while (1) {
        READ_DATA_OUT();                                    
        raw_data = (int32_t)display[0]; 
        true_raw = Filter_Process(raw_data);                
        Check_Buttons(true_raw);                            
        
        val_display = Get_Physical_Value(true_raw);         
        val_display = val_display * s_direction_sign; 

        // 极限值打擂台与冻结
        if (s_max_val == -9999999 || s_min_val == 9999999) {
            s_max_val = val_display; s_min_val = val_display;
        } else if (s_measure_mode == 1 || s_measure_mode == 2) {
            if (val_display > s_max_val) s_max_val = val_display;
            if (val_display < s_min_val) s_min_val = val_display;
        }

        // 路由分发要显示的数据
        if (s_tol_mode == 2) {
            // SET 模式下，强制显示正在设定的门槛值
            final_show = (s_edit_target == 0) ? s_limit_up : s_limit_down;
        } else {
            switch (s_measure_mode) {
                case 0: final_show = val_display; break;
                case 1: final_show = s_max_val; break;
                case 2: final_show = s_min_val; break;
                case 3: final_show = s_max_val - s_min_val; break; 
                default: final_show = val_display; break;
            }
        }

        // 闪烁时钟 (20ms * 10 = 200ms)
        s_blink_timer++;
        if (s_blink_timer >= 10) { 
            s_blink_timer = 0; 
            s_blink_flag = !s_blink_flag;
            if (s_tol_mode == 2) s_last_display = -999999; // 仅在设置模式下强刷屏幕产生闪烁
        }

        Update_LCD(final_show); 

        if (g_rx_completed) {
            // 打印收到的原始数据和长度，看看有没有隐藏字符（如 \r \n 空格）
            printf("\r\n[UART Recv]: %s | Len: %d\r\n", g_rx_buffer, (int)strlen(g_rx_buffer));

            // 为了防止末尾换行符干扰，我们不再用 strcmp
            // 改用 strstr (查找包含关系) 这种方式最稳
            if (strstr(g_rx_buffer, "DUMP")) {
                Dump_Calibration_Data();
            } 
            else if (strstr(g_rx_buffer, "CAL:")) {
                Process_Serial_Cal_Command(g_rx_buffer);
            }
            else {
                printf("Error: Unknown Command!\r\n");
            }
            
            // 处理完必须重置，否则会反复触发
            g_rx_index = 0;
            g_rx_completed = 0;
            memset(g_rx_buffer, 0, RX_BUF_SIZE);
        }

        PLATFORM_DelayMS(20);
    }
}

