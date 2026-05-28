#define _PLATFORM_C_
#include <stdio.h>
#include <string.h>
#include "platform.h"
#include "user.h"
#include "RAWdata.h"
#include "uart.h"
#include "power.h"
#include "calibration.h"
#include "postern.h"
/* 按键按下时的电平，除 PA0 外其它按键均为上拉输入，按下为低电平 */
#define KEY_PRESS_LEVEL              Bit_RESET
#define PA0_RELEASE_WAIT_COUNT       800000U
#define PA0_WAKE_DEBOUNCE_COUNT      20U
#define PWR_WAKE_FLAG_CLEAR_MASK     (PWR_SCR_CWUF0_Msk | PWR_SCR_CWUF1_Msk | PWR_SCR_CWUF2_Msk | \
                                      PWR_SCR_CWUF3_Msk | PWR_SCR_CWUF4_Msk | PWR_SCR_CWUF5_Msk)
/* 短按判定的最小扫描次数，用来过滤机械抖动 */
#define KEY_SHORT_MIN_COUNT          2U
/* 长按判定次数，当前主循环节拍下约为长按 1 秒左右 */
#define KEY_LONG_COUNT               50U
/* 强制刷新显示的哨兵值，确保下一次 LCD_ShowNumber 不会因为数值相同而跳过刷新 */
#define DISPLAY_FORCE_REFRESH        0x7FFFFFFF
/* 原始计数换算到微米的分子，根据容栅尺比例设置 */
#define RULER_UM_NUMERATOR           5080L
/* 原始计数换算到微米的分母，与 RULER_UM_NUMERATOR 配合使用 */
#define RULER_UM_DENOMINATOR         1024L
/* 微米换算到英制半位的分子，半位代表 0.00005 inch */
#define INCH_FINE_HALF_STEP_NUMERATOR 20000L
#define INCH_COARSE_HALF_STEP_NUMERATOR 2000L
/* 微米换算到英制显示值的分母，1 inch = 25400 um */
#define INCH_DISPLAY_DENOMINATOR     25400L
/* 显示死区滤波阈值，原始换算后的显示值在正负 10 内跳动时保持不变 */
#define DISPLAY_FILTER_DEADBAND      10L
#define STARTUP_ZERO_FRAME_COUNT      16U
#define STARTUP_ZERO_MAX_ATTEMPTS     64U

typedef enum
{
    KEY_ACTION_ZERO = 0,
    KEY_ACTION_CLEAR_EXTREME,
    KEY_ACTION_ABS_TOGGLE,
    KEY_ACTION_MEASURE_MODE_NEXT,
    KEY_ACTION_SET_DIGIT_NEXT,
    KEY_ACTION_UNIT_SWITCH,
    KEY_ACTION_SET_DIGIT_INC,
    KEY_ACTION_DIRECTION_TOGGLE,
    KEY_ACTION_TOL_TOGGLE,
    KEY_ACTION_SET_TOGGLE,
    KEY_ACTION_SET_TARGET_TOGGLE
} KeyAction_t;
/* SysTick 毫秒延时计数器，由中断递减 */
volatile uint32_t PLATFORM_DelayTick = 0U;
/* 断码 LCD 段码映射表，在 slcd_basic.c 中定义 */
extern SLCD_IO_TypeDef SLCD_SCH[];
/* 上一次显示值，用来减少重复刷屏 */
static int32_t s_last_display = 0x7FFFFFFF;
/* INC 模式零点原始值 */
static int32_t s_zero_offset = 0;
/* ABS 模式参考零点原始值 */
static int32_t s_abs_offset = 0;
static uint8_t s_abs_mode = 0U;
static uint8_t s_unit_mode = 0U;
static int8_t s_direction_sign = 1;
static uint8_t s_measure_mode = 0U;
static int32_t s_max_val = -9999999L;
static int32_t s_min_val = 9999999L;
static uint8_t s_tol_mode = 0U;
static int32_t s_limit_up = 10000L;
static int32_t s_limit_down = 5000L;
static uint8_t s_edit_target = 0U;
static uint8_t s_edit_digit = 0U;
static uint8_t s_is_first_run = 1U;
/* PA0 中断置位的电源请求：运行时按一下关机，STOP 模式中按一下唤醒开机 */
static volatile uint8_t s_pa0_power_request = 0U;
static volatile uint8_t s_pa0_wakeup_event = 0U;
static volatile uint8_t s_low_power_active = 0U;
static uint8_t s_pa0_debounce_count = 0U;
/* 显示滤波器是否已经有基准值 */
static uint8_t s_display_filter_ready = 0U;
static int32_t s_display_filter_value = 0L;
/**
 * @brief 复位显示滤波器
 */
static void Reset_Display_Filter(void);
static void Platform_Capture_Startup_Zero(void);
/**
 * @brief 对显示值做死区滤波，抑制正负 10 内的跳动
 * @param new_value 最新计算出的显示值
 * @return 滤波后的稳定显示值
 */
static int32_t Filter_Display_Value(int32_t new_value);
/**
 * @brief 低电量保护休眠入口
 */
static void Platform_Enter_LowBattery_Sleep(void);
/**
 * @brief 处理低电量唤醒后的保存值闪烁和重新归零
 * @param raw_value 当前原始值，用作新的开机零点
 * @return 1 表示已处理恢复流程，0 表示没有恢复请求
 */
