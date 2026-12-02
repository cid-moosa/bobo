#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "drivers/storage_driver.h"
#include "module_interface.h"

struct PortalCaptureRecord {
    uint32_t timestampMs = 0;
    char clientIp[16] = {};
    char fields[128] = {};
};

class PortalModule final : public IModule {
  public:
    static constexpr size_t MAX_TEMPLATES = 16;
    static constexpr size_t MAX_CAPTURES = 16;

    explicit PortalModule(StorageDriver& storage);
    ~PortalModule() override;

    PortalModule(const PortalModule&) = delete;
    PortalModule& operator=(const PortalModule&) = delete;

    const char* name() const override { return "Captive Portal"; }
    const char* id() const override { return "portal"; }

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

#if ENABLE_MODULE_PORTAL
    bool isPortalActive() const { return _active; }
    size_t captureCount() const { return _captureCount; }
    size_t templateCount() const { return _templateCount; }
    const char* activeSsid() const { return _ssid; }

    bool startPortal(const char* ssid = nullptr);
    void stopPortal();
    size_t refreshTemplates();
    bool selectTemplate(size_t index);
#else
    bool isPortalActive() const { return false; }
    size_t captureCount() const { return 0; }
    size_t templateCount() const { return 0; }
    const char* activeSsid() const { return ""; }
#endif

  private:
    bool _enabled = (ENABLE_MODULE_PORTAL != 0);

#if ENABLE_MODULE_PORTAL
    StorageDriver& _storage;
    bool _initialized = false;
    bool _connected = false;
    bool _active = false;
    int32_t _lastError = 0;
    char _ssid[33] = "Sentinel-Guest";
    char _templates[MAX_TEMPLATES][64] = {};
    size_t _templateCount = 0;
    size_t _selectedTemplate = 0;
    PortalCaptureRecord _captures[MAX_CAPTURES] = {};
    size_t _captureCount = 0;
    uint32_t _totalCaptures = 0;
    uint32_t _hitCount = 0;

    struct Impl;
    Impl* _impl = nullptr;

    void flushPendingCaptures();
#endif
};
