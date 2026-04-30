// hal_button.cpp — 按键事件合并
// 星智AI Metal 4G 硬件抽象层
//
// 合并三种输入源为统一的 ButtonEvent：
//   1. CST816 触摸事件（通过 hal_touch_read()）
//   2. BOOT 按键（GPIO0，内部上拉，按下=LOW）
//   3. 电源键（GPIO47，内部上拉，按下=LOW）
//
// 优先级（高→低）：电源键 > 触摸 > BOOT 按键
//
// BOOT 按键：
//   短按 → BTN_A_PRESS
//   长按 (>1s) → BTN_A_LONG
//
// 电源键：
//   短按 (<3s) → BTN_PWR_SHORT
//   长按 (≥3s) → BTN_PWR_LONG
//
// 触摸区域映射：
//   TOUCH_LEFT  短按 → BTN_A_PRESS
//   TOUCH_RIGHT 短按 → BTN_B_PRESS
//   TOUCH_CENTER 短按 → BTN_CENTER_TAP
//   TOUCH_CENTER 长按 → BTN_A_LONG (菜单)
//
// 三连击检测：
//   500ms 内中间区域 3 次单击 → BTN_DIZZY_TRIGGER
//
// 当触摸初始化失败（touchAvailable == false）时，回退到仅 BOOT 按键输入。

#include "hal.h"
#include <Arduino.h>

// ============ 外部依赖 ============
// 由 hal_touch.cpp 暴露，指示触摸芯片是否可用
extern bool touchAvailable;

// ============ 时间常量 ============
static const uint32_t BOOT_LONG_PRESS_MS   = 1000;  // BOOT 长按阈值
static const uint32_t PWR_LONG_PRESS_MS    = 3000;  // 电源键长按阈值
static const uint32_t TRIPLE_TAP_WINDOW_MS = 500;   // 三连击时间窗口

// ============ BOOT 按键状态 ============
static bool     bootLastState     = HIGH;   // 上一次读取的电平（上拉，未按=HIGH）
static bool     bootPressed       = false;  // 当前是否处于按下状态
static uint32_t bootPressTime     = 0;      // 按下时刻 (millis)
static bool     bootLongFired     = false;  // 长按事件是否已触发（避免重复）

// ============ 电源键状态 ============
static bool     pwrLastState      = HIGH;   // 上一次读取的电平（上拉，未按=HIGH）
static bool     pwrPressed        = false;  // 当前是否处于按下状态
static uint32_t pwrPressTime      = 0;      // 按下时刻 (millis)
static bool     pwrLongFired      = false;  // 长按事件是否已触发

// ============ 三连击检测状态 ============
static uint32_t centerTapTimes[3] = {0, 0, 0};  // 最近 3 次中间区域短按时间戳
static uint8_t  centerTapIndex    = 0;           // 环形索引

// ============ 初始化 ============

void hal_button_init() {
    // 配置 BOOT 按键 GPIO0 为输入，内部上拉
    pinMode(PIN_BOOT_BTN, INPUT_PULLUP);

    // 配置电源键 GPIO47 为输入，内部上拉
    // 电源键按下时为 LOW（active LOW）
    pinMode(PIN_PWR_KEY, INPUT_PULLUP);

    // 重置状态
    bootLastState  = digitalRead(PIN_BOOT_BTN);
    bootPressed    = false;
    bootLongFired  = false;

    pwrLastState   = digitalRead(PIN_PWR_KEY);
    pwrPressed     = false;
    pwrLongFired   = false;

    centerTapIndex = 0;
    for (int i = 0; i < 3; i++) centerTapTimes[i] = 0;

    Serial.println("[HAL] Button: initialized (BOOT=GPIO0, PWR=GPIO47)");
    Serial.printf("[HAL] Button: touch %s\n",
                  touchAvailable ? "available" : "unavailable (BOOT only)");
}

// ============ 内部：电源键轮询 ============
// 返回 BTN_PWR_SHORT / BTN_PWR_LONG / BTN_NONE

static ButtonEvent pollPowerKey() {
    bool currentState = digitalRead(PIN_PWR_KEY);
    uint32_t now = millis();
    ButtonEvent evt = BTN_NONE;

    if (currentState == LOW && pwrLastState == HIGH) {
        // 下降沿：按下
        pwrPressed   = true;
        pwrPressTime = now;
        pwrLongFired = false;
    } else if (pwrPressed && currentState == LOW) {
        // 持续按住：检查长按
        if (!pwrLongFired && (now - pwrPressTime) >= PWR_LONG_PRESS_MS) {
            pwrLongFired = true;
            evt = BTN_PWR_LONG;
            Serial.println("[HAL] Button: PWR long press (>=3s)");
        }
    } else if (currentState == HIGH && pwrLastState == LOW) {
        // 上升沿：释放
        if (pwrPressed && !pwrLongFired) {
            evt = BTN_PWR_SHORT;
            Serial.println("[HAL] Button: PWR short press");
        }
        pwrPressed = false;
    }

    pwrLastState = currentState;
    return evt;
}

