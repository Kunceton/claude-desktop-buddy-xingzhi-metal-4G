// hal_touch.cpp — CST816 触摸驱动
// 星智AI Metal 4G 硬件抽象层
//
// 使用 koendv/cst816t 库驱动 CST816 触摸芯片。
// I2C 接口：SDA=GPIO41, SCL=GPIO42
// 配置 mode_motion 模式获取硬件手势识别（单击/长按/滑动）。
//
// 触摸区域划分（240×240 屏幕，按 X 轴三等分）：
//   x ∈ [0,   79]  → TOUCH_LEFT   (等效 BtnA)
//   x ∈ [80,  159]  → TOUCH_CENTER (中间圆圈)
//   x ∈ [160, 239]  → TOUCH_RIGHT  (等效 BtnB)

#include "hal.h"
#include <Wire.h>
#include <cst816t.h>

// ============ 触摸芯片实例 ============
// cst816t 构造函数：cst816t(TwoWire &wire, int8_t rst, int8_t irq)
// 星智AI Metal 无独立 RST/IRQ 引脚连接，传 -1
static cst816t touch(Wire, -1, -1);

// ============ 状态标志 ============
bool touchAvailable = false;

// ============ 区域边界常量 ============
static const uint16_t ZONE_LEFT_MAX   = 79;
static const uint16_t ZONE_CENTER_MAX = 159;

// ============ 触摸接口实现 ============

bool hal_touch_init() {
    Serial.println("[HAL] Touch: initializing I2C (SDA=41, SCL=42)...");

    // 先初始化 I2C 总线（指定 SDA/SCL 引脚）
    Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL);

    Serial.println("[HAL] Touch: initializing CST816...");

    // begin() 返回 void，无法检测失败
    // 通过后续 available() 调用来判断芯片是否响应
    touch.begin(mode_motion);

    // 检查芯片 ID 来验证通信是否正常
    if (touch.chip_id == 0 || touch.chip_id == 0xFF) {
        Serial.println("[HAL] Touch: WARNING - chip_id invalid, touch may not work");
        Serial.println("[HAL] Touch: falling back to BOOT button only");
        touchAvailable = false;
        return false;
    }

    touchAvailable = true;
    Serial.printf("[HAL] Touch: CST816 initialized (chip_id=0x%02X, fw=%d)\n",
                  touch.chip_id, touch.firmware_version);
    return true;
}

bool hal_touch_available() {
    if (!touchAvailable) return false;
    return touch.available();
}

TouchEvent hal_touch_read() {
    TouchEvent evt;
    evt.zone = TOUCH_NONE;
    evt.isLongPress = false;
    evt.x = 0;
    evt.y = 0;

    if (!touchAvailable) return evt;

    // 读取触摸坐标（直接从成员变量获取）
    uint16_t x = touch.x;
    uint16_t y = touch.y;
    evt.x = x;
    evt.y = y;

    // X 轴三等分区域映射
    if (x <= ZONE_LEFT_MAX) {
        evt.zone = TOUCH_LEFT;
    } else if (x <= ZONE_CENTER_MAX) {
        evt.zone = TOUCH_CENTER;
    } else {
        evt.zone = TOUCH_RIGHT;
    }

    // CST816 硬件长按手势检测
    if (touch.gesture_id == GESTURE_LONG_PRESS) {
        evt.isLongPress = true;
    }

    Serial.printf("[HAL] Touch: x=%d y=%d zone=%d longPress=%d gesture=0x%02X\n",
                  x, y, evt.zone, evt.isLongPress, touch.gesture_id);

    return evt;
}
