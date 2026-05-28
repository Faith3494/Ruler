#include "RAWdata.h"

/** ======================== 宏定义 ======================== */
/* 容栅尺芯片 SN7750A01 一次完整输出 24 位数据，每个时钟上升沿输出 4 位（1个nibble）。 */
#define SN7750_READ_BITS       24U           /* 总共需要读取的比特数 */
#define SN7750_READ_NIBBLES     6U           /* 需要读取的 4 位数据组数（24位/4=6组） */
#define SN7750_SIGN_BIT 0x00800000UL        /* 24 位数据中的符号位位置 */
#define SN7750_SIGN_EXT 0xFF000000UL        /* 符号扩展掩码，用于将 24 位有符号数转换为 32 位 */
#define SN7750_REQ_DELAY      1500U          /* REQ 信号高电平持续时间的延时周期数 */
#define SN7750_CLK_DELAY      800U          /* 时钟信号的延时周期数，保证读取数据的稳定性 */

/** ======================== 全局变量 ======================== */
/* 保存最近一次读取到的 24 位无符号原始码，便于调试时直接观察。 */
volatile uint32_t g_sn7750_raw24 = 0U;

/* 保存最近一次符号扩展后的原始码，正负号按芯片文档的 24 位补码规则处理。
   范围：-131072 ~ +131071（-2^19 ~ 2^19-1） */
volatile int32_t g_sn7750_signed_raw = 0;

/* 保存 6 个时钟分别读到的 4 位数据，可用于核对 D0 到 D23 的拼接顺序。
   g_sn7750_nibble[0] = D0-D3, g_sn7750_nibble[1] = D4-D7, ... g_sn7750_nibble[5] = D20-D23 */
volatile uint8_t g_sn7750_nibble[SN7750_READ_NIBBLES] = {0U};

/* 最近一次帧校验结果：1 表示本帧有效，0 表示第 7 个时钟校验失败（重复读取验证）。 */
volatile uint8_t g_sn7750_frame_valid = 0U;

/* 帧校验失败次数，调试时如果持续增加，说明时序或硬件信号需要继续检查。 */
volatile uint32_t g_sn7750_frame_error_count = 0U;

/** ======================== 辅助函数 ======================== */
/**
 * @brief 用几个空操作做短延时，给外部芯片的数据输出和 GPIO 采样留出稳定时间。
 * @param[in] cycles 延时的空操作循环次数
 * @return 无
 * @note 精确延时时间 = cycles * 单个 __NOP() 执行时间，该函数会阻塞 MCU
 */
static void RAW_DelayCycles(uint16_t cycles)
{
    while (cycles-- != 0U) {
        __NOP();  /* 执行空操作，不做任何实际的处理 */
    }
}

/**
 * @brief 读取当前时刻 MCU_DATA0 到 MCU_DATA3 的 4 位数据组合（nibble）。
 * 
 * @details 文档规定第 1 个时钟时 DATA0=D0、DATA1=D1、DATA2=D2、DATA3=D3，
 *          因此这里按低位到高位组成一个 4 位数。
 *          - DATA0 对应 Bit 0
 *          - DATA1 对应 Bit 1
 *          - DATA2 对应 Bit 2
 *          - DATA3 对应 Bit 3
 * 
 * @return 读取到的 4 位数据（0x00 ~ 0x0F），每个 GPIO 电平为一位
 */
static uint8_t RAW_ReadNibble(void)
{
    uint8_t value = 0U;

    /* 读取 GPIOD 的 MCU_DATA0 引脚，将其状态写入 value 的 Bit 0 */
    if (GPIO_ReadInputDataBit(GPIOD, MCU_DATA0) != 0U) {
        value |= 0x01U;
    }
    
    /* 读取 GPIOD 的 MCU_DATA1 引脚，将其状态写入 value 的 Bit 1 */
    if (GPIO_ReadInputDataBit(GPIOD, MCU_DATA1) != 0U) {
        value |= 0x02U;
    }
    
    /* 读取 GPIOB 的 MCU_DATA2 引脚，将其状态写入 value 的 Bit 2 */
    if (GPIO_ReadInputDataBit(GPIOB, MCU_DATA2) != 0U) {
        value |= 0x04U;
    }
    
    /* 读取 GPIOB 的 MCU_DATA3 引脚，将其状态写入 value 的 Bit 3 */
    if (GPIO_ReadInputDataBit(GPIOB, MCU_DATA3) != 0U) {
        value |= 0x08U;
    }

    return value;
}

