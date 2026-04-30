// hal_backlight.cpp — PWM 背光控制
// 星智AI Metal 4G 硬件抽象层
//
// 使用 ESP32-S3 LEDC 外设驱动 GPIO13 (PIN_DISP_BL) 的 PWM 背光。
// 支持 5 级亮度：0=关闭, 1=25%, 2=50%, 3=75%, 4=100%
// PWM 频率 5000Hz，8-bit 分辨率 (0-255)
// 背光非反转 (DISPLAY_BACKLIGHT_OUTPUT_INVERT = false)

#include "hal.h"
#include <Arduino.h>

// ============ 配置常量 ============
static const uint32_t BL_PWM_FREQ       = 5000;   // 5kHz PWM 频率
static const uint8_t  BL_PWM_RESOLUTION = 8;       // 8-bit (0-255)

// 5 级亮度对应的 PWM 占空比值
// 非反转：0=全灭, 255=全亮
static const uint8_t BL_DUTY_TABLE[5] = {
    0,    // level 0: 关闭
    64,   // level 1: 25%  (255 * 0.25 ≈ 64)
    128,  // level 2: 50%  (255 * 0.50 = 128)
    191,  // level 3: 75%  (255 * 0.75 ≈ 191)
    255   // level 4: 100%
};

// ============ 状态变量 ============
static uint8_t currentLevel = 0;  // 当前亮度级别 (0-4)

// ============ 背光接口实现 ============

void hal_backlight_init() {
    Serial.println("[HAL] Backlight: initializing PWM on GPIO13...");

    // ESP32-S3 Arduino 3.x API: ledcAttach(pin, freq, resolution)
    // 自动分配 LEDC 通道
    ledcAttach(PIN_DISP_BL, BL_PWM_FREQ, BL_PWM_RESOLUTION);

    // 初始化为关闭状态
    currentLevel = 0;
    ledcWrite(PIN_DISP_BL, BL_DUTY_TABLE[0]);

    Serial.println("[HAL] Backlight: PWM initialized (5kHz, 8-bit)");
}

void hal_backlight_set(uint8_t level) {
    // 限制到有效范围
    if (level > 4) level = 4;

    currentLevel = level;
    ledcWrite(PIN_DISP_BL, BL_DUTY_TABLE[level]);

    Serial.printf("[HAL] Backlight: set level %d (duty=%d/255)\n",
                  level, BL_DUTY_TABLE[level]);
}

uint8_t hal_backlight_get() {
    return currentLevel;
}
