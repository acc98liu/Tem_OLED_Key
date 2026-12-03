#ifndef __CUBE_ANIM_H
#define __CUBE_ANIM_H

#include <stdint.h>

/* 开机动画方体姿态约定：起始/结束均为"顶角超前"——在正对姿态（角度 0）
 * 基础上顺时针偏 45°，即起始角 -45°；旋转方向为角度递增，
 * 总转角 195°，结束角 +150°。 */
#define BOOT_A0 (-45.0f)     /* 起始角：顶角超前 */
#define BOOT_A1 (150.0f)     /* 结束角：-45° + 195° */

void DrawCubeEx(float angleDeg, int16_t cy, int16_t scale);  /* 参数化线框方体：只画显存 */
void DrawMastercard3D(float angleDeg, int16_t cy);           /* 待机 3D 双环标志：只画显存 */
void DrawBootCredit(int16_t hw);                             /* 开机底部字幕幕布：hw=左右半宽px */
void BootAnim(void);   /* 开机动画全程：定格->PD旋转+字幕幕布->定格，自带清屏/发送 */

#endif
