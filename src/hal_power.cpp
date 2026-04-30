// hal_power.cpp — GPIO 电源管理
// 星智AI Metal 4G 硬件抽象层
//
// 电源管理功能：
//   - GPIO48 自锁开机：启动后拉高维持 MOSFET 导通
//   - GPIO48 拉低关机：切断 MOSFET，设备断电
//   - GPIO7 (ADC1_CH6) 电池电压读取：分段线性插值 → 0-100%
//   - GPIO1 (ADC1_CH0) USB 充电检测：ADC 值在 1500-4000 范围内 → 充电中
//   - 滑动平均滤波（窗口 8）消除 ADC 噪声
//   - 每 30 秒自动采样电池电压（millis() 跟踪）
//   - ESP32-S3 light sleep 模式支持
//
// ADC 说明（ESP32-S3）：
//   - analogRead() 返回 0-4095（12-bit）
//   - 11dB 衰减，量程 0-3.3V
//   - 电池经分压电阻后接 ADC，以下 ADC 值已包含分压比：
//     1970→0%, 2062→20%, 2154→40%, 2246→60%, 2338→80%, 2430→100%
//   - USB 检测（GPIO1）：ADC 值 1500-4000 表示 USB 已插入

#include "hal.h"
#include <Arduino.h>
#include <esp_sleep.h>

// ============ ADC 电量查找表 ============
// ADC 原始值直接映射到百分比（已包含分压比）
// 从 xiaozhi 板级配置提取，与设计文档电压表对应

struct AdcPctEntry {
    uint16_t adc;   // analogRead() 原始值
    uint8_t  pct;   // 对应百分比
};

static const AdcPctEntry batteryTable[] = {
    {2430, 100},
    {2384,  90},
    {2338,  80},
    {2292,  70},
    {2246,  60},
    {2200,  50},
    {2154,  40},
    {2108,  30},
    {2062,  20},
    {2016,  10},
    {1993,   5},
    {1970,   0},
};

static const int BATTERY_TABLE_SIZE = sizeof(batteryTable) / sizeof(batteryTable[0]);

// ============ USB 检测阈值 ============
// GPIO1 ADC 值在此范围内表示 USB 已插入（充电中）
static const uint16_t USB_ADC_LOW  = 1500;
static const uint16_t USB_ADC_HIGH = 4000;

// ============ 滑动平均滤波 ============
static const int FILTER_WINDOW = 8;
static uint16_t adcBuffer[FILTER_WINDOW];
static int      adcBufferIndex = 0;
static int      adcBufferCount = 0;  // 已填充的样本数（启动阶段 < FILTER_WINDOW）

// ============ 自动采样 ============
static const uint32_t SAMPLE_INTERVAL_MS = 30000;  // 30 秒
static uint32_t lastSampleMs = 0;

// ============ 缓存值 ============
static uint16_t filteredAdcValue = 0;  // 滤波后的 ADC 值
static uint8_t  cachedBatteryPct = 50; // 缓存的电量百分比（默认 50%）

// ============ 内部：ADC 读取并更新滑动平均 ============

static uint16_t readBatteryAdcFiltered() {
    uint16_t raw = analogRead(PIN_BAT_ADC);

    // 异常值检测：忽略明显超出范围的读数
    // 有效 ADC 范围大约 1800-2600（对应电池电压范围）
    // 全 0 或全 4095 通常表示 ADC 故障
    if (raw == 0 || raw == 4095) {
        Serial.printf("[HAL] Power: ADC anomaly (raw=%u), skipping\n", raw);
        // 返回上一次的滤波值，不更新缓冲区
        return filteredAdcValue;
    }

    // 写入环形缓冲区
    adcBuffer[adcBufferIndex] = raw;
    adcBufferIndex = (adcBufferIndex + 1) % FILTER_WINDOW;
    if (adcBufferCount < FILTER_WINDOW) {
        adcBufferCount++;
    }

    // 计算滑动平均
    uint32_t sum = 0;
    for (int i = 0; i < adcBufferCount; i++) {
        sum += adcBuffer[i];
    }
    filteredAdcValue = (uint16_t)(sum / adcBufferCount);

    return filteredAdcValue;
}

// ============ 内部：ADC 值 → 百分比（分段线性插值） ============

static uint8_t adcToPct(uint16_t adcVal) {
    // 超出上限
    if (adcVal >= batteryTable[0].adc) {
        return 100;
    }
    // 低于下限
    if (adcVal <= batteryTable[BATTERY_TABLE_SIZE - 1].adc) {
        return 0;
    }

    // 查找表从高到低排列，找到 adcVal 所在的区间
    for (int i = 0; i < BATTERY_TABLE_SIZE - 1; i++) {
        uint16_t adcHigh = batteryTable[i].adc;
        uint16_t adcLow  = batteryTable[i + 1].adc;

        if (adcVal <= adcHigh && adcVal >= adcLow) {
            // 线性插值
            uint8_t pctHigh = batteryTable[i].pct;
            uint8_t pctLow  = batteryTable[i + 1].pct;

            // pct = pctLow + (adcVal - adcLow) * (pctHigh - pctLow) / (adcHigh - adcLow)
            float ratio = (float)(adcVal - adcLow) / (float)(adcHigh - adcLow);
            uint8_t pct = pctLow + (uint8_t)(ratio * (pctHigh - pctLow));
            return pct;
        }
    }

    // 不应到达这里
    return 50;
}

// ============ 内部：执行一次采样并更新缓存 ============

