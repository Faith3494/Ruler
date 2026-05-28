#ifndef __POSTERN_H
#define __POSTERN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "hal_conf.h"

/* 后门菜单选项：
 * 1 = 百分位显示，普通测量时按 0.01mm 分辨率显示；
 * 2 = 千分位显示，普通测量时按 0.001mm 分辨率显示；
 * 3 = 预留功能位，当前只做菜单占位，后续可以扩展其它功能。
 */
#define POSTERN_OPTION_PERCENT      1U
#define POSTERN_OPTION_THOUSAND     2U
#define POSTERN_OPTION_RESERVED     3U
#define POSTERN_OPTION_MIN          POSTERN_OPTION_PERCENT
#define POSTERN_OPTION_MAX          POSTERN_OPTION_RESERVED

void Postern_Init(uint8_t saved_option);
void Postern_Start(void);
void Postern_Task(void);
uint8_t Postern_IsActive(void);
uint8_t Postern_RecordZeroPress(void);
uint8_t Postern_RecordAbsPress(void);
uint8_t Postern_GetMenuOption(void);
uint8_t Postern_GetSelectedOption(void);
uint8_t Postern_GetMetricPrecision(void);

#ifdef __cplusplus
}
#endif

#endif
