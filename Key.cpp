/*
 * Key.cpp —— Arduino Uno R3 移植版
 * 原 STM32F103 版：PA9/PA10、上拉输入、GPIO_ReadInputDataBit 读取。
 * 本版逻辑（单击松手触发、200ms判长按、长按后不再报单击）与原版逐行对应，
 * 只替换三处平台相关部分：
 *   1) 引脚读取  -> digitalRead(KEYx_PIN)，引脚号全部来自 PinConfig.h
 *   2) 引脚模式  -> pinMode(..., INPUT_PULLUP)，等价于原 GPIO_Mode_IPU
 *   3) 20ms节拍  -> millis() 自节流，loop() 里直接反复调用 Key_Tick()
 */
#include <Arduino.h>
#include "Key.h"
#include "PinConfig.h"

/* 读引脚：1=松开 0=按下（内部上拉、按键接地，与原版一致） */
#define KEY1_READ   (uint8_t)digitalRead(KEY1_PIN)
#define KEY2_READ   (uint8_t)digitalRead(KEY2_PIN)

uint8_t KeyState[KEY_NUM] = {0};     /* 0=空闲 1=单击 2=长按 */

/* ---------- 私有变量 ---------- */
static struct {
    uint8_t cnt;     /* 计时器（KEY_TICK_MS 单位） */
    uint8_t last;    /* 上一次电平（1=松开 0=按下） */
} key[KEY_NUM];

/* ---------- 初始化 ---------- */
void Key_Init(void)
{
    for (uint8_t i = 0; i < KEY_NUM; i++) KeyState[i] = 0;

    pinMode(KEY1_PIN, INPUT_PULLUP);
    pinMode(KEY2_PIN, INPUT_PULLUP);
}

/* ---------- 周期扫描（内部自节流到 KEY_TICK_MS） ---------- */
void Key_Tick(void)
{
    static uint32_t lastTickMs = 0;
    static uint8_t longPressed[KEY_NUM] = {0}; /* 是否已触发长按 */

    uint32_t now = millis();
    if (now - lastTickMs < KEY_TICK_MS) return;  /* 未到20ms，本轮不处理 */
    lastTickMs = now;

    for (uint8_t i = 0; i < KEY_NUM; i++)
    {
        uint8_t pin = (i == 0) ? KEY1_READ : KEY2_READ;

        /* 1. 计数器累加：按下时 +1，松开时清 0 */
        if (!pin) /* 按下 */
        {
            if (key[i].cnt < 0xFF) key[i].cnt++;
        }
        else /* 松开 */
        {
            if (key[i].cnt)
            {
                key[i].cnt = 0;
                if (!longPressed[i]) /* 未触发长按，则触发短按事件 */
                {
                    KeyState[i] = KEY_CLICK;
                }
            }
        }

        /* 2. 状态机：只在“边沿”或“超时”时更新 KeyState */
        if (key[i].last && !pin) /* 刚按下 */
        {
            longPressed[i] = 0; /* 重置长按标志 */
        }
        else if (key[i].cnt >= KEY_LONG_TICKS && !longPressed[i] && !pin)
        {
            /* 按满 KEY_TICK_MS*KEY_LONG_TICKS（默认200ms）：长按触发
             * 注：原版写的是 cnt==10 精确相等；这里用 >= 并配合 longPressed
             * 锁存，效果相同且不怕计数被改动后错过触发点。 */
            KeyState[i] = KEY_LONG;
            longPressed[i] = 1;
        }

        key[i].last = pin;
    }
}