static uint8_t Platform_Handle_LowBattery_Restore(int32_t raw_value);
static void Platform_Prepare_Stop_Entry(void);
static uint8_t Platform_Handle_Power_Key_Request(void);
static uint8_t Platform_Is_Key_Action_Allowed(KeyAction_t action);
static void Handle_Abs_Action(void);
static uint8_t Handle_Debug_Key_Action(void);
static uint8_t Check_Postern_Buttons(void);
static void LCD_ShowPosternOption(uint8_t option);
/**
 * @brief 软件空循环延时
 * @param cycles 循环次数，数值越大延时越长
 */
static void APP_DelayCycles(uint32_t cycles)
{
    while (cycles-- != 0U) {
        __NOP();
    }
}

/**
 * @brief  低电量保护休眠入口
 */
static void Platform_Prepare_Stop_Entry(void)
{
    EXTI_ClearITPendingBit(EXTI_Line0);
    PWR->SCR = PWR_WAKE_FLAG_CLEAR_MASK;

    EXTI_ClearITPendingBit(EXTI_Line0);
    PWR->SCR = PWR_WAKE_FLAG_CLEAR_MASK;
    __DSB();
}
/**
 * @brief 按段码名称控制单个图标或段的亮灭
 * @param name 段码名称，例如 "W6 "、"MM "、"P4 "
 * @param state 非 0 点亮，0 熄灭
 */
static void LCD_SetIcon(const char *name, uint8_t state)
{
    uint8_t com;
    uint8_t seg;
    SLCD_SearchName(name, &com, &seg);
    if ((com != 0xFFU) && (seg != 0xFFU)) {
        SLCD_WriteBit(com, SLCD_SCH[seg].Line, SLCD_SCH[seg].LineGroup, state);
    }
}
/**
 * @brief 控制负号段显示
 * @param enable 非 0 显示负号，0 关闭负号
 */
static void LCD_ShowMinus(uint8_t enable)
{
    uint8_t com;
    uint8_t seg;
    SLCD_SearchName("1G ", &com, &seg);
    if ((com != 0xFFU) && (seg != 0xFFU)) {
        SLCD_WriteBit(com, SLCD_SCH[seg].Line, SLCD_SCH[seg].LineGroup, enable);
    }
}
/**
 * @brief 按当前单位格式显示测量值
 * @param value 公制时单位为 0.001mm，英制时单位为 0.00005inch 半位
 * @param unit_mode 0 表示 mm，1 表示 inch
 */
static void LCD_ShowNumber(int32_t value, uint8_t unit_mode)
{
    char buf[8];
    uint8_t is_negative = 0U;
    int32_t abs_value;
    int32_t centi_value;
    uint8_t inch_half_5 = 0U;
    uint8_t display_precision;
    uint8_t i;
    /* 显示值没有变化时不重复写 LCD，减少断码屏闪烁 */
    if (value == s_last_display) {
        return;
    }   
    s_last_display = value;
    if (value < 0) {
        is_negative = 1U;
        abs_value = -value;
    } else {
        abs_value = value;
    }
    /* 公制显示：小于 10mm 显示 3.000，超过 10mm 显示 12.000 */
    if (unit_mode == 0U) {
        LCD_SetIcon("P4 ", 0U);
        display_precision = Postern_GetMetricPrecision();
        if (display_precision == 2U) {
            /* 后门选项 1：百分位显示内部仍使用 0.001mm 计算，只在显示时四舍五入到 0.01mm */
            centi_value = (abs_value + 5L) / 10L;
            if (centi_value > 99999L) {
                centi_value = 99999L;
            }
            if (centi_value == 0L) {
                is_negative = 0U;
            }
            sprintf(buf, "%05ld", centi_value);
            if (centi_value < 1000L) {
                SLCD_DisplayNumber2(0U, ' ', 0U);
                SLCD_DisplayNumber2(1U, ' ', 0U);
                SLCD_DisplayNumber2(2U, buf[2], 1U);
                SLCD_DisplayNumber2(3U, buf[3], 0U);
                SLCD_DisplayNumber2(4U, buf[4], 0U);
            } else if (centi_value < 10000L) {
                SLCD_DisplayNumber2(0U, ' ', 0U);
                for (i = 1U; i < 5U; i++) {
                    SLCD_DisplayNumber2(i, buf[i], (i == 2U) ? 1U : 0U);
                }
            } else {
                for (i = 0U; i < 5U; i++) {
                    SLCD_DisplayNumber2(i, buf[i], (i == 2U) ? 1U : 0U);
                }
            }
        } else {
            /* 后门选项 2：千分位显示选项 3 预留，当前也按千分位显示 */
            if (abs_value > 99999L) {
                abs_value = 99999L;
            }
            if (abs_value < 10000L) {
                sprintf(buf, "%04ld", abs_value);
                SLCD_DisplayNumber2(0U, ' ', 0U);
                for (i = 0U; i < 4U; i++) {
                    SLCD_DisplayNumber2((uint8_t)(i + 1U), buf[i], (i == 0U) ? 1U : 0U);
                }
            } else {
                sprintf(buf, "%05ld", abs_value);
                for (i = 0U; i < 5U; i++) {
                    SLCD_DisplayNumber2(i, buf[i], (i == 1U) ? 1U : 0U);
                }
            }
        }
    } else {
        /* 英制显示：主数字显示 0.0000，P4 半位显示最后的 5 */
        display_precision = Postern_GetMetricPrecision();
        inch_half_5 = (uint8_t)(abs_value & 0x01L);
        abs_value = abs_value / 2L;
        if (abs_value > 99999L) {
            abs_value = 99999L;
            inch_half_5 = 0U;
        }
        if ((abs_value == 0L) && (inch_half_5 == 0U)) {
            is_negative = 0U;
        }
        sprintf(buf, "%05ld", abs_value);
        if (display_precision == 2U) {
            if (abs_value < 10000L) {
                SLCD_DisplayNumber2(0U, ' ', 0U);
                SLCD_DisplayNumber2(1U, buf[1], 1U);
                SLCD_DisplayNumber2(2U, buf[2], 0U);
                SLCD_DisplayNumber2(3U, buf[3], 0U);
                SLCD_DisplayNumber2(4U, buf[4], 0U);
            } else {
                for (i = 0U; i < 5U; i++) {
                    SLCD_DisplayNumber2(i, buf[i], (i == 1U) ? 1U : 0U);
                }
            }
        } else {
            for (i = 0U; i < 5U; i++) {
                SLCD_DisplayNumber2(i, buf[i], (i == 0U) ? 1U : 0U);
            }
        }
    }
    LCD_SetIcon("P4 ", inch_half_5);
    LCD_ShowMinus(is_negative);
}
/**
 * @brief 校准移动过程中显示传感器原始值
 * @param raw_value SN7750A01 当前有符号原始值
 */
