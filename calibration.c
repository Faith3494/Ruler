#include "calibration.h"
/* 连续按 ABS 7 次进入校准模式。 */
#define CALIBRATION_ENTER_CLICK_COUNT       7U
#define CALIBRATION_CLICK_TIMEOUT_TICKS     120U
#define CALIBRATION_BLINK_TIMES             3U
#define CALIBRATION_BLINK_HALF_TICKS        8U
#define CALIBRATION_STABLE_RAW_DEADBAND     10L
#define CALIBRATION_STABLE_REQUIRED_TICKS   20U
/* 进入下一个校准点前，原始值必须比上一个点至少增加 200，防止反向或误采样。 */
#define CALIBRATION_NEXT_POINT_RAW_DELTA    200L
#define CALIBRATION_ALL_ON_TICKS            30U
/* 校准数据保存到最后一页 Flash，工程链接地址已预留该页。 */
#define CALIBRATION_FLASH_PAGE_ADDR         0x0800F000UL
#define CALIBRATION_FLASH_MAGIC             0x5243414CUL
#define CALIBRATION_FLASH_VERSION           3UL
#define CALIBRATION_FLASH_LOCKED            0xA55A5AA5UL
#define CALIBRATION_DEFAULT_POSTERN_OPTION  2U
/**
 * @brief 校准流程状态。
 */
typedef enum
{
    CAL_STATE_IDLE = 0,         
    CAL_STATE_BLINK,            
    CAL_STATE_WAIT_MOVE,        
    CAL_STATE_WAIT_STABLE,      
    CAL_STATE_ALL_ON,           
    CAL_STATE_DONE              
} CalibrationState_TypeDef;
/**
 * @brief Flash 中保存的校准数据结构。
 */
typedef struct
{
    uint32_t magic;                               
    uint32_t version;                             
    uint32_t build_signature;                     
    uint32_t locked;                              
    int32_t raw_delta[CALIBRATION_POINT_COUNT];   
    uint32_t postern_option;
    uint32_t checksum;                            
} CalibrationFlash_TypeDef;
/* 六点校准目标值，单位为 0.001mm。 */
static const int32_t s_target_um[CALIBRATION_POINT_COUNT] = {
    0L, 2000L, 4000L, 6000L, 8000L, 12500L
};
/* 各校准点相对 0 点的原始增量。 */
static int32_t s_raw_delta[CALIBRATION_POINT_COUNT];
static uint8_t s_table_valid = 0U;
/* 校准完成后置位锁定，防止同一固件再次进入校准。 */
static uint8_t s_calibration_locked = 0U;
static CalibrationState_TypeDef s_state = CAL_STATE_IDLE;
static uint8_t s_point_index = 0U;
static uint8_t s_abs_click_count = 0U;
static uint16_t s_click_timeout = 0U;
static uint8_t s_blink_tick = 0U;
static uint8_t s_blink_toggle_count = 0U;
static uint8_t s_hide_display = 0U;
static int32_t s_stable_base_raw = 0L;
static uint8_t s_stable_count = 0U;
/* 上一个已保存校准点的原始值，用于判断下一点是否正向移动足够距离。 */
static int32_t s_last_saved_raw = 0L;
static int32_t s_zero_raw = 0L;
static uint8_t s_all_on_count = 0U;
/* 校准流程从全显提示结束切到 DONE 时置位一次，主循环消费后进入 postern 后门菜单。 */
static uint8_t s_done_event = 0U;
/* 后门菜单保存的功能选项：1=百分位，2=千分位，3=预留。 */
static uint8_t s_postern_option = CALIBRATION_DEFAULT_POSTERN_OPTION;
/**
 * @brief 根据编译时间生成校准表签名，重新烧录后旧校准表自动失效。
 * @return 当前固件编译签名。
 */
