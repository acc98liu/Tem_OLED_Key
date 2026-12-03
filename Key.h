#ifndef __KEY_H
#define __KEY_H

#include <stdint.h>
#include "PinConfig.h"   /* KEY_NUM / KEY1_PIN / KEY2_PIN 等全部GPIO宏都在这里 */

#define KEY_NONE 0
#define KEY_UP   1
#define KEY_DOWN 2
#define KEY_OK   3
#define KEY_BACK 4

/* 按键事件：KeyState[i] 的取值
 * 0 = 空闲，1 = 单击（松手时触发），2 = 长按（按下满 KEY_TICK_MS*KEY_LONG_TICKS 时触发）
 * 读到事件后请由应用层清零，否则会重复处理（与原 STM32 版语义一致）。 */
typedef enum {
    KEY_RELEASE = 0,
    KEY_CLICK   = 1,
    KEY_LONG    = 2
} KeyEvent;

extern uint8_t KeyState[KEY_NUM];  /* [0]=KEY1, [1]=KEY2 */

void Key_Init(void);

/* 在 loop() 里无条件反复调用即可：函数内部用 millis() 自行节流到
 * KEY_TICK_MS，原 STM32 版“定时器中断/主循环每20ms调一次”的要求已内置。
 * 不要放进中断里调用（内部用了 millis() 和 digitalRead()）。 */
void Key_Tick(void);

#endif