/**
 * @brief 后门菜单只显示 1/2/3 当前选项，不带小数点和普通测量图标
 */
static void LCD_ShowPosternOption(uint8_t option)
{
    static uint8_t s_last_option = 0xFFU;
    if (option == s_last_option) {
        return;
    }
    s_last_option = option;
    SLCD_Clear(0U);
    SLCD_DisplayNumber2(0U, ' ', 0U);
    SLCD_DisplayNumber2(1U, ' ', 0U);
    SLCD_DisplayNumber2(2U, ' ', 0U);
    SLCD_DisplayNumber2(3U, ' ', 0U);
    SLCD_DisplayNumber2(4U, (char)('0' + option), 0U);
    LCD_ShowMinus(0U);
    s_last_display = DISPLAY_FORCE_REFRESH;
}

static void LCD_ShowRawNumber(int32_t raw_value)
{
    char buf[8];
    uint8_t is_negative = 0U;
    int32_t abs_value;
    uint8_t i;
    if (raw_value < 0) {
        is_negative = 1U;
        abs_value = -raw_value;
    } else {
        abs_value = raw_value;
    }
    if (abs_value > 99999L) {
        abs_value = 99999L;
    }
    sprintf(buf, "%05ld", abs_value);
    for (i = 0U; i < 5U; i++) {
        SLCD_DisplayNumber2(i, buf[i], 0U);
    }
    LCD_SetIcon("P4 ", 0U);
    LCD_ShowMinus(is_negative);
    s_last_display = DISPLAY_FORCE_REFRESH;
}
/**
 * @brief 刷新 ABS、单位、方向、极值和公差等状态图标
 * @param value 当前显示值，用于判断公差范围图标
 */
static void LCD_UpdateStatusIcons(int32_t value)
{
    uint8_t show_w9 = 0U;
    uint8_t show_l2 = 0U;
    uint8_t show_l1 = 0U;
    LCD_SetIcon("W6 ", s_abs_mode);
    LCD_SetIcon("MM ", (s_unit_mode == 0U));
    LCD_SetIcon("IN ", (s_unit_mode != 0U));
    LCD_SetIcon("L5 ", (s_direction_sign > 0));
    LCD_SetIcon("L4 ", (s_direction_sign < 0));
    LCD_SetIcon("L3 ", (s_measure_mode != 0U));
    LCD_SetIcon("W7 ", (s_tol_mode == 1U));
    LCD_SetIcon("W8 ", (s_tol_mode == 2U));
    if (s_tol_mode == 1U) {
        if (value > s_limit_up) {
            show_l2 = 1U;
        } else if (value < s_limit_down) {
            show_w9 = 1U;
        } else {
            show_l1 = 1U;
        }
    } else if (s_tol_mode == 2U) {
        if (s_edit_target == 0U) {
            show_l2 = 1U;
        } else {
            show_w9 = 1U;
        }
    } else {
        show_w9 = (s_measure_mode == 1U);
        show_l2 = (s_measure_mode == 2U);
        show_l1 = 0U;
    }
    LCD_SetIcon("W9 ", show_w9);
    LCD_SetIcon("L2 ", show_l2);
    LCD_SetIcon("L1 ", show_l1);
}
/**
 * @brief 进入低功耗前清空 LCD，避免断码屏残影
 */
static void LCD_Clear_Before_Sleep(void)
{
    SLCD_Clear(0U);
    APP_DelayCycles(300000U);
    SLCD_Clear(0U);
    APP_DelayCycles(300000U);
}
/**
 * @brief 初始化按键 GPIO，并配置 PA0 外部中断
 */
static void Platform_Capture_Startup_Zero(void)
{
    uint8_t valid_count = 0U;
    uint8_t attempt_count = 0U;
    int64_t raw_sum = 0;
    int32_t raw_value = 0;

    SLCD_Clear(1U);
    s_last_display = DISPLAY_FORCE_REFRESH;

    while ((valid_count < STARTUP_ZERO_FRAME_COUNT) &&
           (attempt_count < STARTUP_ZERO_MAX_ATTEMPTS)) {
        attempt_count++;
        READ_DATA_OUT();
        if (g_sn7750_frame_valid != 0U) {
            raw_value = g_sn7750_signed_raw;
            raw_sum += raw_value;
            valid_count++;
        }
        APP_DelayCycles(200000U);
    }

    if (valid_count != 0U) {
        raw_value = (int32_t)(raw_sum / valid_count);
    } else {
        raw_value = g_sn7750_signed_raw;
    }

    s_zero_offset = raw_value;
    s_abs_offset = raw_value;
    s_is_first_run = 0U;
    Reset_Display_Filter();
    s_last_display = DISPLAY_FORCE_REFRESH;
}

