#define _SLCD_BASIC_C_

#include "user.h"
#include <string.h>

/* LCD 显示缓存，display[0] 当前用于保存容栅尺原始数据。 */
volatile double display[6];

/* 段码字典：Data 的 bit0-bit6 分别对应 A-G 七段。 */
typedef struct { char ch; uint8_t Data; } SLCD_Code_TypeDef;

/* MCU 引脚到 SLCD 线号的物理映射。 */
typedef struct { GPIO_TypeDef *GPIOn; uint16_t PINn; uint32_t Line; } SLCD_Line_TypeDef;

#define SLCD_COM_NUMBER 4
#define SLCD_SEG_NUMBER 14
#define SLCD_PIN_NUMBER (SLCD_SEG_NUMBER + SLCD_COM_NUMBER)

/* 断码 LCD 可显示字符的七段编码表。 */
const SLCD_Code_TypeDef SLCD_CodeTable[] = {
    {' ', 0x00}, {'0', 0x3F}, {'1', 0x06}, {'2', 0x5B}, {'3', 0x4F}, {'4', 0x66},
    {'5', 0x6D}, {'6', 0x7D}, {'7', 0x07}, {'8', 0x7F}, {'9', 0x6F}, {'-', 0x40},
    {'A', 0x77}, {'b', 0x7C}, {'C', 0x39}, {'d', 0x5E}, {'E', 0x79}, {'F', 0x71}
};

/* 芯片 SLCD 线号和实际 GPIO 引脚的对应关系。 */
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

/* 屏幕丝印名称表：通过名称找到对应的公共端和段序号。 */
const char SLCD_NAME_Table[SLCD_COM_NUMBER][SLCD_SEG_NUMBER][4] = {
    { "2F ", "2A ", "3F ", "3A ", "4F ", "4A ", "5F ", "5A ", "6F ", "6A ", "MM ", "W1 ", "W7 ", "L5 "},
    { "2G ", "2B ", "3G ", "3B ", "4G ", "4B ", "5G ", "5B ", "6G ", "6B ", "IN ", "W2 ", "W8 ", "L4 "},
    { "2E ", "2C ", "3E ", "3C ", "4E ", "4C ", "5E ", "5C ", "6E ", "6C ", "W6 ", "W3 ", "W9 ", "L3 "},
    { "2D ", "1G ", "3D ", "P1 ", "4D ", "P2 ", "5D ", "P3 ", "6D ", "P4 ", "W5 ", "W4 ", "L1 ", "L2 "},
};

/* 当前屏幕实际使用的段和公共端配置表。 */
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

/* 清屏：Mode 为 0 时全部熄灭，非 0 时全部点亮。 */
void SLCD_Clear(uint8_t Mode)
{
    uint8_t i;
    uint32_t data = (Mode != 0U) ? 0xFFFFFFFFU : 0x00000000U;

    for (i = 0U; i < 16U; i++) {
        SLCD->DR[i] = data;
    }
}

/* 写单个段位：根据公共端、段线和线组修改 SLCD 数据寄存器。 */
void SLCD_WriteBit(uint8_t COMn, uint32_t SEGn, uint32_t Group, uint8_t State)
{
    uint8_t index = (uint8_t)(COMn * 2U + Group);

    if (State != 0U) {
        SLCD->DR[index] |= SEGn;
    } else {
        SLCD->DR[index] &= ~SEGn;
    }
}

/* 查找字符对应的七段编码。 */
uint8_t SLCD_SearchCode(char ch)
{
    uint8_t i;

    for (i = 0U; i < sizeof(SLCD_CodeTable) / sizeof(SLCD_Code_TypeDef); i++) {
        if (ch == SLCD_CodeTable[i].ch) {
            return SLCD_CodeTable[i].Data;
        }
    }

    return 0xFFU;
}

/* 根据屏幕丝印名称查找公共端和段序号。 */
void SLCD_SearchName(const char *str, uint8_t *COMn, uint8_t *SEGn)
{
    uint8_t i;
    uint8_t j;

    for (i = 0U; i < SLCD_COM_NUMBER; i++) {
        for (j = 0U; j < SLCD_SEG_NUMBER; j++) {
            if (strcmp(str, SLCD_NAME_Table[i][j]) == 0) {
                *COMn = i;
                *SEGn = j;
                return;
            }
        }
    }

    *COMn = 0xFFU;
    *SEGn = 0xFFU;
}