static void sampleBattery() {
    uint16_t adcVal = readBatteryAdcFiltered();
    cachedBatteryPct = adcToPct(adcVal);
}

// ============ 公共接口 ============

bool hal_power_init() {
    // 1. GPIO48 输出高电平 — 自锁供电
    pinMode(PIN_PWR_CTRL, OUTPUT);
    digitalWrite(PIN_PWR_CTRL, HIGH);
    Serial.println("[HAL] Power: GPIO48 HIGH (self-latch ON)");

    // 2. GPIO47 输入上拉 — 电源键
    // 注意：hal_button.cpp 也会配置 GPIO47，这里确保初始状态正确
    pinMode(PIN_PWR_KEY, INPUT_PULLUP);

    // 3. 配置 ADC
    // ESP32-S3 Arduino 框架下 analogRead() 默认 12-bit，11dB 衰减
    // 显式设置以确保一致性
    analogSetAttenuation(ADC_11db);
    analogReadResolution(12);

    // 配置 ADC 引脚
    pinMode(PIN_BAT_ADC, INPUT);
    pinMode(PIN_USB_DET, INPUT);

    // 4. 初始化滤波缓冲区
    adcBufferIndex = 0;
    adcBufferCount = 0;
    filteredAdcValue = 0;
    for (int i = 0; i < FILTER_WINDOW; i++) {
        adcBuffer[i] = 0;
    }

    // 5. 首次采样：填充滤波缓冲区
    // 连续读取 FILTER_WINDOW 次以快速建立基线
    for (int i = 0; i < FILTER_WINDOW; i++) {
        uint16_t raw = analogRead(PIN_BAT_ADC);
        if (raw > 0 && raw < 4095) {
            adcBuffer[adcBufferIndex] = raw;
            adcBufferIndex = (adcBufferIndex + 1) % FILTER_WINDOW;
            adcBufferCount++;
        }
        delay(5);  // 短暂延迟让 ADC 稳定
    }

    // 计算初始滤波值
    if (adcBufferCount > 0) {
        uint32_t sum = 0;
        for (int i = 0; i < adcBufferCount; i++) {
            sum += adcBuffer[i];
        }
        filteredAdcValue = (uint16_t)(sum / adcBufferCount);
        cachedBatteryPct = adcToPct(filteredAdcValue);
    } else {
        // ADC 全部异常，使用默认值
        filteredAdcValue = 2200;  // 约 50%
        cachedBatteryPct = 50;
        Serial.println("[HAL] Power: WARNING - ADC init failed, using default 50%");
    }

    lastSampleMs = millis();

    Serial.printf("[HAL] Power: init complete (ADC=%u, battery=%u%%)\n",
                  filteredAdcValue, cachedBatteryPct);
    return true;
}

void hal_power_off() {
    Serial.println("[HAL] Power: shutting down (GPIO48 LOW)");
    Serial.flush();  // 确保日志输出完成
    delay(100);

    // 拉低 GPIO48，切断 MOSFET，设备断电
    digitalWrite(PIN_PWR_CTRL, LOW);

    // 如果硬件没有立即断电，进入死循环等待
    while (true) {
        delay(1000);
    }
}

uint8_t hal_power_battery_pct() {
    // 检查是否需要自动采样
    uint32_t now = millis();
    if ((now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
        sampleBattery();
        lastSampleMs = now;
    }

    return cachedBatteryPct;
}

float hal_power_battery_voltage() {
    // 检查是否需要自动采样
    uint32_t now = millis();
    if ((now - lastSampleMs) >= SAMPLE_INTERVAL_MS) {
        sampleBattery();
        lastSampleMs = now;
    }

    // 从 ADC 值反推电压
    // ADC 查找表的线性关系：
    //   ADC 1970 ≈ 3.00V, ADC 2430 ≈ 4.20V
    //   voltage = 3.00 + (adcVal - 1970) * (4.20 - 3.00) / (2430 - 1970)
    //           = 3.00 + (adcVal - 1970) * 1.20 / 460
    //           = 3.00 + (adcVal - 1970) * 0.002609
    if (filteredAdcValue <= 1970) return 3.0f;
    if (filteredAdcValue >= 2430) return 4.2f;

    float voltage = 3.0f + (float)(filteredAdcValue - 1970) * 1.2f / 460.0f;
    return voltage;
}

bool hal_power_is_charging() {
    // 读取 GPIO1 (USB 检测) ADC 值
    uint16_t usbAdc = analogRead(PIN_USB_DET);

    // ADC 值在 1500-4000 范围内表示 USB 已插入
    return (usbAdc >= USB_ADC_LOW && usbAdc <= USB_ADC_HIGH);
}

void hal_power_enter_light_sleep(uint32_t ms) {
    Serial.printf("[HAL] Power: entering light sleep for %lu ms\n", (unsigned long)ms);
    Serial.flush();

    // 配置定时器唤醒源
    esp_sleep_enable_timer_wakeup((uint64_t)ms * 1000ULL);  // 微秒

    // 配置 GPIO 唤醒源：触摸或按键可唤醒
    // GPIO0 (BOOT) 和 GPIO47 (电源键) 低电平唤醒
    esp_sleep_enable_gpio_wakeup();
    // 注意：ESP32-S3 light sleep 下 GPIO 唤醒需要 RTC 域的 GPIO
    // GPIO0 和 GPIO47 支持 light sleep 唤醒

    // 进入 light sleep
    esp_light_sleep_start();

    // 唤醒后继续执行
    Serial.println("[HAL] Power: woke up from light sleep");
}