/* 按键配置 */
void Key_Configure(void)
{
    GPIO_InitTypeDef gpio;
    /* 打开按键端口、PWR 和 EXTI 相关时钟 */
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_GPIOA | RCC_AHBPeriph_GPIOC | RCC_AHBPeriph_GPIOD, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);
    GPIO_StructInit(&gpio);
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    gpio.GPIO_Pin = GPIO_Pin_11 | GPIO_Pin_12;
    GPIO_Init(GPIOA, &gpio);
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    gpio.GPIO_Pin = GPIO_Pin_13;
    GPIO_Init(GPIOC, &gpio);
    gpio.GPIO_Pin = GPIO_Pin_7;
    GPIO_Init(GPIOD, &gpio);
    /* PA0 使用上升沿外部中断，睡眠时作为唤醒键，运行时作为关机键 */
}

void PA0_Key_EXTI_Init(void)
{
    GPIO_InitTypeDef gpio;
    EXTI_InitTypeDef exti;
    NVIC_InitTypeDef nvic;

    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_GPIOA, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_SYSCFG | RCC_APB2Periph_EXTI, ENABLE);

    GPIO_StructInit(&gpio);
    gpio.GPIO_Pin = GPIO_Pin_0;
    gpio.GPIO_Mode = GPIO_Mode_FLOATING;
    GPIO_Init(GPIOA, &gpio);

    SYSCFG_EXTILineConfig(EXTI_PortSourceGPIOA, EXTI_PinSource0);
    EXTI_ClearITPendingBit(EXTI_Line0);
    EXTI_StructInit(&exti);
    exti.EXTI_Line = EXTI_Line0;
    exti.EXTI_Mode = EXTI_Mode_Interrupt;
    exti.EXTI_Trigger = EXTI_Trigger_Rising;
    exti.EXTI_LineCmd = ENABLE;
    EXTI_Init(&exti);
    nvic.NVIC_IRQChannel = EXTI0_1_IRQn;
    nvic.NVIC_IRQChannelPriority = 0U;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);
}
/**
 * @brief PA0 外部中断服务函数
 */
void EXTI0_1_IRQHandler(void)
{
    if (EXTI_GetITStatus(EXTI_Line0) != RESET) {
        /* 低功耗状态下 PA0 只作为唤醒事件，不立即执行关机请求 */
        EXTI_ClearITPendingBit(EXTI_Line0);

        if (s_low_power_active != 0U) {
            s_pa0_wakeup_event = 1U;
        } else {
            s_pa0_power_request = 1U;
        }
    }
}
/**
 * @brief STOP 模式唤醒后恢复系统时钟、LCD、按键、串口和电量采样
 * @param pa0_wake 非 0 表示本次由 PA0 唤醒，用于屏蔽唤醒瞬间误触发电源键
 */
static void Platform_Recover_From_Stop(uint8_t pa0_wake)
{
    (void)pa0_wake;
    s_pa0_power_request = 0U;
    s_pa0_debounce_count = PA0_WAKE_DEBOUNCE_COUNT;

    /* STOP 唤醒后系统时钟会变化，必须重新初始化依赖时钟的外设 */
    SystemInit();
    SLCD_Configure();
    Power_Configure();
    CPLD_Configure();
    Key_Configure();
    PA0_Key_EXTI_Init();
    /* UART1 调试串口暂时不恢复
       当前阶段低功耗唤醒后只恢复显示、按键、ADC 和容栅采样，减少调试外设对稳定性的影响 */
    s_pa0_power_request = 0U;
    Reset_Display_Filter();
    s_last_display = DISPLAY_FORCE_REFRESH;
    EXTI_ClearITPendingBit(EXTI_Line0);
}

/**
 * @brief 消费 PA0 电源键请求，并在允许时进入 STOP 休眠
 * @return 1 表示本轮已经处理电源键并进入过休眠，0 表示没有电源键请求
 * @note PA0 是独立电源键，不应受校准、后门菜单、普通测量模式影响
 */
static uint8_t Platform_Handle_Power_Key_Request(void)
{
    if (s_pa0_debounce_count > 0U) {
        s_pa0_debounce_count--;
    }

    if (s_pa0_power_request == 0U) {
        return 0U;
    }

    s_pa0_power_request = 0U;
    if (s_pa0_debounce_count != 0U) {
        return 0U;
    }

    Enter_Deep_Sleep();
    s_last_display = DISPLAY_FORCE_REFRESH;
    return 1U;
}
/**
 * @brief 普通长按休眠入口
 */
void Enter_Deep_Sleep(void)
{
    uint8_t pa0_wake;
    LCD_Clear_Before_Sleep();
    s_pa0_power_request = 0U;
    s_pa0_wakeup_event = 0U;
    s_pa0_debounce_count = 0U;
    s_last_display = DISPLAY_FORCE_REFRESH;
    Platform_Prepare_Stop_Entry();
    s_low_power_active = 1U;
    /* 进入 STOP，等待 PA0 外部中断唤醒 */
    PWR_EnterSTOPMode(PWR_MODE_STOP, PWR_STOPEntry_WFI);
    s_low_power_active = 0U;
    pa0_wake = s_pa0_wakeup_event;
    s_pa0_wakeup_event = 0U;
    Platform_Recover_From_Stop(pa0_wake);
}
/**
 * @brief 低电量保护休眠入口
 * @details 电量仍低于开机阈值时会反复清屏并进入 STOP，直到电压恢复后才回到主流程
 */
