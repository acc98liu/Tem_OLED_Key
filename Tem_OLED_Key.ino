/*
 * Tem_OLED_Key.ino —— 教室环境控制 + 字符UI版（仿 STM32 Easy_UI）
 *
 * 页面结构：
 *   第一层：传感器总览 Overview（开机首页）
 *   第二层：菜单列表 —— Settings（第一项）/ DHT11 / Light-AO / PIR，
 *           各传感器详情页与设置页并列在这一层。
 *   第三层：弹窗（仅设置页）—— 在 Settings 里右键(KEY2)长按某参数弹出：
 *           · 参数弹窗（Mode/Font/Frame）：左右短按改值，左键(KEY1)长按退出
 *           · 传感器弹窗（Sensors>>）：左右短按选传感器，右键长按切换使能，
 *             左键长按退出
 *           弹窗照原 STM32 对话框的进出方式：DialogMv 运动器从屏幕上方
 *           滑入/滑出（EasyUI_Dialog_Set 同款）；边框为 1 像素圆角线框，
 *           参数值切换带左右滑动动画，传感器光标平滑滑动。
 *
 * 层间过渡（参考原 EasyUI_LAY1toLAY2 并按使用反馈调整）：
 *   单段无缝衔接——旧页向下滑动的同时新页紧贴其上方跟随滑入，两页交界
 *   处画 2 像素横线分割；位移经驱动全局 OLED_YOff 实现（图元自带裁剪），
 *   运动器 TransMv 以 20ms 节拍推进，过渡期间不响应按键。
 *
 * 按键：KEY1单击=上/左 KEY2单击=下/右 KEY2长按=确定 KEY1长按=返回
 * 引脚：KEY1=D2 KEY2=D9（D3让给DHT11，见PinConfig.h）| OLED SDA=A4 SCL=A5
 *       DHT11=D3 PIR=D4 光敏=A0 LED 黄5/红6/蓝7/绿8 有源蜂鸣器=D10
 * 说明：字库汉字表只有占位字模，故UI文字用英文。
 */
#include "DHT.h"
#include "OLED.h"
#include "Key.h"
#include "PinConfig.h"
#include "ui_move.h"
#include "ProgressBar.h"
#include "CubeAnim.h"

/* 页面枚举前置声明（Arduino 自动生成函数原型时会引用它，须放在所有函数之前） */
enum Page {PG_BOOT, PG_OVERVIEW, PG_MENU, PG_SET_LIST, PG_DET, PG_STANDBY};

#define DHTPIN 3
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

/* AVR省RAM：UI字符串放Flash（PROGMEM），显示前拷到RAM小缓冲。 */
#include <avr/pgmspace.h>
static void ShowP(int16_t x, int16_t y, const char *ps, uint8_t font)
{
    char b[32];
    strncpy_P(b, ps, sizeof(b) - 1); b[sizeof(b) - 1] = '\0';
    OLED_ShowString(x, y, b, font);
}

const int pirPin   = 4;
const int lightPin = A0;
const int ledLight = 5, ledHeat = 6, ledCool = 7, ledHumAlarm = 8;
const int buzzerPin = 10;             /* 有源蜂鸣器接 D10 */
#define BUZZER_ON  HIGH               /* 若为低电平触发的3针模块，将 HIGH/LOW 互换 */
#define BUZZER_OFF LOW

/* ---------- 阈值（同 tem 原版） ---------- */
const int   lightThresh = 400;
const float tempHigh = 28, tempLow = 20, humHigh = 60;

/* ---------- 运行模式与设置项 ---------- */
enum Mode {NORMAL, FORCE_PEOPLE, FORCE_NOPEOPLE};
Mode runMode = NORMAL;

uint8_t uiFont  = OLED_8X16;          /* 设置：字体大小 OLED_8X16(大) / OLED_6X8(小) */
uint16_t frameMs = 40;                /* 设置：动画帧率 20ms=50FPS / 40ms=25FPS / 80ms=12FPS */
bool enDHT = true, enPIR = true, enLight = true, enBuzzer = true;   /* 设置：传感器与蜂鸣器启用开关 */

/* ---------- 传感器状态 ---------- */
bool  hasPeople = false, pirReal = false, pirSeen = false;
int   lightVal = 0;
float temp = 0, hum = 0;
bool  dhtOk = false;
bool  outLight = false, outHeat = false, outCool = false, outHum = false;
unsigned long lastMotionTime = 0;
const unsigned long holdTime = 10000;
bool  buzzerActive = false, prevPirRaw = false;
unsigned long buzzerStartMs = 0;
const unsigned long buzzerBeepMs = 1000;  /* 检测到人时蜂鸣器响 1 秒 */

/* ---------- 页面状态 ---------- */
Page page = PG_BOOT;                         /* 开机先播方体动画，结束后衔接进总览 */
int8_t pageIndex[6] = {0, 0, 0, 0, 0, 0};    /* 每页各自记住光标位置 */
uint8_t detSel = 0;                          /* 详情页：0=DHT11 1=光敏 2=PIR */

/* 开机动画方体角度 BOOT_A0/BOOT_A1 定义在 CubeAnim.h */

