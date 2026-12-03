#pragma once

#include <cstddef>
#include <cstdint>

#include "bus_manager.h"
#include "config.h"
#include "config_manager.h"
#include "module_interface.h"
#include "module_registry.h"
#include "pin_guardrails.h"
#include "ui/mascot_animator.h"
#include "ui/web_ui_lifecycle.h"

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Stream.h>
#endif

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

class SerialCli {
  public:
    static constexpr size_t MAX_CONTROLS = ModuleRegistry::MAX_MODULES;
    static constexpr size_t LINE_BUF_SIZE = 192;

    using RebootCallback = void (*)(void* ctx);

    SerialCli() = default;

#if !defined(UNIT_TEST) && defined(ARDUINO)
    void init(Stream& io,
              ModuleRegistry& registry,
              ConfigManager& config,
              WebUiLifecycle& webUi,
              MascotAnimator& mascot,
              const UiModuleControl* controls = nullptr,
              size_t controlCount = 0);
#endif

    void init(ModuleRegistry& registry,
              ConfigManager& config,
              WebUiLifecycle& webUi,
              MascotAnimator& mascot,
              const UiModuleControl* controls = nullptr,
              size_t controlCount = 0);

    void setControls(const UiModuleControl* controls, size_t controlCount);
    void setTelemetry(const SystemTelemetry& telemetry);
    void setStateMutex(void* mutexHandle);
    void setBusManager(BusManager* bus);
    void setRebootCallback(RebootCallback cb, void* ctx = nullptr);

    void update();
    bool processCommand(const char* line, char* outBuf, size_t outBufLen);

  private:
    bool lockState() const;
    void unlockState() const;
    const UiModuleControl* findControl(const char* id) const;

    bool handleHelp(char* outBuf, size_t outBufLen) const;
    bool handleStatus(char* outBuf, size_t outBufLen) const;
    bool handleModules(char* outBuf, size_t outBufLen) const;
    bool handleModCommand(const char* args, char* outBuf, size_t outBufLen);
    bool handlePins(char* outBuf, size_t outBufLen) const;
    bool handlePinSet(const char* args, char* outBuf, size_t outBufLen);
    bool handlePinReset(char* outBuf, size_t outBufLen);
    bool handleSave(char* outBuf, size_t outBufLen);
    bool handleReboot(char* outBuf, size_t outBufLen);
    bool handleWebUi(const char* args, char* outBuf, size_t outBufLen);
    bool handleMascot(const char* args, char* outBuf, size_t outBufLen);
    bool handleSleep(const char* args, char* outBuf, size_t outBufLen);
    bool handleBrightness(const char* args, char* outBuf, size_t outBufLen);
    bool handleRgb(const char* args, char* outBuf, size_t outBufLen);

#if !defined(UNIT_TEST) && defined(ARDUINO)
    Stream* _io = nullptr;
#endif
    ModuleRegistry* _registry = nullptr;
    ConfigManager* _config = nullptr;
    WebUiLifecycle* _webUi = nullptr;
    MascotAnimator* _mascot = nullptr;
    BusManager* _bus = nullptr;
    void* _stateMutex = nullptr;

    RebootCallback _rebootCb = nullptr;
    void* _rebootCtx = nullptr;

    UiModuleControl _controls[MAX_CONTROLS] = {};
    size_t _controlCount = 0;
    SystemTelemetry _telemetry = {};

    char _lineBuf[LINE_BUF_SIZE] = {};
    size_t _lineLen = 0;
    bool _discardUntilEol = false;
};