static void Platform_Enter_LowBattery_Sleep(void)
{
    uint8_t pa0_wake;
    do {
        LCD_Clear_Before_Sleep();
        s_pa0_power_request = 0U;
        s_pa0_wakeup_event = 0U;
        s_pa0_debounce_count = 0U;
        s_last_display = DISPLAY_FORCE_REFRESH;
        Platform_Prepare_Stop_Entry();
        s_low_power_active = 1U;
        /* 进入 STOP，等待 PA0 外部中断唤醒 */
        PWR_EnterSTOPMode(PWR_MODE_STOP, PWR_STOPEntry_WFI);
        s_low_power_active = 0U;
        pa0_wake = s_pa0_wakeup_event;
        s_pa0_wakeup_event = 0U;
        Platform_Recover_From_Stop(pa0_wake);
    } while (Power_Is_Wake_Voltage_Enough() == 0U);
    Power_Mark_LowBattery_WakeReady();
}
/**
 * @brief 处理低电量唤醒后的保存值闪烁和重新归零
 * @param raw_value 当前原始值，用作新的开机零点
 * @return 1 表示已完成恢复流程，0 表示没有恢复请求
 */
static uint8_t Platform_Handle_LowBattery_Restore(int32_t raw_value)
{
    uint8_t i;
    int32_t saved_value;
    uint8_t saved_unit;
    if (Power_Consume_Restore_Request() == 0U) {
        return 0U;
    }
    /* 如果低电量休眠前保存过测量值，唤醒后先闪烁三次提示用户 */
    if (Power_Has_Saved_Measure() != 0U) {
        saved_value = Power_Get_Saved_Measure();
        saved_unit = Power_Get_Saved_Unit_Mode();
        for (i = 0U; i < 3U; i++) {
            LCD_ShowNumber(saved_value, saved_unit);
            LCD_UpdateStatusIcons(saved_value);
            APP_DelayCycles(450000U);
            SLCD_Clear(0U);
            s_last_display = DISPLAY_FORCE_REFRESH;
            APP_DelayCycles(450000U);
        }
        Power_Clear_Saved_Measure();
    }
    s_zero_offset = raw_value;
    s_abs_offset = raw_value;
    s_abs_mode = 0U;
    s_measure_mode = 0U;
    s_max_val = -9999999L;
    s_min_val = 9999999L;
    s_is_first_run = 0U;
    Reset_Display_Filter();
    s_last_display = DISPLAY_FORCE_REFRESH;
    return 1U;
}
/**
 * @brief 将传感器原始值转换成当前单位下的显示值
 * @param true_raw 当前有符号原始值
 * @return 公制返回 0.001mm 单位，英制返回 0.00005inch 半位单位
 */
static int32_t Get_Display_Value(int32_t true_raw)
{
    int32_t diff_raw;
    int32_t um_value;
    if (s_is_first_run != 0U) {
        s_zero_offset = true_raw;
        s_abs_offset = true_raw;
        s_is_first_run = 0U;
    }
    if (s_abs_mode != 0U) {
        diff_raw = true_raw - s_abs_offset;
    } else {
        diff_raw = true_raw - s_zero_offset;
    }
    um_value = (int32_t)(((int64_t)diff_raw * RULER_UM_NUMERATOR) / RULER_UM_DENOMINATOR);
    /* 如果已经完成 6 点校准，优先使用校准表修正线性误差 */
    um_value = Calibration_ApplyToUm(diff_raw, um_value);
    if (s_unit_mode != 0U) {
        if (Postern_GetMetricPrecision() == 2U) {
            return (int32_t)(((int64_t)um_value * INCH_COARSE_HALF_STEP_NUMERATOR) / INCH_DISPLAY_DENOMINATOR);
        }
        return (int32_t)(((int64_t)um_value * INCH_FINE_HALF_STEP_NUMERATOR) / INCH_DISPLAY_DENOMINATOR);
    }
    return um_value;
}
/**
 * @brief 复位显示滤波器
 */
static void Reset_Display_Filter(void)
{
    s_display_filter_ready = 0U;
}

/**
 * @brief 对显示值做死区滤波，抑制正负 10 内的小幅跳动
 * @param new_value 最新计算出的显示值
 * @return 滤波后的稳定显示值
 */
static int32_t Filter_Display_Value(int32_t new_value)
{
    int32_t diff;
    int32_t abs_diff;
    if (s_display_filter_ready == 0U) {
        s_display_filter_value = new_value;
        s_display_filter_ready = 1U;
        return s_display_filter_value;
    }

    diff = new_value - s_display_filter_value;
    abs_diff = (diff < 0) ? -diff : diff;

    if (abs_diff > DISPLAY_FILTER_DEADBAND) {
        s_display_filter_value = new_value;
    }

    return s_display_filter_value;
}
/**
 * @brief 扫描并处理按键功能
 * @param true_raw 当前原始值，用于清零和低功耗前记录基准
 * @return 1 表示本轮已进入特殊流程，0 表示继续普通显示流程
 */
/**
 * @brief 执行一次 ABS 按键动作
 * @details 现在 ABS 由 K2 长按触发；PA0 已改为独立电源键，不再参与 ABS/校准连击
 */
static void Handle_Abs_Action(void)
{
    s_abs_mode = !s_abs_mode;
    Reset_Display_Filter();
    s_last_display = DISPLAY_FORCE_REFRESH;
}