/* ---------- 待机 ----------
 * 无按键操作达到设定间隔 -> 经页面过渡动画进入待机页：3D 双环标志匀速慢转
 * （36°/s，10 秒一圈，起始姿态/方向与开机动画一致）；任意按键经同样的
 * 过渡动画退出，回到进入前的页面。设置项 Standby：5s/10s/30s/OFF，
 * 默认 10s；OFF 表示无待机状态。 */
static uint8_t standbySel = 1;               /* 0=5s 1=10s 2=30s 3=OFF */
static const uint16_t standbyMsTab[3] = {5000, 10000, 30000};
static unsigned long lastActMs = 0;          /* 最近一次按键操作的时刻 */
static Page standbyReturn = PG_OVERVIEW;     /* 待机前所在页，退出时回到这里 */
static unsigned long standbyStartMs = 0;     /* 进入待机的时刻（算旋转角用） */
static float standbyAngle = BOOT_A0;         /* 待机动画当前角 */

static void standbyText(char *buf, uint8_t n)
{
    snprintf_P(buf, n, standbySel == 0 ? PSTR("5s") : standbySel == 1 ? PSTR("10s")
                     : standbySel == 2 ? PSTR("30s") : PSTR("OFF"));
}

/* ---------- 列表动画（与原第二层同构：StrPos管滚动，CursorY/CursorW管光标） ---------- */
#define UI_KP 1000
#define UI_KI 0
#define UI_KD 60
Move8_t StrPos, CursorY, CursorW;
PROGRESS_BAR BarV;

static uint8_t lineH(void)    { return (uiFont == OLED_8X16) ? 16 : 12; }
static uint8_t fontH(void)    { return (uiFont == OLED_8X16) ? 16 : 8; }
static bool isListPage(Page p){ return p == PG_MENU || p == PG_SET_LIST; }
static uint8_t listCount(Page p){
    switch (p) {
        case PG_MENU:     return 4;   /* Settings / DHT11 / Light / PIR */
        case PG_SET_LIST: return 5;   /* Sensors>> / Mode / Font / Frame / Standby */
        default:          return 0;
    }
}
static uint8_t visibleCount(Page p){
    uint8_t v = 64 / lineH();
    uint8_t c = listCount(p);
    return (v < c) ? v : c;
}

/* 生成某个列表项的显示文字 */
static void buildItem(Page p, uint8_t i, char *buf, uint8_t n)
{
    switch (p) {
        case PG_MENU:   /* 第二层：设置排第一，其余为各传感器详情入口 */
            if (i == 0) snprintf_P(buf, n, PSTR("Settings"));
            else if (i == 1) snprintf_P(buf, n, PSTR("DHT11"));
            else if (i == 2) snprintf_P(buf, n, PSTR("Light - AO"));
            else snprintf_P(buf, n, PSTR("PIR Motion"));
            break;
        case PG_SET_LIST:   /* Sensors 置顶，其后 Mode / Font / Frame / Standby */
            if (i == 0) snprintf_P(buf, n, PSTR("Sensors >>"));
            else if (i == 1) snprintf_P(buf, n, PSTR("Mode: %s"), runMode == NORMAL ? "NORMAL" : (runMode == FORCE_PEOPLE ? "FORCE-P" : "FORCE-N"));
            else if (i == 2) snprintf_P(buf, n, PSTR("Font: %s"), (uiFont == OLED_8X16) ? "LARGE" : "SMALL");
            else if (i == 3) snprintf_P(buf, n, PSTR("Frame: %s"), frameMs == 20 ? "50FPS" : (frameMs == 40 ? "25FPS" : "12FPS"));
            else { char sb[6]; standbyText(sb, sizeof(sb)); snprintf_P(buf, n, PSTR("Standby: %s"), sb); }
            break;
        default: buf[0] = '\0'; break;
    }
}

/* 计算当前页列表目标位置并喂给运动器（原 SecondLayer_Set 的通用化） */
static void listSetTargets(void)
{
    uint8_t cnt = listCount(page);
    uint8_t vis = visibleCount(page);
    int8_t idx = pageIndex[page];
    if (idx >= (int8_t)cnt) { idx = cnt - 1; pageIndex[page] = idx; }

    int16_t listY = 0;
    if (cnt > vis) {
        /* 只滚到"选中项刚好可见"为止，且不超过最后一项贴底：
         * over = 选中项超出可视区底部的行数，钳制在 [0, cnt-vis]。
         * （旧公式在 cnt<2*vis-1 时会算出正的 listY，列表整体下移、上方留白。） */
        int8_t over = idx - ((int8_t)vis - 1);
        int8_t maxOver = (int8_t)cnt - (int8_t)vis;
        if (over < 0) over = 0;
        if (over > maxOver) over = maxOver;
        listY = -(int16_t)lineH() * over;
    }
    move8_set(&StrPos, 0, listY);
    move8_set(&CursorY, 0, (int16_t)idx * lineH());

    char buf[24];
    buildItem(page, idx, buf, sizeof(buf));
    move8_set(&CursorW, 0, (int16_t)(strlen(buf) * uiFont + 6));

    ProgressBar_SetTarget(&BarV, idx, cnt);
}

static void listSnap(void)   /* 进页面/改字体时让运动器直接到位 */
{
    listSetTargets();
    move8_init(&StrPos, 0, StrPos.y_tar, UI_KP, UI_KI, UI_KD);
    move8_init(&CursorY, 0, CursorY.y_tar, UI_KP, UI_KI, UI_KD);
    move8_init(&CursorW, 0, CursorW.y_tar, UI_KP, UI_KI, UI_KD);
    ProgressBar_Init(&BarV, 1000, PROGMODE_VERT);
    ProgressBar_SetTarget(&BarV, pageIndex[page], listCount(page));
    BarV.current_set = BarV.target_set;
}

