#ifndef __USER_H
#define __USER_H

#include <stdio.h>
#include "main.h"
#include <string.h>
#include "platform.h"
#include "slcd_basic.h"
#include "platform.h"
#include "mm32l0130_it.h"

/**********************公制英制数据定义*************************/
#define	DOT_MM					2		//mm小数点位置
#define	DOT_INCH			  1		//inch小数点位置
#define	MENU_MM			    10
#define	MENU_INCH	     	254
/**********************轴数据定义*******************************/
#define X_DATA 	0			//X轴定义
#define OFF 		0x55	//BIT 关闭
#define ON  		0XAA	//BIT 开启
/**********************按键值据定义*******************************/
#define MCU_REQ   GPIO_Pin_15
#define MCU_CLK   GPIO_Pin_15 
#define MCU_DATA0 GPIO_Pin_2
#define MCU_DATA1 GPIO_Pin_3
#define MCU_DATA2 GPIO_Pin_8
#define MCU_DATA3 GPIO_Pin_9

extern volatile double display[6]; 
extern volatile int32_t zero_offset;
int32_t Filter_Process(int32_t new_raw);



extern volatile float count_buf[];					// 光栅尺数据										USER.C 
extern volatile float count_key[];					// 光栅尺按键输入数据						USER.C 
extern volatile double display[];    				// LCD显示数据缓存变量 								USER.C
extern volatile uint32_t Display_data[4][6];
extern volatile uint32_t count_data;

/* ======================== 线性数据测试使用变量 ======================== */
#define MAX_CAL_POINTS 10  // 最多支持10个校准点
/* 校准点结构体 */
// typedef struct {
//     int32_t std; // 标准值 (量块尺寸, 单位: 微米)
//     int32_t raw; // 原始内码 (传感器读数)
// } CalPoint_t;




#endif
