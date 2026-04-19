#define _SLCD_BASIC_C_
#include "user.h"
#include <string.h>

/* --- 全局变量 --- */
volatile double display[6];

/* --- 私有类型定义 --- */
typedef struct { char ch; uint8_t Data; } SLCD_Code_TypeDef;
typedef struct { GPIO_TypeDef *GPIOn; uint16_t PINn; uint32_t Line; } SLCD_Line_TypeDef;

#define SLCD_COM_NUMBER 4
#define SLCD_SEG_NUMBER 14
#define SLCD_PIN_NUMBER (SLCD_SEG_NUMBER + SLCD_COM_NUMBER)

/* --- SLCD 段码字典表 --- */
const SLCD_Code_TypeDef SLCD_CodeTable[] = {
    {' ', 0x00}, {'0', 0x3F}, {'1', 0x06}, {'2', 0x5B}, {'3', 0x4F}, {'4', 0x66},
    {'5', 0x6D}, {'6', 0x7D}, {'7', 0x07}, {'8', 0x7F}, {'9', 0x6F}, {'-', 0x40},
    {'A', 0x77}, {'b', 0x7C}, {'C', 0x39}, {'d', 0x5E}, {'E', 0x79}, {'F', 0x71}
};

/* --- SLCD 硬件引脚物理映射表 --- */
const SLCD_Line_TypeDef SLCD_LineTable[] = {
    {GPIOC, GPIO_Pin_13, SLCD_L0},  {GPIOD, GPIO_Pin_7,  SLCD_L1},
    {GPIOB, GPIO_Pin_9,  SLCD_L2},  {GPIOB, GPIO_Pin_8,  SLCD_L3},
    {GPIOC, GPIO_Pin_12, SLCD_L4},  {GPIOC, GPIO_Pin_11, SLCD_L5},
    {GPIOC, GPIO_Pin_10, SLCD_L6},  {GPIOA, GPIO_Pin_15, SLCD_L7},
    {GPIOD, GPIO_Pin_3,  SLCD_L8},  {GPIOD, GPIO_Pin_2,  SLCD_L9},
    {GPIOA, GPIO_Pin_12, SLCD_L10}, {GPIOA, GPIO_Pin_11, SLCD_L11},
    {GPIOA, GPIO_Pin_10, SLCD_L12}, {GPIOA, GPIO_Pin_9,  SLCD_L13},
    {GPIOA, GPIO_Pin_8,  SLCD_L14}, {GPIOC, GPIO_Pin_9,  SLCD_L15},
    {GPIOC, GPIO_Pin_8,  SLCD_L16}, {GPIOC, GPIO_Pin_7,  SLCD_L17},
    {GPIOC, GPIO_Pin_6,  SLCD_L18}, {GPIOB, GPIO_Pin_15, SLCD_L19},
    {GPIOB, GPIO_Pin_14, SLCD_L20}, {GPIOB, GPIO_Pin_13, SLCD_L21},
    {GPIOB, GPIO_Pin_12, SLCD_L22}, {GPIOB, GPIO_Pin_11, SLCD_L23},
    {GPIOB, GPIO_Pin_10, SLCD_L24}, {GPIOB, GPIO_Pin_2,  SLCD_L25},
    {GPIOB, GPIO_Pin_1,  SLCD_L26}, {GPIOB, GPIO_Pin_0,  SLCD_L27},
    {GPIOC, GPIO_Pin_5,  SLCD_L28}, {GPIOC, GPIO_Pin_4,  SLCD_L29},
    {GPIOA, GPIO_Pin_7,  SLCD_L30}, {GPIOA, GPIO_Pin_6,  SLCD_L31},
    {GPIOA, GPIO_Pin_5,  SLCD_L32}, {GPIOA, GPIO_Pin_4,  SLCD_L33},
    {GPIOD, GPIO_Pin_5,  SLCD_L34}, {GPIOD, GPIO_Pin_4,  SLCD_L35},
    {GPIOA, GPIO_Pin_3,  SLCD_L36}, {GPIOA, GPIO_Pin_2,  SLCD_L37},
    {GPIOA, GPIO_Pin_1,  SLCD_L38}, {GPIOA, GPIO_Pin_0,  SLCD_L39}
};