/**
 * @brief 执行一次调试/校准入口键动作
 * @details K3 原来是公英制转换键，现在改为调试键；连续短按 7 次进入首次校准
 *          校准完成保存后会锁定，后期不能重新进入，除非重新烧录程序让校准表失效
 */
static uint8_t Handle_Debug_Key_Action(void)
{
    if (Calibration_RecordAbsPress() != 0U) {
        s_abs_mode = 0U;
        s_unit_mode = 0U;
        Reset_Display_Filter();
        s_last_display = DISPLAY_FORCE_REFRESH;
        return 1U;
    }
    return 0U;
}

/**
 * @brief 判断某个按键动作在当前工作模式下是否允许执行
 * @details
 * 这里集中维护“模式互锁”规则，避免每个按键分支里散落很多条件：
 * 1. 普通测量模式：允许归零、ABS、单位切换、方向切换、进入 MAX/MIN/RAN、进入 TOL/SET
 * 2. MAX/MIN/RAN 模式：K2 短按只允许清极值，不允许改零点；同时禁止 TOL/SET，避免两个统计/判定模式叠在一起
 * 3. TOL 判定模式：不允许归零、ABS、单位切换、方向切换和 MAX/MIN/RAN，只允许退出 TOL 或长按进入 SET
 * 4. SET 设置模式：只允许编辑公差数值、切换上下限、退出 SET；其它测量类动作全部屏蔽
 * 5. ABS 模式：K2 短按不改 INC 零点，避免用户在绝对模式下误把相对零点覆盖
 */
static uint8_t Platform_Is_Key_Action_Allowed(KeyAction_t action)
{
    switch (action) {
        case KEY_ACTION_ZERO:
            return ((s_tol_mode == 0U) && (s_measure_mode == 0U) && (s_abs_mode == 0U)) ? 1U : 0U;

        case KEY_ACTION_CLEAR_EXTREME:
            return ((s_tol_mode == 0U) && (s_measure_mode != 0U)) ? 1U : 0U;

        case KEY_ACTION_ABS_TOGGLE:
        case KEY_ACTION_DIRECTION_TOGGLE:
            return ((s_tol_mode == 0U) && (s_measure_mode == 0U)) ? 1U : 0U;

        case KEY_ACTION_MEASURE_MODE_NEXT:
            return (s_tol_mode == 0U) ? 1U : 0U;

        case KEY_ACTION_UNIT_SWITCH:
            return ((s_tol_mode == 0U) && (s_measure_mode == 0U)) ? 1U : 0U;

        case KEY_ACTION_TOL_TOGGLE:
            return ((s_tol_mode != 2U) && (s_measure_mode == 0U)) ? 1U : 0U;

        case KEY_ACTION_SET_TOGGLE:
            return ((s_tol_mode == 2U) || (s_measure_mode == 0U)) ? 1U : 0U;

        case KEY_ACTION_SET_DIGIT_NEXT:
        case KEY_ACTION_SET_DIGIT_INC:
        case KEY_ACTION_SET_TARGET_TOGGLE:
            return (s_tol_mode == 2U) ? 1U : 0U;

        default:
            return 0U;
    }
}

