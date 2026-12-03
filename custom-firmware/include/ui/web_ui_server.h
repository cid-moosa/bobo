#pragma once

#include <cstddef>
#include <cstdint>

#include "bus_manager.h"
#include "config.h"
#include "config_manager.h"
#include "drivers/storage_driver.h"
#include "module_interface.h"
#include "module_registry.h"
#include "modules/wifi_module.h"
#include "pin_guardrails.h"
#include "ui/display_menu.h"
#include "ui/mascot_animator.h"
#include "ui/serial_cli.h"
#include "ui/web_ui_lifecycle.h"

#ifndef SENTINEL_UI_MODULE_CONTROL_DEFINED
#define SENTINEL_UI_MODULE_CONTROL_DEFINED
struct UiModuleControl {
    IModule* module = nullptr;
    bool (*isBusy)(const void* ctx) = nullptr;
    size_t (*actionCount)(const void* ctx) = nullptr;
    const char* (*actionLabel)(const void* ctx, size_t idx) = nullptr;
    bool (*triggerAction)(void* ctx, size_t idx, char* outMsg, size_t outLen) = nullptr;
    bool (*executeCommand)(void* ctx, const char* cmd, char* outMsg, size_t outLen) = nullptr;
    void* ctx = nullptr;
};

template <typename T>
inline UiModuleControl makeUiModuleControl(T& mod) {
    UiModuleControl entry;
    entry.module = &mod;
    entry.ctx = &mod;
    entry.isBusy = [](const void* c) -> bool {
        return static_cast<const T*>(c)->isBusy();
    };
    entry.actionCount = [](const void* c) -> size_t {
        return static_cast<const T*>(c)->actionCount();
    };
    entry.actionLabel = [](const void* c, size_t idx) -> const char* {
        return static_cast<const T*>(c)->actionLabel(idx);
    };
    entry.triggerAction = [](void* c, size_t idx, char* outMsg, size_t outLen) -> bool {
        return static_cast<T*>(c)->triggerAction(idx, outMsg, outLen);
    };
    entry.executeCommand = [](void* c, const char* cmd, char* outMsg, size_t outLen) -> bool {
        return static_cast<T*>(c)->executeCommand(cmd, outMsg, outLen);
    };
    return entry;
}
#endif

#ifndef SENTINEL_UI_TELEMETRY_DEFINED
#define SENTINEL_UI_TELEMETRY_DEFINED
struct SystemTelemetry {
    uint16_t batteryMv = 0;
    uint8_t batteryPct = 0;
    bool lowBattery = false;
    uint16_t sleepTimeoutSec = 30;
    uint32_t sleepRemainingSec = 0;
    bool sleeping = false;
    uint32_t psramFreeKb = 0;
    uint32_t psramTotalKb = 0;
    uint32_t heapFreeKb = 0;
    char webUiUrl[40] = {};
};
#endif

class WebUiServer {
  public:
    static constexpr uint16_t DEFAULT_PORT = 80;
    static constexpr uint32_t HTTP_SESSION_WINDOW_MS = 15000;
    static constexpr uint32_t WS_BROADCAST_INTERVAL_MS = 1000;
    static constexpr uint32_t WS_MIRROR_MIN_INTERVAL_MS = 40;
    static constexpr size_t MAX_CONTROLS = ModuleRegistry::MAX_MODULES;

    WebUiServer();
    ~WebUiServer();

    WebUiServer(const WebUiServer&) = delete;
    WebUiServer& operator=(const WebUiServer&) = delete;

    void init(ModuleRegistry& registry,
              ConfigManager& config,
              WebUiLifecycle& lifecycle,
              MascotAnimator& mascot,
              const UiModuleControl* controls = nullptr,
              size_t controlCount = 0,
              uint16_t port = DEFAULT_PORT);

    void setControls(const UiModuleControl* controls, size_t controlCount);
    void setTelemetry(const SystemTelemetry& telemetry);
    void setStateMutex(void* mutexHandle);
    void setBusManager(BusManager* bus);
    void setStorageDriver(StorageDriver* storage);
    void setDisplayMenu(DisplayMenu* menu);
    void setSerialCli(SerialCli* cli);
    void setWifiModule(WifiModule* wifi);
    void onWifiCoexSuspend(bool suspendSoftAp);
    void scheduleReboot(uint32_t delayMs = 250);

    void tick(uint32_t nowMs);
    void shutdown();

    bool isRunning() const { return _running; }
    uint32_t clientCount() const { return _lastClientCount; }
    const char* ipAddress() const { return _ipStr; }

  private:
    bool lockState() const;
    void unlockState() const;
    const UiModuleControl* findControl(const char* id) const;

    bool startServer(uint32_t nowMs);
    void stopServer();
    void noteHttpActivity();
    uint32_t computeActiveClients(uint32_t nowMs) const;
    void broadcastStatusIfReady(uint32_t nowMs, bool force = false);

    ModuleRegistry* _registry = nullptr;
    ConfigManager* _config = nullptr;
    WebUiLifecycle* _lifecycle = nullptr;
    MascotAnimator* _mascot = nullptr;
    BusManager* _bus = nullptr;
    StorageDriver* _storage = nullptr;
    DisplayMenu* _displayMenu = nullptr;
    SerialCli* _serialCli = nullptr;
    WifiModule* _wifiMod = nullptr;
    void* _stateMutex = nullptr;

    UiModuleControl _controls[MAX_CONTROLS] = {};
    size_t _controlCount = 0;
    SystemTelemetry _telemetry = {};

    uint16_t _port = DEFAULT_PORT;
    bool _initialized = false;
    bool _running = false;
    uint32_t _lastHttpActivityMs = 0;
    bool _hasHttpActivity = false;
    uint32_t _lastBroadcastMs = 0;
    uint32_t _lastClientCount = 0;
    uint32_t _lastBroadcastRevision = 0;
    uint8_t _lastBroadcastScenario = 255U;
    uint8_t _lastBroadcastFrame = 255U;
    bool _lastBroadcastSleeping = false;
    bool _rebootPending = false;
    uint32_t _rebootAtMs = 0;
    char _ipStr[24] = "0.0.0.0";

    struct Impl;
    Impl* _impl = nullptr;
};
