#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "module_interface.h"

struct BleDeviceRecord {
    char address[18] = {};
    char name[32] = {};
    int8_t rssi = -127;
    uint16_t mfgId = 0;
    bool hasMfg = false;
    bool connectable = false;
};

class BleModule final : public IModule {
  public:
    static constexpr size_t MAX_DEVICES = 32;

    BleModule();
    ~BleModule() override;

    BleModule(const BleModule&) = delete;
    BleModule& operator=(const BleModule&) = delete;

    const char* name() const override { return "BLE 5.0 Suite"; }
    const char* id() const override { return "ble"; }

    bool init() override;
    void update() override;
    ModuleStatus status() const override;
    bool isEnabled() const override { return _enabled; }
    void setEnabled(bool en) override;
    bool isConnected() const override;

    bool isBusy() const;
    size_t actionCount() const;
    const char* actionLabel(size_t idx) const;
    bool triggerAction(size_t idx, char* outMsg, size_t outLen);
    bool executeCommand(const char* cmd, char* outMsg, size_t outLen);

#if ENABLE_MODULE_BLE
    size_t deviceCount() const { return _deviceCount; }
    const BleDeviceRecord* devices() const { return _devices; }
    uint32_t advPacketsSent() const { return _advSentCount; }

    bool startScan(uint32_t durationMs = 8000);
    void stopScan();
    bool startContinuityAdv();
    void stopContinuityAdv();
    bool startHidMode();
    void stopHidMode();
    bool queueHidText(const char* text, bool pressEnter = false);
#else
    size_t deviceCount() const { return 0; }
    const BleDeviceRecord* devices() const { return nullptr; }
    uint32_t advPacketsSent() const { return 0; }
#endif

  private:
    bool _enabled = (ENABLE_MODULE_BLE != 0);

#if ENABLE_MODULE_BLE
    bool _initialized = false;
    bool _connected = false;
    bool _scanning = false;
    bool _advSpamActive = false;
    bool _hidActive = false;
    int32_t _lastError = 0;
    uint32_t _advSentCount = 0;
    size_t _deviceCount = 0;
    BleDeviceRecord _devices[MAX_DEVICES] = {};

    struct Impl;
    Impl* _impl = nullptr;
    friend class SentinelBleScanCallbacks;

    void stopAllModes();
    void stepContinuityAdv(uint32_t nowMs);
    void stepHidTyping(uint32_t nowMs);
#endif
};
