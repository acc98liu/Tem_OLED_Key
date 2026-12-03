/* ProgressBar.cpp - Arduino port of STM32 ProgressBar.c (platform-independent, unchanged) */
#include "ProgressBar.h"
#include <stdlib.h>
#include <stdint.h>

#define THRESHOLD 1     /* 像素级误差阈值 */
#define Q12       12    /* 定点小数位   */
#define LIMIT     16    /* 单步最大像素 */

/* 四舍五入右移 */
static inline int16_t rsh12(int32_t v)
{
    return (int16_t)((v + (1 << (Q12 - 1))) >> Q12);
}

/* ---------- 接口实现 ---------- */
void ProgressBar_Init(PROGRESS_BAR* Bar, int16_t Kp, uint8_t mode)
{
    Bar->mode        = mode;   /* 默认横向 */
    Bar->target_set  = 0;
    Bar->current_set = 0;
    Bar->kp          = Kp;
}

void ProgressBar_SetTarget(PROGRESS_BAR* Bar, uint16_t target, uint8_t total_index)
{
    if (total_index == 0) total_index = 1;          /* 防除零 */

    uint16_t full = (Bar->mode == PROGMODE_HORI) ? WIDTH : HEIGHT;
    Bar->target_set = ((uint32_t)(target + 1) * full) / total_index;
}

uint8_t ProgressBar_Run(PROGRESS_BAR* Bar)
{
    int16_t err     = Bar->target_set - Bar->current_set;
    int16_t abs_err = (err >= 0) ? err : -err;

    if (abs_err > THRESHOLD)
    {
        int16_t step = rsh12((int32_t)err * Bar->kp);
        if (step >  LIMIT) step =  LIMIT;
        if (step < -LIMIT) step = -LIMIT;

        int16_t next = Bar->current_set + step;
        /* 防过冲 */
        if ((step > 0 && next > Bar->target_set) ||
            (step < 0 && next < Bar->target_set))
            next = Bar->target_set;

        Bar->current_set = next;
    }
    else
    {
        Bar->current_set = Bar->target_set;
    }

    return Bar->current_set != Bar->target_set;
}
