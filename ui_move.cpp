/* ui_move.cpp - Arduino port of STM32 ui_move.c (logic unchanged except prev update, see move8_run) */
#include "ui_move.h"
#include <stdlib.h>
#include <math.h>

/* ---------- 配置 ---------- */
#define OUT_LIMIT   16          /* 单次最大移动像素（步进）  */
#define Q12         12          /* 12 位定点小数               */
#define ENTER_THR   1           /* 进入 PD 调节阈值            */
#define EXIT_THR    2           /* 完全锁定阈值，需>ENTER_THR  */

/* 四舍五入右移，shift>0 */
static inline int32_t rsh(int32_t v, int shift)
{
    return (v + (1 << (shift - 1))) >> shift;
}

/* ---------- PID（纯 PD，Ki=0） ---------- */
static int16_t pd_step(int16_t err, int16_t *prev,
                       int16_t Kp, int16_t Kd)
{
    int32_t p = rsh((int32_t)err * Kp, Q12);

    int32_t der = err - *prev;
    *prev = err;
    int32_t d = rsh(der * Kd, Q12);

    int32_t out = p + d;
    if (out >  OUT_LIMIT) out =  OUT_LIMIT;
    if (out < -OUT_LIMIT) out = -OUT_LIMIT;
    return (int16_t)out;
}

/* ---------- 对外接口 ---------- */
void move8_init(Move8_t *m, int16_t x0, int16_t y0,
                int16_t Kp, int16_t Ki, int16_t Kd)
{
    (void)Ki;                    /* Ki 强制为 0，忽略传入值  */
    m->x_now = m->x_tar = x0;
    m->y_now = m->y_tar = y0;
    m->Kp = Kp;
    m->Kd = Kd;
    m->x_i = m->y_i = 0;         /* 清零积分（虽然不会被用） */
    m->prev_x = m->prev_y = 0;
}

void move8_set(Move8_t *m, int16_t x, int16_t y)
{
    m->x_tar = x;
    m->y_tar = y;
}

uint8_t move8_run(Move8_t *m)
{
    int16_t ex = m->x_tar - m->x_now;
    int16_t ey = m->y_tar - m->y_now;

    /* 四舍五入右移 */
    int32_t outx = ((int32_t)ex * m->Kp + ((int32_t)ex - m->prev_x) * m->Kd + (1 << 11)) >> 12;
    int32_t outy = ((int32_t)ey * m->Kp + ((int32_t)ey - m->prev_y) * m->Kd + (1 << 11)) >> 12;

    if (outx > 16) outx = 16;
    if (outx < -16) outx = -16;
    if (outy > 16) outy = 16;
    if (outy < -16) outy = -16;

    m->x_now += (int16_t)outx;
    m->y_now += (int16_t)outy;

    /* 移植修正（与STM32原版的唯一逻辑差异）：原版move8_run从不更新prev，
       D项退化为err*Kd；这里补上更新，D项才真正起微分作用，手感参数不变。 */
    m->prev_x = ex;
    m->prev_y = ey;

    /* 误差小于 1 像素即到位 */
    if (abs(ex) <= 1 && abs(ey) <= 1) {
        m->x_now = m->x_tar;
        m->y_now = m->y_tar;
    }

    return (m->x_now != m->x_tar) || (m->y_now != m->y_tar);
}

void move8_get(const Move8_t *m, int16_t *x, int16_t *y)
{
    if (x) *x = m->x_now;
    if (y) *y = m->y_now;
}

uint8_t move8_arrived(const Move8_t *m)
{
    int16_t ex = m->x_tar - m->x_now;
    int16_t ey = m->y_tar - m->y_now;
    return (abs(ex) <= EXIT_THR && abs(ey) <= EXIT_THR);
}