/* --- 屏幕逻辑名称表 --- */
const char SLCD_NAME_Table[SLCD_COM_NUMBER][SLCD_SEG_NUMBER][4] = {
    { "2F ", "2A ", "3F ", "3A ", "4F ", "4A ", "5F ", "5A ", "6F ", "6A ", "MM ", "W1 ", "W7 ", "L5 "},
    { "2G ", "2B ", "3G ", "3B ", "4G ", "4B ", "5G ", "5B ", "6G ", "6B ", "IN ", "W2 ", "W8 ", "L4 "},
    { "2E ", "2C ", "3E ", "3C ", "4E ", "4C ", "5E ", "5C ", "6E ", "6C ", "W6 ", "W3 ", "W9 ", "L3 "},
    { "2D ", "1G ", "3D ", "P1 ", "4D ", "P2 ", "5D ", "P3 ", "6D ", "P4 ", "W5 ", "W4 ", "L1 ", "L2 "},
};

/* --- SLCD IO 配置表 --- */
SLCD_IO_TypeDef SLCD_SCH[SLCD_PIN_NUMBER] = {
    {GPIOA, GPIO_Pin_6, 0, 0, SLCD_IOConfigSEG}, {GPIOA, GPIO_Pin_7, 0, 0, SLCD_IOConfigSEG},
    {GPIOB, GPIO_Pin_0, 0, 0, SLCD_IOConfigSEG}, {GPIOB, GPIO_Pin_1, 0, 0, SLCD_IOConfigSEG},
    {GPIOB, GPIO_Pin_2, 0, 0, SLCD_IOConfigSEG}, {GPIOB, GPIO_Pin_10, 0, 0, SLCD_IOConfigSEG},
    {GPIOB, GPIO_Pin_11, 0, 0, SLCD_IOConfigSEG}, {GPIOB, GPIO_Pin_12, 0, 0, SLCD_IOConfigSEG},
    {GPIOB, GPIO_Pin_13, 0, 0, SLCD_IOConfigSEG}, {GPIOB, GPIO_Pin_14, 0, 0, SLCD_IOConfigSEG},
    {GPIOB, GPIO_Pin_15, 0, 0, SLCD_IOConfigSEG}, {GPIOA, GPIO_Pin_8, 0, 0, SLCD_IOConfigSEG},
    {GPIOA, GPIO_Pin_9, 0, 0, SLCD_IOConfigSEG},  {GPIOA, GPIO_Pin_10, 0, 0, SLCD_IOConfigSEG},
    {GPIOA, GPIO_Pin_1, 0, 0, SLCD_IOConfigCOM},  {GPIOA, GPIO_Pin_2, 0, 0, SLCD_IOConfigCOM},
    {GPIOA, GPIO_Pin_4, 0, 0, SLCD_IOConfigCOM},  {GPIOA, GPIO_Pin_5, 0, 0, SLCD_IOConfigCOM}
};

/* --- SLCD 底层控制函数 --- */

void SLCD_Clear(uint8_t Mode) {
    uint8_t i;
    uint32_t data = (Mode != 0) ? 0xFFFFFFFF : 0x00000000;
    for (i = 0; i < 16; i++) SLCD->DR[i] = data;
}

// 基于 COM/SEG 逻辑的位控制函数，简化后续显示函数的位操作逻辑
void SLCD_WriteBit(uint8_t COMn, uint32_t SEGn, uint32_t Group, uint8_t State) {
    uint8_t Index = (uint8_t)(COMn * 2 + Group);
    if (State) SLCD->DR[Index] |= SEGn;
    else SLCD->DR[Index] &= ~SEGn;
}

// 根据字符查找对应的段码数据，简化后续显示函数的字符到段码转换逻辑`
uint8_t SLCD_SearchCode(char ch) {
    uint8_t i;
    for (i = 0; i < sizeof(SLCD_CodeTable)/sizeof(SLCD_Code_TypeDef); i++) {
        if (ch == SLCD_CodeTable[i].ch) return SLCD_CodeTable[i].Data;
    }
    return 0xFF;
}

// 根据 SLCD_SCH 表自动生成 IO 配置表，简化后续配置逻辑
void SLCD_SearchName(const char *str, uint8_t *COMn, uint8_t *SEGn) {
    uint8_t i, j;
    for (i = 0; i < SLCD_COM_NUMBER; i++) {
        for (j = 0; j < SLCD_SEG_NUMBER; j++) {
            if (strcmp(str, SLCD_NAME_Table[i][j]) == 0) {
                *COMn = i; *SEGn = j; return;
            }
        }
    }
    *COMn = 0xFF; *SEGn = 0xFF;
}

