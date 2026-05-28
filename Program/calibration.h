#ifndef __CALIBRATION_H
#define __CALIBRATION_H

#ifdef __cplusplus
extern "C" {
#endif

#include "hal_conf.h"

/* 校准点数量：本项目固定使用 0、2、4、6、8、12.5mm 六个标准位置。 */
#define CALIBRATION_POINT_COUNT       6U

void Calibration_Init(void);
uint8_t Calibration_RecordAbsPress(void);
void Calibration_Task(int32_t raw_value);
uint8_t Calibration_IsActive(void);
uint8_t Calibration_ShouldHideDisplay(void);
uint8_t Calibration_ShouldShowAll(void);
uint8_t Calibration_ShouldShowRaw(void);
int32_t Calibration_GetDisplayUm(void);
int32_t Calibration_ApplyToUm(int32_t raw_delta, int32_t fallback_um);
uint8_t Calibration_ConsumeDoneEvent(void);
uint8_t Calibration_GetPosternOption(void);
uint8_t Calibration_SavePosternOption(uint8_t option);

#ifdef __cplusplus
}
#endif

#endif
