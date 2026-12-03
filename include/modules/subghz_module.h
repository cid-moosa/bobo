#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "drivers/cc1101_driver.h"
#include "drivers/storage_driver.h"
#include "module_interface.h"

struct SubGhzPacketRecord {
    uint32_t frequencyHz = 433920000UL;
    float rssiDbm = -120.0f;
    uint8_t lqi = 0;
    uint8_t len = 0;
    uint8_t data[Cc1101Driver::MAX_PACKET_LEN] = {};
};

class SubGhzModule final : public IModule {
  public:
    static constexpr size_t SWEEP_POINTS = 16;

    SubGhzModule(Cc1101Driver& drv, StorageDriver& storage);
    ~SubGhzModule() override = default;

    SubGhzModule(const SubGhzModule&) = delete;
    SubGhzModule& operator=(const SubGhzModule&) = delete;

    const char* name() const override { return "Sub-GHz CC1101"; }
    const char* id() const override { return "subghz"; }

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

#if ENABLE_MODULE_SUBGHZ
    uint32_t frequencyHz() const { return _freqHz; }
    uint32_t peakFrequencyHz() const { return _peakFreqHz; }
    float peakRssiDbm() const { return _peakRssiDbm; }
    bool hasCapturedPacket() const { return _hasCapture; }
    const SubGhzPacketRecord& lastCapture() const { return _lastCapture; }

    bool startRssiSweep();
    bool startOokRx(uint32_t freqHz = 0);
    bool replayLastCapture();
    void stopRadio();
    bool saveLastCapture(char* outPath = nullptr, size_t outPathLen = 0);
#else
    uint32_t frequencyHz() const { return 433920000UL; }
    uint32_t peakFrequencyHz() const { return 433920000UL; }
    float peakRssiDbm() const { return -120.0f; }
    bool hasCapturedPacket() const { return false; }
    const SubGhzPacketRecord& lastCapture() const {
        static const SubGhzPacketRecord empty{};
        return empty;
    }
#endif

  private:
    bool _enabled = (ENABLE_MODULE_SUBGHZ != 0);

#if ENABLE_MODULE_SUBGHZ
    enum class Mode : uint8_t {
        IDLE = 0,
        SWEEP,
        RX_OOK,
        TX_REPLAY
    };

    Cc1101Driver& _drv;
    StorageDriver& _storage;
    bool _initialized = false;
    Mode _mode = Mode::IDLE;
    int32_t _lastError = 0;
    uint32_t _freqHz = 433920000UL;
    size_t _sweepIdx = 0;
    uint32_t _peakFreqHz = 433920000UL;
    float _peakRssiDbm = -120.0f;
    float _sweepRssi[SWEEP_POINTS] = {};
    uint32_t _lastStepMs = 0;
    uint32_t _rxCount = 0;
    uint32_t _txCount = 0;
    bool _hasCapture = false;
    SubGhzPacketRecord _lastCapture = {};
#endif
};
