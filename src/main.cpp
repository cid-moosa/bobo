#include <Arduino.h>
#include <Esp.h>
#include <cstdio>
#include <cstring>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "boot_diagnostics.h"
#include "bus_manager.h"
#include "config.h"
#include "config_manager.h"
#include "module_interface.h"
#include "module_registry.h"
#include "pin_guardrails.h"
#include "psram_allocator.h"

#include "drivers/cc1101_driver.h"
#include "drivers/display_driver.h"
#include "drivers/gps_driver.h"
#include "drivers/input_driver.h"
#include "drivers/ir_driver.h"
#include "drivers/led_driver.h"
#include "drivers/pn532_driver.h"
#include "drivers/rf24_driver.h"
#include "drivers/storage_driver.h"
#include "drivers/usb_hid_driver.h"

#include "modules/ble_module.h"
#include "modules/gps_module.h"
#include "modules/ir_module.h"
#include "modules/nfc_module.h"
#include "modules/nrf24_module.h"
#include "modules/portal_module.h"
#include "modules/subghz_module.h"
#include "modules/usb_hid_module.h"
#include "modules/wifi_module.h"

#include "ui/display_menu.h"
#include "ui/mascot_animator.h"
#include "ui/serial_cli.h"
#include "ui/web_ui_lifecycle.h"
#include "ui/web_ui_server.h"

SET_LOOP_TASK_STACK_SIZE(SentinelConfig::LOOP_TASK_STACK_SIZE);

