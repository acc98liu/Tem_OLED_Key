# Tem_OLED_Key

Arduino Uno R3 教室环境监测控制器：DHT11 温湿度 + PIR 人体红外 + 光敏检测，
四路 LED 输出（照明 / 加热 / 制冷 / 湿度报警），配一套带完整动画系统的
SSD1306 字符 UI——三层页面、PD 运动动画、线框方体开机动画与待机动画。

UI 框架移植自一套 STM32（Easy_UI）界面：运动器、列表、对话框的逻辑与
手感保持原样，底层换成 ATmega328P 实现（字库 PROGMEM、软件 I2C 寄存器
直写加速，全屏刷新 214 ms → 34 ms）。

## 功能

- **环境控制**（500 ms 采样）：有人（PIR 触发后保持 10 s）时才输出——
  光暗（AO > 400）开照明、温度 > 28 ℃ 制冷、< 20 ℃ 加热、湿度 > 60 % 报警
- **三层 UI**：总览 → 菜单/详情/设置 → 设置弹窗；每页记住自己的光标位置
- **动画系统**：所有运动由 PD/P 运动器驱动（`ui_move` / `ProgressBar`）
  - 页面切换：单段无缝滑动（新页紧贴旧页滑入，交界 2 px 分割线）
  - 弹窗：从屏幕上方滑入/滑出，帧率与设置中的 Frame 选项同步
  - 列表：光标与滚动均带运动动画，右侧滚动条
- **开机动画**：线框方体旋转 195°（PD 跟踪 smoothstep 目标，慢-快-慢，
  约 1 s），终末定格 0.2 s 后衔接滑入总览页
- **待机模式**：无操作 5 s / 10 s / 30 s（可关）后滑入待机页，方体匀速
  慢转（10 s 一圈）；任意键唤醒并回到原页面；待机期间控制逻辑照常运行
- **设置项**：传感器使能（逐个开关）、运行模式（正常/强制有人/强制无人）、
  字体（8×16 / 6×8）、帧率（50/25/12 FPS）、待机间隔

## 硬件

| 模块 | 引脚 | 说明 |
|---|---|---|
| DHT11 | D3 | 温湿度单总线 |
| PIR | D4 | 人体红外，数字输出 |
| 光敏模块 | A0 | 模拟量 AO |
| SSD1306 OLED | A4 (SDA) / A5 (SCL) | 软件 I2C，地址 0x3C |
| KEY1 / KEY2 | D2 / D9 | 按下接 GND，内部上拉 |
| LED ×4 | D5 / D6 / D7 / D8 | 照明（黄）/ 加热（红）/ 制冷（蓝）/ 报警（绿） |

完整接线见 [docs/wiring.txt](docs/wiring.txt)。所有 GPIO 集中定义在
`PinConfig.h`，换接线只改这一个文件。**注意：所有模块必须与 Uno 共地。**

## 工程结构

```
Tem_OLED_Key/
├── Tem_OLED_Key.ino   应用层：页面状态机 / 列表 / 弹窗 / 过渡 / 待机 / 采样控制
├── CubeAnim.h/.cpp    方体动画：线框方体绘制（顶点+棱表、正交投影）+ 开机 PD 旋转
├── ui_move.h/.cpp     二维 PD 运动器（Q12 定点，原 Easy_UI move 逻辑）
├── ProgressBar.h/.cpp 一维 P 运动器（列表滚动条）
├── OLED.h/.cpp        SSD1306 软件 I2C 驱动（端口寄存器直写快速版，含 Y 偏移合成）
├── OLED_Data.h/.cpp   字库（8×16 / 6×8 ASCII + 16×16 汉字占位，全部 PROGMEM）
├── Key.h/.cpp         双键扫描：单击（松手触发）/ 长按（200 ms），20 ms 自节流
├── PinConfig.h        全部 GPIO 与时序宏定义
└── docs/              ui-guide.md（界面使用说明）、wiring.txt（接线表）
```

## UI 架构

```
开机 ── BootAnim（方体 PD 旋转）──衔接滑动──► 总览 PG_OVERVIEW
总览 ──KEY2长按──► 菜单 PG_MENU ──► 设置 PG_SET_LIST ──KEY2长按──► 弹窗（第三层）
  ▲                    │                    ▲   │                     │
  └────KEY1长按────────┴──► 详情 PG_DET ────┘   └──KEY1长按退出弹窗─────┘
任意页 ──无操作超时──► 待机 PG_STANDBY（方体匀速旋转）──任意键──► 回原页
```

- 页面切换统一走 `switchPage()`：运动器 `TransMv` 以 20 ms 节拍推进，
  绘制时用驱动全局 `OLED_YOff` 把新旧两页同帧合成，过渡期间不响应按键
- 弹窗统一走 `popupOpen()/popupClose()`：运动器 `DialogMv` 按帧率推进
- 按键事件由 `Key` 驱动以状态字上报，`HandleKeys()` 按
  弹窗 > 过渡 > 页面 的优先级分发

## 构建

- Arduino IDE 2.x 或 arduino-cli，板型 **Arduino Uno**（ATmega328P）
- 依赖库：**DHT sensor library**（Adafruit）+ **Adafruit Unified Sensor**
- 资源占用：Flash ≈ 23 KB / 32 KB，SRAM ≈ 1.6 KB / 2 KB

界面操作详见 [docs/ui-guide.md](docs/ui-guide.md)。

## 致谢

- OLED / Key 驱动由江协科技 STM32 例程移植而来（字库为其 OLED 驱动 V2.0）
- UI 的运动器、列表与对话框设计来自 Easy_UI（STM32 版）

## License

MIT，见 [LICENSE](LICENSE)。上述第三方来源部分遵循其原始条款。