static uint32_t Calibration_GetBuildSignature(void)
{
    const char *text;
    uint32_t signature;
    /* 使用 FNV-1a 方式把编译日期和时间压缩成 32 位签名。 */
    signature = 2166136261UL;
    text = __DATE__ " " __TIME__;
    while (*text != '\0') {
        signature ^= (uint8_t)(*text);
        signature *= 16777619UL;
        text++;
    }
    return signature;
}
/**
 * @brief 计算校准 Flash 数据校验值。
 * @param data 待校验的数据结构。
 * @return 校验值。
 */
static uint32_t Calibration_CalcChecksum(const CalibrationFlash_TypeDef *data)
{
    uint32_t checksum;
    uint8_t i;
    checksum = data->magic ^ data->version ^ data->build_signature ^ data->locked;
    for (i = 0U; i < CALIBRATION_POINT_COUNT; i++) {
        checksum ^= (uint32_t)data->raw_delta[i];
        checksum = (checksum << 5) | (checksum >> 27);
    }
    checksum ^= data->postern_option;
    checksum = (checksum << 5) | (checksum >> 27);
    return checksum;
}
/**
 * @brief 判断 Flash 中的校准数据是否有效。
 * @param data Flash 中的数据地址。
 * @return 1 表示有效，0 表示无效。
 */
static uint8_t Calibration_IsFlashDataValid(const CalibrationFlash_TypeDef *data)
{
    if (data->magic != CALIBRATION_FLASH_MAGIC) {
        return 0U;
    }
    if (data->version != CALIBRATION_FLASH_VERSION) {
        return 0U;
    }
    if (data->build_signature != Calibration_GetBuildSignature()) {
        return 0U;
    }
    if (data->locked != CALIBRATION_FLASH_LOCKED) {
        return 0U;
    }
    if (data->checksum != Calibration_CalcChecksum(data)) {
        return 0U;
    }
    return 1U;
}
/**
 * @brief 从 Flash 加载校准数据，并设置校准锁定状态。
 */
static void Calibration_LoadFromFlash(void)
{
    const CalibrationFlash_TypeDef *flash_data;
    uint8_t i;
    flash_data = (const CalibrationFlash_TypeDef *)CALIBRATION_FLASH_PAGE_ADDR;
    /* Flash 数据无效时允许重新校准，烧录新程序后也会走到这里。 */
    if (Calibration_IsFlashDataValid(flash_data) == 0U) {
        s_table_valid = 0U;
        s_calibration_locked = 0U;
        return;
    }
    for (i = 0U; i < CALIBRATION_POINT_COUNT; i++) {
        s_raw_delta[i] = flash_data->raw_delta[i];
    }
    if ((flash_data->postern_option >= 1UL) && (flash_data->postern_option <= 3UL)) {
        s_postern_option = (uint8_t)flash_data->postern_option;
    } else {
        s_postern_option = CALIBRATION_DEFAULT_POSTERN_OPTION;
    }
    s_table_valid = 1U;
    s_calibration_locked = 1U;
}
/**
 * @brief 将六点校准增量写入 Flash。
 * @return 1 表示保存成功，0 表示保存失败。
 */
static uint8_t Calibration_SaveToFlash(void)
{
    CalibrationFlash_TypeDef data;
    FLASH_Status status;
    uint32_t *word_ptr;
    uint8_t word_count;
    uint8_t i;
    data.magic = CALIBRATION_FLASH_MAGIC;
    data.version = CALIBRATION_FLASH_VERSION;
    data.build_signature = Calibration_GetBuildSignature();
    data.locked = CALIBRATION_FLASH_LOCKED;
    for (i = 0U; i < CALIBRATION_POINT_COUNT; i++) {
        data.raw_delta[i] = s_raw_delta[i];
    }
    data.postern_option = s_postern_option;
    data.checksum = Calibration_CalcChecksum(&data);
    FLASH_Unlock();
    FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPRTERR);
    status = FLASH_ErasePage(CALIBRATION_FLASH_PAGE_ADDR);
    if (status == FLASH_COMPLETE) {
        word_ptr = (uint32_t *)&data;
        word_count = (uint8_t)(sizeof(CalibrationFlash_TypeDef) / sizeof(uint32_t));
        for (i = 0U; i < word_count; i++) {
            status = FLASH_ProgramWord(CALIBRATION_FLASH_PAGE_ADDR + ((uint32_t)i * 4UL), word_ptr[i]);
            if (status != FLASH_COMPLETE) {
                break;
            }
        }
    }
    FLASH_Lock();
    if (status != FLASH_COMPLETE) {
        return 0U;
    }
    s_table_valid = 1U;
    s_calibration_locked = 1U;
    return 1U;
}
/**
 * @brief 开始目标值三次闪烁提示。
 */
