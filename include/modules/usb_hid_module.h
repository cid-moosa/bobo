#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "drivers/storage_driver.h"
#include "drivers/usb_hid_driver.h"
#include "module_interface.h"

class UsbHidModule final : public IModule {
  public:
    static constexpr size_t MAX_SCRIPTS = 24;

    UsbHidModule(UsbHidDriver& drv, StorageDriver& storage);
    ~UsbHidModule() override = default;

    UsbHidModule(const UsbHidModule&) = delete;
    UsbHidModule& operator=(const UsbHidModule&) = delete;

    const char* name() const override { return "USB BadUSB"; }
    const char* id() const override { return "usbhid"; }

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

#if ENABLE_MODULE_USBHID
    size_t scriptCount() const { return _scriptCount; }
    uint32_t runsCompleted() const { return _runsCompleted; }

    size_t scanScripts();
    bool runSampleScript();
    bool runScriptFile(const char* path);
    bool runScriptText(const char* scriptText);
    void abort();
#else
    size_t scriptCount() const { return 0; }
    uint32_t runsCompleted() const { return 0; }
#endif

  private:
    bool _initialized = false;
    bool _enabled = (ENABLE_MODULE_USBHID != 0);

#if ENABLE_MODULE_USBHID
    UsbHidDriver& _drv;
    StorageDriver& _storage;
    bool _wasRunning = false;
    int32_t _lastError = 0;
    char _scripts[MAX_SCRIPTS][96] = {};
    StorageTarget _scriptTargets[MAX_SCRIPTS] = {};
    size_t _scriptCount = 0;
    size_t _selectedScript = 0;
    uint32_t _runsCompleted = 0;
    char _lastScriptName[48] = {};
#endif
};