static void listTick(void)
{
    listSetTargets();
    move8_run(&StrPos);
    move8_run(&CursorY);
    move8_run(&CursorW);
    ProgressBar_Run(&BarV);
}

/* 只绘制不发送（清屏/位移/发送由帧调度统一做）；p 决定画哪个列表页，
 * 光标位置取共享运动器的当前值（切页时已为目标页 snap 好）。 */
static void drawList(Page p)
{
    char buf[24];
    int16_t baseX, baseY, cy, cw;
    move8_get(&StrPos, &baseX, &baseY);
    move8_get(&CursorY, NULL, &cy);
    move8_get(&CursorW, NULL, &cw);
    (void)baseX;

    uint8_t cnt = listCount(p);
    for (uint8_t i = 0; i < cnt; i++) {
        int16_t y = baseY + (int16_t)i * lineH();
        if (y <= -lineH() || y >= 64) continue;
        buildItem(p, i, buf, sizeof(buf));
        OLED_ShowString(1, y + (lineH() - fontH()) / 2, buf, uiFont);
    }
    /* 光标：圆角反色条（原第二层同款 MyReverseArea） */
    int16_t cursorRealY = baseY + cy;
    OLED_MyReverseArea(0, cursorRealY + (lineH() - fontH()) / 2 - 1, (uint8_t)cw, fontH() + 2, 2);
    /* 右侧滚动条 */
    OLED_DrawLine(127, 0, 127, 63);
    if (BarV.current_set > 0) OLED_DrawRectangle(123, 0, 3, (uint8_t)BarV.current_set, OLED_FILLED);
}

/* ---------- 第一层：总览页 ---------- */
static void fmtTempHum(char *buf, uint8_t n)
{
    if (!enDHT) { snprintf_P(buf, n, PSTR("DHT OFF")); return; }
    if (!dhtOk) { snprintf_P(buf, n, PSTR("DHT ERROR")); return; }
    int t10 = (int)(temp * 10 + (temp >= 0 ? 0.5f : -0.5f));
    int h10 = (int)(hum * 10 + 0.5f);
    snprintf_P(buf, n, PSTR("%d.%dC %d.%d%%"), t10 / 10, (t10 < 0 ? -t10 : t10) % 10, h10 / 10, h10 % 10);
}

static void drawOverview(void)
{
    char buf[28];
    if (uiFont == OLED_8X16) {
        ShowP(0, 0, (runMode == NORMAL ? PSTR("NORMAL") : (runMode == FORCE_PEOPLE ? PSTR("FORCE PEOPLE") : PSTR("FORCE NOPEOPLE"))), OLED_8X16);
        snprintf_P(buf, sizeof(buf), PSTR("People: %s"), hasPeople ? "YES" : "NO");
        OLED_ShowString(0, 16, buf, OLED_8X16);
        if (enLight) snprintf_P(buf, sizeof(buf), PSTR("Light: %d %s"), lightVal, (lightVal > lightThresh) ? "DARK" : "BRIGHT");
        else snprintf_P(buf, sizeof(buf), PSTR("Light: OFF"));
        OLED_ShowString(0, 32, buf, OLED_8X16);
        fmtTempHum(buf, sizeof(buf));
        OLED_ShowString(0, 48, buf, OLED_8X16);
    } else {
        ShowP(0, 0, (runMode == NORMAL ? PSTR("NORMAL MODE") : (runMode == FORCE_PEOPLE ? PSTR("FORCE PEOPLE") : PSTR("FORCE NOPEOPLE"))), OLED_6X8);
        OLED_Printf_P(0, 8, OLED_6X8, PSTR("People: %s (PIR %s)"), hasPeople ? "YES" : "NO", enPIR ? (pirReal ? "MOTION" : "idle") : "OFF");
        if (enLight) OLED_Printf_P(0, 16, OLED_6X8, PSTR("Light : %4d %s"), lightVal, (lightVal > lightThresh) ? "DARK" : "BRIGHT");
        else ShowP(0, 16, PSTR("Light : OFF"), OLED_6X8);
        if (enDHT && dhtOk) {
            int t10 = (int)(temp * 10 + (temp >= 0 ? 0.5f : -0.5f));
            int h10 = (int)(hum * 10 + 0.5f);
            OLED_Printf_P(0, 24, OLED_6X8, PSTR("Temp  : %d.%d C"), t10 / 10, (t10 < 0 ? -t10 : t10) % 10);
            OLED_Printf_P(0, 32, OLED_6X8, PSTR("Hum   : %d.%d %%"), h10 / 10, h10 % 10);
        } else {
            ShowP(0, 24, enDHT ? PSTR("Temp  : ERROR") : PSTR("Temp  : OFF"), OLED_6X8);
            ShowP(0, 32, enDHT ? PSTR("Hum   : ERROR") : PSTR("Hum   : OFF"), OLED_6X8);
        }
        OLED_Printf_P(0, 40, OLED_6X8, PSTR("LED L:%d H:%d C:%d A:%d"), outLight, outHeat, outCool, outHum);
        ShowP(0, 56, PSTR("OK: Menu"), OLED_6X8);
    }
}

