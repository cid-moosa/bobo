#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "drivers/rf24_driver.h"
#include "module_interface.h"

struct Nrf24PacketRecord {
    uint8_t channel = 0;
    uint8_t len = 0;
    uint8_t payload[Rf24Driver::MAX_PAYLOAD] = {};
};

class Nrf24Module final : public IModule {
  public:
    static constexpr size_t SPECTRUM_CHANNELS = Rf24Driver::MAX_CHANNEL + 1;
    static constexpr size_t MAX_PACKETS = 16;

    explicit Nrf24Module(Rf24Driver& drv);
    ~Nrf24Module() override = default;

    Nrf24Module(const Nrf24Module&) = delete;
    Nrf24Module& operator=(const Nrf24Module&) = delete;

    const char* name() const override { return "nRF24 2.4GHz"; }
    const char* id() const override { return "nrf24"; }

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

#if ENABLE_MODULE_NRF24
    const uint8_t* spectrum() const { return _spectrum; }
    uint8_t peakChannel() const { return _peakChannel; }
    uint8_t peakEnergy() const { return _peakEnergy; }
    uint32_t snifferPacketCount() const { return _rxTotalCount; }

    bool startSpectrumSweep();
    bool startEsbSniffer(uint8_t channel = 76);
    bool startHidProbeTx(uint8_t channel = 76);
    void stopRadio();
#else
    const uint8_t* spectrum() const { return nullptr; }
    uint8_t peakChannel() const { return 0; }
    uint8_t peakEnergy() const { return 0; }
    uint32_t snifferPacketCount() const { return 0; }
#endif

  private:
    bool _enabled = (ENABLE_MODULE_NRF24 != 0);

#if ENABLE_MODULE_NRF24
    enum class Mode : uint8_t {
        IDLE = 0,
        SWEEP,
        SNIFF,
        HID_TEST
    };

    Rf24Driver& _drv;
    bool _initialized = false;
    Mode _mode = Mode::IDLE;
    int32_t _lastError = 0;
    uint8_t _sweepChannel = 0;
    uint8_t _sniffChannel = 76;
    uint8_t _peakChannel = 0;
    uint8_t _peakEnergy = 0;
    uint32_t _lastStepMs = 0;
    uint32_t _rxTotalCount = 0;
    uint32_t _txProbeCount = 0;
    uint8_t _spectrum[SPECTRUM_CHANNELS] = {};
    Nrf24PacketRecord _packets[MAX_PACKETS] = {};
    size_t _packetHead = 0;
    size_t _packetCount = 0;
#endif
};
