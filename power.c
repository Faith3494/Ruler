#include "power.h"
#include "platform.h"
#include "uart.h"
#include <stdio.h>
/* 断码 LCD 段码映射表，电池图标通过该表查找 COM/SEG。 */
extern SLCD_IO_TypeDef SLCD_SCH[];
/* 最近一次电池 ADC 原始值，范围 0~4095，便于串口或调试器观察。 */
volatile uint16_t g_power_adc_raw = 0U;
/* 当前电量档位，0 表示无电，1~4 表示 1~4 格。 */
volatile uint8_t g_power_level = 0U;
volatile uint8_t g_power_charging = 0U;
/* 低电量休眠请求，由 power.c 置位，platform.c 消费后真正进入 STOP。 */
static volatile uint8_t s_low_sleep_request = 0U;
/* 低电量休眠前保存的测量值是否有效。 */
static volatile uint8_t s_saved_measure_valid = 0U;
static volatile int32_t s_saved_measure_value = 0L;
static volatile uint8_t s_saved_unit_mode = 0U;
static volatile uint8_t s_restore_request = 0U;
/* 低电量保护触发锁，电量恢复到更高档位后才允许再次触发。 */
static uint8_t s_low_sleep_armed = 0U;
void Power_Update_Display(uint8_t level);
static uint8_t Power_Get_Level(uint16_t adc_raw);
#if (POWER_ADC_DEBUG_PRINT_ENABLE != 0U)
static void Power_Print_ADC_Debug(uint16_t adc_raw, uint8_t level);
#endif
/**
 * @brief 按段码名称控制电池图标的单个部分。
 * @param name 段码名称，例如 "W1 "、"W5 "。
 * @param state 非 0 点亮，0 熄灭。
 */
static void Battery_Set_Icon(const char *name, uint8_t state)
{
    uint8_t com;        
    uint8_t seg;        
    SLCD_SearchName(name, &com, &seg);
    if ((com != 0xFFU) && (seg != 0xFFU)) {
        SLCD_WriteBit(com, SLCD_SCH[seg].Line, SLCD_SCH[seg].LineGroup, state);
    }
}

static void Power_Write_Bars(uint8_t bar1, uint8_t bar2, uint8_t bar3, uint8_t bar4)
{
    Battery_Set_Icon("W1 ", 1U);
    Battery_Set_Icon("W5 ", bar1);
    Battery_Set_Icon("W4 ", bar2);
    Battery_Set_Icon("W3 ", bar3);
    Battery_Set_Icon("W2 ", bar4);
}

void Power_Set_Charging(uint8_t charging)
{
    (void)charging;
    g_power_charging = 0U;
    Power_Update_Display(g_power_level);
}

#if (POWER_ADC_DEBUG_PRINT_ENABLE != 0U)
static void Power_Print_ADC_Debug(uint16_t adc_raw, uint8_t level)
{
    static uint8_t print_count = 0U;
    static uint8_t has_last_adc = 0U;
    static uint16_t last_adc = 0U;
    char buf[128];
    int32_t delta;

    /* 串口输出本身会占用一定时间，所以这里保留一个分频计数。
       当前 power.h 里默认周期为 1，表示每次 Power_Task() 都输出；
       如果后面发现测量刷新被串口拖慢，可以把周期调大，比如 5 或 10。 */
    print_count++;
    if (print_count < POWER_ADC_DEBUG_PRINT_PERIOD_COUNT) {
        return;
    }
    print_count = 0U;

    /* delta 用来观察插入充电器瞬间 ADC 是否有明显跳变：
       正数表示本次采样比上次高，负数表示比上次低。
       如果充电时只是缓慢爬升，delta 会长期小幅为正；
       如果充电器接入会抬高采样电压，通常能看到某一次 delta 明显变大。 */
    if (has_last_adc == 0U) {
        delta = 0L;
        has_last_adc = 1U;
    } else {
        delta = (int32_t)adc_raw - (int32_t)last_adc;
    }
    last_adc = adc_raw;

    sprintf(buf,
            "BAT_ADC=%u LEVEL=%u CHG=%u DELTA=%ld TH1=%u TH2=%u TH3=%u TH4=%u\r\n",
            adc_raw,
            level,
            g_power_charging,
            delta,
            (uint16_t)POWER_ADC_LEVEL1,
            (uint16_t)POWER_ADC_LEVEL2,
            (uint16_t)POWER_ADC_LEVEL3,
            (uint16_t)POWER_ADC_LEVEL4);
    UART1_SendString(buf);
}
#endif