/* ---------- 第二层：各传感器详情页（detSel: 0=DHT11 1=光敏 2=PIR） ---------- */
static void drawDetail(void)
{
    char buf[28];
    const char *name = detSel == 0 ? PSTR("DHT11") : detSel == 1 ? PSTR("Light - AO") : PSTR("PIR Motion");
    ShowP(0, 0, name, OLED_8X16);

    if (detSel == 0) {          /* DHT11：温度 + 湿度 */
        if (!enDHT)      { ShowP(0, 16, PSTR("Sensor OFF"), OLED_8X16); }
        else if (!dhtOk) { ShowP(0, 16, PSTR("READ ERROR"), OLED_8X16); }
        else {
            fmtTempHum(buf, sizeof(buf));
            OLED_ShowString(0, 16, buf, OLED_8X16);
            ShowP(0, 32, (outCool ? PSTR("Status: COOLING") : outHeat ? PSTR("Status: HEATING") : outHum ? PSTR("Status: HUM ALARM") : PSTR("Status: NORMAL")), OLED_6X8);
            ShowP(0, 40, PSTR("Heat<20 Cool>28 Hum>60"), OLED_6X8);
            OLED_Printf_P(0, 48, OLED_6X8, PSTR("LED H:%d C:%d A:%d"), outHeat, outCool, outHum);
        }
    } else if (detSel == 1) {   /* 光敏 AO */
        if (!enLight) { ShowP(0, 16, PSTR("Sensor OFF"), OLED_8X16); }
        else {
            snprintf_P(buf, sizeof(buf), PSTR("AO %d"), lightVal);
            OLED_ShowString(0, 16, buf, OLED_8X16);
            ShowP(0, 32, ((lightVal > lightThresh) ? PSTR("Status: DARK") : PSTR("Status: BRIGHT")), OLED_6X8);
            ShowP(0, 40, PSTR("Lamp on when AO > 400"), OLED_6X8);
            OLED_Printf_P(0, 48, OLED_6X8, PSTR("LED Lamp: %d"), outLight);
        }
    } else {                    /* PIR */
        if (!enPIR) { ShowP(0, 16, PSTR("Sensor OFF"), OLED_8X16); }
        else {
            ShowP(0, 16, (pirReal ? PSTR("MOTION") : PSTR("NO MOTION")), OLED_8X16);
            OLED_Printf_P(0, 32, OLED_6X8, PSTR("People(final): %s"), hasPeople ? "YES" : "NO");
            ShowP(0, 40, PSTR("Hold 10s after motion"), OLED_6X8);
            OLED_Printf_P(0, 48, OLED_6X8, PSTR("Mode: %s"), runMode == NORMAL ? "NORMAL" : (runMode == FORCE_PEOPLE ? "FORCE-P" : "FORCE-N"));
        }
    }
    ShowP(0, 56, PSTR("BACK: Menu"), OLED_6X8);
}


static void drawPage(Page p)
{
    if (isListPage(p)) drawList(p);
    else if (p == PG_OVERVIEW) drawOverview();
    else if (p == PG_BOOT) { DrawCubeEx(BOOT_A1, 24, 16); DrawBootCredit(0); } /* 衔接动画期间：与开机终帧一致 */
    else if (p == PG_STANDBY) { DrawMastercard3D(standbyAngle, 25); ShowP(22, 55, PSTR("Design by X__X"), OLED_6X8); } /* 待机页：放大厚体3D万事达匀速慢转 */
    else drawDetail();
}

/* ---------- 层间过渡动画（单段无缝：新页紧贴旧页上方跟随滑入） ---------- */
Move8_t TransMv;
static uint8_t transActive = 0;
static Page pendingPage = PG_OVERVIEW;

static void switchPage(Page p)
{
    if (p == page || transActive) return;
    pendingPage = p;
    if (isListPage(p)) {                 /* 先把共享列表运动器 snap 到目标页 */
        Page old = page; page = p; listSnap(); page = old;
    }
    move8_init(&TransMv, 0, 0, UI_KP * 2, UI_KI, UI_KD);
    move8_set(&TransMv, 0, 64);
    transActive = 1;
}

static void transTick(void)              /* 20ms 节拍调用 */
{
    if (!transActive) return;
    move8_run(&TransMv);
    if (move8_arrived(&TransMv)) {
        page = pendingPage;
        transActive = 0;
        OLED_YOff = 0;
    }
}

/* ---------- 第三层：弹窗（原 STM32 对话框的移植） ----------
 * 外形：圆角反色框 + 内清（EasyUI_DrawDialog 同款画法）；
 * 进出：DialogMv 从屏幕上方滑入到居中，退出滑回上方（EasyUI_Dialog_Set 同款，
 *       增益 Kp = UI_KP*2 与原版一致）。 */
enum PopKind {POP_NONE, POP_PARAM, POP_SENSORS};
static uint8_t popKind = POP_NONE;
static uint8_t popParam = 0;             /* 参数弹窗：0=Mode 1=Font 2=Frame 3=Standby */
static uint8_t popSel = 0;               /* 传感器弹窗：0=DHT11 1=PIR 2=Light 3=Buzzer */
static uint8_t popClosing = 0;
static const char *popOldVal = NULL;     /* 参数弹窗切换动画：旧值 PROGMEM 指针 */
static int8_t popDir = 1;                /* 参数弹窗切换方向：+1=右进左出 -1=左进右出 */
Move8_t DialogMv, PopCurMv;              /* PopCurMv 复用：参数弹窗管X滑动，传感器弹窗管Y光标 */
static int16_t dlgW, dlgH, dlgX, dlgCenterY;