static void Calibration_StartBlink(void)
{
    s_state = CAL_STATE_BLINK;
    s_blink_tick = 0U;
    s_blink_toggle_count = 0U;
    s_hide_display = 1U;
}
/**
 * @brief 进入稳定检测状态。
 * @param raw_value 当前原始值，作为稳定基准。
 */
static void Calibration_PrepareStable(int32_t raw_value)
{
    s_stable_base_raw = raw_value;
    s_stable_count = 0U;
    s_state = CAL_STATE_WAIT_STABLE;
}
/**
 * @brief 采集当前校准点并切换到下一点。
 * @param raw_value 当前稳定后的原始值。
 */
static void Calibration_CapturePoint(int32_t raw_value)
{
    if (s_point_index == 0U) {
        s_zero_raw = raw_value;
    }
    s_raw_delta[s_point_index] = raw_value - s_zero_raw;
    s_last_saved_raw = raw_value;
    s_point_index++;
    if (s_point_index >= CALIBRATION_POINT_COUNT) {
        (void)Calibration_SaveToFlash();
        s_state = CAL_STATE_ALL_ON;
        s_all_on_count = 0U;
        s_hide_display = 0U;
    } else {
        Calibration_StartBlink();
    }
}
/**
 * @brief 更新稳定检测，并在满足条件后采集校准点。
 * @param raw_value 当前原始值。
 */
static void Calibration_UpdateStableState(int32_t raw_value)
{
    int32_t diff;
    /* 非 0 点必须正向移动超过阈值，反向或移动不够都不采集。 */
    if ((s_point_index > 0U) &&
        ((raw_value - s_last_saved_raw) <= CALIBRATION_NEXT_POINT_RAW_DELTA)) {
        s_stable_count = 0U;
        s_state = CAL_STATE_WAIT_MOVE;
        return;
    }
    diff = raw_value - s_stable_base_raw;
    if ((diff <= CALIBRATION_STABLE_RAW_DEADBAND) &&
        (diff >= -CALIBRATION_STABLE_RAW_DEADBAND)) {
        if (s_stable_count < CALIBRATION_STABLE_REQUIRED_TICKS) {
            s_stable_count++;
        }
    } else {
        s_stable_base_raw = raw_value;
        s_stable_count = 0U;
    }
    if (s_stable_count >= CALIBRATION_STABLE_REQUIRED_TICKS) {
        Calibration_CapturePoint(raw_value);
    }
}
/**
 * @brief 初始化校准模块并读取 Flash 中的校准表。
 */
void Calibration_Init(void)
{
    uint8_t i;
    for (i = 0U; i < CALIBRATION_POINT_COUNT; i++) {
        s_raw_delta[i] = 0L;
    }
    s_state = CAL_STATE_IDLE;
    s_point_index = 0U;
    s_abs_click_count = 0U;
    s_click_timeout = 0U;
    s_blink_tick = 0U;
    s_blink_toggle_count = 0U;
    s_hide_display = 0U;
    s_stable_base_raw = 0L;
    s_stable_count = 0U;
    s_last_saved_raw = 0L;
    s_zero_raw = 0L;
    s_all_on_count = 0U;
    s_done_event = 0U;
    s_postern_option = CALIBRATION_DEFAULT_POSTERN_OPTION;
    Calibration_LoadFromFlash();
}
/**
 * @brief 记录一次 ABS 按键，用于判断是否连续 7 次进入校准。
 * @return 1 表示已进入校准，0 表示未进入。
 */