#if 0
static int32_t Power_Update_Charging_By_ADC(uint16_t adc_raw)
{
    static uint8_t has_last_adc = 0U;
    static uint16_t last_adc = 0U;
    int32_t delta;

    /* 第一次采样只能作为基准，不能判断充电状态。
       后续每次采样都和上一帧比较：插入充电器时 ADC 会被抬高，delta 为较大的正数；
       拔掉充电器时 ADC 会回落，delta 为较大的负数。 */
    if (has_last_adc == 0U) {
        has_last_adc = 1U;
        last_adc = adc_raw;
        return 0L;
    }

    delta = (int32_t)adc_raw - (int32_t)last_adc;
    last_adc = adc_raw;

    /* 这里采用带方向的阶跃判断，而不是只看当前电压高低。
       原因是满电或高电量时 ADC 本来就很高，单纯看绝对值会一直误判为充电；
       只有出现“突然升高”才认为插入充电器，出现“突然降低”才认为拔掉。 */
    if (delta >= POWER_CHARGE_DELTA_ON) {
        Power_Set_Charging(1U);
    } else if (delta <= -POWER_CHARGE_DELTA_OFF) {
        Power_Set_Charging(0U);
    }

    return delta;
}
#endif
/**
 * @brief 将 ADC 原始值换算为 0~4 格电量。
 * @param adc_raw ADC 原始采样值。
 * @return 电量档位，范围 0~4。
 */
static uint8_t Power_Get_Level(uint16_t adc_raw)
{
    if (adc_raw >= POWER_ADC_LEVEL4) {
        return 4U;  
    }
    if (adc_raw >= POWER_ADC_LEVEL3) {
        return 3U;  
    }
    if (adc_raw >= POWER_ADC_LEVEL2) {
        return 2U;  
    }
    if (adc_raw >= POWER_ADC_LEVEL1) {
        return 1U;  
    }
    return 0U;      
}

#if 0
static uint8_t Power_Read_Charging_State(void)
{
#if (POWER_CHARGE_DETECT_ENABLE != 0U)
    return (GPIO_ReadInputDataBit(POWER_CHARGE_GPIO_PORT, POWER_CHARGE_GPIO_PIN) == POWER_CHARGE_ACTIVE_LEVEL) ? 1U : 0U;
#else
    return g_power_charging;
#endif
}
#endif
/**
 * @brief 初始化 PA3/ADC3 电池电压采样，并立即刷新一次电量图标。
 */
void Power_Configure(void)
{
    GPIO_InitTypeDef gpio;
    ADC_InitTypeDef adc;
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_GPIOA, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC, ENABLE);
    GPIO_StructInit(&gpio);
#if (POWER_CHARGE_DETECT_ENABLE != 0U)
    gpio.GPIO_Pin = POWER_CHARGE_GPIO_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(POWER_CHARGE_GPIO_PORT, &gpio);
#endif
    gpio.GPIO_Pin = POWER_ADC_GPIO_PIN;      
    gpio.GPIO_Mode = GPIO_Mode_AIN;          
    GPIO_Init(POWER_ADC_GPIO_PORT, &gpio);
    ADC_DeInit(ADC);                         
    ADC_StructInit(&adc);
    adc.ADC_Resolution = ADC_Resolution_12b; 
    adc.ADC_Prescaler = ADC_Prescaler_16;    
    adc.ADC_Mode = ADC_Mode_Imm;             
    adc.ADC_DataAlign = ADC_DataAlign_Right; 
    ADC_Init(ADC, &adc);
    ADC_SampleTimeConfig(ADC, POWER_ADC_CHANNEL, ADC_SampleTime_240_5);  
    ADC_ChannelCmd(ADC, POWER_ADC_CHANNEL, ENABLE);                       
    ADC_Cmd(ADC, DISABLE);                                                
    g_power_adc_raw = Power_Read_ADC();
    g_power_level = Power_Get_Level(g_power_adc_raw);
    Power_Update_Display(g_power_level);
}
/**
 * @brief 读取一次电池 ADC 原始值。
 * @return ADC 采样值，超时时返回上一次有效值。
 */