static const char *paramValStr(uint8_t p)
{
    if (p == 0) return runMode == NORMAL ? PSTR("NORMAL") : (runMode == FORCE_PEOPLE ? PSTR("FORCE-P") : PSTR("FORCE-N"));
    if (p == 1) return (uiFont == OLED_8X16) ? PSTR("LARGE") : PSTR("SMALL");
    if (p == 2) return frameMs == 20 ? PSTR("50FPS") : (frameMs == 40 ? PSTR("25FPS") : PSTR("12FPS"));
    return standbySel == 0 ? PSTR("5s") : standbySel == 1 ? PSTR("10s") : standbySel == 2 ? PSTR("30s") : PSTR("OFF");
}

static void popupOpen(uint8_t kind, uint8_t param)
{
    popKind = kind;
    popParam = param;
    popClosing = 0;
    popOldVal = NULL;
    if (kind == POP_PARAM) {
        dlgW = 104; dlgH = 34;
        move8_init(&PopCurMv, 0, 0, UI_KP * 2, UI_KI, UI_KD);
    } else {
        dlgW = 104; dlgH = 56;
        move8_init(&PopCurMv, 0, (int16_t)popSel * 10, UI_KP * 2, UI_KI, UI_KD);
    }
    dlgX = (128 - dlgW) / 2;
    dlgCenterY = (64 - dlgH) / 2;
    move8_init(&DialogMv, 0, -dlgH, UI_KP * 2, UI_KI, UI_KD);
    move8_set(&DialogMv, 0, dlgCenterY);
}

static void popupClose(void)
{
    if (popKind == POP_NONE || popClosing) return;
    popClosing = 1;
    move8_set(&DialogMv, 0, -dlgH);
}

static void popupTick(void)              /* 20ms 节拍调用 */
{
    if (popKind == POP_NONE) return;
    move8_run(&DialogMv);
    move8_run(&PopCurMv);
    if (popKind == POP_PARAM && PopCurMv.x_now == 0) popOldVal = NULL;
    int16_t y; move8_get(&DialogMv, NULL, &y);
    if (popClosing && y <= -dlgH + 8) { popKind = POP_NONE; popOldVal = NULL; }
}

static bool popupAnimating(void)
{
    if (popKind == POP_NONE) return false;
    return popClosing || !move8_arrived(&DialogMv)
        || (PopCurMv.x_now != PopCurMv.x_tar)
        || (PopCurMv.y_now != PopCurMv.y_tar);
}

/* 在弹窗框内水平居中显示一行 PROGMEM 文字 */
static void dlgTextC(int16_t y, const char *ps, uint8_t font)
{
    char b[24];
    strncpy_P(b, ps, sizeof(b) - 1); b[sizeof(b) - 1] = '\0';
    int16_t w = (int16_t)strlen(b) * font;
    OLED_ShowString(dlgX + (dlgW - w) / 2, y, b, font);
}

/* 在弹窗内部裁剪绘制居中 8x16 PROGMEM 文字（用于参数左右滚动切换，绝不穿出弹窗边框） */
static void dlgText8x16Clipped(int16_t xOff, int16_t y, const char *ps)
{
    char b[16];
    strncpy_P(b, ps, sizeof(b) - 1); b[sizeof(b) - 1] = '\0';
    int16_t len = (int16_t)strlen(b);
    int16_t x0 = dlgX + (dlgW - len * 8) / 2 + xOff;
    int16_t minX = dlgX + 2, maxX = dlgX + dlgW - 3;
    int16_t y0 = y + OLED_YOff;

    for (int16_t ci = 0; ci < len; ci++) {
        uint8_t ch = (uint8_t)b[ci];
        if (ch < ' ' || ch > '~') ch = ' ';
        int16_t cx = x0 + ci * 8;
        if (cx + 7 < minX || cx > maxX) continue;
        const uint8_t *glyph = OLED_F8x16[ch - ' '];
        for (uint8_t col = 0; col < 8; col++) {
            int16_t px = cx + col;
            if (px < minX || px > maxX || px < 0 || px > 127) continue;
            uint8_t hi = pgm_read_byte(&glyph[col]);
            uint8_t lo = pgm_read_byte(&glyph[col + 8]);
            for (uint8_t bit = 0; bit < 8; bit++) {
                if (hi & (1u << bit)) {
                    int16_t py = y0 + bit;
                    if (py >= 0 && py <= 63) OLED_DisplayBuf[py >> 3][px] |= (uint8_t)(1u << (py & 7));
                }
                if (lo & (1u << bit)) {
                    int16_t py = y0 + 8 + bit;
                    if (py >= 0 && py <= 63) OLED_DisplayBuf[py >> 3][px] |= (uint8_t)(1u << (py & 7));
                }
            }
        }
    }
}

