#ifndef __UI_MOVE8_H
#define __UI_MOVE8_H
#include <stdint.h>

typedef struct {
    int16_t x_now, y_now;   /* 当前坐标（支持负值、>255） */
    int16_t x_tar, y_tar;   /* 目标坐标 */
    int16_t x_i,   y_i;     /* 积分项 */
    int16_t Kp, Ki, Kd;     /* PID 增益 */
    int16_t prev_x, prev_y; /* 上一次的误差 */
} Move8_t;

/* 初始化 */
void move8_init(Move8_t *m, int16_t x0, int16_t y0,
                int16_t Kp, int16_t Ki, int16_t Kd);

/* 设置目标 */
void move8_set (Move8_t *m, int16_t x, int16_t y);

/* 20 ms 周期调用；返回 1=仍在动 */
uint8_t move8_run(Move8_t *m);

/* 读出坐标 */
void move8_get(const Move8_t *m, int16_t *x, int16_t *y);

/* 已到达返回 1，未到返回 0 */
uint8_t move8_arrived(const Move8_t *m);

#endif
