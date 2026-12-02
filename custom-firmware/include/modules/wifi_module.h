#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "drivers/storage_driver.h"
#include "module_interface.h"

struct WifiApRecord {
    char ssid[33] = {};
    uint8_t bssid[6] = {};
    int32_t rssi = -127;
    uint8_t channel = 0;
    uint8_t authMode = 0;
};

struct WifiSnifferStats {
    uint32_t totalPackets = 0;
    uint32_t mgmtPackets = 0;
    uint32_t ctrlPackets = 0;
    uint32_t dataPackets = 0;
    uint32_t beaconPackets = 0;
    uint32_t probeReqPackets = 0;
    uint32_t deauthPackets = 0;
    uint32_t eapolPackets = 0;
    uint32_t pmkidCount = 0;
    uint32_t pcapBytesBuffered = 0;
    uint32_t pcapDropped = 0;
    uint8_t currentChannel = 1;
};

class WifiModule final : public IModule {
  public:
    static constexpr size_t MAX_APS = 32;
    static constexpr size_t PCAP_RING_BYTES = 32768;

    explicit WifiModule(StorageDriver& storage);
    ~WifiModule() override;

    WifiModule(const WifiModule&) = delete;
    WifiModule& operator=(const WifiModule&) = delete;

    const char* name() const override { return "Wi-Fi Diagnostics"; }
    const char* id() const override { return "wifi"; }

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

#if ENABLE_MODULE_WIFI
    size_t apCount() const { return _apCount; }
    const WifiApRecord* apRecords() const { return _aps; }
    WifiSnifferStats snifferStats() const;

    bool startScan();
    bool startSniffer(uint8_t channel = 1, bool channelHop = true);
    void stopSniffer();
    bool setChannel(uint8_t channel);
    bool flushPcapToStorage(char* outPath = nullptr, size_t outPathLen = 0);
#else
    size_t apCount() const { return 0; }
    const WifiApRecord* apRecords() const { return nullptr; }
    WifiSnifferStats snifferStats() const { return WifiSnifferStats{}; }
#endif

  private:
    bool _enabled = (ENABLE_MODULE_WIFI != 0);

#if ENABLE_MODULE_WIFI
    StorageDriver& _storage;
    bool _initialized = false;
    bool _connected = false;
    bool _scanning = false;
    bool _sniffing = false;
    bool _channelHop = true;
    uint8_t _channel = 1;
    int32_t _lastError = 0;
    size_t _apCount = 0;
    WifiApRecord _aps[MAX_APS] = {};
    WifiSnifferStats _stats = {};

    struct Impl;
    Impl* _impl = nullptr;

    void collectScanResults();
    void stopAllOperations();
#endif
};