/* 显示一位数字，同时可控制该位的小数点。 */
void SLCD_DisplayNumber2(uint8_t Index, char ch, uint8_t Point)
{
    char tab[5][8][4] = {
        {"2A ", "2B ", "2C ", "2D ", "2E ", "2F ", "2G ", "P1 "},
        {"3A ", "3B ", "3C ", "3D ", "3E ", "3F ", "3G ", "P2 "},
        {"4A ", "4B ", "4C ", "4D ", "4E ", "4F ", "4G ", "P3 "},
        {"5A ", "5B ", "5C ", "5D ", "5E ", "5F ", "5G ", "P4 "},
        {"6A ", "6B ", "6C ", "6D ", "6E ", "6F ", "6G ", "   "},
    };
    uint8_t com = 0xFFU;
    uint8_t seg = 0xFFU;
    uint8_t code = SLCD_SearchCode(ch);
    uint8_t i;

    if ((Index >= 5U) || (code == 0xFFU)) {
        return;
    }

    for (i = 0U; i < 7U; i++) {
        SLCD_SearchName(tab[Index][i], &com, &seg);
        if ((com != 0xFFU) && (seg != 0xFFU)) {
            SLCD_WriteBit(com, SLCD_SCH[seg].Line, SLCD_SCH[seg].LineGroup, (code >> i) & 0x01U);
        }
    }

    SLCD_SearchName(tab[Index][7], &com, &seg);
    if ((com != 0xFFU) && (seg != 0xFFU)) {
        SLCD_WriteBit(com, SLCD_SCH[seg].Line, SLCD_SCH[seg].LineGroup, Point);
    }
}

/* 根据屏幕配置表生成 SLCD 引脚功能配置。 */
void SLCD_ConfigureSEGoCOM(void)
{
    uint8_t config_table[64];
    uint8_t i;
    uint8_t j;

    memset(config_table, SLCD_IOConfigNone, sizeof(config_table));

    for (i = 0U; i < 40U; i++) {
        for (j = 0U; j < SLCD_PIN_NUMBER; j++) {
            if ((SLCD_LineTable[i].GPIOn == SLCD_SCH[j].GPIOn) &&
                (SLCD_LineTable[i].PINn == SLCD_SCH[j].PINn)) {
                config_table[i] = SLCD_SCH[j].Mode;
                SLCD_SCH[j].Line = SLCD_LineTable[i].Line;
                SLCD_SCH[j].LineGroup = (i > 31U) ? 1U : 0U;
            }
        }
    }

    SLCD_IO_Config(config_table);
}

/* 生成公共端索引表，使驱动知道哪些线作为公共端使用。 */
void SLCD_ConfigureCOMnIDX(void)
{
    uint8_t i = 0U;
    uint8_t j;
    uint8_t k;
    uint8_t com_index_table[8];

    for (k = 0U; k < 8U; k++) {
        com_index_table[k] = (uint8_t)(50U + k);
    }

    for (j = 0U; j < SLCD_PIN_NUMBER; j++) {
        if (SLCD_IOConfigCOM == SLCD_SCH[j].Mode) {
            for (k = 0U; k < 40U; k++) {
                if ((SLCD_LineTable[k].GPIOn == SLCD_SCH[j].GPIOn) &&
                    (SLCD_LineTable[k].PINn == SLCD_SCH[j].PINn)) {
                    com_index_table[i++] = k;
                }
            }
        }
    }

    SLCD_COM_IndexInit(com_index_table);
}

/* 初始化断码 LCD 控制器、电荷泵、偏压、对比度和屏幕引脚。 */
void SLCD_Configure(void)
{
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

    SLCD_Clear(1U);
    for (t = 0U; t < 500000U; t++) {
        __NOP();
    }
    SLCD_Clear(0U);
}

/* 容栅尺接口配置：
   MCU_REQ 和 MCU_CLK 是 MCU 输出给 SN7750A01 的控制信号；
   MCU_DATA0 到 MCU_DATA3 是 SN7750A01 输出给 MCU 的 4 位数据线。
   数据线使用浮空输入，避免内部上拉影响外部芯片输出的原始位状态。 */
void CPLD_Configure(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_GPIOA | RCC_AHBPeriph_GPIOB | RCC_AHBPeriph_GPIOC | RCC_AHBPeriph_GPIOD, ENABLE);

    GPIO_StructInit(&GPIO_InitStruct);
    GPIO_InitStruct.GPIO_Pin = MCU_REQ;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOA, &GPIO_InitStruct);
    GPIO_ResetBits(GPIOA, MCU_REQ);

    GPIO_InitStruct.GPIO_Pin = MCU_CLK;
    GPIO_Init(GPIOC, &GPIO_InitStruct);
    GPIO_ResetBits(GPIOC, MCU_CLK);

    GPIO_InitStruct.GPIO_Pin = MCU_DATA0 | MCU_DATA1;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_FLOATING;
    GPIO_Init(GPIOD, &GPIO_InitStruct);

    GPIO_InitStruct.GPIO_Pin = MCU_DATA2 | MCU_DATA3;
    GPIO_Init(GPIOB, &GPIO_InitStruct);
}
