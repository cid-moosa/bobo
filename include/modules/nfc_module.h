#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "drivers/pn532_driver.h"
#include "module_interface.h"

class NfcModule final : public IModule {
  public:
    explicit NfcModule(Pn532Driver& drv);
    ~NfcModule() override = default;

    NfcModule(const NfcModule&) = delete;
    NfcModule& operator=(const NfcModule&) = delete;

    const char* name() const override { return "NFC / RFID"; }
    const char* id() const override { return "nfc"; }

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

#if ENABLE_MODULE_NFC
    bool hasTag() const { return _hasTag; }
    const NfcTagInfo& tagInfo() const { return _lastTag; }
    const NfcNdefData& ndefData() const { return _lastNdef; }
    const char* uidString() const { return _uidStr; }

    bool startScanning();
    void stopScanning();
    bool pollOnce();
    void clearCache();
#else
    bool hasTag() const { return false; }
    const NfcTagInfo& tagInfo() const {
        static const NfcTagInfo empty{};
        return empty;
    }
    const NfcNdefData& ndefData() const {
        static const NfcNdefData empty{};
        return empty;
    }
    const char* uidString() const { return ""; }
#endif

  private:
    bool _initialized = false;
    bool _enabled = (ENABLE_MODULE_NFC != 0);

#if ENABLE_MODULE_NFC
    Pn532Driver& _drv;
    bool _scanning = false;
    bool _hasTag = false;
    int32_t _lastError = 0;
    uint32_t _lastPollMs = 0;
    uint32_t _tagReadCount = 0;
    NfcTagInfo _lastTag = {};
    NfcNdefData _lastNdef = {};
    char _uidStr[32] = {};

    void formatUid(const NfcTagInfo& tag);
    bool isSameUid(const NfcTagInfo& a, const NfcTagInfo& b) const;
#endif
};
