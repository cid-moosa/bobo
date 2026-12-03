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
    bool wpsFlag = false;
};

struct WifiChannelStat {
    uint8_t channel = 0;
    uint8_t apCount = 0;
    int32_t peakRssi = -127;
    uint32_t pktCount = 0;
    uint32_t congestionScore = 0;
};

struct WifiPacketSummary {
    uint32_t tsMs = 0;
    uint8_t channel = 0;
    int8_t rssi = -127;
    char kind[8] = {};
    char srcMac[18] = {};
    char info[24] = {};
};

struct WifiClientProbe {
    char mac[18] = {};
    char probedSsid[33] = {};
    int8_t rssi = -127;
    uint8_t channel = 0;
    uint32_t lastSeenMs = 0;
};

struct WifiDeauthAlert {
    bool alertActive = false;
    uint32_t recentWindowCount = 0;
    uint32_t totalAlerts = 0;
    uint32_t lastAlertMs = 0;
    uint8_t alertChannel = 0;
    char bssidStr[18] = {};
};

enum class WifiWpsState : uint8_t {
    IDLE = 0,
    LISTENING_PBC = 1,
    SUCCESS_WAIT_CHOICE = 2,
    FAILED = 3,
    TIMEOUT = 4,
};

struct WifiWpsResult {
    char ssid[33] = {};
    char pass[65] = {};
    char sdPath[64] = {};
    bool valid = false;
    bool savedToSd = false;
    bool passCleared = false;
    bool pendingPrompt = false;
    uint32_t capturedAtMs = 0;
};

struct WifiLanHost {
    char ip[16] = {};
    uint16_t ports[6] = {};
    uint8_t portCount = 0;
    uint32_t latencyMs = 0;
    bool alive = false;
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
    static constexpr size_t NUM_CHANNELS = 13;
    static constexpr size_t MAX_PKT_LOG = 32;
    static constexpr size_t MAX_CLIENTS = 24;
    static constexpr size_t MAX_LAN_HOSTS = 24;
    static constexpr uint32_t DEAUTH_WINDOW_MS = 2000;
    static constexpr uint32_t DEAUTH_ALERT_THRESHOLD = 8;

    static float estimateDistanceMeters(int32_t rssi, int32_t txPowerDbm = -40);
    static const char* distanceZone(float meters);
    static const char* authLabel(uint8_t authMode);
    static const char* securityRating(uint8_t authMode);
    static bool isDeauthWindowAlert(uint32_t countInWindow, uint32_t threshold = DEAUTH_ALERT_THRESHOLD);
    static const char* snortyDialogue(uint8_t index);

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

    // Spectrum & Packet Audit
    void computeChannelStats(WifiChannelStat outStats[NUM_CHANNELS]) const;
    uint8_t cleanestChannel() const;
    size_t copyPacketLog(WifiPacketSummary* out, size_t maxCount) const;
    size_t copyClientProbes(WifiClientProbe* out, size_t maxCount) const;
    WifiDeauthAlert deauthAlert() const;
    void clearDeauthAlert();

    // Snorty Diagnostic Mode (FSPL Proximity + AP Posture Audit)
    bool startSnorty(int32_t targetIdx = -1);
    void stopSnorty();
    bool isSnortyActive() const { return _snortyActive; }
    bool selectNextSnortyTarget();
    int32_t snortyTargetIndex() const { return _snortyTargetIdx; }
    const char* snortyTargetSsid() const { return _snortyTargetSsid; }
    int32_t snortyTargetRssi() const { return _snortyTargetRssi; }
    uint8_t snortyTargetAuth() const { return _snortyTargetAuth; }
    uint8_t snortyTargetChannel() const { return _snortyTargetChannel; }
    float snortyTargetDistanceM() const;
    const char* snortyCurrentLine() const;

    // WPS Push-Button Provisioning (WPS_TYPE_PBC)
    using WpsCoexCallback = void (*)(void* ctx, bool suspendSoftAp);
    void setWpsCoexCallback(WpsCoexCallback cb, void* ctx);
    bool needsExclusiveSta() const { return _wpsState == WifiWpsState::LISTENING_PBC; }
    bool startWpsPbc();
    void stopWpsPbc();
    WifiWpsState wpsState() const { return _wpsState; }
    const WifiWpsResult& wpsResult() const { return _wpsResult; }
    bool hasPendingWpsPrompt() const { return _wpsResult.valid && _wpsResult.pendingPrompt; }
    void clearWpsPromptFlag() { _wpsResult.pendingPrompt = false; }
    void clearWpsTempRam();

