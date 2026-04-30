# Claude Desktop Buddy — XingZhi AI Metal 4G Port

A port of [Anthropic's Claude Desktop Buddy](https://github.com/anthropics/claude-desktop-buddy) firmware to the **Nologo XingZhi AI Metal 4G** (ESP32-S3) development board.

This turns the XingZhi Metal into a physical BLE companion for Claude Code Desktop — displaying session status, ASCII pet animations, and allowing you to approve/deny tool execution requests directly from the device.

![ESP32-S3](https://img.shields.io/badge/ESP32--S3-supported-blue)
![PlatformIO](https://img.shields.io/badge/PlatformIO-build-orange)
![License](https://img.shields.io/badge/license-MIT-green)

## Photos

### Buddy Firmware Running
<p align="center">
  <img src="docs/images/buddy-running.jpg" width="500">
</p>

### Hardware: XingZhi AI Metal 4G
<p align="center">
  <img src="docs/images/xingzhi-metal-front.jpg" width="220">&nbsp;&nbsp;&nbsp;
  <img src="docs/images/xingzhi-metal-back.jpg" width="220">
</p>

## Features

- ✅ BLE connection to Claude Code Desktop (NimBLE Nordic UART Service)
- ✅ 240×240 ST7789 TFT display with dashboard UI
- ✅ 18 ASCII pet species with animations
- ✅ GIF character support (upload via Hardware Buddy page)
- ✅ Touch-based approve/deny for permission requests
- ✅ Battery monitoring and USB charge detection
- ✅ Power self-latch (GPIO48) with auto-shutdown
- ✅ 5-level PWM backlight control

## Hardware

| Component | Spec |
|-----------|------|
| MCU | ESP32-S3, 16MB Flash, 8MB PSRAM |
| Display | 1.54" 240×240 ST7789 TFT (SPI) |
| Touch | CST816 (I2C 0x15) |
| Power | LiPo battery, GPIO48 self-latch |
| Connectivity | BLE 5.0 (WiFi/4G unused) |

**Where to buy**: Search "星智AI Metal 4G" or "Nologo XingZhi Metal" on Taobao/AliExpress.

## Quick Start

### Prerequisites

- [PlatformIO](https://platformio.org/) (VS Code extension or CLI)
- USB-C cable
- XingZhi AI Metal 4G board

### Build & Flash

```bash
# Clone the repo
git clone https://github.com/Kunceton/claude-desktop-buddy-xingzhi-metal-4G.git
cd claude-desktop-buddy-xingzhi-metal-4G

# First build — downloads all dependencies
pio run

# Copy TFT_eSPI display config (IMPORTANT!)
cp User_Setup.h.template .pio/libdeps/xingzhi-metal-4g/TFT_eSPI/User_Setup.h

# Rebuild with correct display config
pio run

# Flash (hold BOOT button if needed)
pio run -t upload
```

> ⚠️ If you get SHA-256 verification errors, erase flash first: `pio run -t erase`

### Connect to Claude Desktop

1. Open Claude Desktop → Help → Troubleshooting → Enable Developer Mode
2. Developer → Open Hardware Buddy…
3. Click "Connect" and select the device (named `Claude-XXXX`)
4. macOS: approve Bluetooth permission when prompted

## How It Works

The device communicates with Claude Desktop over BLE using Nordic UART Service (NUS) — a virtual serial port over Bluetooth, exchanging newline-delimited JSON messages.

**Claude Desktop → Device:**
- Session state, permission approval requests, transcript, token stats, time sync

**Device → Claude Desktop:**
- Approve/deny responses, device status

### Touch Zones

| Zone | Action |
|------|--------|
| Left third | Approve |
| Right third | Deny |
| Center | Menu / cycle pages |

### Pet States

| State | Trigger |
|-------|---------|
| idle | No active task |
| busy | Claude Code executing |
| attention | Permission request pending |
| heart | Approved within 5 seconds |
| celebrate | Task completed |
| sleep | Screen timeout |

## Project Structure

```
├── platformio.ini          # Build configuration
├── no_ota.csv              # Partition table (4MB app + 3.93MB LittleFS)
├── User_Setup.h.template   # TFT_eSPI display config (copy after first build)
├── characters/bufo/        # Example GIF character pack
└── src/
    ├── hal.h               # Hardware Abstraction Layer interface
    ├── hal_display.cpp     # ST7789 SPI display driver
    ├── hal_backlight.cpp   # PWM backlight (5 levels)
    ├── hal_touch.cpp       # CST816 touch driver (3-zone mapping)
    ├── hal_button.cpp      # Button event merging (touch + BOOT + power)
    ├── hal_power.cpp       # Power management (self-latch, battery ADC)
    ├── main.cpp            # Main loop + UI rendering
    ├── ble_bridge.cpp/h    # BLE NUS communication
    ├── buddy.cpp/h         # ASCII pet rendering
    ├── character.cpp/h     # GIF character rendering
    ├── data.h              # JSON protocol parsing
    ├── stats.h             # NVS persistent statistics
    ├── xfer.h              # GIF file transfer
    └── buddies/            # 18 ASCII pet species
```

## Key Design Decisions

| Decision | Reason |
|----------|--------|
| TFT_eSPI (not M5Unified) | Best ESP32-S3 + ST7789 ecosystem support |
| HSPI port (SPI3) | FSPI conflicts with Flash SPI, causes crash |
| No DMA | DMA causes StoreProhibited on ESP32-S3 |
| SPI @ 27MHz | 40MHz unstable on some S3 boards |
| NimBLE (not Bluedroid) | Lower memory, better power efficiency |
| No light sleep | Breaks BLE connection; using delay() instead |
| User_Setup.h config | build_flags unreliable on ESP32-S3 |

## Upstream References

- [anthropics/claude-desktop-buddy](https://github.com/anthropics/claude-desktop-buddy) — Original firmware (M5StickC Plus)
- [ApexLGF/claude-desktop-buddy-StickS3](https://github.com/ApexLGF/claude-desktop-buddy-StickS3) — ESP32-S3 port (M5Stack StickS3) that this project is based on

## Known Limitations

- Requires Claude Pro/Max/Team/Enterprise for Code tab approval features (free tier only has Chat)
- Light sleep disabled to maintain BLE connection (higher idle power consumption)
- No audio support (Buddy protocol has no audio channel)
- WiFi and 4G modules are unused

## License

MIT License — see [LICENSE](LICENSE)

## Contributing

Issues and PRs welcome! If you're porting to another ESP32-S3 board, the HAL layer (`src/hal_*.cpp`) is where you'll make most changes.
