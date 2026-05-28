#include "postern.h"

/* ABS 连续按 7 次确认并退出后门菜单。这样和“进入校准”的手势保持一致，
 * 用户不需要再记一套新的退出方式。
 */
#define POSTERN_EXIT_ABS_COUNT             7U

/* ABS 连击超时时间，单位是主循环调用 Postern_Task 的次数。
 * 超时后重新从 0 次开始计数，避免间隔很久的 ABS 被误认为连续退出操作。
 */
#define POSTERN_ABS_TIMEOUT_TICKS          120U

static uint8_t s_postern_active = 0U;
static uint8_t s_menu_option = POSTERN_OPTION_THOUSAND;
static uint8_t s_selected_option = POSTERN_OPTION_THOUSAND;
static uint8_t s_abs_count = 0U;
static uint16_t s_abs_timeout = 0U;

static uint8_t Postern_NormalizeOption(uint8_t option)
{
    if ((option < POSTERN_OPTION_MIN) || (option > POSTERN_OPTION_MAX)) {
        return POSTERN_OPTION_THOUSAND;
    }
    return option;
}

/**
 * @brief 初始化后门模块。
 * @param saved_option 从 Flash 校准表中读出的上一次选择。
 */
void Postern_Init(uint8_t saved_option)
{
    s_selected_option = Postern_NormalizeOption(saved_option);
    s_menu_option = s_selected_option;
    s_postern_active = 0U;
    s_abs_count = 0U;
    s_abs_timeout = 0U;
}

/**
 * @brief 校准完成后进入后门菜单。
 */
void Postern_Start(void)
{
    s_menu_option = s_selected_option;
    s_postern_active = 1U;
    s_abs_count = 0U;
    s_abs_timeout = 0U;
}

/**
 * @brief 后门菜单周期任务，只负责 ABS 连击超时。
 */
void Postern_Task(void)
{
    if (s_abs_timeout > 0U) {
        s_abs_timeout--;
        if (s_abs_timeout == 0U) {
            s_abs_count = 0U;
        }
    }
}

uint8_t Postern_IsActive(void)
{
    return s_postern_active;
}

/**
 * @brief 记录一次归零键短按，菜单值按 1 -> 2 -> 3 -> 1 循环累加。
 * @return 当前显示的菜单选项。
 */
uint8_t Postern_RecordZeroPress(void)
{
    if (s_postern_active == 0U) {
        return s_menu_option;
    }
    if (s_menu_option >= POSTERN_OPTION_MAX) {
        s_menu_option = POSTERN_OPTION_MIN;
    } else {
        s_menu_option++;
    }
    return s_menu_option;
}

/**
 * @brief 记录一次 ABS 按键。连续 7 次后保存当前菜单值并退出后门菜单。
 * @return 1 表示刚刚退出菜单，0 表示仍在菜单内。
 */
uint8_t Postern_RecordAbsPress(void)
{
    if (s_postern_active == 0U) {
        return 0U;
    }
    s_abs_count++;
    s_abs_timeout = POSTERN_ABS_TIMEOUT_TICKS;
    if (s_abs_count >= POSTERN_EXIT_ABS_COUNT) {
        s_selected_option = s_menu_option;
        s_postern_active = 0U;
        s_abs_count = 0U;
        s_abs_timeout = 0U;
        return 1U;
    }
    return 0U;
}

uint8_t Postern_GetMenuOption(void)
{
    return s_menu_option;
}

uint8_t Postern_GetSelectedOption(void)
{
    return s_selected_option;
}

/**
 * @brief 获取普通公制显示的小数位数。
 * @return 2 表示百分位，3 表示千分位；预留选项暂时保持千分位。
 */
uint8_t Postern_GetMetricPrecision(void)
{
    if (s_selected_option == POSTERN_OPTION_PERCENT) {
        return 2U;
    }
    return 3U;
}