uint16_t Power_Read_ADC(void)
{
    uint32_t timeout = POWER_ADC_TIMEOUT;
    uint16_t adc_raw;
    /* 每次采样前开启 ADC，采样完成后关闭以降低功耗。 */
    ADC_Cmd(ADC, ENABLE);
    ADC_ClearFlag(ADC, ADC_FLAG_EOC);
    ADC_SoftwareStartConvCmd(ADC, ENABLE);
    while (((ADC->ADSTA_EXT & ADC_ADSTA_EXT_EOCIF_Msk) == 0U) && (timeout > 0U)) {
        timeout--;
    }
    if (timeout == 0U) {
        ADC_Cmd(ADC, DISABLE);
        return g_power_adc_raw;
    }
    adc_raw = (uint16_t)(ADC_GetConversionValue(ADC) & 0x0FFFU);
    ADC_Cmd(ADC, DISABLE);
    return adc_raw;
}
/**
 * @brief 根据电量档位刷新电池框和四格电量。
 * @param level 电量档位，范围 0~4。
 */
void Power_Update_Display(uint8_t level)
{
    /* W1 是电池外框，始终点亮；W5 是最后一格，低电量时只亮 W5。 */
#if 0
    if ((g_power_charging != 0U) && (level < 4U)) {
        uint8_t bar_on[4] = {0U, 0U, 0U, 0U};
        uint8_t i;
        uint8_t anim_bar = (uint8_t)(level + s_charge_anim_step);

        for (i = 0U; i < level; i++) {
            bar_on[i] = 1U;
        }
        if (anim_bar < 4U) {
            bar_on[anim_bar] = 1U;
        }
        Power_Write_Bars(bar_on[0], bar_on[1], bar_on[2], bar_on[3]);
        return;
    }

    if ((g_power_charging != 0U) && (level >= 4U)) {
        /* 满电但仍处于充电状态时，不再做流水格动画，而是让整个电池图标闪烁。
           这里连电池外框 W1 一起闪，用户能明显看出“已满电且插着充电器”。 */
        Power_Write_Battery(s_charge_full_blink_on,
                            s_charge_full_blink_on,
                            s_charge_full_blink_on,
                            s_charge_full_blink_on,
                            s_charge_full_blink_on);
        return;
    }

#endif
    g_power_charging = 0U;
    Power_Write_Bars((level >= 1U), (level >= 2U), (level >= 3U), (level >= 4U));
}
/**
 * @brief 立即采样一次电池电压并返回最新电量档位。
 * @return 最新电量档位。
 */
uint8_t Power_Read_Current_Level(void)
{
    g_power_adc_raw = Power_Read_ADC();
    g_power_level = Power_Get_Level(g_power_adc_raw);
    Power_Update_Display(g_power_level);
    return g_power_level;
}
/**
 * @brief 检查是否已经低到最后一格，并在需要时保存测量值后请求休眠。
 * @param measure_value 当前测量显示值。
 * @param unit_mode 当前单位模式，0 为 mm，1 为 inch。
 */
void Power_Check_LowBattery(int32_t measure_value, uint8_t unit_mode)
{
    if (g_power_charging != 0U) {
        s_low_sleep_armed = 1U;
        return;
    }
    if (g_power_adc_raw > POWER_LOW_SLEEP_ADC) {
        s_low_sleep_armed = 1U;
        return;
    }
    if ((g_power_adc_raw <= POWER_LOW_SLEEP_ADC) && (s_low_sleep_armed != 0U)) {
        /* 第一次进入低电量保护时保存最后显示值，唤醒后用于闪烁提示。 */
        s_saved_measure_value = measure_value;
        s_saved_unit_mode = unit_mode;
        s_saved_measure_valid = 1U;
        s_low_sleep_request = 1U;
        s_low_sleep_armed = 0U;
    }
}
/**
 * @brief 消费低电量休眠请求。
 * @return 1 表示需要休眠，0 表示无请求。
 */
uint8_t Power_Consume_LowSleep_Request(void)
{
    if (s_low_sleep_request == 0U) {
        return 0U;
    }
    s_low_sleep_request = 0U;
    return 1U;
}
/**
 * @brief 判断当前电压是否足够开机运行。
 * @return 1 表示至少达到开机电量，0 表示仍需继续休眠。
 */
