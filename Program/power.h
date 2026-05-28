#ifndef __POWER_H
#define __POWER_H

#include "hal_conf.h"

/* 电量采样使用 PA3/ADC3。 */
#define POWER_ADC_GPIO_PORT          GPIOA
#define POWER_ADC_GPIO_PIN           GPIO_Pin_3
#define POWER_ADC_CHANNEL            ADC_Channel_3

/* 充电检测脚，把 ENABLE 改为 1，并填写端口、引脚和有效电平。 */
#define POWER_CHARGE_DETECT_ENABLE   0U
#define POWER_CHARGE_GPIO_PORT       GPIOA
#define POWER_CHARGE_GPIO_PIN        GPIO_Pin_0
#define POWER_CHARGE_ACTIVE_LEVEL    Bit_RESET

/* 电量刷新慢一点：主循环每调用 Power_Task() 一次计数一次，到这个值才采样刷新。 */
#define POWER_SAMPLE_PERIOD_COUNT    50U

/* 充电动画步进周期：Power_Task 每调用一次计数一次。 */
#define POWER_CHARGE_ANIM_PERIOD_COUNT  10U

/* ADC 超时保护，避免 ADC 异常时卡死主循环。 */
#define POWER_ADC_TIMEOUT            50000U

/* 0~4 格电量阈值。
   后期标定时只需要改这里的 ADC 原始值即可：
   adc < LEVEL1        ：0 格，只亮电池外框；
   LEVEL1 <= adc < LEVEL2：1 格；
   LEVEL2 <= adc < LEVEL3：2 格；
   LEVEL3 <= adc < LEVEL4：3 格；
   adc >= LEVEL4       ：4 格。 */
#define POWER_ADC_LEVEL4   2520   // 高电
#define POWER_ADC_LEVEL3   2360
#define POWER_ADC_LEVEL2   2200
#define POWER_ADC_LEVEL1   2000
#define POWER_ADC_EMPTY    1860

/* 低电量保护 ADC 阈值。
   保护条件直接看 ADC 原始值，而不是看 LCD 显示格数，避免用户看到两格电时被强制关机。 */
#define POWER_LOW_SLEEP_ADC          POWER_ADC_LEVEL1

/* 低电量休眠后的开机恢复 ADC 阈值。
   这里保留少量回差，避免电压在保护点附近抖动时反复休眠/唤醒。 */
#define POWER_WAKE_MIN_ADC           (POWER_LOW_SLEEP_ADC + 80U)

/* 电量低到最后一格时触发保护休眠；0 表示已经低于最低一格。 */
#define POWER_LOW_SLEEP_LEVEL        1U

/* 低电量休眠后，唤醒显示仍按正常电量格数刷新，实际开机判断使用 POWER_WAKE_MIN_ADC。 */
#define POWER_WAKE_MIN_LEVEL         1U

#define POWER_ADC_DEBUG_PRINT_ENABLE  0U

#define POWER_ADC_DEBUG_PRINT_PERIOD_COUNT  5U

/* 没有独立充电检测脚时，使用电池 ADC 的瞬间阶跃来软判断插拔充电器。
   根据实测插拔会出现约 90 多个 ADC 计数的跳变，这里默认留一点余量设为 70：
   - 本次 ADC - 上次 ADC >= 70：认为插入充电器，进入充电动画；
   - 本次 ADC - 上次 ADC <= -70：认为拔掉充电器，退出充电动画。
   如果现场误判，可适当调大；如果不灵敏，可适当调小。 */
#define POWER_CHARGE_DELTA_ON         70L
#define POWER_CHARGE_DELTA_OFF        70L

extern volatile uint16_t g_power_adc_raw;
extern volatile uint8_t g_power_level;
extern volatile uint8_t g_power_charging;

void Power_Configure(void);
void Power_Task(void);
uint16_t Power_Read_ADC(void);
void Power_Update_Display(uint8_t level);
void Power_Set_Charging(uint8_t charging);
uint8_t Power_Read_Current_Level(void);
void Power_Check_LowBattery(int32_t measure_value, uint8_t unit_mode);
uint8_t Power_Consume_LowSleep_Request(void);
uint8_t Power_Is_Wake_Voltage_Enough(void);
void Power_Mark_LowBattery_WakeReady(void);
uint8_t Power_Consume_Restore_Request(void);
uint8_t Power_Has_Saved_Measure(void);
int32_t Power_Get_Saved_Measure(void);
uint8_t Power_Get_Saved_Unit_Mode(void);
void Power_Clear_Saved_Measure(void);

#endif