static uint8_t Check_Buttons(int32_t true_raw)
{
    int32_t *target_limit;
    int32_t pow10[5] = {10000, 1000, 100, 10, 1};
    int32_t val;
    int32_t p_val;
    int32_t d_val;
    static uint16_t k2_press_timer = 0U;
    static uint8_t k2_was_pressed = 0U;
    static uint16_t k3_press_timer = 0U;
    static uint8_t k3_was_pressed = 0U;
    static uint16_t k5_press_timer = 0U;
    static uint8_t k5_was_pressed = 0U;
    /* PA0 是独立电源键，统一交给公共入口处理，保证普通测量和特殊模式行为一致 */
    if (Platform_Handle_Power_Key_Request() != 0U) {
        return 1U;
    }
    /* K2：短按归零或清极值，长按执行 ABS */
    if (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_12) == KEY_PRESS_LEVEL) {
        k2_press_timer++;
        k2_was_pressed = 1U;
        if (k2_press_timer == KEY_LONG_COUNT) {
            if (Platform_Is_Key_Action_Allowed(KEY_ACTION_ABS_TOGGLE) != 0U) {
                Handle_Abs_Action();
            }
        }
    } else if (k2_was_pressed != 0U) {
        if ((k2_press_timer > KEY_SHORT_MIN_COUNT) && (k2_press_timer < KEY_LONG_COUNT)) {
            if (Platform_Is_Key_Action_Allowed(KEY_ACTION_CLEAR_EXTREME) != 0U) {
                s_max_val = -9999999L;
                s_min_val = 9999999L;
                Reset_Display_Filter();
                s_last_display = DISPLAY_FORCE_REFRESH;
            } else if (Platform_Is_Key_Action_Allowed(KEY_ACTION_ZERO) != 0U) {
                s_zero_offset = true_raw;
                Reset_Display_Filter();
                s_last_display = DISPLAY_FORCE_REFRESH;
            }
        }
        k2_press_timer = 0U;
        k2_was_pressed = 0U;
    }
    /* K4：普通模式切换最大/最小/差值，设置模式移动编辑位 */
    if (GPIO_ReadInputDataBit(GPIOD, GPIO_Pin_7) == KEY_PRESS_LEVEL) {
        APP_DelayCycles(30000U);
        if (GPIO_ReadInputDataBit(GPIOD, GPIO_Pin_7) == KEY_PRESS_LEVEL) {
            if (Platform_Is_Key_Action_Allowed(KEY_ACTION_SET_DIGIT_NEXT) != 0U) {
                s_edit_digit = (uint8_t)((s_edit_digit + 1U) % 5U);
                Reset_Display_Filter();
                s_last_display = DISPLAY_FORCE_REFRESH;
            } else if (Platform_Is_Key_Action_Allowed(KEY_ACTION_MEASURE_MODE_NEXT) != 0U) {
                s_measure_mode = (uint8_t)((s_measure_mode + 1U) % 4U);
                if (s_measure_mode == 1U) {
                    s_max_val = -9999999L;
                    s_min_val = 9999999L;
                }
                Reset_Display_Filter();
                s_last_display = DISPLAY_FORCE_REFRESH;
            }
            while (GPIO_ReadInputDataBit(GPIOD, GPIO_Pin_7) == KEY_PRESS_LEVEL) {
                APP_DelayCycles(20000U);
            }
        }
    }
    /* K3：短按切换单位或编辑数字，长按翻转测量方向 */
    if (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_11) == KEY_PRESS_LEVEL) {
        k3_press_timer++;
        k3_was_pressed = 1U;
        if (k3_press_timer == KEY_LONG_COUNT) {
            if (Platform_Is_Key_Action_Allowed(KEY_ACTION_DIRECTION_TOGGLE) != 0U) {
                s_direction_sign = (int8_t)-s_direction_sign;
                s_max_val = -9999999L;
                s_min_val = 9999999L;
                Reset_Display_Filter();
                s_last_display = DISPLAY_FORCE_REFRESH;
            }
        }
    } else if (k3_was_pressed != 0U) {
        if ((k3_press_timer > KEY_SHORT_MIN_COUNT) && (k3_press_timer < KEY_LONG_COUNT)) {
            if (Platform_Is_Key_Action_Allowed(KEY_ACTION_SET_DIGIT_INC) != 0U) {
                target_limit = (s_edit_target == 0U) ? &s_limit_up : &s_limit_down;
                val = *target_limit;
                p_val = pow10[s_edit_digit];
                d_val = (val / p_val) % 10;
                val -= d_val * p_val;
                d_val = (d_val + 1) % 10;
                val += d_val * p_val;
                *target_limit = val;
                s_last_display = DISPLAY_FORCE_REFRESH;
            } else if ((Platform_Is_Key_Action_Allowed(KEY_ACTION_UNIT_SWITCH) != 0U) &&
                       (Handle_Debug_Key_Action() == 0U)) {
                s_unit_mode = !s_unit_mode;
                s_max_val = -9999999L;
                s_min_val = 9999999L;
                Reset_Display_Filter();
                s_last_display = DISPLAY_FORCE_REFRESH;
            }
        }
        k3_press_timer = 0U;
        k3_was_pressed = 0U;
    }
    /* K5：短按开关公差或切换上下限，长按进入/退出公差设置 */
    if (GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_13) == KEY_PRESS_LEVEL) {
        k5_press_timer++;
        k5_was_pressed = 1U;
        if (k5_press_timer == KEY_LONG_COUNT) {
            if (Platform_Is_Key_Action_Allowed(KEY_ACTION_SET_TOGGLE) != 0U) {
                if (s_tol_mode == 2U) {
                    s_tol_mode = 0U;
                } else {
                    s_tol_mode = 2U;
                    s_edit_target = 0U;
                    s_edit_digit = 0U;
                }
                s_last_display = DISPLAY_FORCE_REFRESH;
            }
        }
    } else if (k5_was_pressed != 0U) {
        if ((k5_press_timer > KEY_SHORT_MIN_COUNT) && (k5_press_timer < KEY_LONG_COUNT)) {
            if (Platform_Is_Key_Action_Allowed(KEY_ACTION_SET_TARGET_TOGGLE) != 0U) {
                s_edit_target = !s_edit_target;
                s_last_display = DISPLAY_FORCE_REFRESH;
            } else if (Platform_Is_Key_Action_Allowed(KEY_ACTION_TOL_TOGGLE) != 0U) {
                s_tol_mode = (s_tol_mode == 0U) ? 1U : 0U;
                s_last_display = DISPLAY_FORCE_REFRESH;
            }
        }
        k5_press_timer = 0U;
        k5_was_pressed = 0U;
    }
    return 0U;
}

/* 滤波函数 */
/**
 * @brief 后门菜单按键处理
 * @details 校准完成后进入菜单：K2 短按让 1/2/3 循环累加，K2 长按记一次 ABS；
 *          ABS 连续 7 次后保存当前选项并退出PA0 在菜单中仍是电源键
 */
static uint8_t Check_Postern_Buttons(void)
{
    static uint16_t k2_press_timer = 0U;
    static uint8_t k2_was_pressed = 0U;
    static uint16_t k3_press_timer = 0U;
    static uint8_t k3_was_pressed = 0U;

    Postern_Task();

    if (Platform_Handle_Power_Key_Request() != 0U) {
        return 1U;
    }

    if (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_12) == KEY_PRESS_LEVEL) {
        k2_press_timer++;
        k2_was_pressed = 1U;
    } else if (k2_was_pressed != 0U) {
        if ((k2_press_timer > KEY_SHORT_MIN_COUNT) && (k2_press_timer < KEY_LONG_COUNT)) {
            (void)Postern_RecordZeroPress();
            s_last_display = DISPLAY_FORCE_REFRESH;
        }
        k2_press_timer = 0U;
        k2_was_pressed = 0U;
    }

    if (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_11) == KEY_PRESS_LEVEL) {
        k3_press_timer++;
        k3_was_pressed = 1U;
    } else if (k3_was_pressed != 0U) {
        if ((k3_press_timer > KEY_SHORT_MIN_COUNT) && (k3_press_timer < KEY_LONG_COUNT)) {
            if (Postern_RecordAbsPress() != 0U) {
                (void)Calibration_SavePosternOption(Postern_GetSelectedOption());
                Reset_Display_Filter();
                s_last_display = DISPLAY_FORCE_REFRESH;
            }
        }
        k3_press_timer = 0U;
        k3_was_pressed = 0U;
    }

    return 1U;
}