    // Own-LAN Diagnostics (STA Connect + Non-Blocking Host/Port Scanner)
    bool connectSta(const char* ssid, const char* pass);
    void disconnectSta();
    bool isStaConnected() const;
    void staIpStr(char* out, size_t outLen) const;
    bool startLanScan();
    void stopLanScan();
    bool isLanScanning() const { return _lanScanning; }
    size_t copyLanHosts(WifiLanHost* out, size_t maxCount) const;
    uint8_t lanScanProgressPct() const;

    const char* mascotHint() const;
#if defined(UNIT_TEST)
    void seedMockTestData(bool connected, size_t apCount, const WifiApRecord* aps);
#endif
#else
    size_t apCount() const { return 0; }
    const WifiApRecord* apRecords() const { return nullptr; }
    WifiSnifferStats snifferStats() const { return WifiSnifferStats{}; }
    void computeChannelStats(WifiChannelStat outStats[NUM_CHANNELS]) const { (void)outStats; }
    uint8_t cleanestChannel() const { return 1; }
    size_t copyPacketLog(WifiPacketSummary* out, size_t maxCount) const { (void)out; (void)maxCount; return 0; }
    size_t copyClientProbes(WifiClientProbe* out, size_t maxCount) const { (void)out; (void)maxCount; return 0; }
    WifiDeauthAlert deauthAlert() const { return WifiDeauthAlert{}; }
    void clearDeauthAlert() {}
    bool startSnorty(int32_t targetIdx = -1) { (void)targetIdx; return false; }
    void stopSnorty() {}
    bool isSnortyActive() const { return false; }
    bool selectNextSnortyTarget() { return false; }
    int32_t snortyTargetIndex() const { return -1; }
    const char* snortyTargetSsid() const { return ""; }
    int32_t snortyTargetRssi() const { return -127; }
    uint8_t snortyTargetAuth() const { return 0; }
    uint8_t snortyTargetChannel() const { return 1; }
    float snortyTargetDistanceM() const { return 999.0f; }
    const char* snortyCurrentLine() const { return ""; }
    bool startWpsPbc() { return false; }
    void stopWpsPbc() {}
    WifiWpsState wpsState() const { return WifiWpsState::IDLE; }
    WifiWpsResult wpsResult() const { return WifiWpsResult{}; }
    bool hasPendingWpsPrompt() const { return false; }
    void clearWpsPromptFlag() {}
    void clearWpsTempRam() {}
    bool needsExclusiveSta() const { return false; }
    bool connectSta(const char* ssid, const char* pass) { (void)ssid; (void)pass; return false; }
    void disconnectSta() {}
    bool isStaConnected() const { return false; }
    void staIpStr(char* out, size_t outLen) const { if (out && outLen) out[0] = '\0'; }
    bool startLanScan() { return false; }
    void stopLanScan() {}
    bool isLanScanning() const { return false; }
    size_t copyLanHosts(WifiLanHost* out, size_t maxCount) const { (void)out; (void)maxCount; return 0; }
    uint8_t lanScanProgressPct() const { return 0; }
    const char* mascotHint() const { return nullptr; }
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

    bool _snortyActive = false;
    int32_t _snortyTargetIdx = -1;
    char _snortyTargetSsid[33] = {};
    uint8_t _snortyTargetBssid[6] = {};
    int32_t _snortyTargetRssi = -127;
    uint8_t _snortyTargetAuth = 0;
    uint8_t _snortyTargetChannel = 1;
    uint8_t _snortyDialogueIdx = 0;
    uint32_t _lastSnortyStepMs = 0;

    WifiWpsState _wpsState = WifiWpsState::IDLE;
    WifiWpsResult _wpsResult = {};
    uint32_t _wpsStartMs = 0;
    WpsCoexCallback _wpsCoexCb = nullptr;
    void* _wpsCoexCtx = nullptr;

    bool _lanScanning = false;
    uint8_t _lanScanNextHost = 1;
    uint8_t _lanScanTotalAlive = 0;
    bool _staConnecting = false;
    uint32_t _staConnectStartMs = 0;

    struct Impl;
    Impl* _impl = nullptr;

    void collectScanResults();
    void stopAllOperations();
    void stepSnorty(uint32_t nowMs);
    void stepLanScan(uint32_t nowMs);
    void handleWpsSuccess(const char* ssid, const char* pass);
#endif
};