static void drawDialog(void)
{
    int16_t y; move8_get(&DialogMv, NULL, &y);
    /* 高速圆角弹窗框：直接清黑底框 + 只画 1 像素白色圆角边框（避免整块反色再清空的无效像素计算） */
    OLED_MyClearArea(dlgX, y, (uint8_t)dlgW, (uint8_t)dlgH, 2);
    OLED_DrawLine(dlgX + 2, y, dlgX + dlgW - 3, y);
    OLED_DrawLine(dlgX + 2, y + dlgH - 1, dlgX + dlgW - 3, y + dlgH - 1);
    OLED_DrawLine(dlgX, y + 2, dlgX, y + dlgH - 3);
    OLED_DrawLine(dlgX + dlgW - 1, y + 2, dlgX + dlgW - 1, y + dlgH - 3);
    OLED_DrawPoint(dlgX + 1, y + 1);
    OLED_DrawPoint(dlgX + dlgW - 2, y + 1);
    OLED_DrawPoint(dlgX + 1, y + dlgH - 2);
    OLED_DrawPoint(dlgX + dlgW - 2, y + dlgH - 2);

    if (popKind == POP_PARAM) {
        const char *nm = popParam == 0 ? PSTR("Mode") : popParam == 1 ? PSTR("Font") : popParam == 2 ? PSTR("Frame") : PSTR("Standby");
        const char *vl = paramValStr(popParam);
        dlgTextC(y + 4, nm, OLED_6X8);
        int16_t dx; move8_get(&PopCurMv, &dx, NULL);
        if (popOldVal != NULL && dx != 0) {
            dlgText8x16Clipped(dx - (int16_t)popDir * 84, y + 14, popOldVal);
            dlgText8x16Clipped(dx, y + 14, vl);
        } else {
            dlgTextC(y + 14, vl, OLED_8X16);
        }
    } else { /* POP_SENSORS */
        dlgTextC(y + 3, PSTR("Sensors"), OLED_6X8);
        char buf[20];
        for (uint8_t i = 0; i < 4; i++) {
            if (i == 0) snprintf_P(buf, sizeof(buf), PSTR("DHT11 : %s"), enDHT ? "ON" : "OFF");
            else if (i == 1) snprintf_P(buf, sizeof(buf), PSTR("PIR   : %s"), enPIR ? "ON" : "OFF");
            else if (i == 2) snprintf_P(buf, sizeof(buf), PSTR("Light : %s"), enLight ? "ON" : "OFF");
            else snprintf_P(buf, sizeof(buf), PSTR("Buzzer: %s"), enBuzzer ? "ON" : "OFF");
            OLED_ShowString(dlgX + 10, y + 14 + (int16_t)i * 10, buf, OLED_6X8);
        }
        /* 选中行反色（由 PopCurMv 平滑驱动上下滑动） */
        int16_t cy; move8_get(&PopCurMv, NULL, &cy);
        OLED_MyReverseArea(dlgX + 4, y + 13 + cy, (uint8_t)(dlgW - 8), 10, 2);
    }
}

/* 参数值调整：dir>0 向下/向右（下一个），dir<0 上一个 */
static void adjustParam(int8_t dir)
{
    popOldVal = paramValStr(popParam);
    popDir = (dir > 0) ? 1 : -1;
    if (popParam == 0) {                 /* Mode：三态循环 */
        int8_t m = (int8_t)runMode + dir;
        if (m > 2) m = 0; if (m < 0) m = 2;
        runMode = (Mode)m;
    } else if (popParam == 1) {         /* Font：二态，任意方向都翻转 */
        uiFont = (uiFont == OLED_8X16) ? OLED_6X8 : OLED_8X16;
        listSnap();                      /* 底层设置列表按新字体重排 */
    } else if (popParam == 2) {          /* Frame：三档循环 */
        if (dir > 0) frameMs = (frameMs == 20) ? 40 : (frameMs == 40) ? 80 : 20;
        else         frameMs = (frameMs == 20) ? 80 : (frameMs == 40) ? 20 : 40;
    } else {                             /* Standby：5s/10s/30s/OFF 四档循环 */
        int8_t s = (int8_t)standbySel + dir;
        if (s > 3) s = 0; if (s < 0) s = 3;
        standbySel = (uint8_t)s;
        lastActMs = millis();            /* 改完设置重新计时，避免立即触发 */
    }
    move8_init(&PopCurMv, (int16_t)popDir * 84, 0, UI_KP * 2, UI_KI, UI_KD);
    move8_set(&PopCurMv, 0, 0);
}

static void popupKeys(void)
{
    if (KeyState[0] == KEY_LONG) {       /* 左长按：退出弹窗（按满 200ms 阈值立即触发） */
        KeyState[0] = KEY_RELEASE;
        popupClose();
        KeyState[1] = KEY_RELEASE;       /* 吞掉同时可能产生的右键状态 */
        return;
    }
    if (popClosing) {                    /* 退出动画中不再响应 */
        KeyState[0] = KEY_RELEASE; KeyState[1] = KEY_RELEASE;
        return;
    }
    if (popKind == POP_PARAM) {
        if (KeyState[0] == KEY_CLICK) { KeyState[0] = KEY_RELEASE; adjustParam(-1); }
        if (KeyState[1] == KEY_CLICK) { KeyState[1] = KEY_RELEASE; adjustParam(+1); }
        if (KeyState[1] == KEY_LONG)  { KeyState[1] = KEY_RELEASE; }  /* 参数弹窗里右长按无动作 */
    } else { /* POP_SENSORS：短按选传感器/蜂鸣器，右长按切换使能（阈值立即触发） */
        if (KeyState[0] == KEY_CLICK) { KeyState[0] = KEY_RELEASE; popSel = (popSel + 3) % 4; move8_set(&PopCurMv, 0, (int16_t)popSel * 10); }
        if (KeyState[1] == KEY_CLICK) { KeyState[1] = KEY_RELEASE; popSel = (popSel + 1) % 4; move8_set(&PopCurMv, 0, (int16_t)popSel * 10); }
        if (KeyState[1] == KEY_LONG) {
            KeyState[1] = KEY_RELEASE;
            if (popSel == 0) enDHT = !enDHT;
            else if (popSel == 1) enPIR = !enPIR;
            else if (popSel == 2) enLight = !enLight;
            else enBuzzer = !enBuzzer;
        }
    }
}