int32_t Filter_Process(int32_t in)
{
    static int32_t buf[5] = {0};
    static uint8_t init = 0;
    static int32_t avg = 0;

    int32_t temp[5];
    uint8_t i,j;
    int32_t t;

    if(init < 5)
    {
        buf[init++] = in;
        avg = in;
        return in;
    }

    for(i=0;i<4;i++)
        buf[i] = buf[i+1];

    buf[4] = in;

    for(i=0;i<5;i++)
        temp[i]=buf[i];

    for(i=0;i<4;i++)
    {
        for(j=0;j<4-i;j++)
        {
            if(temp[j] > temp[j+1])
            {
                t=temp[j];
                temp[j]=temp[j+1];
                temp[j+1]=t;
            }
        }
    }

    t = temp[2];

    if((in - avg > 20) || (avg - in > 20))
        avg = in;
    else
        avg = (avg * 3 + t) / 4;

    return avg;
}

/**
 * @brief 主采样循环，负责读数、校准、显示、按键、电量和串口调试
 */
void SLCD_Basic_Sample(void){
    int32_t raw_data;
    int32_t display_value;
    int32_t final_show;
    Calibration_Init();
    Postern_Init(Calibration_GetPosternOption());
    Platform_Capture_Startup_Zero();
    while (1) {
        /* 读取 SN7750A01 原始 24 位数据，并在 RAWdata.c 中完成符号扩展 */
        READ_DATA_OUT();
        if (Platform_Handle_Power_Key_Request() != 0U) {
            Power_Task();
            APP_DelayCycles(200000U);
            continue;
        }
        if (g_sn7750_frame_valid == 0U) {
            Power_Task();
            APP_DelayCycles(200000U);
            continue;
        }
        raw_data = g_sn7750_signed_raw;
        raw_data = Filter_Process(raw_data);
        Calibration_Task(raw_data);
        if (Calibration_ConsumeDoneEvent() != 0U) {
            Postern_Start();
            s_last_display = DISPLAY_FORCE_REFRESH;
        }
        /* 校准模式优先级最高，进入后暂停普通测量显示 */
        if (Calibration_IsActive() != 0U) {
            if (Calibration_ShouldShowAll() != 0U) {
                SLCD_Clear(1U);
                s_last_display = DISPLAY_FORCE_REFRESH;
            } else if (Calibration_ShouldHideDisplay() != 0U) {
                SLCD_Clear(0U);
                s_last_display = DISPLAY_FORCE_REFRESH;
            } else if (Calibration_ShouldShowRaw() != 0U) {
                LCD_ShowRawNumber(raw_data);
                LCD_UpdateStatusIcons(raw_data);
            } else {
                LCD_ShowNumber(Calibration_GetDisplayUm(), 0U);
                LCD_UpdateStatusIcons(Calibration_GetDisplayUm());
            }
            // UART1_PrintRawData();
            Power_Task();
            APP_DelayCycles(200000U);
            continue;
        }
        if (Postern_IsActive() != 0U) {
            LCD_ShowPosternOption(Postern_GetMenuOption());
            (void)Check_Postern_Buttons();
            Power_Task();
            APP_DelayCycles(200000U);
            continue;
        }
        if (Platform_Handle_LowBattery_Restore(raw_data) != 0U) {
            Power_Task();
            APP_DelayCycles(200000U);
            continue;
        }
        if (Check_Buttons(raw_data) != 0U) {
            Power_Task();
            APP_DelayCycles(200000U);
            continue;
        }
        display_value = Get_Display_Value(raw_data) * s_direction_sign;
        display_value = Filter_Display_Value(display_value);
        if ((s_max_val == -9999999L) || (s_min_val == 9999999L)) {
            s_max_val = display_value;
            s_min_val = display_value;
        } else if ((s_measure_mode == 1U) || (s_measure_mode == 2U)) {
            if (display_value > s_max_val) {
                s_max_val = display_value;
            }
            if (display_value < s_min_val) {
                s_min_val = display_value;
            }
        }
        if (s_tol_mode == 2U) {
            final_show = (s_edit_target == 0U) ? s_limit_up : s_limit_down;
        } else {
            switch (s_measure_mode) {
                case 1U:
                    final_show = s_max_val;
                    break;
                case 2U:
                    final_show = s_min_val;
                    break;
                case 3U:
                    final_show = s_max_val - s_min_val;
                    break;
                default:
                    final_show = display_value;
                    break;
            }
        }
        LCD_ShowNumber(final_show, s_unit_mode);
        LCD_UpdateStatusIcons(final_show);
        /* 充电 ADC 调试期间先关闭容栅原始数据连续输出，避免串口日志太乱
           如需同时观察容栅数据，可以重新打开 UART1_PrintRawData() */
        // UART1_PrintRawData();
        Power_Task();
        /* 电量低到最后一格时保存当前值并请求低电量休眠 */
        Power_Check_LowBattery(final_show, s_unit_mode);
        if (Power_Consume_LowSleep_Request() != 0U) {
            Platform_Enter_LowBattery_Sleep();
        }
        APP_DelayCycles(200000U);
    }
}
