#ifndef _PLATFORM_H_
#define _PLATFORM_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "hal_conf.h"

#undef EXTERN
#ifdef _PLATFORM_C_
#define EXTERN
#else
#define EXTERN extern
#endif

/* SysTick 中断使用的毫秒节拍变量。 */
EXTERN volatile uint32_t PLATFORM_DelayTick;

/* 断码 LCD 的一个引脚配置项，记录物理 GPIO、SLCD 线号、线组和工作模式。 */
typedef struct
{
    GPIO_TypeDef *GPIOn;
    uint16_t PINn;
    uint32_t Line;
    uint8_t LineGroup;
    uint8_t Mode;
} SLCD_IO_TypeDef;

void SLCD_Configure(void);
void SLCD_Clear(uint8_t Mode);
void SLCD_DisplayNumber2(uint8_t Index, char ch, uint8_t Point);
void SLCD_WriteBit(uint8_t COMn, uint32_t SEGn, uint32_t Group, uint8_t State);
void SLCD_SearchName(const char *str, uint8_t *COMn, uint8_t *SEGn);
void CPLD_Configure(void);
void SLCD_Basic_Sample(void);
void Key_Configure(void);
void PA0_Key_EXTI_Init(void);
void Enter_Deep_Sleep(void);

#ifdef __cplusplus
}
#endif

#endif
