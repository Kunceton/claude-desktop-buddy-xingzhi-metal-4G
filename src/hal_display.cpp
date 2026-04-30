// hal_display.cpp — TFT_eSPI ST7789 显示驱动
// 星智AI Metal 4G 硬件抽象层
//
// TFT_eSPI 引脚配置通过 platformio.ini build_flags 完成，
// 无需 User_Setup.h 文件。

#include "hal.h"
#include <TFT_eSPI.h>

// ============ 全局 TFT 实例 ============
// 暴露给 UI 渲染代码，以便 TFT_eSprite 可以绑定到此实例
TFT_eSPI tft = TFT_eSPI(SCREEN_W, SCREEN_H);

// 显示初始化状态标志
static bool displayReady = false;

// ============ 显示接口实现 ============

bool hal_display_init() {
    Serial.println("[HAL] Display: initializing ST7789...");

    tft.init();

    // 设置旋转方向（0=正常, 1=90°, 2=180°, 3=270°）
    // 240×240 方形屏幕，旋转 0 即可
    tft.setRotation(0);

    // 清屏为黑色
    tft.fillScreen(TFT_BLACK);

    // 验证 SPI 通信是否正常
    // TFT_eSPI 没有直接的错误返回，通过读取显示 ID 来验证
    uint32_t id = tft.readcommand8(0x04);  // Read Display ID
    if (id == 0x00) {
        // 可能是通信失败，但某些 ST7789 变体确实返回 0
        // 输出警告但不阻止初始化
        Serial.println("[HAL] Display: WARNING - readID returned 0x00, SPI may have issues");
    }

    displayReady = true;
    Serial.printf("[HAL] Display: ST7789 initialized (%dx%d)\n", SCREEN_W, SCREEN_H);
    return true;
}

void hal_display_push(uint16_t* buf, int x, int y, int w, int h) {
    if (!displayReady || buf == nullptr) return;
    if (w <= 0 || h <= 0) return;

    // 边界检查
    if (x < 0 || y < 0 || x + w > SCREEN_W || y + h > SCREEN_H) {
        Serial.println("[HAL] Display: push out of bounds, clipping");
        // 简单裁剪：跳过越界的推送
        if (x < 0) { buf += (-x); w += x; x = 0; }
        if (y < 0) { buf += (-y) * w; h += y; y = 0; }
        if (x + w > SCREEN_W) w = SCREEN_W - x;
        if (y + h > SCREEN_H) h = SCREEN_H - y;
        if (w <= 0 || h <= 0) return;
    }

    // 使用 pushImage 将 RGB565 缓冲区推送到屏幕指定区域
    tft.pushImage(x, y, w, h, buf);
}

void hal_display_sleep() {
    if (!displayReady) return;

    Serial.println("[HAL] Display: entering sleep (SLPIN)");
    // 发送 ST7789 SLPIN 命令 (0x10)
    tft.writecommand(0x10);  // SLPIN
    delay(120);  // ST7789 要求 SLPIN 后等待 120ms
}

void hal_display_wakeup() {
    if (!displayReady) return;

    Serial.println("[HAL] Display: waking up (SLPOUT)");
    // 发送 ST7789 SLPOUT 命令 (0x11)
    tft.writecommand(0x11);  // SLPOUT
    delay(120);  // ST7789 要求 SLPOUT 后等待 120ms
}