// ============ 内部：BOOT 按键轮询 ============
// 返回 BTN_A_PRESS / BTN_A_LONG / BTN_NONE

static ButtonEvent pollBootButton() {
    bool currentState = digitalRead(PIN_BOOT_BTN);
    uint32_t now = millis();
    ButtonEvent evt = BTN_NONE;

    if (currentState == LOW && bootLastState == HIGH) {
        // 下降沿：按下
        bootPressed   = true;
        bootPressTime = now;
        bootLongFired = false;
    } else if (bootPressed && currentState == LOW) {
        // 持续按住：检查长按
        if (!bootLongFired && (now - bootPressTime) >= BOOT_LONG_PRESS_MS) {
            bootLongFired = true;
            evt = BTN_A_LONG;
            Serial.println("[HAL] Button: BOOT long press (>1s)");
        }
    } else if (currentState == HIGH && bootLastState == LOW) {
        // 上升沿：释放
        if (bootPressed && !bootLongFired) {
            evt = BTN_A_PRESS;
            Serial.println("[HAL] Button: BOOT short press");
        }
        bootPressed = false;
    }

    bootLastState = currentState;
    return evt;
}

// ============ 内部：三连击检测 ============
// 记录中间区域短按时间戳，检查最近 3 次是否在 500ms 窗口内
// 返回 true 如果触发三连击

static bool checkTripleTap(uint32_t now) {
    centerTapTimes[centerTapIndex] = now;
    centerTapIndex = (centerTapIndex + 1) % 3;

    // 检查最近 3 次点击是否都有效（非零）且在窗口内
    // 找到最早和最晚的时间戳
    uint32_t oldest = centerTapTimes[0];
    uint32_t newest = centerTapTimes[0];
    for (int i = 1; i < 3; i++) {
        if (centerTapTimes[i] == 0) return false;  // 还没有 3 次点击
        if (centerTapTimes[i] < oldest) oldest = centerTapTimes[i];
        if (centerTapTimes[i] > newest) newest = centerTapTimes[i];
    }

    if ((newest - oldest) <= TRIPLE_TAP_WINDOW_MS) {
        // 触发三连击，重置计数器
        for (int i = 0; i < 3; i++) centerTapTimes[i] = 0;
        centerTapIndex = 0;
        Serial.println("[HAL] Button: triple tap detected → DIZZY");
        return true;
    }

    return false;
}

// ============ 内部：触摸事件转换 ============
// 将 TouchEvent 转换为 ButtonEvent，包含三连击检测

static ButtonEvent pollTouch() {
    if (!touchAvailable) return BTN_NONE;
    if (!hal_touch_available()) return BTN_NONE;

    TouchEvent te = hal_touch_read();
    if (te.zone == TOUCH_NONE) return BTN_NONE;

    uint32_t now = millis();

    switch (te.zone) {
        case TOUCH_LEFT:
            // 左三角：短按 → BTN_A_PRESS（长按也视为 BTN_A_PRESS，左区无长按特殊行为）
            return BTN_A_PRESS;

        case TOUCH_RIGHT:
            // 右三角：短按 → BTN_B_PRESS
            return BTN_B_PRESS;

        case TOUCH_CENTER:
            if (te.isLongPress) {
                // 中间长按 → BTN_A_LONG（菜单）
                Serial.println("[HAL] Button: center long press → menu");
                return BTN_A_LONG;
            }
            // 中间短按：先检查三连击
            if (checkTripleTap(now)) {
                return BTN_DIZZY_TRIGGER;
            }
            return BTN_CENTER_TAP;

        default:
            return BTN_NONE;
    }
}

// ============ 公共接口：轮询所有输入源 ============

ButtonEvent hal_button_poll() {
    // 优先级：电源键 > 触摸 > BOOT 按键
    // 电源键事件优先级最高（关机/亮屏操作不应被其他事件覆盖）

    ButtonEvent evt;

    // 1. 电源键（最高优先级）
    evt = pollPowerKey();
    if (evt != BTN_NONE) return evt;

    // 2. 触摸事件
    evt = pollTouch();
    if (evt != BTN_NONE) return evt;

    // 3. BOOT 按键（最低优先级，备用输入）
    evt = pollBootButton();
    if (evt != BTN_NONE) return evt;

    return BTN_NONE;
}
