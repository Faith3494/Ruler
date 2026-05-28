#ifndef __RAWDATA_H
#define __RAWDATA_H

#include "user.h"

/* 最近一次读取到的 24 位无符号原始码。 */
extern volatile uint32_t g_sn7750_raw24;

/* 最近一次按 24 位补码符号扩展后的原始码。 */
extern volatile int32_t g_sn7750_signed_raw;

/* 6 个时钟分别读到的 4 位数据，便于调试拼接顺序。 */
extern volatile uint8_t g_sn7750_nibble[6];

/* 最近一次帧校验结果：1 表示有效，0 表示无效。 */
extern volatile uint8_t g_sn7750_frame_valid;

/* 帧校验失败累计次数。 */
extern volatile uint32_t g_sn7750_frame_error_count;

void READ_DATA_OUT(void);

#endif