/* ---------- 一帧：清屏 + 绘制（含过渡合成/弹窗叠加） + 发送 ---------- */
static void drawFrame(void)
{
    OLED_Clear();
    if (transActive) {
        int16_t dy; move8_get(&TransMv, NULL, &dy);
        OLED_YOff = dy - 64;             /* 新页：紧贴旧页上方 */
        drawPage(pendingPage);
        OLED_YOff = dy;                  /* 旧页：向下滑动退出 */
        drawPage(page);
        OLED_YOff = 0;
        OLED_DrawLine(0, dy - 1, 127, dy - 1);   /* 两页交界：2 像素横线分割 */
        OLED_DrawLine(0, dy, 127, dy);
    } else {
        drawPage(page);
    }
    if (popKind != POP_NONE) drawDialog();
    OLED_Update();
}

/* ---------- 按键动作 ---------- */
static void doOK(void)
{
    uint8_t idx = pageIndex[page];
    switch (page) {
        case PG_OVERVIEW:   /* 第一层总览 --确定--> 第二层菜单 */
            switchPage(PG_MENU);
            break;
        case PG_MENU:       /* 第二层：设置排第一，其余并列各传感器 */
            if (idx == 0) switchPage(PG_SET_LIST);
            else { detSel = idx - 1; switchPage(PG_DET); }
            break;
        case PG_SET_LIST:   /* 设置页：右长按选中项 -> 第三层弹窗 */
            if (idx == 0) popupOpen(POP_SENSORS, 0);            /* Sensors 置顶 */
            else if (idx <= 3) popupOpen(POP_PARAM, idx - 1);   /* Mode/Font/Frame */
            else popupOpen(POP_PARAM, 3);   /* Standby 间隔 */
            break;
        default: break;
    }
}

static void doBack(void)
{
    switch (page) {
        case PG_MENU:     switchPage(PG_OVERVIEW); break;   /* 第二层 --返回--> 第一层 */
        case PG_SET_LIST: switchPage(PG_MENU); break;
        case PG_DET:      switchPage(PG_MENU); break;
        default: break;
    }
}

static void HandleKeys(void)
{
    uint8_t anyKey = (KeyState[0] != KEY_RELEASE || KeyState[1] != KEY_RELEASE);
    if (anyKey) lastActMs = millis();            /* 任何按键操作都刷新待机计时 */
    if (page == PG_STANDBY && !transActive) {    /* 待机中：任意键退出（该键吞掉） */
        if (anyKey) {
            KeyState[0] = KEY_RELEASE;
            KeyState[1] = KEY_RELEASE;
            switchPage(standbyReturn);
        }
        return;
    }
    if (transActive) {               /* 过渡期间按键只消费不响应 */
        KeyState[0] = KEY_RELEASE;
        KeyState[1] = KEY_RELEASE;
        return;
    }
    if (popKind != POP_NONE) {       /* 弹窗打开时按键归弹窗 */
        popupKeys();
        return;
    }
    if (KeyState[0] == KEY_CLICK) {          /* 上 */
        KeyState[0] = KEY_RELEASE;
        if (isListPage(page)) {
            uint8_t cnt = listCount(page);
            pageIndex[page] = (pageIndex[page] <= 0) ? (int8_t)cnt - 1 : pageIndex[page] - 1;
        }
    }
    if (KeyState[1] == KEY_CLICK) {          /* 下 */
        KeyState[1] = KEY_RELEASE;
        if (isListPage(page)) {
            uint8_t cnt = listCount(page);
            pageIndex[page] = (pageIndex[page] >= (int8_t)cnt - 1) ? 0 : pageIndex[page] + 1;
        }
    }
    if (KeyState[1] == KEY_LONG) { KeyState[1] = KEY_RELEASE; doOK(); }    /* 确定 */
    if (KeyState[0] == KEY_LONG) { KeyState[0] = KEY_RELEASE; doBack(); }  /* 返回 */
}

/* ---------- 待机推进：进入判定 + 方体匀速角（每 loop 调用） ---------- */
static void standbyTick(void)
{
    if (page == PG_STANDBY || (transActive && pendingPage == PG_STANDBY)) {
        /* 匀速慢转：36°/s（10 秒一圈）；进入/退出过渡期间也持续转，不跳变 */
        standbyAngle = BOOT_A0 + (float)((millis() - standbyStartMs) % 10000UL) * 0.036f;
        return;
    }
    if (transActive || popKind != POP_NONE) return;   /* 过渡中/弹窗开着不进待机 */
    if (standbySel >= 3) return;                      /* 设为 OFF：无待机状态 */
    if (millis() - lastActMs >= standbyMsTab[standbySel]) {
        standbyReturn = page;
        standbyStartMs = millis();
        standbyAngle = BOOT_A0;
        switchPage(PG_STANDBY);
    }
}

