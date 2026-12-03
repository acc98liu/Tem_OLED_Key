/*
 * CubeAnim.cpp —— 线框方体动画模块
 *
 * DrawCube(angle)：给定角度绘制一帧线框方体到 OLED 显存（不清屏、不发送，
 *                   由调用方统一清屏与发送，因此可直接用于页面过渡合成）。
 * BootAnim()：开机动画。目标角走 smoothstep 曲线，实际角由 PD 控制器跟踪，
 *             形成慢-快-慢的转速曲线，全程约 1 秒；到达终末姿态后定格
 *             0.2 秒返回，后续衔接动画由调用方（setup 的 switchPage）负责。
 *
 * 几何：边长为 2 的方体，8 顶点 + 12 棱的线框模型；绕竖直轴(Y)旋转，
 *       再叠加固定俯角（绕 X 轴 -0.42 rad）呈现立体视角，正交投影。
 */
#include <Arduino.h>
#include <math.h>
#include "CubeAnim.h"
#include "OLED.h"

/* ---------- 开机动画：线框方体旋转（PD 控制，慢-快-慢，约 1 秒） ----------
 * 姿态约定（2026-11-25 按 Liu 要求）：初始/结束姿态都为"顶角超前"——
 * 在原正对姿态（角度 0）基础上顺时针偏 45°，即起始角 -45°；旋转方向
 * 不变（角度递增），总转角 180°，结束角 +135°；2026-11-25 追加：
 * 结束位置再转 15°（终角 150°，总转角 195°），开头定格 0.2 秒，
 * 目标角改走 smoothstep（中段峰值 1.5 倍速），实际角由 PD 控制器跟踪：
 * 起步慢、中段快、末段衰减收尾，自然形成慢-快-慢（ui_move 同款思路）。
 * 方体带固定俯角投影，呈现图中立体线框视角；单色屏上线条全为亮线。
 * 动画结束后由 setup 调 switchPage 走页面衔接动画滑入总览页。 */

void DrawCube(float angleDeg)   /* 只绘制到显存，不清屏不发送 */
{
    static const int8_t V[8][3] = {
        {-1,-1,-1},{1,-1,-1},{1,-1,1},{-1,-1,1},
        {-1, 1,-1},{1, 1,-1},{1, 1,1},{-1, 1,1}
    };
    static const uint8_t E[12][2] = {
        {0,1},{1,2},{2,3},{3,0},   /* 上面 */
        {4,5},{5,6},{6,7},{7,4},   /* 下面 */
        {0,4},{1,5},{2,6},{3,7}    /* 竖边 */
    };
    const float tilt = -0.42f;             /* 固定俯角（弧度） */
    const float ct = cosf(tilt), st = sinf(tilt);
    const int16_t CX = 64, CY = 32, S = 21;

    float a = angleDeg * 0.0174533f;
    float ca = cosf(a), sa = sinf(a);
    int16_t px[8], py[8];
    for (uint8_t i = 0; i < 8; i++) {
        float x = V[i][0], y = V[i][1], z = V[i][2];
        float rx = x * ca + z * sa;            /* 绕竖直轴（Y）旋转 */
        float rz = -x * sa + z * ca;
        float ry = y * ct - rz * st;           /* 再绕 X 轴固定俯角 */
        px[i] = CX + (int16_t)(rx * (float)S);
        py[i] = CY + (int16_t)(ry * (float)S);
    }
    for (uint8_t i = 0; i < 12; i++)
        OLED_DrawLine(px[E[i][0]], py[E[i][0]], px[E[i][1]], py[E[i][1]]);
}

void BootAnim(void)
{
    float angle = BOOT_A0, prevErr = 0;
    unsigned long t0 = millis();
    for (;;) {
        unsigned long el = millis() - t0;
        /* 目标走 smoothstep 曲线：两端慢、中段峰值速度为平均速度的 1.5 倍
         * （即"中间快的部分加快 0.5 倍"），PD 再叠加一层平滑跟踪。 */
        float u = (el >= 850) ? 1.0f : (float)el / 850.0f;
        float s = u * u * (3.0f - 2.0f * u);
        float target = BOOT_A0 + (BOOT_A1 - BOOT_A0) * s;
        float err = target - angle;
        float step = 0.38f * err + 0.08f * (err - prevErr);   /* PD 输出（度/帧） */
        if (step > 22.0f) step = 22.0f;
        if (step < -22.0f) step = -22.0f;
        prevErr = err;
        angle += step;
        if (el >= 850 && err < 2.5f && err > -2.5f) angle = BOOT_A1;   /* 收尾吸附 */

        OLED_Clear();
        DrawCube(angle);
        OLED_Update();

        if (angle >= BOOT_A1 - 0.1f && el >= 850) break;
        if (el > 1600) break;                      /* 兜底，绝不卡住开机 */
    }
    /* 到达终末位置后定格 0.2 秒（最后一帧已是终末姿态，屏幕保持），
     * 然后由 setup 的 switchPage 进入衔接动画。 */
    delay(200);
}

