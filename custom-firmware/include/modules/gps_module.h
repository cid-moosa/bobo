#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "drivers/gps_driver.h"
#include "drivers/storage_driver.h"
#include "module_interface.h"

class GpsModule final : public IModule {
  public:
    GpsModule(GpsDriver& drv, StorageDriver& storage);
    ~GpsModule() override = default;

    GpsModule(const GpsModule&) = delete;
    GpsModule& operator=(const GpsModule&) = delete;

    const char* name() const override { return "GPS Wardrive"; }
    const char* id() const override { return "gps"; }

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

#if ENABLE_MODULE_GPS
    bool isLogging() const { return _logging; }
    uint32_t loggedPoints() const { return _loggedPoints; }
    const char* csvPath() const { return _csvPath; }
    const char* kmlPath() const { return _kmlPath; }

    bool startWardrive();
    void stopWardrive();
    bool logApObservation(const char* bssid, const char* ssid, const char* auth, int32_t rssi, uint8_t channel);
    bool exportKmlSnapshot(char* outPath = nullptr, size_t outPathLen = 0);
#else
    bool isLogging() const { return false; }
    uint32_t loggedPoints() const { return 0; }
    const char* csvPath() const { return ""; }
    const char* kmlPath() const { return ""; }
#endif

  private:
    bool _initialized = false;
    bool _enabled = (ENABLE_MODULE_GPS != 0);

#if ENABLE_MODULE_GPS
    GpsDriver& _drv;
    StorageDriver& _storage;
    bool _logging = false;
    int32_t _lastError = 0;
    uint32_t _lastLogMs = 0;
    uint32_t _loggedPoints = 0;
    double _lastLat = 0.0;
    double _lastLon = 0.0;
    bool _hasLastLoggedCoord = false;
    StorageTarget _logTarget = StorageTarget::LITTLEFS;
    char _csvPath[64] = {};
    char _kmlPath[64] = {};
    bool _csvHeaderWritten = false;
    bool _kmlStarted = false;

    StorageTarget activeStorageTarget() const;
    bool ensureLogFiles();
    bool appendWigleRow(const char* mac, const char* ssid, const char* auth, int32_t rssi, uint8_t channel,
                        const char* typeTag);
    bool appendKmlPoint(const char* label, const GpsFixData& fix);
#endif
};
