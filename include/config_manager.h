#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "config.h"
#include "pin_guardrails.h"

struct ModuleEnableConfig {
    bool wifi = (ENABLE_MODULE_WIFI != 0);
    bool portal = (ENABLE_MODULE_PORTAL != 0);
    bool ble = (ENABLE_MODULE_BLE != 0);
    bool nrf24 = (ENABLE_MODULE_NRF24 != 0);
    bool subghz = (ENABLE_MODULE_SUBGHZ != 0);
    bool ir = (ENABLE_MODULE_IR != 0);
    bool nfc = (ENABLE_MODULE_NFC != 0);
    bool usbhid = (ENABLE_MODULE_USBHID != 0);
    bool gps = (ENABLE_MODULE_GPS != 0);
    bool webui = (ENABLE_MODULE_WEBUI != 0);
    bool display = (ENABLE_MODULE_DISPLAY != 0);

    static ModuleEnableConfig defaults();
};

struct FirmwareConfig {
    uint16_t schemaVersion = 1;
    PinConfig pins = PinConfig::defaults();
    ModuleEnableConfig modules = ModuleEnableConfig::defaults();
    uint32_t i2cFreqHz = SentinelConfig::I2C0_DEFAULT_FREQ_HZ;
    uint32_t webUiIdleOffMs = SentinelConfig::WEBUI_IDLE_OFF_MS;
    uint16_t sleepTimeoutSec = SentinelConfig::DEFAULT_SLEEP_TIMEOUT_SEC;
    uint8_t displayBrightness = SentinelConfig::DEFAULT_DISPLAY_BRIGHTNESS;
    bool rgbLedEnabled = SentinelConfig::DEFAULT_RGB_LED_ENABLED;

    static FirmwareConfig defaults();
};

class IConfigBackend {
  public:
    virtual ~IConfigBackend() = default;
    virtual bool loadJson(std::string& outJson) = 0;
    virtual bool saveJson(const std::string& json) = 0;
    virtual bool clear() = 0;
};

class InMemoryConfigBackend final : public IConfigBackend {
  public:
    explicit InMemoryConfigBackend(bool useSharedStore = false);

    bool loadJson(std::string& outJson) override;
    bool saveJson(const std::string& json) override;
    bool clear() override;

    static void resetSharedStore();

  private:
    bool _useSharedStore;
    std::string _localJson;
    static std::string s_sharedJson;
};

class ConfigManager {
  public:
    static ConfigManager& instance();

    ConfigManager();
    explicit ConfigManager(IConfigBackend* backend);

    bool init();
    bool load();
    bool save();
    bool resetToDefaults();
    bool factoryReset();

    const FirmwareConfig& config() const;
    const PinConfig& pinConfig() const;
    const PinConfig& getPinConfig() const;
    const PinConfig& pins() const;
    const ModuleEnableConfig& modules() const;
    uint32_t i2cFreqHz() const;
    uint32_t webUiIdleOffMs() const;
    uint16_t sleepTimeoutSec() const;
    uint8_t displayBrightness() const;
    bool rgbLedEnabled() const;

    PinValidationResult setPinConfig(const PinConfig& newPins);
    PinValidationResult setPins(const PinConfig& newPins);
    PinValidationResult setSinglePin(const char* signalName, int8_t gpio);
    bool getSinglePin(const char* signalName, int8_t& outGpio) const;

    bool setModuleEnabled(const char* moduleId, bool enabled);
    bool isModuleEnabled(const char* moduleId) const;
    bool setI2cFreqHz(uint32_t freqHz);
    bool setSleepTimeoutSec(uint16_t seconds);
    bool setDisplayBrightness(uint8_t level);
    bool setRgbLedEnabled(bool enabled);

    std::string toJson() const;
    bool fromJson(const std::string& json);
    bool fromJson(const char* json);

    static std::string serializeJson(const FirmwareConfig& cfg);
    static bool parseJson(const char* json, size_t len, FirmwareConfig& outCfg);

  private:
    IConfigBackend* _backend;
    FirmwareConfig _config;
    bool _initialized = false;
};