namespace {

// 10 Hardware Drivers
StorageDriver s_storage;
DisplayDriver s_display;
InputDriver s_input;
LedDriver s_led;
Rf24Driver s_rf24;
Cc1101Driver s_cc1101;
Pn532Driver s_pn532;
IrDriver s_ir;
GpsDriver s_gps;
UsbHidDriver s_usbHid;

// 9 Protocol Modules
WifiModule s_wifiMod(s_storage);
PortalModule s_portalMod(s_storage);
BleModule s_bleMod;
Nrf24Module s_nrf24Mod(s_rf24);
SubGhzModule s_subGhzMod(s_cc1101, s_storage);
IrModule s_irMod(s_ir, s_storage);
NfcModule s_nfcMod(s_pn532);
UsbHidModule s_usbHidMod(s_usbHid, s_storage);
GpsModule s_gpsMod(s_gps, s_storage);

UiModuleControl s_controls[ModuleRegistry::MAX_MODULES] = {};
size_t s_controlCount = 0;

// UI & Lifecycle Controllers
MascotAnimator s_mascot;
WebUiLifecycle s_webUiLifecycle;
DisplayMenu s_displayMenu;
SerialCli s_serialCli;
WebUiServer s_webUiServer;

SemaphoreHandle_t s_uiStateMutex = nullptr;
TaskHandle_t s_netTaskHandle = nullptr;

// Runtime Telemetry & State Tracking
SystemTelemetry s_telemetry = {};
uint32_t s_lastBatterySampleMs = 0;
uint32_t s_lastTelemetryPushMs = 0;
bool s_prevWebUiActive = false;
char s_prevBusyModule[24] = {};
uint8_t s_prevLedState = 255;

class DualSerialStream final : public Stream {
  public:
    int available() override {
        int n = Serial.available();
#if defined(ARDUINO_USB_CDC_ON_BOOT) && (ARDUINO_USB_CDC_ON_BOOT == 1)
        n += Serial0.available();
#endif
        return n;
    }
    int read() override {
        if (Serial.available() > 0) {
            return Serial.read();
        }
#if defined(ARDUINO_USB_CDC_ON_BOOT) && (ARDUINO_USB_CDC_ON_BOOT == 1)
        if (Serial0.available() > 0) {
            return Serial0.read();
        }
#endif
        return -1;
    }
    int peek() override {
        if (Serial.available() > 0) {
            return Serial.peek();
        }
#if defined(ARDUINO_USB_CDC_ON_BOOT) && (ARDUINO_USB_CDC_ON_BOOT == 1)
        if (Serial0.available() > 0) {
            return Serial0.peek();
        }
#endif
        return -1;
    }
    void flush() override {
        Serial.flush();
#if defined(ARDUINO_USB_CDC_ON_BOOT) && (ARDUINO_USB_CDC_ON_BOOT == 1)
        Serial0.flush();
#endif
    }
    size_t write(uint8_t ch) override {
        const size_t w1 = Serial.write(ch);
#if defined(ARDUINO_USB_CDC_ON_BOOT) && (ARDUINO_USB_CDC_ON_BOOT == 1)
        const size_t w0 = Serial0.write(ch);
        return (w1 > w0) ? w1 : w0;
#else
        return w1;
#endif
    }
    size_t write(const uint8_t* buf, size_t size) override {
        if (buf == nullptr || size == 0) {
            return 0;
        }
        const size_t w1 = Serial.write(buf, size);
#if defined(ARDUINO_USB_CDC_ON_BOOT) && (ARDUINO_USB_CDC_ON_BOOT == 1)
        const size_t w0 = Serial0.write(buf, size);
        return (w1 > w0) ? w1 : w0;
#else
        return w1;
#endif
    }
};

DualSerialStream s_dualSerial;

template <typename TMod>
void addAndRegisterModule(TMod& mod, ConfigManager& cfg, ModuleRegistry& reg) {
    mod.setEnabled(cfg.isModuleEnabled(mod.id()));
    if (reg.registerModule(&mod) && s_controlCount < ModuleRegistry::MAX_MODULES) {
        s_controls[s_controlCount++] = makeUiModuleControl(mod);
    }
}

void sampleBattery(const PinConfig& pins) {
    (void)pins;
    // BOBO-S3 runs USB-powered with no onboard battery divider; do not
    // synthesize fake battery percentages or trigger low-battery sleep.
    s_telemetry.batteryMv = 0;
    s_telemetry.batteryPct = 0;
    s_telemetry.lowBattery = false;
}

void refreshTelemetry(bool webActive) {
    s_telemetry.psramTotalKb = ESP.getPsramSize() / 1024UL;
    s_telemetry.psramFreeKb = ESP.getFreePsram() / 1024UL;
    s_telemetry.heapFreeKb = ESP.getFreeHeap() / 1024UL;
    s_telemetry.sleepTimeoutSec = ConfigManager::instance().sleepTimeoutSec();
    s_telemetry.sleeping = s_mascot.isSleeping();
    s_telemetry.sleepRemainingSec = s_displayMenu.sleepRemainingSec();
    if (webActive && s_webUiServer.isRunning()) {
        std::snprintf(s_telemetry.webUiUrl, sizeof(s_telemetry.webUiUrl),
                      "http://%s/", s_webUiServer.ipAddress());
    } else {
        s_telemetry.webUiUrl[0] = '\0';
    }
}

const char* findBusyModuleId() {
    for (size_t i = 0; i < s_controlCount; ++i) {
        const UiModuleControl& c = s_controls[i];
        if (c.module != nullptr && c.module->isEnabled() && c.module->isConnected() &&
            c.isBusy != nullptr && c.isBusy(c.ctx)) {
            return c.module->id();
        }
    }
    return nullptr;
}

void updateStatusLed(bool hasBusy, bool lowBat, bool webActive, bool rgbAllowed) {
    uint8_t targetState = 0;
    if (!rgbAllowed) {
        targetState = 4;
    } else if (lowBat) {
        targetState = 3;
    } else if (hasBusy) {
        targetState = 2;
    } else if (webActive) {
        targetState = 1;
    }
    if (targetState == s_prevLedState) {
        return;
    }
    s_prevLedState = targetState;
    if (targetState == 4) {
        s_led.off();
    } else if (targetState == 3) {
        s_led.setBlink(220, 120, 0, 700);
    } else if (targetState == 2) {
        s_led.setPulse(0, 200, 255, 900);
    } else if (targetState == 1) {
        s_led.setBreathe(0, 210, 110, 1800);
    } else {
        s_led.setBreathe(0, 110, 180, 2600);
    }
}

void networkWebUiTask(void* param) {
    (void)param;
    for (;;) {
        s_webUiServer.tick(millis());
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

}  // namespace

void setup() {
    Serial.begin(SentinelConfig::SERIAL_BAUD_RATE);
#if defined(ARDUINO_USB_CDC_ON_BOOT) && (ARDUINO_USB_CDC_ON_BOOT == 1)
    Serial0.begin(SentinelConfig::SERIAL_BAUD_RATE);
#endif
    // Never block on while (!Serial) so headless battery boots proceed cleanly.

    s_uiStateMutex = xSemaphoreCreateMutex();

    ConfigManager& cfgMgr = ConfigManager::instance();
    cfgMgr.init();
    const FirmwareConfig& cfg = cfgMgr.config();

    BusManager& bus = BusManager::instance();
    bus.init(cfg.pins, cfg.i2cFreqHz);

    // Initialize all 10 hardware drivers with graceful degradation
    s_storage.init(bus, cfg.pins);
    s_display.init(bus, cfg.pins);
    if (s_display.isConnected()) {
        s_display.setBacklight(cfg.displayBrightness);
    }
    s_input.init(cfg.pins);
    s_led.init(cfg.pins);
    s_rf24.init(bus, cfg.pins);
    s_cc1101.init(bus, cfg.pins);
    s_pn532.init(bus, cfg.pins);
    s_ir.init(cfg.pins);
    s_gps.init(cfg.pins);
    s_usbHid.init(cfg.pins, false);

    // Register all 9 protocol modules & bind UI adapter controls
    ModuleRegistry& reg = ModuleRegistry::instance();
    reg.clear();
    s_controlCount = 0;

    addAndRegisterModule(s_wifiMod, cfgMgr, reg);
    addAndRegisterModule(s_portalMod, cfgMgr, reg);
    addAndRegisterModule(s_bleMod, cfgMgr, reg);
    addAndRegisterModule(s_nrf24Mod, cfgMgr, reg);
    addAndRegisterModule(s_subGhzMod, cfgMgr, reg);
    addAndRegisterModule(s_irMod, cfgMgr, reg);
    addAndRegisterModule(s_nfcMod, cfgMgr, reg);
    addAndRegisterModule(s_usbHidMod, cfgMgr, reg);
    addAndRegisterModule(s_gpsMod, cfgMgr, reg);

    reg.initAll();

    BootDiagnostics::printBanner(s_dualSerial, cfgMgr, bus, reg);

    const uint32_t nowMs = millis();
    s_mascot.init(nowMs, true);
    s_webUiLifecycle.init(s_display.isConnected(), cfg.webUiIdleOffMs);

    sampleBattery(cfg.pins);
    refreshTelemetry(false);

    s_displayMenu.init(s_display, s_input, reg, cfgMgr, s_webUiLifecycle, s_mascot,
                       s_controls, s_controlCount);
    s_displayMenu.setStateMutex(s_uiStateMutex);
    s_displayMenu.setTelemetry(s_telemetry);
    s_displayMenu.setWifiModule(&s_wifiMod);

    s_serialCli.init(s_dualSerial, reg, cfgMgr, s_webUiLifecycle, s_mascot,
                     s_controls, s_controlCount);
    s_serialCli.setStateMutex(s_uiStateMutex);
    s_serialCli.setBusManager(&bus);
    s_serialCli.setRebootCallback(
        [](void* ctx) {
            if (ctx != nullptr) {
                static_cast<WebUiServer*>(ctx)->scheduleReboot(250);
            }
        },
        &s_webUiServer);
    s_serialCli.setTelemetry(s_telemetry);

    s_webUiServer.init(reg, cfgMgr, s_webUiLifecycle, s_mascot,
                       s_controls, s_controlCount, WebUiServer::DEFAULT_PORT);
    s_webUiServer.setStateMutex(s_uiStateMutex);
    s_webUiServer.setBusManager(&bus);
    s_webUiServer.setStorageDriver(&s_storage);
    s_webUiServer.setDisplayMenu(&s_displayMenu);
    s_webUiServer.setSerialCli(&s_serialCli);
    s_webUiServer.setWifiModule(&s_wifiMod);
    s_webUiServer.setTelemetry(s_telemetry);

    s_wifiMod.setWpsCoexCallback(
        [](void* ctx, bool suspendSoftAp) {
            if (ctx != nullptr) {
                static_cast<WebUiServer*>(ctx)->onWifiCoexSuspend(suspendSoftAp);
            }
        },
        &s_webUiServer);

    if (s_display.isConnected()) {
        s_displayMenu.render();
    }
    updateStatusLed(false, s_telemetry.lowBattery, false, cfg.rgbLedEnabled);

    xTaskCreatePinnedToCore(
        networkWebUiTask,
        "bobo_net",
        SentinelConfig::NET_TASK_STACK_SIZE,
        nullptr,
        SentinelConfig::NET_TASK_PRIORITY,
        &s_netTaskHandle,
        SentinelConfig::CORE_NET);

    s_dualSerial.println(F("BOBO-S3 ready. Type 'help' for Serial CLI commands."));
    s_dualSerial.print(F("bobo> "));
}

void loop() {
    const uint32_t nowMs = millis();
    const PinConfig& pins = ConfigManager::instance().pins();

    BusManager::instance().pollI2c0Recovery(nowMs);

    // Non-blocking driver ticks
    s_storage.update();
    s_input.update();
    s_led.update();
    s_ir.update();
    s_gps.update();
    s_pn532.update();
    s_usbHid.update();
    s_rf24.update();
    s_cc1101.update();
    s_display.update();

    // Non-blocking module ticks (connected && enabled only)
    if (s_uiStateMutex == nullptr || xSemaphoreTake(s_uiStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        ModuleRegistry::instance().updateAll();
        if (s_uiStateMutex != nullptr) {
            xSemaphoreGive(s_uiStateMutex);
        }
    }

    // Periodic battery & telemetry sampling
    if (static_cast<uint32_t>(nowMs - s_lastBatterySampleMs) >= 2000U) {
        s_lastBatterySampleMs = nowMs;
        sampleBattery(pins);
    }

    bool webActive = false;
    bool deauthAlert = false;
    bool isSleeping = false;
    const char* busyMod = nullptr;
    if (s_uiStateMutex == nullptr || xSemaphoreTake(s_uiStateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        webActive = s_webUiLifecycle.isActive();
        deauthAlert = s_wifiMod.isEnabled() && s_wifiMod.deauthAlert().alertActive;
        busyMod = findBusyModuleId();
        if (busyMod != nullptr && std::strcmp(busyMod, "wifi") == 0) {
            const char* hint = s_wifiMod.mascotHint();
            if (hint != nullptr) {
                busyMod = hint;
            }
        } else if (busyMod == nullptr && deauthAlert) {
            busyMod = "deauth";
        }

        if (busyMod != nullptr) {
            if (std::strcmp(s_prevBusyModule, busyMod) != 0) {
                std::snprintf(s_prevBusyModule, sizeof(s_prevBusyModule), "%s", busyMod);
                s_mascot.triggerFromModule(busyMod, true);
            }
        } else if (s_prevBusyModule[0] != '\0') {
            s_prevBusyModule[0] = '\0';
            s_mascot.triggerFromModule(nullptr, false);
        }

        if (webActive != s_prevWebUiActive) {
            s_prevWebUiActive = webActive;
            s_mascot.setWebUiActive(webActive);
        }

        s_mascot.update(nowMs);
        isSleeping = s_mascot.isSleeping();
        if (s_uiStateMutex != nullptr) {
            xSemaphoreGive(s_uiStateMutex);
        }
    }

    if (static_cast<uint32_t>(nowMs - s_lastTelemetryPushMs) >= 250U) {
        s_lastTelemetryPushMs = nowMs;
        refreshTelemetry(webActive);
        s_displayMenu.setTelemetry(s_telemetry);
        s_serialCli.setTelemetry(s_telemetry);
        s_webUiServer.setTelemetry(s_telemetry);
    }

    const ConfigManager& liveCfg = ConfigManager::instance();
    const bool rgbAllowed = liveCfg.rgbLedEnabled() && !isSleeping;
    updateStatusLed(busyMod != nullptr, deauthAlert, webActive, rgbAllowed);

    if (s_display.isConnected()) {
        const uint8_t activeBright = liveCfg.displayBrightness();
        const uint8_t targetBright =
            isSleeping
                ? ((activeBright > SentinelConfig::SLEEP_DISPLAY_BRIGHTNESS)
                       ? SentinelConfig::SLEEP_DISPLAY_BRIGHTNESS
                       : activeBright)
                : activeBright;
        if (s_display.backlight() != targetBright) {
            s_display.setBacklight(targetBright);
        }
    }

    s_displayMenu.update(nowMs);
    s_serialCli.update();

    vTaskDelay(pdMS_TO_TICKS(10));
}