// 显示函数：根据字符和小数点状态自动控制对应 COM/SEG 位，简化后续显示逻辑
void SLCD_DisplayNumber2(uint8_t Index, char ch, uint8_t Point)
{
    char TAB[5][8][4] =
        {
            {"2A ", "2B ", "2C ", "2D ", "2E ", "2F ", "2G ", "   "},
            {"3A ", "3B ", "3C ", "3D ", "3E ", "3F ", "3G ", "P1 "},
            {"4A ", "4B ", "4C ", "4D ", "4E ", "4F ", "4G ", "P2 "},
            {"5A ", "5B ", "5C ", "5D ", "5E ", "5F ", "5G ", "P3 "},
            {"6A ", "6B ", "6C ", "6D ", "6E ", "6F ", "6G ", "P4 "},
        };
    uint8_t COMn = 0xFF, SEGn = 0xFF;
    uint8_t Code = SLCD_SearchCode(ch);
    uint8_t i = 0;

    if (Code != 0xFF)
    {
        for (i = 0; i < 7; i++)
        {
            SLCD_SearchName(TAB[Index][i], &COMn, &SEGn);

            if ((COMn != 0xFF) && (SEGn != 0xFF))
            {
                SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, (Code >> i) & 0x01);
            }
        }

        SLCD_SearchName(TAB[Index][7], &COMn, &SEGn);

        if ((COMn != 0xFF) && (SEGn != 0xFF))
        {
            SLCD_WriteBit(COMn, SLCD_SCH[SEGn].Line, SLCD_SCH[SEGn].LineGroup, Point);
        }
    }
}

/* --- 容栅尺数据采集 --- */

void READ_DATA_OUT(void) {
    uint32_t raw_val = 0;
    uint8_t b0, b1, b2, b3;
    int i, j;
    int32_t signed_val;

    __disable_irq();

    // 拉低时钟，拉高请求信号开始通讯
    GPIO_ResetBits(GPIOC, MCU_CLK);   
    GPIO_SetBits(GPIOA, MCU_REQ);

    // 等待 CPLD/传感器响应
    for(j = 0; j < 95000; j++){ __NOP(); }

    // 循环 6 次读取 24 位数据 
    for (i = 0; i < 6; i++)
    {
        GPIO_SetBits(GPIOC, MCU_CLK);
        
        // 增加采样延时
        for(j = 0; j < 800; j++){ __NOP(); }

        b0 = (GPIO_ReadInputDataBit(GPIOD, GPIO_Pin_2) != 0) ? 1 : 0;
        b1 = (GPIO_ReadInputDataBit(GPIOD, GPIO_Pin_3) != 0) ? 1 : 0;
        b2 = (GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_8) != 0) ? 1 : 0;
        b3 = (GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_9) != 0) ? 1 : 0;

        raw_val |= ((uint32_t)b0 << (i * 4 + 0));
        raw_val |= ((uint32_t)b1 << (i * 4 + 1));
        raw_val |= ((uint32_t)b2 << (i * 4 + 2));
        raw_val |= ((uint32_t)b3 << (i * 4 + 3));

        for(j = 0; j < 400; j++){ __NOP(); }
        GPIO_ResetBits(GPIOC, MCU_CLK);   
        for(j = 0; j < 400; j++){ __NOP(); }
    }

    GPIO_ResetBits(GPIOA, MCU_REQ);

    __enable_irq();

    // 24位补码扩展至32位有符号数
    if (raw_val & 0x00800000)
        signed_val = (int32_t)(raw_val | 0xFF000000);
    else
        signed_val = (int32_t)raw_val;

    // 存入全局变量的是原始脉冲数值，不在这里做任何毫米换算
    display[0] = (double)signed_val;

    // 调试打印：只看原始十六进制和二进制，判断波形是否正确
    // printf("Raw: %ld | Hex: 0x%06X | Bin: ", signed_val, raw_val & 0xFFFFFF);
    // for (j = 23; j >= 0; j--) {
    //     printf("%d", (uint8_t)((raw_val >> j) & 1));
    //     if (j % 4 == 0 && j != 0) printf(" ");
    // }
    // printf("\r\n");
}

/* --- 屏幕底层配置 --- */