/* ---------- 采样 + 控制（需求图逻辑，叠加传感器开关） ---------- */
static void SampleAndControl(void)
{
    if (enPIR && digitalRead(pirPin) == HIGH) {
        lastMotionTime = millis();
        pirSeen = true;
    }
    pirReal = enPIR && pirSeen && ((millis() - lastMotionTime) < holdTime);
    lightVal = enLight ? analogRead(lightPin) : 0;

    if (enDHT) {
        temp = dht.readTemperature();
        hum  = dht.readHumidity();
        dhtOk = !(isnan(temp) || isnan(hum));
        if (!dhtOk) Serial.println(F("DHT传感器读取失败！"));
    } else dhtOk = false;

    if (runMode == NORMAL)            hasPeople = pirReal;
    else if (runMode == FORCE_PEOPLE) hasPeople = true;
    else                              hasPeople = false;

    outLight = hasPeople && enLight && (lightVal > lightThresh);
    outCool  = hasPeople && enDHT && dhtOk && (temp > tempHigh);
    outHeat  = hasPeople && enDHT && dhtOk && (temp < tempLow);
    outHum   = hasPeople && enDHT && dhtOk && (hum > humHigh);

    digitalWrite(ledLight,    outLight ? HIGH : LOW);
    digitalWrite(ledCool,     outCool  ? HIGH : LOW);
    digitalWrite(ledHeat,     outHeat  ? HIGH : LOW);
    digitalWrite(ledHumAlarm, outHum   ? HIGH : LOW);

    Serial.print(F("模式："));
    if (runMode == NORMAL)       Serial.print(F("正常检测"));
    if (runMode == FORCE_PEOPLE) Serial.print(F("强制有人"));
    if (runMode == FORCE_NOPEOPLE) Serial.print(F("强制无人"));
    Serial.print(F(" | 有人：")); Serial.print(hasPeople);
    Serial.print(F(" | 光照：")); Serial.print(enLight ? lightVal : -1);
    Serial.print(F(" | 温度：")); Serial.print(enDHT && dhtOk ? temp : NAN);
    Serial.print(F(" | 湿度：")); Serial.println(enDHT && dhtOk ? hum : NAN);
}

static void buzzerTick(unsigned long now)
{
    bool allowBuzzer = enPIR && enBuzzer && (runMode != FORCE_NOPEOPLE);
    bool pirPinHigh = (digitalRead(pirPin) == HIGH);
    if (allowBuzzer && pirPinHigh && !prevPirRaw) {   /* PIR 实时检测到人（低->高）立刻响 1 秒；FORCE-N 或关闭蜂鸣器时静音 */
        buzzerActive = true;
        buzzerStartMs = now;
        digitalWrite(buzzerPin, BUZZER_ON);
    }
    prevPirRaw = pirPinHigh;

    if (buzzerActive && (!allowBuzzer || (now - buzzerStartMs >= buzzerBeepMs))) {
        buzzerActive = false;
        digitalWrite(buzzerPin, BUZZER_OFF);
    }
}

void setup()
{
    Serial.begin(9600);
    dht.begin();
    pinMode(pirPin, INPUT);
    pinMode(ledLight, OUTPUT);
    pinMode(ledHeat, OUTPUT);
    pinMode(ledCool, OUTPUT);
    pinMode(ledHumAlarm, OUTPUT);
    pinMode(buzzerPin, OUTPUT);
    digitalWrite(buzzerPin, BUZZER_OFF);

    Key_Init();
    OLED_Init();
    BootAnim();                      /* 开机动画：方体旋转 195° + 字幕幕布，约 2 秒 */
    switchPage(PG_OVERVIEW);         /* 衔接动画：方体滑出、总览滑入（与页面切换一致） */
    ProgressBar_Init(&BarV, 1000, PROGMODE_VERT);
    SampleAndControl();
    prevPirRaw = enPIR && (digitalRead(pirPin) == HIGH);
    lastActMs = millis();            /* 待机计时从开机完成开始 */
}

void loop()
{
    static unsigned long lastTick = 0, lastFrame = 0, lastSample = 0;
    unsigned long now = millis();

    Key_Tick();
    HandleKeys();
    standbyTick();
    buzzerTick(now);

    if (now - lastTick >= 20) {              /* 运动节拍 20ms（原框架TIM2节拍） */
        lastTick = now;
        transTick();                         /* 层间过渡推进 */
        popupTick();                         /* 弹窗推进与 20ms 节拍同步，不受帧率拖慢 */
        if (isListPage(page) && !transActive) listTick();
    }
    uint16_t curFrameMs = (transActive || popupAnimating()) ? 20 : frameMs;
    if (now - lastFrame >= curFrameMs) {     /* 滑动动画期间满帧(50FPS)，静止时按设置帧率 */
        lastFrame = now;
        drawFrame();
    }
    if (!transActive && !popupAnimating() && (now - lastSample >= 500)) { /* 传感器采样 500ms（避开滑动瞬间防DHT卡顿） */
        lastSample = now;
        SampleAndControl();
    }
}
