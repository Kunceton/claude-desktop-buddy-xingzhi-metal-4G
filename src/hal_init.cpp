// hal_init.cpp — 统一初始化入口
// 星智AI Metal 4G 硬件抽象层
//
// 按依赖顺序初始化所有 HAL 模块：
//   1. 电源管理（GPIO48 自锁必须最先执行）
//   2. 显示驱动（SPI + ST7789）
//   3. 背光控制（PWM）
//   4. 触摸驱动（I2C + CST816）
//   5. 按键事件合并（依赖触摸状态）

#include "hal.h"
#include <Arduino.h>

bool hal_init() {
    Serial.println("[HAL] ========== hal_init() ==========");

    // 1. 电源管理 — 必须最先初始化，GPIO48 自锁保持供电
    if (!hal_power_init()) {
        Serial.println("[HAL] CRITICAL: power init failed!");
        // 电源初始化失败是致命错误，但仍尝试继续
    }

    // 2. 显示驱动 — SPI + ST7789
    if (!hal_display_init()) {
        Serial.println("[HAL] ERROR: display init failed, entering safe mode");
        // 安全模式：背光关闭，BLE 继续运行
        return false;
    }

    // 3. 背光控制 — PWM on GPIO13
    hal_backlight_init();
    hal_backlight_set(2);  // 默认亮度级别 2（50%）

    // 4. 触摸驱动 — I2C + CST816
    // 失败不阻止启动，hal_button 会回退到仅 BOOT 按键
    hal_touch_init();

    // 5. 按键事件合并 — 依赖触摸初始化结果
    hal_button_init();

    Serial.println("[HAL] ========== hal_init() complete ==========");
    return true;
}