uint8_t Calibration_RecordAbsPress(void)
{
    if ((s_state != CAL_STATE_IDLE) || (s_calibration_locked != 0U)) {
        return 0U;
    }
    s_abs_click_count++;
    s_click_timeout = CALIBRATION_CLICK_TIMEOUT_TICKS;
    if (s_abs_click_count >= CALIBRATION_ENTER_CLICK_COUNT) {
        s_point_index = 0U;
        s_abs_click_count = 0U;
        s_click_timeout = 0U;
        Calibration_StartBlink();
        return 1U;
    }
    return 0U;
}
/**
 * @brief 校准状态机任务。
 * @param raw_value 当前传感器原始值。
 */
void Calibration_Task(int32_t raw_value)
{
    int32_t move_diff;
    if (s_click_timeout > 0U) {
        s_click_timeout--;
        if (s_click_timeout == 0U) {
            s_abs_click_count = 0U;
        }
    }
    if ((s_state == CAL_STATE_IDLE) || (s_state == CAL_STATE_DONE)) {
        return;
    }
    /* 目标值先闪三次，提示用户放对应标准量块。 */
    if (s_state == CAL_STATE_BLINK) {
        s_blink_tick++;
        if (s_blink_tick >= CALIBRATION_BLINK_HALF_TICKS) {
            s_blink_tick = 0U;
            s_hide_display = !s_hide_display;
            s_blink_toggle_count++;
        }
        if (s_blink_toggle_count >= (CALIBRATION_BLINK_TIMES * 2U)) {
            s_hide_display = 0U;
            if (s_point_index == 0U) {
                Calibration_PrepareStable(raw_value);
            } else {
                s_state = CAL_STATE_WAIT_MOVE;
            }
        }
        return;
    }
    /* 等待用户推动尺子到下一个点，移动期间主界面显示原始值。 */
    if (s_state == CAL_STATE_WAIT_MOVE) {
        move_diff = raw_value - s_last_saved_raw;
        if (move_diff > CALIBRATION_NEXT_POINT_RAW_DELTA) {
            Calibration_PrepareStable(raw_value);
        }
        return;
    }
    /* 原始值连续稳定到指定次数后才采集，避免手还在动时误保存。 */
    if (s_state == CAL_STATE_WAIT_STABLE) {
        Calibration_UpdateStableState(raw_value);
        return;
    }
    if (s_state == CAL_STATE_ALL_ON) {
        if (s_all_on_count < CALIBRATION_ALL_ON_TICKS) {
            s_all_on_count++;
        } else {
            s_state = CAL_STATE_DONE;
            s_done_event = 1U;
        }
    }
}
/**
 * @brief 查询校准流程是否正在运行。
 * @return 1 表示正在校准，0 表示普通模式。
 */
uint8_t Calibration_IsActive(void)
{
    return (s_state != CAL_STATE_IDLE) && (s_state != CAL_STATE_DONE);
}
/**
 * @brief 查询当前校准闪烁相位是否需要熄屏。
 * @return 1 表示熄屏，0 表示正常显示。
 */
uint8_t Calibration_ShouldHideDisplay(void)
{
    return s_hide_display;
}
/**
 * @brief 查询当前是否应显示原始值。
 * @return 1 表示显示原始值，0 表示显示目标值。
 */
uint8_t Calibration_ShouldShowRaw(void)
{
    /* 非 0 点必须正向移动超过阈值，反向或移动不够都不采集。 */
    if ((s_point_index > 0U) &&
        ((s_state == CAL_STATE_WAIT_MOVE) || (s_state == CAL_STATE_WAIT_STABLE))) {
        return 1U;
    }
    return 0U;
}
/**
 * @brief 查询校准结束时是否需要全显。
 * @return 1 表示全显，0 表示普通显示。
 */