// SEG/COM 配置函数：根据 SLCD_SCH 表自动生成 IO 配置表，简化后续配置逻辑
void SLCD_ConfigureSEGoCOM(void) {
    uint8_t SLCD_IOConfigTable[64];
    uint8_t i, j;
    memset(SLCD_IOConfigTable, SLCD_IOConfigNone, 64);

    for (i = 0; i < 40; i++) {
        for (j = 0; j < SLCD_PIN_NUMBER; j++) {
            if ((SLCD_LineTable[i].GPIOn == SLCD_SCH[j].GPIOn) && (SLCD_LineTable[i].PINn == SLCD_SCH[j].PINn)) {
                SLCD_IOConfigTable[i] = SLCD_SCH[j].Mode;
                SLCD_SCH[j].Line = SLCD_LineTable[i].Line;
                SLCD_SCH[j].LineGroup = (i > 31) ? 1 : 0;
            }
        }
    }
    SLCD_IO_Config(SLCD_IOConfigTable);
}

// COMnIDX 配置函数：根据 SLCD_SCH 表自动生成 COM 索引映射表，简化后续 COM 控制逻辑
void SLCD_ConfigureCOMnIDX(void) {
    uint8_t i = 0, j, k;
    uint8_t SCLD_COM_IndexTable[8];
    for (k = 0; k < 8; k++) SCLD_COM_IndexTable[k] = (uint8_t)(50 + k);
    for (j = 0; j < SLCD_PIN_NUMBER; j++) {
        if (SLCD_IOConfigCOM == SLCD_SCH[j].Mode) {
            for (k = 0; k < 40; k++) {
                if ((SLCD_LineTable[k].GPIOn == SLCD_SCH[j].GPIOn) && (SLCD_LineTable[k].PINn == SLCD_SCH[j].PINn))
                    SCLD_COM_IndexTable[i++] = k;
            }
        }
    }
    SLCD_COM_IndexInit(SCLD_COM_IndexTable);
}

void SLCD_Configure(void) {
    SLCD_InitTypeDef SLCD_InitStructure;
    uint32_t t;
    
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_GPIOA | RCC_AHBPeriph_GPIOB | RCC_AHBPeriph_GPIOC | RCC_AHBPeriph_GPIOD, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    RCC_HSIConfig(RCC_HSI_8M);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_LCD, ENABLE);
    SLCD_DeInit();
    RCC_SLCDCLKConfig(RCC_SLCDCLKSource_HSI_Div8);

    SLCD_StructInit(&SLCD_InitStructure);
    SLCD_InitStructure.SLCD_Prescaler = SLCD_Prescaler_64;
    SLCD_InitStructure.SLCD_Divider = SLCD_Divider_16;
    SLCD_InitStructure.SLCD_Duty = SLCD_Duty_1_4;
    SLCD_InitStructure.SLCD_Bias = SLCD_Bias_1_3;
    SLCD_InitStructure.SLCD_VoltageSource = SLCD_VoltSrcCapCharggDownVdd;
    SLCD_Init(&SLCD_InitStructure);

    SLCD_ConfigureSEGoCOM();
    SLCD_ConfigureCOMnIDX();

    SLCD_ChargePumpClockDivConfig(SLCD_ChargePumpClock_Div1024);
    SLCD_ChargePumpModeConfig(SLCD_ChargePump_2);
    SLCD_InternalVrefCmd(ENABLE);
    SLCD_Internal_VddCmd(ENABLE);
    SLCD_ContrastConfig(SLCD_Contrast_Level_12);
    SLCD_Cmd(ENABLE);

    SLCD_Clear(1); 
    for (t = 0; t < 500000; t++) { __NOP(); }
    SLCD_Clear(0);
}

// CPLD 配置函数：配置 CPLD 通信引脚，简化后续数据采集逻辑
void CPLD_Configure(void) {
    GPIO_InitTypeDef GPIO_InitStruct;
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_GPIOA | RCC_AHBPeriph_GPIOB | RCC_AHBPeriph_GPIOC | RCC_AHBPeriph_GPIOD, ENABLE);

    GPIO_StructInit(&GPIO_InitStruct);
    GPIO_InitStruct.GPIO_Pin = MCU_REQ;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.GPIO_Pin = MCU_CLK;
    GPIO_Init(GPIOC, &GPIO_InitStruct);

    GPIO_InitStruct.GPIO_Pin = MCU_DATA0 | MCU_DATA1;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOD, &GPIO_InitStruct);
    GPIO_InitStruct.GPIO_Pin = MCU_DATA2 | MCU_DATA3;
    GPIO_Init(GPIOB, &GPIO_InitStruct);
}


