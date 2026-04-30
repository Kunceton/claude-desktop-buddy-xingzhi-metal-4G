// hal.h - 星智AI Metal 4G 硬件抽象层
#pragma once
#include <stdint.h>
#include <stdbool.h>

// ============ GPIO 引脚定义 ============
// 屏幕 SPI
#define PIN_DISP_MOSI   10
#define PIN_DISP_SCK    9
#define PIN_DISP_DC     8
#define PIN_DISP_CS     14
#define PIN_DISP_RST    18
#define PIN_DISP_BL     13

// 触摸 I2C
#define PIN_TOUCH_SDA   41
#define PIN_TOUCH_SCL   42
#define TOUCH_I2C_ADDR  0x15

// 电源
#define PIN_USB_DET     1   // ADC1_CH0
#define PIN_BAT_ADC     7   // ADC1_CH6
#define PIN_PWR_CTRL    48  // 输出，高=保持供电
#define PIN_PWR_KEY     47  // 输入，电源键

// 按键
#define PIN_BOOT_BTN    0

// 屏幕参数
#define SCREEN_W        240
#define SCREEN_H        240

// ============ 显示接口 ============
bool     hal_display_init();
void     hal_display_push(uint16_t* buf, int x, int y, int w, int h);
void     hal_display_sleep();
void     hal_display_wakeup();

// ============ 背光接口 ============
void     hal_backlight_init();
void     hal_backlight_set(uint8_t level);  // 0-4, 0=关闭
uint8_t  hal_backlight_get();

// ============ 触摸接口 ============
bool     hal_touch_init();
bool     hal_touch_available();

// 触摸区域枚举
enum TouchZone {
    TOUCH_NONE = 0,
    TOUCH_LEFT,     // 左三角 → BtnA
    TOUCH_CENTER,   // 中间圆圈
    TOUCH_RIGHT     // 右三角 → BtnB
};

struct TouchEvent {
    TouchZone zone;
    bool      isLongPress;
    uint16_t  x, y;
};

TouchEvent hal_touch_read();

// ============ 按键接口 ============
void     hal_button_init();

enum ButtonEvent {
    BTN_NONE = 0,
    BTN_A_PRESS,      // 左三角短按 / BOOT 短按
    BTN_B_PRESS,      // 右三角短按
    BTN_A_LONG,       // 中间圆圈长按 / BOOT 长按
    BTN_CENTER_TAP,   // 中间圆圈短按（切屏）
    BTN_PWR_SHORT,    // 电源键短按（亮屏/息屏）
    BTN_PWR_LONG,     // 电源键长按（关机）
    BTN_DIZZY_TRIGGER // 快速三连击中间圆圈（替代摇一摇）
};

ButtonEvent hal_button_poll();

// ============ 电源接口 ============
bool     hal_power_init();
void     hal_power_off();           // GPIO48 拉低关机
uint8_t  hal_power_battery_pct();   // 0-100
bool     hal_power_is_charging();   // GPIO1 USB 检测
float    hal_power_battery_voltage();
void     hal_power_enter_light_sleep(uint32_t ms);

// ============ 统一初始化 ============
bool     hal_init();
