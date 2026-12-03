#pragma once

#include <cstddef>
#include <cstdint>

#include "config.h"
#include "config_manager.h"
#include "drivers/display_driver.h"
#include "drivers/input_driver.h"
#include "module_interface.h"
#include "module_registry.h"
#include "pin_guardrails.h"
#include "ui/mascot_animator.h"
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

struct DisplayScreenSnapshot {
    char screen[20] = {};
    char title[24] = {};
    char rightTag[16] = {};
    char lines[8][36] = {};
    size_t lineCount = 0;
    int8_t selectedRow = -1;
    char feedback[64] = {};
};

class WifiModule;

class DisplayMenu {
  public:
    enum class Screen : uint8_t {
        HOME = 0,
        MAIN_MENU,
        MODULE_DETAIL,
        WIFI_SUITE,
        WIFI_SUBMENU,
        WIFI_SPECTRUM,
        WIFI_SNORTY,
        WIFI_WPS_CHOICE,
        WIFI_AP_AUDIT,
        WIFI_PROBES,
        WIFI_LAN_HOSTS,
        SETTINGS_MENU,
        SETTINGS_SLEEP,
        SETTINGS_BRIGHTNESS,
        MASCOT_THEATER,
        SETTINGS_MODULES,
        SETTINGS_PINS,
        PIN_EDIT
    };

    static constexpr size_t MAX_CONTROLS = ModuleRegistry::MAX_MODULES;
    static constexpr uint32_t TELEMETRY_REFRESH_MS = 250;

    DisplayMenu() = default;

    void init(DisplayDriver& display,
              InputDriver& input,
              ModuleRegistry& registry,
              ConfigManager& config,
              WebUiLifecycle& webUi,
              MascotAnimator& mascot,
              const UiModuleControl* controls = nullptr,
              size_t controlCount = 0);

    void setControls(const UiModuleControl* controls, size_t controlCount);
    void setTelemetry(const SystemTelemetry& telemetry);
    void setStateMutex(void* mutexHandle);
    void setWifiModule(WifiModule* wifi);

    void update(uint32_t nowMs);
    void render();
    void forceRedraw();

    bool injectEvent(NavEvent ev);
    void exportSnapshot(DisplayScreenSnapshot& out) const;
    uint32_t sleepRemainingSec() const;
    void resetIdleTimer(uint32_t nowMs);
    void showHome();
    void toggleWebUiFromHardware();
    uint32_t stateRevision() const { return _stateRevision; }

    Screen currentScreen() const { return _screen; }
    bool isDirty() const { return _dirty; }

  private:
    bool lockState() const;
    void unlockState() const;

    const UiModuleControl* findControl(const char* id) const;
    void handleEvent(NavEvent ev, uint32_t nowMs);
    void handleHomeEvent(NavEvent ev);
    void handleMainMenuEvent(NavEvent ev);
    void handleModuleDetailEvent(NavEvent ev);
    void handleWifiSuiteEvent(NavEvent ev);
    void handleWifiSubmenuEvent(NavEvent ev);
    void handleWifiSpectrumEvent(NavEvent ev);
    void handleWifiSnortyEvent(NavEvent ev);
    void handleWifiWpsChoiceEvent(NavEvent ev);
    void handleWifiListEvent(NavEvent ev);
    void handleSettingsMenuEvent(NavEvent ev);
    void handleSettingsSleepEvent(NavEvent ev);
    void handleSettingsBrightnessEvent(NavEvent ev);
    void handleMascotTheaterEvent(NavEvent ev);
    void handleSettingsModulesEvent(NavEvent ev);
    void handleSettingsPinsEvent(NavEvent ev);
    void handlePinEditEvent(NavEvent ev);

    void renderHome();
    void renderMainMenu();
    void renderModuleDetail();
    void renderWifiSuite();
    void renderWifiSubmenu();
    void renderWifiSpectrum();
    void renderWifiSnorty();
    void renderWifiWpsChoice();
    void renderWifiApAudit();
    void renderWifiProbes();
    void renderWifiLanHosts();
    void renderSettingsMenu();
    void renderSettingsSleep();
    void renderSettingsBrightness();
    void renderMascotTheater();
    void renderSettingsModules();
    void renderSettingsPins();
    void renderPinEdit();

    void drawHeader(const char* title, const char* rightTag = nullptr);
    void drawMenuSideMascot();
    MascotScenario currentSelectionScenario() const;
    void syncMascotForSelection(int moveDir, bool playMoveAnim);
    void setFeedback(const char* msg, uint32_t nowMs);
    size_t visibleModulesSnapshot(IModule** outMods, size_t maxCount) const;
    size_t allModulesSnapshot(IModule** outMods, size_t maxCount) const;
    bool hasAltNavigation() const;

    DisplayDriver* _display = nullptr;
    InputDriver* _input = nullptr;
    ModuleRegistry* _registry = nullptr;
    ConfigManager* _config = nullptr;
    WebUiLifecycle* _webUi = nullptr;
    MascotAnimator* _mascot = nullptr;
    WifiModule* _wifiMod = nullptr;
    void* _stateMutex = nullptr;

    UiModuleControl _controls[MAX_CONTROLS] = {};
    size_t _controlCount = 0;
    SystemTelemetry _telemetry = {};

    Screen _screen = Screen::HOME;
    bool _theaterFromSettings = false;
    uint8_t _wifiCategory = 0;
    bool _showWpsSecretOnOled = false;
    size_t _cursor = 0;
    size_t _scrollOffset = 0;
    size_t _subCursor = 0;
    size_t _subScroll = 0;

    char _selectedModId[24] = {};
    size_t _selectedPinIndex = 0;
    int8_t _candidateGpio = -1;

    char _feedback[64] = {};
    uint32_t _feedbackUntilMs = 0;
    uint32_t _lastNowMs = 0;
    uint32_t _lastActivityMs = 0;
    uint32_t _lastPeriodicRenderMs = 0;
    uint32_t _stateRevision = 1;
    bool _dirty = true;
};
