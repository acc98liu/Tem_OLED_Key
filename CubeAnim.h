#ifndef __CUBE_ANIM_H
#define __CUBE_ANIM_H

/* 方体动画姿态约定：起始/结束均为"顶角超前"——在正对姿态（角度 0）
 * 基础上顺时针偏 45°，即起始角 -45°；旋转方向为角度递增，
 * 总转角 195°，结束角 +150°。 */
#define BOOT_A0 (-45.0f)     /* 起始角：顶角超前 */
#define BOOT_A1 (150.0f)     /* 结束角：-45° + 195° */

void DrawCube(float angleDeg);   /* 按角度绘制一帧线框方体到显存（不清屏不发送） */
void BootAnim(void);             /* 开机动画：PD 控制慢-快-慢，约 1 秒，末尾定格 0.2 秒 */

#endif
