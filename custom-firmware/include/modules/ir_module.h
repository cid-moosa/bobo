#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "drivers/ir_driver.h"
#include "drivers/storage_driver.h"
#include "module_interface.h"

class IrModule final : public IModule {
  public:
    static constexpr size_t MAX_IR_FILES = 24;
    static constexpr size_t MAX_SIGNALS = 16;

    IrModule(IrDriver& drv, StorageDriver& storage);
    ~IrModule() override = default;

    IrModule(const IrModule&) = delete;
    IrModule& operator=(const IrModule&) = delete;

    const char* name() const override { return "Infrared"; }
    const char* id() const override { return "ir"; }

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

#if ENABLE_MODULE_IR
    size_t fileCount() const { return _fileCount; }
    size_t signalCount() const { return _signalCount; }
    size_t capturedCount() const { return _capturedCount; }

    size_t scanIrFiles();
    bool loadIrFile(const char* path);
    bool startRxCapture();
    void stopRxCapture();
    bool replaySignal(size_t index);
    bool startUniversalPowerBlast();
    bool saveCapturedSignals(char* outPath = nullptr, size_t outPathLen = 0);
#else
    size_t fileCount() const { return 0; }
    size_t signalCount() const { return 0; }
    size_t capturedCount() const { return 0; }
#endif

  private:
    bool _initialized = false;
    bool _enabled = (ENABLE_MODULE_IR != 0);

#if ENABLE_MODULE_IR
    IrDriver& _drv;
    StorageDriver& _storage;
    bool _rxActive = false;
    bool _blastActive = false;
    int32_t _lastError = 0;

    char _files[MAX_IR_FILES][96] = {};
    StorageTarget _fileTargets[MAX_IR_FILES] = {};
    size_t _fileCount = 0;
    size_t _selectedFile = 0;

    IrSignal _signals[MAX_SIGNALS] = {};
    size_t _signalCount = 0;
    size_t _selectedSignal = 0;

    IrSignal _captured[MAX_SIGNALS] = {};
    size_t _capturedCount = 0;

    uint32_t _txCount = 0;
    uint8_t _blastStep = 0;
    uint32_t _lastBlastMs = 0;
#endif
};
