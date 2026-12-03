#ifndef __PIN_CONFIG_H
#define __PIN_CONFIG_H

#include <Arduino.h>

/* ============================================================
 * 全部 GPIO 宏定义集中在这里 —— 换接线只改本文件，不动驱动源码
 * 目标板：Arduino Uno R3 (ATmega328P, 16MHz)
 * ============================================================ */

/* ---------- OLED (SSD1306, 4针软件I2C) ---------- */
/* 默认接 Uno 的硬件I2C脚位 A4/A5，这样接线和常见教程一致；
 * 本驱动是软件模拟I2C，其实任意数字脚都可以，改下面两个宏即可。
 * 注意：不要用 D0/D1（硬件串口/下载口）。 */
#define OLED_SCL_PIN            A5
#define OLED_SDA_PIN            A4

/* OLED I2C地址：沿用原程序的8位写地址 0x78（即7位地址0x3C）。
 * 若你的模块地址是0x3D，把这里改成 0x7A。 */
#define OLED_I2C_ADDR           0x78

/* 软件I2C驱动方式：1 = 真开漏（高电平靠上拉电阻，推荐，和原STM32版的
 * GPIO_Mode_Out_OD 行为一致，模块上一般自带上拉）；
 * 0 = 推挽输出（模块无上拉、通信不稳定时再改成0试）。 */
#define OLED_I2C_OPEN_DRAIN     1

/* OLED_Printf 内部缓冲大小。Uno 的 SRAM 只有 2KB，显存已占 1KB，
 * 原 STM32 版的 256 字节在 Uno 上有爆栈风险，默认压到 128。 */
#define OLED_PRINTF_BUF_SIZE    128

/* ---------- 按键 ---------- */
/* 默认 D2/D3：Uno 上仅有的两个外部中断脚，后续想改中断唤醒不用换线；
 * 同样避开 D0/D1 串口。按键另一端接 GND，内部上拉，按下=低电平。 */
#define KEY1_PIN                2
#define KEY2_PIN                9   /* 本工程D3被DHT11占用，KEY2改到D9（改宏即可，这就是集中定义的好处） */

/* 按键数量（与 Key.h 的 KeyState[] 长度一致） */
#define KEY_NUM                 2

/* 按键时序：扫描周期与长按阈值。原 STM32 版靠定时器每20ms调一次
 * Key_Tick、计满10次(200ms)判长按 —— 数值原样保留，只挪到这里。 */
#define KEY_TICK_MS             20
#define KEY_LONG_TICKS          10   /* UI版：长按=10x20ms=200ms（STM32 Easy_UI原框架规格，作OK/BACK键响应才跟手；tem原单键版的2秒不再适用） */

#endif