uint8_t Power_Is_Wake_Voltage_Enough(void)
{
    (void)Power_Read_Current_Level();
    return (g_power_adc_raw >= POWER_WAKE_MIN_ADC) ? 1U : 0U;
}
/**
 * @brief 标记低电量唤醒已满足开机条件，通知 platform.c 做恢复显示。
 */
void Power_Mark_LowBattery_WakeReady(void)
{
    s_restore_request = 1U;
}
/**
 * @brief 消费低电量唤醒后的恢复显示请求。
 * @return 1 表示需要闪烁保存值并归零，0 表示无请求。
 */
uint8_t Power_Consume_Restore_Request(void)
{
    if (s_restore_request == 0U) {
        return 0U;
    }
    s_restore_request = 0U;
    return 1U;
}
/**
 * @brief 查询是否有低电量休眠前保存的测量值。
 * @return 1 表示有保存值，0 表示没有。
 */
uint8_t Power_Has_Saved_Measure(void)
{
    return s_saved_measure_valid;
}
/**
 * @brief 读取低电量休眠前保存的测量值。
 * @return 保存的测量显示值。
 */
int32_t Power_Get_Saved_Measure(void)
{
    return s_saved_measure_value;
}
/**
 * @brief 读取保存测量值时的单位模式。
 * @return 0 为 mm，1 为 inch。
 */
uint8_t Power_Get_Saved_Unit_Mode(void)
{
    return s_saved_unit_mode;
}
/**
 * @brief 清除低电量休眠前保存的测量值有效标志。
 */
void Power_Clear_Saved_Measure(void)
{
    s_saved_measure_valid = 0U;
}
/**
 * @brief 电量周期任务，按宏定义的慢速周期采样并刷新电池图标。
 */
void Power_Task(void)
{
    static uint32_t sample_count = 0U;
#if 0
    static uint8_t last_charging = 0U;
    g_power_charging = Power_Read_Charging_State();
    if (g_power_charging != last_charging) {
        last_charging = g_power_charging;
        s_charge_anim_step = 0U;
        s_charge_anim_count = 0U;
        s_charge_full_blink_on = 1U;
        Power_Update_Display(g_power_level);
    }
    if ((g_power_charging != 0U) && (g_power_level < 4U)) {
        s_charge_anim_count++;
        if (s_charge_anim_count >= POWER_CHARGE_ANIM_PERIOD_COUNT) {
            s_charge_anim_count = 0U;
            s_charge_anim_step++;
            if (s_charge_anim_step >= (uint8_t)(4U - g_power_level)) {
                s_charge_anim_step = 0U;
            }
            Power_Update_Display(g_power_level);
        }
    } else if ((g_power_charging != 0U) && (g_power_level >= 4U)) {
        /* 满电充电时整只电池闪烁，使用和流水动画相同的节拍。 */
        s_charge_anim_count++;
        if (s_charge_anim_count >= POWER_CHARGE_ANIM_PERIOD_COUNT) {
            s_charge_anim_count = 0U;
            s_charge_full_blink_on = (s_charge_full_blink_on == 0U) ? 1U : 0U;
            Power_Update_Display(g_power_level);
        }
    }
#endif
    g_power_charging = 0U;
    /* 电量变化较慢，因此不需要每轮主循环都采样。 */
#if (POWER_ADC_DEBUG_PRINT_ENABLE != 0U)
    /* 调试充电判断时，临时改为每次 Power_Task() 都采样一次电池 ADC。
       这样串口能连续看到 BAT_ADC 的变化，方便比较“未插充电器”和“插入充电器”
       两种状态下是否存在明显抬升。调试结束后，把 power.h 里的
       POWER_ADC_DEBUG_PRINT_ENABLE 改为 0，即可恢复下面的慢速省电采样。 */
    g_power_adc_raw = Power_Read_ADC();
    g_power_level = Power_Get_Level(g_power_adc_raw);
    Power_Print_ADC_Debug(g_power_adc_raw, g_power_level);
    Power_Update_Display(g_power_level);
    return;
#endif

    sample_count++;
    if (sample_count < POWER_SAMPLE_PERIOD_COUNT) {
        return;
    }
    sample_count = 0U;
    g_power_adc_raw = Power_Read_ADC();
    g_power_level = Power_Get_Level(g_power_adc_raw);
    Power_Update_Display(g_power_level);
}