uint8_t Calibration_ShouldShowAll(void)
{
    return (s_state == CAL_STATE_ALL_ON) ? 1U : 0U;
}
/**
 * @brief 获取当前校准点提示显示值。
 * @return 目标值，单位为 0.001mm。
 */
/**
 * @brief 消费一次“校准已完成”事件。
 * @details 校准完成后主循环用这个事件进入 postern 后门菜单；读取一次后自动清零。
 * @return 1 表示本轮刚完成校准，0 表示没有新事件。
 */
uint8_t Calibration_ConsumeDoneEvent(void)
{
    if (s_done_event == 0U) {
        return 0U;
    }
    s_done_event = 0U;
    return 1U;
}

/**
 * @brief 读取 Flash 校准表中保存的 postern 后门选项。
 * @return 1=百分位，2=千分位，3=预留功能。
 */
uint8_t Calibration_GetPosternOption(void)
{
    return s_postern_option;
}

/**
 * @brief 保存 postern 后门菜单选项。
 * @details 选项和六点校准表共用最后一页 Flash，避免额外占用 Flash 页。
 * @param option 1=百分位，2=千分位，3=预留功能。
 * @return 1 表示保存成功，0 表示参数错误或 Flash 写入失败。
 */
uint8_t Calibration_SavePosternOption(uint8_t option)
{
    if ((option < 1U) || (option > 3U) || (s_table_valid == 0U)) {
        return 0U;
    }
    s_postern_option = option;
    return Calibration_SaveToFlash();
}

int32_t Calibration_GetDisplayUm(void)
{
    if (s_point_index >= CALIBRATION_POINT_COUNT) {
        return s_target_um[CALIBRATION_POINT_COUNT - 1U];
    }
    return s_target_um[s_point_index];
}
/**
 * @brief 使用六点校准表把原始增量修正为微米值。
 * @param raw_delta 当前原始增量。
 * @param fallback_um 未校准时的线性换算值。
 * @return 修正后的 0.001mm 值。
 */
int32_t Calibration_ApplyToUm(int32_t raw_delta, int32_t fallback_um)
{
    uint8_t i;
    int32_t raw0;
    int32_t raw1;
    int32_t um0;
    int32_t um1;
    if (s_table_valid == 0U) {
        return fallback_um;
    }
    if (s_raw_delta[CALIBRATION_POINT_COUNT - 1U] >= s_raw_delta[0]) {
        if (raw_delta <= s_raw_delta[0]) {
            i = 0U;
        } else if (raw_delta >= s_raw_delta[CALIBRATION_POINT_COUNT - 1U]) {
            i = CALIBRATION_POINT_COUNT - 2U;
        } else {
            for (i = 0U; i < (CALIBRATION_POINT_COUNT - 1U); i++) {
                if ((raw_delta >= s_raw_delta[i]) && (raw_delta <= s_raw_delta[i + 1U])) {
                    break;
                }
            }
        }
    } else {
        if (raw_delta >= s_raw_delta[0]) {
            i = 0U;
        } else if (raw_delta <= s_raw_delta[CALIBRATION_POINT_COUNT - 1U]) {
            i = CALIBRATION_POINT_COUNT - 2U;
        } else {
            for (i = 0U; i < (CALIBRATION_POINT_COUNT - 1U); i++) {
                if ((raw_delta <= s_raw_delta[i]) && (raw_delta >= s_raw_delta[i + 1U])) {
                    break;
                }
            }
        }
    }
    raw0 = s_raw_delta[i];
    raw1 = s_raw_delta[i + 1U];
    um0 = s_target_um[i];
    um1 = s_target_um[i + 1U];
    if (raw1 == raw0) {
        return fallback_um;
    }
    return um0 + (int32_t)(((int64_t)(raw_delta - raw0) * (int64_t)(um1 - um0)) / (int64_t)(raw1 - raw0));
}