/** ======================== 主要函数 ======================== */
/**
 * @brief 读取 SN7750A01 容栅尺芯片的完整 24 位原始测量数据。
 * 
 * @details 时序依据芯片文档，具体流程如下：
 *   1. CLK 引脚先保持低电平，REQ 引脚拉低以准备新的采样
 *   2. REQ 拉高后锁存芯片的当前输出寄存器（容栅尺当前位置的数据）
 *   3. REQ 为高电平期间连续给 6 个 CLK 上升沿进行串行输出
 *   4. 每个 CLK 上升沿后读取 4 位数据（1个nibble），依次得到：
 *      - D0-D3（Nibble 0）
 *      - D4-D7（Nibble 1）
 *      - D8-D11（Nibble 2）
 *      - D12-D15（Nibble 3）
 *      - D16-D19（Nibble 4）
 *      - D20-D23（Nibble 5）
 *   5. 第 7 个时钟读取重复的第一组数据用于帧校验，检查数据完整性
 *   6. REQ 拉低后芯片允许更新下一帧数据
 * 
 * @return 无
 * 
 * @note 读取结果会同时保存到以下全局变量：
 *       - g_sn7750_raw24：无符号 24 位原始值
 *       - g_sn7750_signed_raw：符号扩展后的有符号值
 *       - g_sn7750_nibble[6]：每个 nibble 的详细数据
 *       - g_sn7750_frame_valid：帧校验结果（1=有效，0=无效）
 *       - g_sn7750_frame_error_count：校验失败次数（仅在失败时递增）
 *       - display[0]：与 g_sn7750_signed_raw 相同
 */
void READ_DATA_OUT(void){
    uint32_t raw_val = 0U;      /* 临时存储合成的 24 位原始数据 */
    uint8_t i;                   /* 循环计数器，用于遍历 6 个 nibble */
    uint8_t nibble;              /* 临时存储每次读取的 4 位数据 */
    int32_t signed_val;          /* 符号扩展后的有符号值 */

    /* 禁用所有中断，确保读数据过程不被中断，避免时序错乱 */
    __disable_irq();

    /* ========== 初始化与锁存阶段 ========== */
    GPIO_ResetBits(GPIOC, MCU_CLK);       /* 将 CLK 拉低到初始状态 */
    GPIO_SetBits(GPIOA, MCU_REQ);         /* 将 REQ 拉高，锁存芯片输出寄存器 */
    RAW_DelayCycles(SN7750_REQ_DELAY);    /* 等待 REQ 信号稳定 */

    /* ========== 串行读取阶段：读取 6 个 nibble ========== */
    for (i = 0U; i < SN7750_READ_NIBBLES; i++) {
        /* 给 CLK 一个上升沿 */
        GPIO_SetBits(GPIOC, MCU_CLK);           /* CLK 拉高 */
        RAW_DelayCycles(SN7750_CLK_DELAY);      /* 等待芯片数据稳定输出 */

        /* 在 CLK 高电平期间读取 4 位数据 */
        nibble = RAW_ReadNibble();              /* 读取当前 nibble 的 4 位数据 */
        g_sn7750_nibble[i] = nibble;            /* 保存 nibble 到全局数组以便调试 */
        raw_val |= ((uint32_t)nibble << (i * 4U));  /* 将该 nibble 插入到对应的位置（i*4 位） */

        /* CLK 返回低电平 */
        GPIO_ResetBits(GPIOC, MCU_CLK);         /* CLK 拉低 */
        RAW_DelayCycles(SN7750_CLK_DELAY);      /* 等待 CLK 稳定 */
    }

    /* ========== 帧校验阶段：第 7 个时钟读取重复数据 ========== */
    GPIO_SetBits(GPIOC, MCU_CLK);               /* 第 7 个 CLK 上升沿 */
    RAW_DelayCycles(SN7750_CLK_DELAY);
    nibble = RAW_ReadNibble();                  /* 读取重复的第一组数据 */
    GPIO_ResetBits(GPIOC, MCU_CLK);             /* CLK 拉低 */
    RAW_DelayCycles(SN7750_CLK_DELAY);

    /* 检查帧校验：第 7 个时钟读到的数据应该与第 1 个时钟相同 */
    if (nibble != g_sn7750_nibble[0]) {
        /* 校验失败：本帧数据无效 */
        g_sn7750_frame_valid = 0U;
        g_sn7750_frame_error_count++;       /* 错误计数递增 */
        GPIO_ResetBits(GPIOA, MCU_REQ);     /* 释放 REQ，芯片准备下一帧 */
        __enable_irq();                      /* 重新启用中断 */
        return;                              /* 直接返回，不更新数据 */
    }

    /* 校验成功，释放 REQ 引脚 */
    GPIO_ResetBits(GPIOA, MCU_REQ);             /* REQ 拉低，芯片允许更新下一帧数据 */

    /* ========== 数据处理阶段 ========== */
    __enable_irq();                             /* 重新启用中断 */

    /* 标记本帧数据有效 */
    g_sn7750_frame_valid = 1U;
    
    /* 24 位掩码，确保只保留有效的 24 位 */
    raw_val &= ((1UL << SN7750_READ_BITS) - 1UL);
    g_sn7750_raw24 = raw_val;                   /* 保存无符号原始值 */

    /* ========== 符号扩展处理 ========== */
    /* 检查 24 位中的符号位（Bit 23）是否为 1（负数） */
    if ((raw_val & SN7750_SIGN_BIT) != 0U) {
        /* 符号位为 1，是负数。进行符号扩展：将高 8 位全部设为 1 */
        signed_val = (int32_t)(raw_val | SN7750_SIGN_EXT);
    } else {
        /* 符号位为 0，是正数。直接转换为 32 位有符号数 */
        signed_val = (int32_t)raw_val;
    }

    /* 保存符号扩展后的值 */
    g_sn7750_signed_raw = signed_val;           /* 用于主程序显示的测量值 */
    display[0] = signed_val;                    /* 同时更新全局显示变量 */
}
