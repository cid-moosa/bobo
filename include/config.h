#pragma once

#include <cstdint>

// ----------------------------------------------------------------------------
// Firmware Identity
// ----------------------------------------------------------------------------
#define SENTINEL_FW_NAME    "BOBO-S3"
#define SENTINEL_FW_VERSION "0.1.0"
#define SENTINEL_HW_TARGET  "ESP32-S3-WROOM-1 N16R8"

// ----------------------------------------------------------------------------
// Compile-Time Module Enable Guards
// ----------------------------------------------------------------------------
#ifndef ENABLE_MODULE_WIFI
#define ENABLE_MODULE_WIFI 1
#endif

#ifndef ENABLE_MODULE_PORTAL
#define ENABLE_MODULE_PORTAL 1
#endif

#ifndef ENABLE_MODULE_BLE
#define ENABLE_MODULE_BLE 1
#endif

#ifndef ENABLE_MODULE_NRF24
#define ENABLE_MODULE_NRF24 1
#endif

#ifndef ENABLE_MODULE_SUBGHZ
#define ENABLE_MODULE_SUBGHZ 1
#endif

#ifndef ENABLE_MODULE_IR
#define ENABLE_MODULE_IR 1
#endif

#ifndef ENABLE_MODULE_NFC
#define ENABLE_MODULE_NFC 1
#endif

#ifndef ENABLE_MODULE_USBHID
#define ENABLE_MODULE_USBHID 1
#endif

#ifndef ENABLE_MODULE_GPS
#define ENABLE_MODULE_GPS 1
#endif

#ifndef ENABLE_MODULE_WEBUI
#define ENABLE_MODULE_WEBUI 1
#endif

#ifndef ENABLE_MODULE_DISPLAY
#define ENABLE_MODULE_DISPLAY 1
#endif

// ----------------------------------------------------------------------------
// FreeRTOS Core Affinity, Timings & Storage Constants
// ----------------------------------------------------------------------------
namespace SentinelConfig {

constexpr uint8_t CORE_NET = 0;  // PRO_CPU: Wi-Fi, NimBLE, AsyncTCP, WebUI
constexpr uint8_t CORE_APP = 1;  // APP_CPU: Arduino loop, drivers, modules, UI

constexpr uint32_t LOOP_TASK_STACK_SIZE = 16384;
constexpr uint32_t NET_TASK_STACK_SIZE = 8192;
constexpr uint8_t NET_TASK_PRIORITY = 3;
constexpr uint32_t CLI_TASK_STACK_SIZE = 4096;
constexpr uint8_t CLI_TASK_PRIORITY = 2;

constexpr uint32_t BUS_MUTEX_TIMEOUT_MS = 1000;
constexpr uint32_t I2C0_DEFAULT_FREQ_HZ = 100000;
constexpr uint32_t I2C_STUCK_THRESHOLD_MS = 1500;
constexpr uint32_t I2C_POLL_INTERVAL_MS = 300;
constexpr uint32_t WEBUI_IDLE_OFF_MS = 60000;
constexpr uint16_t DEFAULT_SLEEP_TIMEOUT_SEC = 30;
constexpr uint16_t MAX_SLEEP_TIMEOUT_SEC = 3600;
constexpr uint8_t DEFAULT_DISPLAY_BRIGHTNESS = 255;
constexpr uint8_t MIN_DISPLAY_BRIGHTNESS = 10;
constexpr uint8_t SLEEP_DISPLAY_BRIGHTNESS = 12;
constexpr bool DEFAULT_RGB_LED_ENABLED = true;

constexpr uint32_t SERIAL_BAUD_RATE = 115200;

constexpr const char* CONFIG_FILE_PATH = "/config.json";
constexpr const char* CONFIG_NVS_NAMESPACE = "bobo_cfg";      // <= 15 chars
constexpr const char* CONFIG_FS_PARTITION = "spiffs";         // LittleFS label

}  // namespace SentinelConfig
