#include "ui/display_menu.h"

#include <cstdio>
#include <cstring>
#include <memory>

#include "modules/wifi_module.h"

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#endif

namespace {

constexpr const char* kEditablePinSignals[] = {
    "spi2Mosi", "spi2Sck",  "spi2Miso",
    "tftCs",    "tftDc",    "tftRst",   "tftBl",
    "sdCs",     "touchCs",
    "spi3Miso", "spi3Sck",  "spi3Mosi",
    "cc1101Cs", "cc1101Gdo0", "cc1101Gdo2",
    "nrf24Csn", "nrf24Ce",
    "i2cSda",   "i2cScl",
    "gpsTx",    "gpsRx",
    "irRx",     "irTx",
    "rgbLed",   "batAdc",
    "btnSel",   "btnUp",    "btnDown",  "encA", "encB",
    "nfcSpiCs", "nfcIrq",   "nfcRst",
};

constexpr size_t kEditablePinCount = sizeof(kEditablePinSignals) / sizeof(kEditablePinSignals[0]);
constexpr uint16_t kSleepPresetsSec[] = {10, 15, 30, 60, 120, 300, 0};
constexpr size_t kSleepPresetCount = sizeof(kSleepPresetsSec) / sizeof(kSleepPresetsSec[0]);
constexpr uint8_t kBrightnessLevels[] = {255, 192, 128, 64, 24};
constexpr const char* kBrightnessLabels[] = {"100%", "75%", "50%", "25%", "10%"};
constexpr size_t kBrightnessPresetCount = sizeof(kBrightnessLevels) / sizeof(kBrightnessLevels[0]);

void copyTruncated(char* dst, size_t dstLen, const char* src) {
    if (dst == nullptr || dstLen == 0) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    while (i + 1 < dstLen && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

size_t computeVisibleRows(uint16_t height, uint8_t headerPx, uint8_t rowHeightPx) {
    if (height <= headerPx + rowHeightPx) {
        return 1;
    }
    const size_t rows = static_cast<size_t>((height - headerPx) / rowHeightPx);
    return rows > 0 ? rows : 1;
}

void adjustScroll(size_t cursor, size_t visibleRows, size_t& scrollOffset) {
    if (visibleRows == 0) {
        scrollOffset = 0;
        return;
    }
    if (cursor < scrollOffset) {
        scrollOffset = cursor;
    } else if (cursor >= scrollOffset + visibleRows) {
        scrollOffset = cursor - visibleRows + 1;
    }
}

void appendSnapLine(DisplayScreenSnapshot& out, const char* txt) {
    if (out.lineCount >= 8U) {
        return;
    }
    copyTruncated(out.lines[out.lineCount], sizeof(out.lines[out.lineCount]), txt);
    ++out.lineCount;
}

bool stepCursor(NavEvent ev, size_t totalItems, size_t& cursor, int& outDir, bool hasAlt) {
    outDir = 0;
    if (totalItems == 0) {
        return false;
    }
    if (ev == NavEvent::UP) {
        cursor = (cursor == 0) ? (totalItems - 1U) : (cursor - 1U);
        outDir = -1;
        return true;
    }
    if (ev == NavEvent::DOWN || (ev == NavEvent::LONG_SELECT && !hasAlt)) {
        cursor = (cursor + 1U) % totalItems;
        outDir = 1;
        return true;
    }
    return false;
}

MascotScenario scenarioForModuleId(const char* id) {
    if (id == nullptr) {
        return MascotScenario::IDLE_CHILL;
    }
    if (std::strcmp(id, "wifi") == 0) return MascotScenario::SCAN_WIFI;
    if (std::strcmp(id, "portal") == 0) return MascotScenario::PORTAL_LURE;
    if (std::strcmp(id, "ble") == 0) return MascotScenario::SCAN_BLE;
    if (std::strcmp(id, "nrf24") == 0) return MascotScenario::RF_NRF24;
    if (std::strcmp(id, "subghz") == 0) return MascotScenario::RF_TX_SUBGHZ;
    if (std::strcmp(id, "ir") == 0) return MascotScenario::IR_BLAST;
    if (std::strcmp(id, "nfc") == 0) return MascotScenario::NFC_READ;
    if (std::strcmp(id, "usbhid") == 0) return MascotScenario::USB_HID;
    if (std::strcmp(id, "gps") == 0) return MascotScenario::GPS_SEARCH;
    return MascotScenario::IDLE_CHILL;
}

void formatClippedLabel(char* out, size_t outLen, const char* src, size_t maxChars) {
    copyTruncated(out, outLen, src);
    if (maxChars > 0 && maxChars < outLen && std::strlen(out) > maxChars) {
        out[maxChars] = '\0';
    }
}

void formatSleepTimeoutTag(uint16_t sec, char* out, size_t outLen) {
    if (sec == 0) {
        std::snprintf(out, outLen, "Never");
    } else {
        std::snprintf(out, outLen, "%us", static_cast<unsigned>(sec));
    }
}

}  // namespace

void DisplayMenu::init(DisplayDriver& display,
                       InputDriver& input,
                       ModuleRegistry& registry,
                       ConfigManager& config,
                       WebUiLifecycle& webUi,
                       MascotAnimator& mascot,
                       const UiModuleControl* controls,
                       size_t controlCount) {
    _display = &display;
    _input = &input;
    _registry = &registry;
    _config = &config;
    _webUi = &webUi;
    _mascot = &mascot;
    setControls(controls, controlCount);

    _screen = Screen::HOME;
    _theaterFromSettings = false;
    _cursor = 0;
    _scrollOffset = 0;
    _subCursor = 0;
    _subScroll = 0;
    _selectedModId[0] = '\0';
    _selectedPinIndex = 0;
    _candidateGpio = -1;
    _feedback[0] = '\0';
    _feedbackUntilMs = 0;
    _lastNowMs = 0;
    _lastActivityMs = 0;
    _dirty = true;
}

void DisplayMenu::setControls(const UiModuleControl* controls, size_t controlCount) {
    _controlCount = 0;
    if (controls == nullptr) {
        return;
    }
    const size_t limit = (controlCount < MAX_CONTROLS) ? controlCount : MAX_CONTROLS;
    for (size_t i = 0; i < limit; ++i) {
        if (controls[i].module != nullptr) {
            _controls[_controlCount++] = controls[i];
        }
    }
}

void DisplayMenu::setTelemetry(const SystemTelemetry& telemetry) {
    _telemetry = telemetry;
}

void DisplayMenu::setStateMutex(void* mutexHandle) {
    _stateMutex = mutexHandle;
}

void DisplayMenu::setWifiModule(WifiModule* wifi) {
    _wifiMod = wifi;
}

bool DisplayMenu::lockState() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_stateMutex != nullptr) {
        return xSemaphoreTake(static_cast<SemaphoreHandle_t>(_stateMutex),
                              pdMS_TO_TICKS(50)) == pdTRUE;
    }
#endif
    return true;
}

void DisplayMenu::unlockState() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_stateMutex != nullptr) {
        xSemaphoreGive(static_cast<SemaphoreHandle_t>(_stateMutex));
    }
#endif
}

const UiModuleControl* DisplayMenu::findControl(const char* id) const {
    if (id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (size_t i = 0; i < _controlCount; ++i) {
        if (_controls[i].module != nullptr && _controls[i].module->id() != nullptr &&
            std::strcmp(_controls[i].module->id(), id) == 0) {
            return &_controls[i];
        }
    }
    return nullptr;
}

bool DisplayMenu::hasAltNavigation() const {
    if (_input == nullptr) {
        return false;
    }
    return _input->hasDirectionButtons() || _input->hasEncoder();
}

void DisplayMenu::setFeedback(const char* msg, uint32_t nowMs) {
    copyTruncated(_feedback, sizeof(_feedback), msg);
    _feedbackUntilMs = nowMs + 2500U;
    _dirty = true;
    ++_stateRevision;
}

void DisplayMenu::forceRedraw() {
    _dirty = true;
    ++_stateRevision;
}

void DisplayMenu::resetIdleTimer(uint32_t nowMs) {
    _lastActivityMs = nowMs;
    if (_mascot != nullptr && _mascot->isSleeping()) {
        _mascot->setSleeping(false);
    }
    _dirty = true;
    ++_stateRevision;
}

void DisplayMenu::showHome() {
    _screen = Screen::HOME;
    _feedback[0] = '\0';
    if (_mascot != nullptr) {
        _mascot->setMenuPreview(false);
        _mascot->setSleeping(false);
    }
    _dirty = true;
    ++_stateRevision;
}

void DisplayMenu::toggleWebUiFromHardware() {
    if (_webUi == nullptr) {
        setFeedback("No WebUI ctrl", _lastNowMs);
        return;
    }
    if (_webUi->isActive()) {
        _webUi->requestDisable();
        setFeedback("WebUI: OFF", _lastNowMs);
        if (_mascot != nullptr && _screen == Screen::HOME) {
            _mascot->setMenuPreview(false);
            _mascot->setScenario(MascotScenario::OPTION_SELECT, true);
        }
    } else {
        const bool ok = _webUi->requestEnable(WebUiTriggerSource::FROM_DISPLAY_MENU);
        setFeedback(ok ? "WebUI:192.168.4.1" : "WebUI blocked", _lastNowMs);
        if (_mascot != nullptr && _screen == Screen::HOME) {
            _mascot->setMenuPreview(false);
            _mascot->setScenario(ok ? MascotScenario::WEBUI_ONLINE : MascotScenario::ALERT_ERROR, true);
        }
    }
}

uint32_t DisplayMenu::sleepRemainingSec() const {
    if (_config == nullptr || _mascot == nullptr) {
        return 0;
    }
    const uint16_t timeoutSec = _config->sleepTimeoutSec();
    if (timeoutSec == 0 || _mascot->isSleeping() || _screen != Screen::HOME ||
        _mascot->isOneShot() || _mascot->hasActiveModule()) {
        return 0;
    }
    const uint32_t timeoutMs = static_cast<uint32_t>(timeoutSec) * 1000UL;
    const uint32_t elapsed = static_cast<uint32_t>(_lastNowMs - _lastActivityMs);
    if (elapsed >= timeoutMs) {
        return 0;
    }
    return (timeoutMs - elapsed + 999UL) / 1000UL;
}

size_t DisplayMenu::visibleModulesSnapshot(IModule** outMods, size_t maxCount) const {
    if (_registry == nullptr || outMods == nullptr || maxCount == 0) {
        return 0;
    }
    return _registry->getVisibleModules(outMods, maxCount);
}

size_t DisplayMenu::allModulesSnapshot(IModule** outMods, size_t maxCount) const {
    if (_registry == nullptr || outMods == nullptr || maxCount == 0) {
        return 0;
    }
    return _registry->getAllModules(outMods, maxCount);
}

MascotScenario DisplayMenu::currentSelectionScenario() const {
    switch (_screen) {
        case Screen::HOME:
            return (_mascot != nullptr) ? _mascot->currentScenario() : MascotScenario::IDLE_CHILL;
        case Screen::MAIN_MENU: {
            if (_cursor == 0) {
                return MascotScenario::MENU_BACK;
            }
            if (_cursor == 1) {
                return MascotScenario::WEBUI_ONLINE;
            }
            IModule* vis[ModuleRegistry::MAX_MODULES] = {nullptr};
            const size_t visCount = visibleModulesSnapshot(vis, ModuleRegistry::MAX_MODULES);
            if (_cursor <= visCount + 1U) {
                return scenarioForModuleId(vis[_cursor - 2U]->id());
            }
            const size_t sysIdx = _cursor - 2U - visCount;
            if (sysIdx == 0) return MascotScenario::SETTINGS_GEAR;
            if (sysIdx == 1) return MascotScenario::SUCCESS_HAPPY;
            return MascotScenario::SLEEP;
        }
        case Screen::MODULE_DETAIL:
            return (_subCursor == 0) ? MascotScenario::MENU_BACK
                                     : scenarioForModuleId(_selectedModId);
        case Screen::WIFI_SUITE:
            if (_subCursor == 0) return MascotScenario::MENU_BACK;
            if (_subCursor == 2) return MascotScenario::DEAUTH_ALERT;
            if (_subCursor == 3) return MascotScenario::WPS_PAIRING;
            if (_subCursor == 4) return MascotScenario::LAN_SCAN;
            if (_subCursor == 5) return MascotScenario::SNORTY_SCAN;
            return MascotScenario::SCAN_WIFI;
        case Screen::WIFI_SUBMENU:
            if (_subCursor == 0) return MascotScenario::MENU_BACK;
            if (_wifiCategory == 0 && _subCursor == 4) return MascotScenario::SNORTY_SCAN;
            if (_wifiCategory == 1) {
                return (_subCursor == 3) ? MascotScenario::DEAUTH_ALERT : MascotScenario::SCAN_WIFI;
            }
            if (_wifiCategory == 2) return MascotScenario::WPS_PAIRING;
            if (_wifiCategory == 3) return MascotScenario::LAN_SCAN;
            return MascotScenario::SCAN_WIFI;
        case Screen::WIFI_SPECTRUM:
        case Screen::WIFI_AP_AUDIT:
        case Screen::WIFI_PROBES:
            return (_subCursor == 0) ? MascotScenario::MENU_BACK : MascotScenario::SCAN_WIFI;
        case Screen::WIFI_SNORTY:
            if (_subCursor == 0) return MascotScenario::MENU_BACK;
            if (_wifiMod != nullptr && _wifiMod->deauthAlert().alertActive) {
                return MascotScenario::DEAUTH_ALERT;
            }
            return MascotScenario::SNORTY_SCAN;
        case Screen::WIFI_WPS_CHOICE:
            return (_subCursor == 0) ? MascotScenario::MENU_BACK : MascotScenario::SNORTY_HAPPY;
        case Screen::WIFI_LAN_HOSTS:
            return (_subCursor == 0) ? MascotScenario::MENU_BACK : MascotScenario::LAN_SCAN;
        case Screen::SETTINGS_MENU:
            if (_subCursor == 0) return MascotScenario::MENU_BACK;
            if (_subCursor == 1) return MascotScenario::SLEEP;
            if (_subCursor == 2 || _subCursor == 3) return MascotScenario::SETTINGS_GEAR;
            if (_subCursor == 4) return MascotScenario::SUCCESS_HAPPY;
            if (_subCursor == 5) return MascotScenario::FILES_BROWSE;
            return MascotScenario::CLI_TERMINAL;
        case Screen::SETTINGS_SLEEP:
            if (_subCursor == 0) return MascotScenario::MENU_BACK;
            if (_subCursor == kSleepPresetCount + 1U) return MascotScenario::SLEEP;
            return (kSleepPresetsSec[_subCursor - 1U] == 0) ? MascotScenario::IDLE_CHILL
                                                            : MascotScenario::SLEEP;
        case Screen::SETTINGS_BRIGHTNESS:
            return (_subCursor == 0) ? MascotScenario::MENU_BACK : MascotScenario::SETTINGS_GEAR;
        case Screen::MASCOT_THEATER:
            if (_subCursor == 0) return MascotScenario::MENU_BACK;
            if (_subCursor == 1) return MascotScenario::IDLE_CHILL;
            return MascotAnimator::scenarioMeta(_subCursor - 2U).id;
        case Screen::SETTINGS_MODULES: {
            if (_subCursor == 0) return MascotScenario::MENU_BACK;
            IModule* mods[ModuleRegistry::MAX_MODULES] = {nullptr};
            const size_t modCount = allModulesSnapshot(mods, ModuleRegistry::MAX_MODULES);
            if (_subCursor <= modCount && mods[_subCursor - 1U] != nullptr) {
                return scenarioForModuleId(mods[_subCursor - 1U]->id());
            }
            return MascotScenario::SETTINGS_GEAR;
        }
        case Screen::SETTINGS_PINS:
            if (_subCursor == 0) return MascotScenario::MENU_BACK;
            if (_subCursor > kEditablePinCount) return MascotScenario::ALERT_ERROR;
            return MascotScenario::SETTINGS_GEAR;
        case Screen::PIN_EDIT:
            return (_subCursor == 0) ? MascotScenario::MENU_BACK : MascotScenario::SETTINGS_GEAR;
    }
    return MascotScenario::IDLE_CHILL;
}

void DisplayMenu::syncMascotForSelection(int moveDir, bool playMoveAnim) {
    if (_mascot == nullptr) {
        return;
    }
    if (_screen == Screen::HOME) {
        _mascot->setMenuPreview(false);
        return;
    }
    const MascotScenario target = currentSelectionScenario();
    if (!playMoveAnim) {
        _mascot->setMenuPreview(true, target);
        return;
    }
    MascotScenario hop = MascotScenario::OPTION_SELECT;
    if (moveDir > 0) {
        hop = MascotScenario::MENU_HOP_NEXT;
    } else if (moveDir < 0) {
        hop = MascotScenario::MENU_HOP_PREV;
    }
    _mascot->playTransitionThenLoop(hop, target);
}

void DisplayMenu::update(uint32_t nowMs) {
    bool needRender = false;
    if (lockState()) {
        _lastNowMs = nowMs;

        if (_feedback[0] != '\0' && static_cast<int32_t>(nowMs - _feedbackUntilMs) >= 0) {
            _feedback[0] = '\0';
            _dirty = true;
            ++_stateRevision;
        }

        if (_input != nullptr) {
            for (int processed = 0; processed < 8; ++processed) {
                const NavEvent ev = _input->pollEvent();
                if (ev == NavEvent::NONE) {
                    break;
                }
                handleEvent(ev, nowMs);
            }
        }

        // Only count idle time while parked on HOME in steady state (post-boot, no active module)
        if (_mascot != nullptr) {
            const bool prevSleep = _mascot->isSleeping();
            if (_screen != Screen::HOME || _mascot->isOneShot() || _mascot->hasActiveModule() ||
                _mascot->isMenuPreview()) {
                _lastActivityMs = nowMs;
            } else if (_config != nullptr) {
                const uint16_t timeoutSec = _config->sleepTimeoutSec();
                if (timeoutSec == 0) {
                    if (_mascot->isSleeping()) {
                        _mascot->setSleeping(false);
                    }
                    _lastActivityMs = nowMs;
                } else {
                    const uint32_t timeoutMs = static_cast<uint32_t>(timeoutSec) * 1000UL;
                    if (static_cast<uint32_t>(nowMs - _lastActivityMs) >= timeoutMs) {
                        _mascot->setSleeping(true);
                    }
                }
            }
            if (_mascot->isSleeping() != prevSleep) {
                ++_stateRevision;
            }

            if (_mascot->isDirty()) {
                _dirty = true;
                _mascot->clearDirty();
            }
        }

        if (_wifiMod != nullptr && _wifiMod->hasPendingWpsPrompt()) {
            _wifiMod->clearWpsPromptFlag();
            _screen = Screen::WIFI_WPS_CHOICE;
            _wifiCategory = 2;
            _subCursor = 1;
            _subScroll = 0;
            _showWpsSecretOnOled = false;
            _lastActivityMs = nowMs;
            if (_mascot != nullptr) {
                _mascot->setSleeping(false);
                _mascot->setMenuPreview(true, MascotScenario::SNORTY_HAPPY);
            }
            setFeedback("WPS OK! View?", nowMs);
        }

        if (static_cast<uint32_t>(nowMs - _lastPeriodicRenderMs) >= TELEMETRY_REFRESH_MS) {
            _lastPeriodicRenderMs = nowMs;
            if (_screen == Screen::HOME || _screen == Screen::MODULE_DETAIL ||
                _screen == Screen::WIFI_SUITE || _screen == Screen::WIFI_SUBMENU ||
                _screen == Screen::WIFI_SPECTRUM || _screen == Screen::WIFI_SNORTY ||
                _screen == Screen::WIFI_WPS_CHOICE || _screen == Screen::WIFI_AP_AUDIT ||
                _screen == Screen::WIFI_PROBES || _screen == Screen::WIFI_LAN_HOSTS) {
                _dirty = true;
            }
        }

        needRender = _dirty;
        unlockState();
    }

    if (needRender) {
        render();
    }
}

bool DisplayMenu::injectEvent(NavEvent ev) {
    if (ev == NavEvent::NONE) {
        return false;
    }
    if (!lockState()) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    const uint32_t nowMs = millis();
#else
    const uint32_t nowMs = _lastNowMs;
#endif
    handleEvent(ev, nowMs);
    _dirty = true;
    ++_stateRevision;
    unlockState();
#if defined(UNIT_TEST) || !defined(ARDUINO)
    render();
#endif
    return true;
}

void DisplayMenu::handleEvent(NavEvent ev, uint32_t nowMs) {
    _lastNowMs = nowMs;
    _lastActivityMs = nowMs;
    if (ev == NavEvent::NONE) {
        return;
    }

    const bool wasSleeping = (_mascot != nullptr && _mascot->isSleeping());
    if (_mascot != nullptr && wasSleeping) {
        _mascot->setSleeping(false);
    }

    switch (_screen) {
        case Screen::HOME:
            if (wasSleeping && (ev == NavEvent::UP || ev == NavEvent::DOWN)) {
                _mascot->setMenuPreview(false);
                _mascot->setScenario(MascotScenario::OPTION_SELECT, true);
                _dirty = true;
                ++_stateRevision;
                return;
            }
            handleHomeEvent(ev);
            break;
        case Screen::MAIN_MENU: handleMainMenuEvent(ev); break;
        case Screen::MODULE_DETAIL: handleModuleDetailEvent(ev); break;
        case Screen::WIFI_SUITE: handleWifiSuiteEvent(ev); break;
        case Screen::WIFI_SUBMENU: handleWifiSubmenuEvent(ev); break;
        case Screen::WIFI_SPECTRUM: handleWifiSpectrumEvent(ev); break;
        case Screen::WIFI_SNORTY: handleWifiSnortyEvent(ev); break;
        case Screen::WIFI_WPS_CHOICE: handleWifiWpsChoiceEvent(ev); break;
        case Screen::WIFI_AP_AUDIT:
        case Screen::WIFI_PROBES:
        case Screen::WIFI_LAN_HOSTS: handleWifiListEvent(ev); break;
        case Screen::SETTINGS_MENU: handleSettingsMenuEvent(ev); break;
        case Screen::SETTINGS_SLEEP: handleSettingsSleepEvent(ev); break;
        case Screen::SETTINGS_BRIGHTNESS: handleSettingsBrightnessEvent(ev); break;
        case Screen::MASCOT_THEATER: handleMascotTheaterEvent(ev); break;
        case Screen::SETTINGS_MODULES: handleSettingsModulesEvent(ev); break;
        case Screen::SETTINGS_PINS: handleSettingsPinsEvent(ev); break;
        case Screen::PIN_EDIT: handlePinEditEvent(ev); break;
    }
    _dirty = true;
    ++_stateRevision;
}

void DisplayMenu::handleHomeEvent(NavEvent ev) {
    if (ev == NavEvent::LONG_SELECT) {
        toggleWebUiFromHardware();
        return;
    }
    if (ev == NavEvent::SELECT) {
        IModule* vis[ModuleRegistry::MAX_MODULES] = {nullptr};
        const size_t visCount = visibleModulesSnapshot(vis, ModuleRegistry::MAX_MODULES);
        const size_t totalItems = 1U + visCount + 4U;
        _screen = Screen::MAIN_MENU;
        _cursor = (totalItems > 1U) ? 1U : 0U;
        _scrollOffset = 0;
        syncMascotForSelection(0, true);
    }
}

void DisplayMenu::handleMainMenuEvent(NavEvent ev) {
    IModule* visible[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t visCount = visibleModulesSnapshot(visible, ModuleRegistry::MAX_MODULES);
    const size_t totalItems = 1U + visCount + 4U;  // Back + WebUI + visible mods + Settings/Anim/Sleep

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::HOME;
        syncMascotForSelection(0, false);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _cursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_cursor == 0) {
        _screen = Screen::HOME;
        if (_mascot != nullptr) {
            _mascot->setMenuPreview(false);
            _mascot->setScenario(MascotScenario::MENU_BACK, true);
        }
        return;
    }

    if (_cursor == 1) {
        toggleWebUiFromHardware();
        syncMascotForSelection(0, true);
        return;
    }

    if (_cursor <= visCount + 1U) {
        IModule* selected = visible[_cursor - 2U];
        if (selected != nullptr && selected->id() != nullptr) {
            copyTruncated(_selectedModId, sizeof(_selectedModId), selected->id());
            if (std::strcmp(_selectedModId, "wifi") == 0 && _wifiMod != nullptr) {
                _screen = Screen::WIFI_SUITE;
                _wifiCategory = 0;
                _subCursor = 1;
                _subScroll = 0;
                syncMascotForSelection(0, true);
                return;
            }
            const UiModuleControl* ctrl = findControl(_selectedModId);
            const size_t actCount = (ctrl != nullptr && ctrl->actionCount != nullptr)
                                        ? ctrl->actionCount(ctrl->ctx)
                                        : 0;
            _screen = Screen::MODULE_DETAIL;
            _subCursor = (actCount > 0) ? 1U : 0U;
            _subScroll = 0;
            syncMascotForSelection(0, true);
        }
        return;
    }

    const size_t sysIdx = _cursor - 2U - visCount;
    if (sysIdx == 0) {
        _screen = Screen::SETTINGS_MENU;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    } else if (sysIdx == 1) {
        _theaterFromSettings = false;
        _screen = Screen::MASCOT_THEATER;
        _subCursor = 2;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    } else {
        _screen = Screen::HOME;
        if (_mascot != nullptr) {
            _mascot->setMenuPreview(false);
            _mascot->setSleeping(true);
        }
    }
}

void DisplayMenu::handleModuleDetailEvent(NavEvent ev) {
    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::MAIN_MENU;
        syncMascotForSelection(-1, true);
        return;
    }

    const UiModuleControl* ctrl = findControl(_selectedModId);
    const size_t actCount = (ctrl != nullptr && ctrl->actionCount != nullptr)
                                ? ctrl->actionCount(ctrl->ctx)
                                : 0;
    const size_t totalItems = 1U + actCount;  // 0: < Back, 1..actCount: Actions

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor == 0) {
        _screen = Screen::MAIN_MENU;
        syncMascotForSelection(-1, true);
        return;
    }

    if (ctrl != nullptr && ctrl->triggerAction != nullptr) {
        char msg[64] = {};
        const bool ok = ctrl->triggerAction(ctrl->ctx, _subCursor - 1U, msg, sizeof(msg));
        if (msg[0] != '\0') {
            setFeedback(msg, _lastNowMs);
        } else {
            setFeedback(ok ? "Action OK" : "Action failed", _lastNowMs);
        }
        if (_mascot != nullptr) {
            _mascot->playTransitionThenLoop(
                ok ? MascotScenario::OPTION_SELECT : MascotScenario::ALERT_ERROR,
                scenarioForModuleId(_selectedModId));
        }
    }
}

void DisplayMenu::handleWifiSuiteEvent(NavEvent ev) {
    constexpr size_t totalItems = 6U;  // Back, Scanners, Monitors, WPS Setup, LAN Tools, Snorty Advisor

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::MAIN_MENU;
        syncMascotForSelection(-1, true);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor == 0) {
        _screen = Screen::MAIN_MENU;
        syncMascotForSelection(-1, true);
    } else if (_subCursor == 5) {
        if (_wifiMod != nullptr) {
            _wifiMod->startSnorty();
        }
        _screen = Screen::WIFI_SNORTY;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    } else {
        _wifiCategory = static_cast<uint8_t>(_subCursor - 1U);
        _screen = Screen::WIFI_SUBMENU;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    }
}

void DisplayMenu::handleWifiSubmenuEvent(NavEvent ev) {
    size_t totalItems = 4U;
    if (_wifiCategory == 0) totalItems = 5U;
    else if (_wifiCategory == 1) totalItems = 6U;
    else if (_wifiCategory == 2) totalItems = 4U;
    else totalItems = 3U;

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::WIFI_SUITE;
        _subCursor = 1U + _wifiCategory;
        _subScroll = 0;
        syncMascotForSelection(-1, true);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor == 0 || _wifiMod == nullptr) {
        _screen = Screen::WIFI_SUITE;
        _subCursor = 1U + _wifiCategory;
        _subScroll = 0;
        syncMascotForSelection(-1, true);
        return;
    }

    if (_wifiCategory == 0) {
        if (_subCursor == 1) {
            const bool ok = _wifiMod->startScan();
            setFeedback(ok ? "AP Scan started" : "Scan failed", _lastNowMs);
            _screen = Screen::WIFI_AP_AUDIT;
            _subCursor = 0;
            _subScroll = 0;
        } else if (_subCursor == 2) {
            _screen = Screen::WIFI_AP_AUDIT;
            _subCursor = 0;
            _subScroll = 0;
        } else if (_subCursor == 3) {
            if (_wifiMod->apCount() == 0) {
                _wifiMod->startScan();
            }
            _screen = Screen::WIFI_SPECTRUM;
            _subCursor = 0;
            _subScroll = 0;
        } else if (_subCursor == 4) {
            _wifiMod->startSnorty();
            _screen = Screen::WIFI_SNORTY;
            _subCursor = 1;
            _subScroll = 0;
        }
        syncMascotForSelection(0, true);
        return;
    }

    if (_wifiCategory == 1) {
        char msg[64] = {};
        if (_subCursor == 1) {
            _wifiMod->triggerAction(1, msg, sizeof(msg));
            setFeedback(msg, _lastNowMs);
        } else if (_subCursor == 2) {
            _wifiMod->triggerAction(2, msg, sizeof(msg));
            setFeedback(msg, _lastNowMs);
        } else if (_subCursor == 3) {
            const WifiDeauthAlert da = _wifiMod->deauthAlert();
            if (da.alertActive) {
                _wifiMod->clearDeauthAlert();
                setFeedback("Deauth Alert Cleared", _lastNowMs);
            } else {
                std::snprintf(msg, sizeof(msg), "Deauth tot:%lu", static_cast<unsigned long>(da.totalAlerts));
                setFeedback(msg, _lastNowMs);
            }
        } else if (_subCursor == 4) {
            _screen = Screen::WIFI_PROBES;
            _subCursor = 0;
            _subScroll = 0;
        } else if (_subCursor == 5) {
            _wifiMod->executeCommand("clear", msg, sizeof(msg));
            setFeedback(msg, _lastNowMs);
        }
        syncMascotForSelection(0, true);
        return;
    }

    if (_wifiCategory == 2) {
        if (_subCursor == 1) {
            char msg[64] = {};
            _wifiMod->triggerAction(4, msg, sizeof(msg));
            setFeedback(msg, _lastNowMs);
        } else if (_subCursor == 2) {
            _screen = Screen::WIFI_WPS_CHOICE;
            _showWpsSecretOnOled = false;
            _subCursor = 1;
            _subScroll = 0;
        } else if (_subCursor == 3) {
            _wifiMod->clearWpsTempRam();
            setFeedback("WPS RAM wiped", _lastNowMs);
        }
        syncMascotForSelection(0, true);
        return;
    }

    if (_wifiCategory == 3) {
        if (_subCursor == 1) {
            if (_wifiMod->isLanScanning()) {
                _wifiMod->stopLanScan();
                setFeedback("LAN scan stopped", _lastNowMs);
            } else {
                const bool ok = _wifiMod->startLanScan();
                setFeedback(ok ? "LAN Scan started" : "Connect STA 1st", _lastNowMs);
                if (ok) {
                    _screen = Screen::WIFI_LAN_HOSTS;
                    _subCursor = 0;
                    _subScroll = 0;
                }
            }
        } else if (_subCursor == 2) {
            _screen = Screen::WIFI_LAN_HOSTS;
            _subCursor = 0;
            _subScroll = 0;
        }
        syncMascotForSelection(0, true);
    }
}

void DisplayMenu::handleWifiSpectrumEvent(NavEvent ev) {
    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::WIFI_SUBMENU;
        _wifiCategory = 0;
        _subCursor = 3;
        _subScroll = 0;
        syncMascotForSelection(-1, true);
        return;
    }
    int dir = 0;
    if (stepCursor(ev, 2U, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }
    if (_subCursor == 0) {
        _screen = Screen::WIFI_SUBMENU;
        _wifiCategory = 0;
        _subCursor = 3;
        _subScroll = 0;
        syncMascotForSelection(-1, true);
    } else if (_wifiMod != nullptr) {
        const bool ok = _wifiMod->startScan();
        setFeedback(ok ? "Rescanning ch..." : "Scan busy/err", _lastNowMs);
    }
}

void DisplayMenu::handleWifiSnortyEvent(NavEvent ev) {
    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        if (_wifiMod != nullptr) {
            _wifiMod->stopSnorty();
        }
        _screen = Screen::WIFI_SUITE;
        _subCursor = 5;
        _subScroll = 0;
        syncMascotForSelection(-1, true);
        return;
    }
    int dir = 0;
    if (stepCursor(ev, 3U, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }
    if (_subCursor == 0) {
        if (_wifiMod != nullptr) {
            _wifiMod->stopSnorty();
        }
        _screen = Screen::WIFI_SUITE;
        _subCursor = 5;
        _subScroll = 0;
        syncMascotForSelection(-1, true);
    } else if (_subCursor == 1 && _wifiMod != nullptr) {
        if (!_wifiMod->selectNextSnortyTarget()) {
            setFeedback("No APs cached", _lastNowMs);
        }
    } else if (_wifiMod != nullptr) {
        _wifiMod->startScan();
        setFeedback("Rescanning APs", _lastNowMs);
    }
}

void DisplayMenu::handleWifiWpsChoiceEvent(NavEvent ev) {
    constexpr size_t totalItems = 4U;  // Back, Show on Display, Open in Web UI, Clear & Exit
    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        if (_wifiMod != nullptr && !_wifiMod->wpsResult().savedToSd) {
            _wifiMod->clearWpsTempRam();
        }
        _showWpsSecretOnOled = false;
        _screen = Screen::WIFI_SUBMENU;
        _wifiCategory = 2;
        _subCursor = 2;
        _subScroll = 0;
        syncMascotForSelection(-1, true);
        return;
    }
    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }
    if (_subCursor == 0 || _subCursor == 3) {
        if (_wifiMod != nullptr && (_subCursor == 3 || !_wifiMod->wpsResult().savedToSd)) {
            _wifiMod->clearWpsTempRam();
        }
        _showWpsSecretOnOled = false;
        _screen = Screen::WIFI_SUBMENU;
        _wifiCategory = 2;
        _subCursor = 2;
        _subScroll = 0;
        setFeedback(_subCursor == 3 ? "WPS RAM wiped" : "Closed", _lastNowMs);
        syncMascotForSelection(-1, true);
    } else if (_subCursor == 1) {
        _showWpsSecretOnOled = !_showWpsSecretOnOled;
        setFeedback(_showWpsSecretOnOled ? "Showing key" : "Key hidden", _lastNowMs);
    } else if (_subCursor == 2) {
        if (_webUi != nullptr && !_webUi->isActive()) {
            _webUi->requestEnable(WebUiTriggerSource::FROM_DISPLAY_MENU);
        }
        setFeedback("AP:192.168.4.1", _lastNowMs);
    }
}

void DisplayMenu::handleWifiListEvent(NavEvent ev) {
    size_t count = 0;
    if (_wifiMod != nullptr) {
        if (_screen == Screen::WIFI_AP_AUDIT) {
            count = _wifiMod->apCount();
        } else if (_screen == Screen::WIFI_PROBES) {
            WifiClientProbe tmp[WifiModule::MAX_CLIENTS] = {};
            count = _wifiMod->copyClientProbes(tmp, WifiModule::MAX_CLIENTS);
        } else if (_screen == Screen::WIFI_LAN_HOSTS) {
            WifiLanHost tmp[WifiModule::MAX_LAN_HOSTS] = {};
            count = _wifiMod->copyLanHosts(tmp, WifiModule::MAX_LAN_HOSTS);
        }
    }
    const size_t totalItems = 1U + count;

    auto goBack = [this]() {
        if (_screen == Screen::WIFI_AP_AUDIT) _wifiCategory = 0;
        else if (_screen == Screen::WIFI_PROBES) _wifiCategory = 1;
        else _wifiCategory = 3;
        _screen = Screen::WIFI_SUBMENU;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(-1, true);
    };

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        goBack();
        return;
    }
    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }
    if (_subCursor == 0) {
        goBack();
        return;
    }
    if (_screen == Screen::WIFI_AP_AUDIT && _wifiMod != nullptr && _subCursor >= 1U) {
        _wifiMod->startSnorty(static_cast<int32_t>(_subCursor - 1U));
        _screen = Screen::WIFI_SNORTY;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    }
}

void DisplayMenu::handleSettingsMenuEvent(NavEvent ev) {
    constexpr size_t totalItems = 7U;  // Back, Sleep Timer, Brightness, RGB, Animations, Modules, Pins

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::MAIN_MENU;
        syncMascotForSelection(-1, true);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor == 0) {
        _screen = Screen::MAIN_MENU;
        syncMascotForSelection(-1, true);
    } else if (_subCursor == 1) {
        _screen = Screen::SETTINGS_SLEEP;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    } else if (_subCursor == 2) {
        _screen = Screen::SETTINGS_BRIGHTNESS;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    } else if (_subCursor == 3) {
        if (_config != nullptr) {
            const bool nextRgb = !_config->rgbLedEnabled();
            const bool ok = _config->setRgbLedEnabled(nextRgb) && _config->save();
            char msg[40] = {};
            std::snprintf(msg, sizeof(msg), "RGB:%s%s", nextRgb ? "ON" : "OFF", ok ? " [OK]" : "");
            setFeedback(msg, _lastNowMs);
        }
        syncMascotForSelection(0, true);
    } else if (_subCursor == 4) {
        _theaterFromSettings = true;
        _screen = Screen::MASCOT_THEATER;
        _subCursor = 2;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    } else if (_subCursor == 5) {
        _screen = Screen::SETTINGS_MODULES;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    } else {
        _screen = Screen::SETTINGS_PINS;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    }
}

void DisplayMenu::handleSettingsSleepEvent(NavEvent ev) {
    const size_t totalItems = 1U + kSleepPresetCount + 1U;  // Back + presets + Sleep Now

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::SETTINGS_MENU;
        _subCursor = 1;
        syncMascotForSelection(-1, true);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor == 0) {
        _screen = Screen::SETTINGS_MENU;
        _subCursor = 1;
        syncMascotForSelection(-1, true);
        return;
    }
    if (_subCursor == kSleepPresetCount + 1U) {
        _screen = Screen::HOME;
        if (_mascot != nullptr) {
            _mascot->setMenuPreview(false);
            _mascot->setSleeping(true);
        }
        return;
    }

    const uint16_t chosenSec = kSleepPresetsSec[_subCursor - 1U];
    if (_config != nullptr) {
        const bool ok = _config->setSleepTimeoutSec(chosenSec) && _config->save();
        char tag[16] = {};
        formatSleepTimeoutTag(chosenSec, tag, sizeof(tag));
        char msg[40] = {};
        std::snprintf(msg, sizeof(msg), "Sleep: %s%s", tag, ok ? " [SAVED]" : "");
        setFeedback(msg, _lastNowMs);
    }
    syncMascotForSelection(0, true);
}

void DisplayMenu::handleSettingsBrightnessEvent(NavEvent ev) {
    const size_t totalItems = 1U + kBrightnessPresetCount;

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::SETTINGS_MENU;
        _subCursor = 2;
        syncMascotForSelection(-1, true);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor == 0) {
        _screen = Screen::SETTINGS_MENU;
        _subCursor = 2;
        syncMascotForSelection(-1, true);
        return;
    }

    const size_t idx = _subCursor - 1U;
    if (idx < kBrightnessPresetCount && _config != nullptr) {
        const uint8_t level = kBrightnessLevels[idx];
        const bool ok = _config->setDisplayBrightness(level) && _config->save();
        if (_display != nullptr && _display->isConnected()) {
            _display->setBacklight(level);
        }
        char msg[40] = {};
        std::snprintf(msg, sizeof(msg), "Bright: %s%s", kBrightnessLabels[idx], ok ? " [OK]" : "");
        setFeedback(msg, _lastNowMs);
    }
    syncMascotForSelection(0, true);
}

void DisplayMenu::handleMascotTheaterEvent(NavEvent ev) {
    const size_t scCount = MascotAnimator::scenarioCount();
    const size_t totalItems = 2U + scCount;  // 0: < Back, 1: Auto Mode, 2..: Scenarios
    const Screen parentScreen = _theaterFromSettings ? Screen::SETTINGS_MENU : Screen::MAIN_MENU;
    const size_t parentCursor = _theaterFromSettings ? 4U : _cursor;

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = parentScreen;
        if (_theaterFromSettings) _subCursor = parentCursor;
        syncMascotForSelection(-1, true);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor == 0) {
        _screen = parentScreen;
        if (_theaterFromSettings) _subCursor = parentCursor;
        syncMascotForSelection(-1, true);
        return;
    }
    if (_subCursor == 1) {
        if (_mascot != nullptr) {
            _mascot->setMenuPreview(false);
            _mascot->setSleeping(false);
            _mascot->setScenario(MascotScenario::OPTION_SELECT, true);
        }
        setFeedback("Mascot: AUTO", _lastNowMs);
        return;
    }

    const MascotScenarioMeta& meta = MascotAnimator::scenarioMeta(_subCursor - 2U);
    if (_mascot != nullptr) {
        _mascot->playTransitionThenLoop(MascotScenario::OPTION_SELECT, meta.id);
    }
    setFeedback(meta.statusText, _lastNowMs);
}

void DisplayMenu::handleSettingsModulesEvent(NavEvent ev) {
    IModule* mods[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t modCount = allModulesSnapshot(mods, ModuleRegistry::MAX_MODULES);
    const size_t totalItems = 1U + modCount;  // 0: < Back, 1..: Modules

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::SETTINGS_MENU;
        _subCursor = 5;
        syncMascotForSelection(-1, true);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor == 0) {
        _screen = Screen::SETTINGS_MENU;
        _subCursor = 5;
        syncMascotForSelection(-1, true);
        return;
    }

    IModule* target = mods[_subCursor - 1U];
    if (target == nullptr || target->id() == nullptr || _config == nullptr || _registry == nullptr) {
        return;
    }

    const bool nextEn = !target->isEnabled();
    _config->setModuleEnabled(target->id(), nextEn);
    _registry->setModuleEnabled(target->id(), nextEn);
    if (nextEn && target->status().state == ModuleState::UNINITIALIZED) {
        target->init();
    }
    const bool saved = _config->save();

    char msg[64] = {};
    std::snprintf(msg, sizeof(msg), "%s:%s%s", target->id(),
                  nextEn ? "ON" : "OFF", saved ? " [SAVED]" : "");
    setFeedback(msg, _lastNowMs);
    syncMascotForSelection(0, true);
}

void DisplayMenu::handleSettingsPinsEvent(NavEvent ev) {
    const size_t totalItems = 1U + kEditablePinCount + 1U;  // 0: < Back, 1..pins, last: Reset

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::SETTINGS_MENU;
        _subCursor = 6;
        syncMascotForSelection(-1, true);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor == 0) {
        _screen = Screen::SETTINGS_MENU;
        _subCursor = 6;
        syncMascotForSelection(-1, true);
        return;
    }

    if (_subCursor <= kEditablePinCount) {
        _selectedPinIndex = _subCursor - 1U;
        int8_t curGpio = -1;
        if (_config != nullptr) {
            _config->getSinglePin(kEditablePinSignals[_selectedPinIndex], curGpio);
        }
        _candidateGpio = curGpio;
        _screen = Screen::PIN_EDIT;
        _subCursor = 1;
        _subScroll = 0;
        syncMascotForSelection(0, true);
    } else {
        if (_config != nullptr) {
            _config->resetToDefaults();
            _config->save();
        }
        setFeedback("Pins reset to defaults", _lastNowMs);
        syncMascotForSelection(0, true);
    }
}

void DisplayMenu::handlePinEditEvent(NavEvent ev) {
    constexpr size_t totalItems = 4U;  // 0: < Back, 1: Save, 2: GPIO -1, 3: GPIO +1

    if (ev == NavEvent::BACK || (ev == NavEvent::LONG_SELECT && hasAltNavigation())) {
        _screen = Screen::SETTINGS_PINS;
        _subCursor = 1U + _selectedPinIndex;
        syncMascotForSelection(-1, true);
        return;
    }

    int dir = 0;
    if (stepCursor(ev, totalItems, _subCursor, dir, hasAltNavigation())) {
        syncMascotForSelection(dir, true);
        return;
    }
    if (ev != NavEvent::SELECT || _config == nullptr) {
        return;
    }

    if (_subCursor == 0) {
        _screen = Screen::SETTINGS_PINS;
        _subCursor = 1U + _selectedPinIndex;
        syncMascotForSelection(-1, true);
    } else if (_subCursor == 1) {
        const char* sig = kEditablePinSignals[_selectedPinIndex];
        const PinValidationResult res = _config->setSinglePin(sig, _candidateGpio);
        if (!res.valid) {
            setFeedback(res.message[0] != '\0' ? res.message : "Guardrail rejected", _lastNowMs);
            if (_mascot != nullptr) {
                _mascot->playTransitionThenLoop(MascotScenario::ALERT_ERROR,
                                                MascotScenario::SETTINGS_GEAR);
            }
            return;
        }
        const bool saved = _config->save();
        setFeedback(saved ? "Saved! Reboot to apply" : "Updated in RAM", _lastNowMs);
        _screen = Screen::SETTINGS_PINS;
        _subCursor = 1U + _selectedPinIndex;
        syncMascotForSelection(0, true);
    } else if (_subCursor == 2) {
        _candidateGpio = (_candidateGpio <= -1) ? 48 : static_cast<int8_t>(_candidateGpio - 1);
    } else {
        _candidateGpio = (_candidateGpio >= 48) ? -1 : static_cast<int8_t>(_candidateGpio + 1);
    }
}

void DisplayMenu::drawHeader(const char* title, const char* rightTag) {
    if (_display == nullptr) {
        return;
    }
    const uint16_t w = _display->width();
    const uint8_t scale = (w >= 200) ? 2 : 1;
    const int16_t lineY = (scale >= 2) ? 20 : 11;

    _display->drawText(2, 1, title != nullptr ? title : "BOBO", scale, false);
    if (rightTag != nullptr && rightTag[0] != '\0') {
        const int16_t charW = (scale >= 2) ? 12 : 6;
        const int16_t tagW = static_cast<int16_t>(std::strlen(rightTag)) * charW;
        const int16_t rx = (static_cast<int16_t>(w) > tagW + 2)
                               ? static_cast<int16_t>(w - tagW - 2)
                               : 2;
        _display->drawText(rx, 1, rightTag, scale, false);
    }
    _display->drawHLine(0, lineY, static_cast<int16_t>(w));
}

void DisplayMenu::drawMenuSideMascot() {
    if (_display == nullptr || _mascot == nullptr) {
        return;
    }
    const uint8_t* bmp = _mascot->currentFrameBitmap();
    if (bmp == nullptr) {
        return;
    }
    const uint16_t w = _display->width();
    const uint16_t mw = _mascot->width();
    const uint16_t mh = _mascot->height();
    const bool large = (w >= 200);
    const int16_t x = large ? static_cast<int16_t>(w - mw - 6) : static_cast<int16_t>(w - mw);
    const int16_t y = large ? 28 : 14;
    _display->drawXbm(x, y, static_cast<int16_t>(mw), static_cast<int16_t>(mh), bmp);
}

void DisplayMenu::render() {
    if (_display == nullptr || !_display->isConnected()) {
        _dirty = false;
        return;
    }
    if (!lockState()) {
        return;
    }

    _display->clearBuffer();

    switch (_screen) {
        case Screen::HOME: renderHome(); break;
        case Screen::MAIN_MENU: renderMainMenu(); break;
        case Screen::MODULE_DETAIL: renderModuleDetail(); break;
        case Screen::WIFI_SUITE: renderWifiSuite(); break;
        case Screen::WIFI_SUBMENU: renderWifiSubmenu(); break;
        case Screen::WIFI_SPECTRUM: renderWifiSpectrum(); break;
        case Screen::WIFI_SNORTY: renderWifiSnorty(); break;
        case Screen::WIFI_WPS_CHOICE: renderWifiWpsChoice(); break;
        case Screen::WIFI_AP_AUDIT: renderWifiApAudit(); break;
        case Screen::WIFI_PROBES: renderWifiProbes(); break;
        case Screen::WIFI_LAN_HOSTS: renderWifiLanHosts(); break;
        case Screen::SETTINGS_MENU: renderSettingsMenu(); break;
        case Screen::SETTINGS_SLEEP: renderSettingsSleep(); break;
        case Screen::SETTINGS_BRIGHTNESS: renderSettingsBrightness(); break;
        case Screen::MASCOT_THEATER: renderMascotTheater(); break;
        case Screen::SETTINGS_MODULES: renderSettingsModules(); break;
        case Screen::SETTINGS_PINS: renderSettingsPins(); break;
        case Screen::PIN_EDIT: renderPinEdit(); break;
    }

    _dirty = false;
    unlockState();
    _display->sendBuffer();
}

void DisplayMenu::renderHome() {
    // Full-screen Senti animation edge-to-edge with zero blank borders around it
    const uint8_t* bmp = (_mascot != nullptr) ? _mascot->currentFrameBitmap() : nullptr;
    if (bmp == nullptr) {
        return;
    }
    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const uint16_t mw = _mascot->width();
    const uint16_t mh = _mascot->height();
    _display->drawXbmScaled(0, 0, static_cast<int16_t>(w), static_cast<int16_t>(h),
                            static_cast<int16_t>(mw), static_cast<int16_t>(mh), bmp);
    if (_feedback[0] != '\0') {
        const uint8_t rowH = (w >= 200) ? 18 : 11;
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderMainMenu() {
    IModule* visible[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t visCount = visibleModulesSnapshot(visible, ModuleRegistry::MAX_MODULES);
    const size_t totalItems = 1U + visCount + 4U;

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    const size_t maxChars = large ? 24U : 10U;

    if (_cursor >= totalItems) {
        _cursor = 0;
    }
    adjustScroll(_cursor, visRows, _scrollOffset);

    char countTag[16] = {};
    std::snprintf(countTag, sizeof(countTag), "%u/%u",
                  static_cast<unsigned>(_cursor + 1U), static_cast<unsigned>(totalItems));
    drawHeader("MENU", countTag);
    drawMenuSideMascot();

    const bool webOn = (_webUi != nullptr) && _webUi->isActive();
    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _scrollOffset + row;
        if (idx >= totalItems) {
            break;
        }
        char raw[36] = {};
        if (idx == 0) {
            std::snprintf(raw, sizeof(raw), "< Back");
        } else if (idx == 1) {
            std::snprintf(raw, sizeof(raw), "WebUI:%s", webOn ? "ON" : "OFF");
        } else if (idx <= visCount + 1U) {
            const UiModuleControl* ctrl = findControl(visible[idx - 2U]->id());
            const bool busy = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
            std::snprintf(raw, sizeof(raw), "%s%s", visible[idx - 2U]->name(), busy ? "*" : "");
        } else {
            const size_t sysIdx = idx - 2U - visCount;
            if (sysIdx == 0) std::snprintf(raw, sizeof(raw), "Settings");
            else if (sysIdx == 1) std::snprintf(raw, sizeof(raw), "Animations");
            else std::snprintf(raw, sizeof(raw), "Sleep Now");
        }
        char label[36] = {};
        formatClippedLabel(label, sizeof(label), raw, maxChars);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _cursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderModuleDetail() {
    IModule* mod = (_registry != nullptr) ? _registry->findModule(_selectedModId) : nullptr;
    const UiModuleControl* ctrl = findControl(_selectedModId);
    if (mod == nullptr) {
        _screen = Screen::MAIN_MENU;
        renderMainMenu();
        return;
    }

    const bool busy = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
    drawHeader(mod->name(), busy ? "BUSY" : "RDY");
    drawMenuSideMascot();

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t actCount = (ctrl != nullptr && ctrl->actionCount != nullptr)
                                ? ctrl->actionCount(ctrl->ctx)
                                : 0;
    const size_t totalItems = 1U + actCount;
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }

    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    const size_t maxChars = large ? 24U : 10U;
    adjustScroll(_subCursor, visRows, _subScroll);

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        const char* raw = "< Back";
        if (idx > 0 && ctrl != nullptr && ctrl->actionLabel != nullptr) {
            const char* a = ctrl->actionLabel(ctrl->ctx, idx - 1U);
            raw = (a != nullptr) ? a : "Action";
        }
        char label[36] = {};
        formatClippedLabel(label, sizeof(label), raw, maxChars);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _subCursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderWifiSuite() {
    constexpr const char* kRows[] = {"< Back", "Scanners", "Monitors", "WPS Setup", "LAN Tools", "Snorty Pig"};
    constexpr size_t totalItems = 6U;

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    if (_subCursor >= totalItems) _subCursor = 0;
    adjustScroll(_subCursor, visRows, _subScroll);

    const bool busy = (_wifiMod != nullptr) && _wifiMod->isBusy();
    drawHeader("WIFI SUITE", busy ? "BUSY" : "RDY");
    drawMenuSideMascot();

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) break;
        char label[36] = {};
        formatClippedLabel(label, sizeof(label), kRows[idx], large ? 24U : 10U);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _subCursor);
    }
    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderWifiSubmenu() {
    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);

    const char* title = "SCANNERS";
    const char* items[6] = {"< Back", nullptr, nullptr, nullptr, nullptr, nullptr};
    size_t totalItems = 2U;

    const bool sniffOn = (_wifiMod != nullptr) && _wifiMod->mascotHint() != nullptr &&
                         std::strcmp(_wifiMod->mascotHint(), "wifi") == 0 && _wifiMod->isBusy();
    const bool wpsOn = (_wifiMod != nullptr) && _wifiMod->wpsState() == WifiWpsState::LISTENING_PBC;
    const bool lanOn = (_wifiMod != nullptr) && _wifiMod->isLanScanning();

    if (_wifiCategory == 0) {
        title = "SCANNERS";
        items[1] = "AP Scan";
        items[2] = "AP Audit";
        items[3] = "Spectrum";
        items[4] = "Snorty Pig";
        totalItems = 5U;
    } else if (_wifiCategory == 1) {
        title = "MONITORS";
        items[1] = sniffOn ? "Stop Sniff" : "Sniff+PCAP";
        items[2] = "Save PCAP";
        items[3] = "DeauthChk";
        items[4] = "Probes";
        items[5] = "Clear Buf";
        totalItems = 6U;
    } else if (_wifiCategory == 2) {
        title = "WPS SETUP";
        items[1] = wpsOn ? "Stop WPS" : "Start PBC";
        items[2] = "View Creds";
        items[3] = "Clear RAM";
        totalItems = 4U;
    } else {
        title = "LAN TOOLS";
        items[1] = lanOn ? "Stop LAN" : "LAN Scan";
        items[2] = "LAN Hosts";
        totalItems = 3U;
    }

    if (_subCursor >= totalItems) _subCursor = 0;
    adjustScroll(_subCursor, visRows, _subScroll);

    drawHeader(title);
    drawMenuSideMascot();

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) break;
        char label[36] = {};
        formatClippedLabel(label, sizeof(label), items[idx] ? items[idx] : "", large ? 24U : 10U);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _subCursor);
    }
    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderWifiSpectrum() {
    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t bestCh = (_wifiMod != nullptr) ? _wifiMod->cleanestChannel() : 1u;

    char tag[12] = {};
    std::snprintf(tag, sizeof(tag), "Best:C%u", static_cast<unsigned>(bestCh));
    drawHeader("SPECTRUM", tag);

    _display->drawText(2, headerPx, "< Back", 1, _subCursor == 0);
    _display->drawText(large ? 96 : 52, headerPx, "Scan", 1, _subCursor == 1);

    WifiChannelStat stats[WifiModule::NUM_CHANNELS] = {};
    uint32_t maxScore = 10u;
    if (_wifiMod != nullptr) {
        _wifiMod->computeChannelStats(stats);
        for (size_t i = 0; i < WifiModule::NUM_CHANNELS; ++i) {
            if (stats[i].congestionScore > maxScore) {
                maxScore = stats[i].congestionScore;
            }
        }
    }

    const int16_t barTop = headerPx + (large ? 22 : 11);
    const int16_t barBase = static_cast<int16_t>(h - (large ? 18 : 10));
    const int16_t maxBarH = (barBase > barTop + 4) ? (barBase - barTop) : 12;
    const int16_t stepX = large ? 17 : 9;
    const int16_t barW = large ? 11 : 6;
    const int16_t startX = large ? 10 : 5;

    for (size_t i = 0; i < WifiModule::NUM_CHANNELS; ++i) {
        const uint32_t sc = stats[i].congestionScore;
        int16_t bh = static_cast<int16_t>((sc * static_cast<uint32_t>(maxBarH)) / maxScore);
        if (bh < 2 && (stats[i].apCount > 0 || stats[i].pktCount > 0)) {
            bh = 2;
        } else if (bh == 0) {
            bh = 1;
        }
        const int16_t x = static_cast<int16_t>(startX + static_cast<int16_t>(i) * stepX);
        _display->drawRect(x, static_cast<int16_t>(barBase - bh), barW, bh, true);
    }

    _display->drawHLine(0, barBase + 1, static_cast<int16_t>(w));
    _display->drawText(startX, static_cast<int16_t>(h - (large ? 14 : 8)), "1    6    11 13", 1, false);
}

void DisplayMenu::renderWifiSnorty() {
    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;

    char tag[16] = {};
    if (_wifiMod != nullptr && _wifiMod->apCount() > 0) {
        std::snprintf(tag, sizeof(tag), "%lddBm", static_cast<long>(_wifiMod->snortyTargetRssi()));
    } else {
        std::snprintf(tag, sizeof(tag), "WAIT");
    }
    drawHeader("SNORTY", tag);

    const uint8_t* bmp = (_mascot != nullptr) ? _mascot->currentFrameBitmap() : nullptr;
    if (bmp != nullptr) {
        const int16_t dw = large ? 96 : 48;
        const int16_t dh = large ? 72 : 36;
        _display->drawXbmScaled(static_cast<int16_t>(w - dw - 2), headerPx, dw, dh,
                                static_cast<int16_t>(_mascot->width()),
                                static_cast<int16_t>(_mascot->height()), bmp);
    }

    _display->drawText(2, headerPx, "< Back", 1, _subCursor == 0);
    _display->drawText(2, static_cast<int16_t>(headerPx + rowH), "Next AP", 1, _subCursor == 1);
    _display->drawText(2, static_cast<int16_t>(headerPx + rowH * 2U), "Scan", 1, _subCursor == 2);

    if (_wifiMod != nullptr) {
        char info1[24] = {};
        char info2[24] = {};
        std::snprintf(info1, sizeof(info1), "%.12s", _wifiMod->snortyTargetSsid());
        std::snprintf(info2, sizeof(info2), "%.1fm %s",
                      static_cast<double>(_wifiMod->snortyTargetDistanceM()),
                      WifiModule::authLabel(_wifiMod->snortyTargetAuth()));
        _display->drawText(2, static_cast<int16_t>(headerPx + rowH * 3U), info1, 1, false);
        if (large || h >= 64) {
            _display->drawText(large ? 2 : 52, large ? static_cast<int16_t>(headerPx + rowH * 4U) : static_cast<int16_t>(headerPx + rowH * 3U),
                               large ? info2 : "", 1, false);
        }
        const char* line = _wifiMod->snortyCurrentLine();
        _display->drawText(2, static_cast<int16_t>(h - rowH), line, 1, true);
    }
}

void DisplayMenu::renderWifiWpsChoice() {
    constexpr const char* kRows[] = {"< Back", "Show Display", "Open Web UI", "Clear & Exit"};
    constexpr size_t totalItems = 4U;

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;

    drawHeader("WPS RESULT", (_wifiMod != nullptr && _wifiMod->wpsResult().valid) ? "OK" : "EMPTY");
    drawMenuSideMascot();

    for (size_t row = 0; row < totalItems; ++row) {
        char label[36] = {};
        formatClippedLabel(label, sizeof(label), kRows[row], large ? 24U : 11U);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, row == _subCursor);
    }

    if (_showWpsSecretOnOled && _wifiMod != nullptr && _wifiMod->wpsResult().valid) {
        const WifiWpsResult& res = _wifiMod->wpsResult();
        char credLine[40] = {};
        if (res.savedToSd) {
            std::snprintf(credLine, sizeof(credLine), "SD:%.16s", res.sdPath);
        } else {
            std::snprintf(credLine, sizeof(credLine), "%.10s:%.10s", res.ssid, res.pass);
        }
        _display->drawText(2, static_cast<int16_t>(h - rowH), credLine, 1, true);
    } else if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderWifiApAudit() {
    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx, rowH);

    const size_t apCnt = (_wifiMod != nullptr) ? _wifiMod->apCount() : 0;
    const size_t totalItems = 1U + apCnt;
    if (_subCursor >= totalItems) _subCursor = 0;
    adjustScroll(_subCursor, visRows, _subScroll);

    char tag[12] = {};
    std::snprintf(tag, sizeof(tag), "%u APs", static_cast<unsigned>(apCnt));
    drawHeader("AP AUDIT", tag);

    const WifiApRecord* aps = (_wifiMod != nullptr) ? _wifiMod->apRecords() : nullptr;
    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) break;
        char line[36] = {};
        if (idx == 0) {
            std::snprintf(line, sizeof(line), "< Back");
        } else if (aps != nullptr) {
            const WifiApRecord& a = aps[idx - 1U];
            const float d = WifiModule::estimateDistanceMeters(a.rssi);
            if (large) {
                std::snprintf(line, sizeof(line), "%.14s %.0fm %s%s", a.ssid, static_cast<double>(d),
                              WifiModule::authLabel(a.authMode), a.wpsFlag ? "[W]" : "");
            } else {
                std::snprintf(line, sizeof(line), "%.9s %.0fm %s", a.ssid, static_cast<double>(d),
                              WifiModule::authLabel(a.authMode));
            }
        }
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), line, 1, idx == _subCursor);
    }
}

void DisplayMenu::renderWifiProbes() {
    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx, rowH);

    std::unique_ptr<WifiClientProbe[]> probes(new WifiClientProbe[WifiModule::MAX_CLIENTS]());
    const size_t cnt = (_wifiMod != nullptr && probes) ? _wifiMod->copyClientProbes(probes.get(), WifiModule::MAX_CLIENTS) : 0;
    const size_t totalItems = 1U + cnt;
    if (_subCursor >= totalItems) _subCursor = 0;
    adjustScroll(_subCursor, visRows, _subScroll);

    char tag[12] = {};
    std::snprintf(tag, sizeof(tag), "%u", static_cast<unsigned>(cnt));
    drawHeader("PROBES", tag);

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) break;
        char line[36] = {};
        if (idx == 0) {
            std::snprintf(line, sizeof(line), "< Back");
        } else {
            const WifiClientProbe& p = probes[idx - 1U];
            std::snprintf(line, sizeof(line), "%.8s>%.10s", p.mac + 9, p.probedSsid[0] ? p.probedSsid : "*");
        }
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), line, 1, idx == _subCursor);
    }
}

void DisplayMenu::renderWifiLanHosts() {
    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx, rowH);

    std::unique_ptr<WifiLanHost[]> hosts(new WifiLanHost[WifiModule::MAX_LAN_HOSTS]());
    const size_t cnt = (_wifiMod != nullptr && hosts) ? _wifiMod->copyLanHosts(hosts.get(), WifiModule::MAX_LAN_HOSTS) : 0;
    const size_t totalItems = 1U + cnt;
    if (_subCursor >= totalItems) _subCursor = 0;
    adjustScroll(_subCursor, visRows, _subScroll);

    char tag[12] = {};
    if (_wifiMod != nullptr && _wifiMod->isLanScanning()) {
        std::snprintf(tag, sizeof(tag), "%u%%", static_cast<unsigned>(_wifiMod->lanScanProgressPct()));
    } else {
        std::snprintf(tag, sizeof(tag), "%u UP", static_cast<unsigned>(cnt));
    }
    drawHeader("LAN HOSTS", tag);

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) break;
        char line[36] = {};
        if (idx == 0) {
            std::snprintf(line, sizeof(line), "< Back");
        } else {
            const WifiLanHost& hst = hosts[idx - 1U];
            if (hst.portCount > 0) {
                std::snprintf(line, sizeof(line), "%s :%u", hst.ip, static_cast<unsigned>(hst.ports[0]));
            } else {
                std::snprintf(line, sizeof(line), "%s up", hst.ip);
            }
        }
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), line, 1, idx == _subCursor);
    }
}

void DisplayMenu::renderSettingsMenu() {
    const bool rgbOn = (_config != nullptr) ? _config->rgbLedEnabled() : true;
    char rgbLabel[16] = {};
    std::snprintf(rgbLabel, sizeof(rgbLabel), "RGB LED:%s", rgbOn ? "ON" : "OFF");
    const char* kRows[] = {"< Back", "Sleep Timer", "Brightness", rgbLabel, "Animations", "Modules", "Pins"};
    constexpr size_t totalItems = 7U;

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }
    adjustScroll(_subCursor, visRows, _subScroll);

    drawHeader("SETTINGS");
    drawMenuSideMascot();

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        char label[32] = {};
        formatClippedLabel(label, sizeof(label), kRows[idx], large ? 24U : 11U);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _subCursor);
    }
    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderSettingsBrightness() {
    const size_t totalItems = 1U + kBrightnessPresetCount;
    const uint8_t curB = (_config != nullptr) ? _config->displayBrightness() : 255U;
    const uint8_t curPct = static_cast<uint8_t>((static_cast<uint16_t>(curB) * 100U) / 255U);

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }
    adjustScroll(_subCursor, visRows, _subScroll);

    char curTag[12] = {};
    std::snprintf(curTag, sizeof(curTag), "%u%%", static_cast<unsigned>(curPct));
    drawHeader("BRIGHTNESS", curTag);
    drawMenuSideMascot();

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        char raw[32] = {};
        if (idx == 0) {
            std::snprintf(raw, sizeof(raw), "< Back");
        } else {
            const uint8_t lvl = kBrightnessLevels[idx - 1U];
            std::snprintf(raw, sizeof(raw), "%s%s", (lvl == curB) ? "*" : " ", kBrightnessLabels[idx - 1U]);
        }
        char label[32] = {};
        formatClippedLabel(label, sizeof(label), raw, large ? 24U : 11U);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _subCursor);
    }
    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderSettingsSleep() {
    const size_t totalItems = 1U + kSleepPresetCount + 1U;
    const uint16_t curSec = (_config != nullptr) ? _config->sleepTimeoutSec() : 30U;

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }
    adjustScroll(_subCursor, visRows, _subScroll);

    char curTag[12] = {};
    formatSleepTimeoutTag(curSec, curTag, sizeof(curTag));
    drawHeader("SLEEP", curTag);
    drawMenuSideMascot();

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        char raw[32] = {};
        if (idx == 0) {
            std::snprintf(raw, sizeof(raw), "< Back");
        } else if (idx <= kSleepPresetCount) {
            const uint16_t sec = kSleepPresetsSec[idx - 1U];
            char tag[12] = {};
            formatSleepTimeoutTag(sec, tag, sizeof(tag));
            std::snprintf(raw, sizeof(raw), "%s%s", (sec == curSec) ? "*" : " ", tag);
        } else {
            std::snprintf(raw, sizeof(raw), "Sleep Now");
        }
        char label[32] = {};
        formatClippedLabel(label, sizeof(label), raw, large ? 24U : 10U);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _subCursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderMascotTheater() {
    const size_t scCount = MascotAnimator::scenarioCount();
    const size_t totalItems = 2U + scCount;
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    adjustScroll(_subCursor, visRows, _subScroll);

    drawHeader("ANIMATIONS");
    drawMenuSideMascot();

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        const char* raw = "< Back";
        if (idx == 1) {
            raw = "Auto Mode";
        } else if (idx >= 2) {
            raw = MascotAnimator::scenarioMeta(idx - 2U).statusText;
        }
        char label[32] = {};
        formatClippedLabel(label, sizeof(label), raw, large ? 24U : 10U);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _subCursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderSettingsModules() {
    IModule* mods[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t modCount = allModulesSnapshot(mods, ModuleRegistry::MAX_MODULES);
    const size_t totalItems = 1U + modCount;
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    adjustScroll(_subCursor, visRows, _subScroll);

    drawHeader("MODULES", "CFG");
    drawMenuSideMascot();

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        char raw[32] = {};
        if (idx == 0) {
            std::snprintf(raw, sizeof(raw), "< Back");
        } else {
            IModule* m = mods[idx - 1U];
            std::snprintf(raw, sizeof(raw), "[%c]%s", m->isEnabled() ? 'x' : ' ', m->id());
        }
        char label[32] = {};
        formatClippedLabel(label, sizeof(label), raw, large ? 24U : 10U);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _subCursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderSettingsPins() {
    const size_t totalItems = 1U + kEditablePinCount + 1U;
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    adjustScroll(_subCursor, visRows, _subScroll);

    drawHeader("PINS", "N16R8");
    drawMenuSideMascot();

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        char raw[32] = {};
        if (idx == 0) {
            std::snprintf(raw, sizeof(raw), "< Back");
        } else if (idx <= kEditablePinCount) {
            int8_t gpio = -1;
            if (_config != nullptr) {
                _config->getSinglePin(kEditablePinSignals[idx - 1U], gpio);
            }
            std::snprintf(raw, sizeof(raw), "%s:%d",
                          kEditablePinSignals[idx - 1U], static_cast<int>(gpio));
        } else {
            std::snprintf(raw, sizeof(raw), "Reset Def");
        }
        char label[32] = {};
        formatClippedLabel(label, sizeof(label), raw, large ? 24U : 10U);
        _display->drawText(2, static_cast<int16_t>(headerPx + row * rowH), label, 1, idx == _subCursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderPinEdit() {
    const char* sig = kEditablePinSignals[_selectedPinIndex];
    drawHeader("EDIT PIN", sig);
    drawMenuSideMascot();

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const uint8_t headerPx = large ? 24 : 13;
    const uint8_t rowH = large ? 18 : 10;

    char saveLbl[24] = {};
    if (_candidateGpio < 0) {
        std::snprintf(saveLbl, sizeof(saveLbl), "Save: OFF");
    } else {
        std::snprintf(saveLbl, sizeof(saveLbl), "Save: G%d", static_cast<int>(_candidateGpio));
    }

    const char* rows[] = {"< Back", saveLbl, "GPIO -1", "GPIO +1"};
    for (size_t idx = 0; idx < 4U; ++idx) {
        char label[32] = {};
        formatClippedLabel(label, sizeof(label), rows[idx], large ? 24U : 10U);
        _display->drawText(2, static_cast<int16_t>(headerPx + idx * rowH), label, 1, idx == _subCursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::exportSnapshot(DisplayScreenSnapshot& out) const {
    out = DisplayScreenSnapshot{};
    out.selectedRow = -1;
    copyTruncated(out.feedback, sizeof(out.feedback), _feedback);

    char line[64] = {};
    const bool webOn = (_webUi != nullptr) && _webUi->isActive();
    constexpr size_t kSnapRows = 5U;

    switch (_screen) {
        case Screen::HOME: {
            copyTruncated(out.screen, sizeof(out.screen), "HOME");
            out.title[0] = '\0';
            out.rightTag[0] = '\0';
            out.lineCount = 0;
            out.selectedRow = -1;
            break;
        }
        case Screen::MAIN_MENU: {
            copyTruncated(out.screen, sizeof(out.screen), "MAIN_MENU");
            copyTruncated(out.title, sizeof(out.title), "MENU");
            IModule* visible[ModuleRegistry::MAX_MODULES] = {nullptr};
            const size_t visCount = visibleModulesSnapshot(visible, ModuleRegistry::MAX_MODULES);
            const size_t totalItems = 1U + visCount + 4U;
            const size_t cur = (_cursor < totalItems) ? _cursor : 0;
            size_t scroll = _scrollOffset;
            adjustScroll(cur, kSnapRows, scroll);

            std::snprintf(out.rightTag, sizeof(out.rightTag), "%u/%u",
                          static_cast<unsigned>(cur + 1U), static_cast<unsigned>(totalItems));

            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                if (idx == 0) {
                    std::snprintf(line, sizeof(line), "< Back");
                } else if (idx == 1) {
                    std::snprintf(line, sizeof(line), "WebUI:%s", webOn ? "ON" : "OFF");
                } else if (idx <= visCount + 1U) {
                    const UiModuleControl* ctrl = findControl(visible[idx - 2U]->id());
                    const bool busy = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
                    std::snprintf(line, sizeof(line), "%s%s", visible[idx - 2U]->name(), busy ? "*" : "");
                } else {
                    const size_t sysIdx = idx - 2U - visCount;
                    if (sysIdx == 0) std::snprintf(line, sizeof(line), "Settings");
                    else if (sysIdx == 1) std::snprintf(line, sizeof(line), "Animations");
                    else std::snprintf(line, sizeof(line), "Sleep Now");
                }
                appendSnapLine(out, line);
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::MODULE_DETAIL: {
            IModule* mod = (_registry != nullptr) ? _registry->findModule(_selectedModId) : nullptr;
            const UiModuleControl* ctrl = findControl(_selectedModId);
            copyTruncated(out.screen, sizeof(out.screen), "MODULE_DETAIL");
            if (mod == nullptr) {
                copyTruncated(out.title, sizeof(out.title), "MODULE");
                copyTruncated(out.rightTag, sizeof(out.rightTag), "ERR");
                appendSnapLine(out, "< Back");
                out.selectedRow = 0;
                break;
            }
            const bool busy = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
            copyTruncated(out.title, sizeof(out.title), mod->name());
            copyTruncated(out.rightTag, sizeof(out.rightTag), busy ? "BUSY" : "RDY");

            const size_t actCount = (ctrl != nullptr && ctrl->actionCount != nullptr)
                                        ? ctrl->actionCount(ctrl->ctx)
                                        : 0;
            const size_t totalItems = 1U + actCount;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);

            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                const char* lbl = "< Back";
                if (idx > 0 && ctrl != nullptr && ctrl->actionLabel != nullptr) {
                    const char* a = ctrl->actionLabel(ctrl->ctx, idx - 1U);
                    lbl = (a != nullptr) ? a : "Action";
                }
                appendSnapLine(out, lbl);
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::WIFI_SUITE: {
            copyTruncated(out.screen, sizeof(out.screen), "WIFI_SUITE");
            copyTruncated(out.title, sizeof(out.title), "WIFI SUITE");
            copyTruncated(out.rightTag, sizeof(out.rightTag), (_wifiMod && _wifiMod->isBusy()) ? "BUSY" : "RDY");
            const char* kRows[] = {"< Back", "Scanners", "Monitors", "WPS Setup", "LAN Tools", "Snorty Pig"};
            const size_t cur = (_subCursor < 6U) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);
            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= 6U) break;
                appendSnapLine(out, kRows[idx]);
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::WIFI_SUBMENU: {
            copyTruncated(out.screen, sizeof(out.screen), "WIFI_SUBMENU");
            const char* title = "SCANNERS";
            const char* items[6] = {"< Back", nullptr, nullptr, nullptr, nullptr, nullptr};
            size_t totalItems = 2U;
            const bool wpsOn = (_wifiMod != nullptr) && _wifiMod->wpsState() == WifiWpsState::LISTENING_PBC;
            const bool lanOn = (_wifiMod != nullptr) && _wifiMod->isLanScanning();
            const bool sniffOn = (_wifiMod != nullptr) && _wifiMod->mascotHint() != nullptr &&
                                 std::strcmp(_wifiMod->mascotHint(), "wifi") == 0 && _wifiMod->isBusy();
            if (_wifiCategory == 0) {
                title = "SCANNERS";
                items[1] = "AP Scan";
                items[2] = "AP Audit";
                items[3] = "Spectrum";
                items[4] = "Snorty Pig";
                totalItems = 5U;
            } else if (_wifiCategory == 1) {
                title = "MONITORS";
                items[1] = sniffOn ? "Stop Sniff" : "Sniff+PCAP";
                items[2] = "Save PCAP";
                items[3] = "DeauthChk";
                items[4] = "Probes";
                items[5] = "Clear Buf";
                totalItems = 6U;
            } else if (_wifiCategory == 2) {
                title = "WPS SETUP";
                items[1] = wpsOn ? "Stop WPS" : "Start PBC";
                items[2] = "View Creds";
                items[3] = "Clear RAM";
                totalItems = 4U;
            } else {
                title = "LAN TOOLS";
                items[1] = lanOn ? "Stop LAN" : "LAN Scan";
                items[2] = "LAN Hosts";
                totalItems = 3U;
            }
            copyTruncated(out.title, sizeof(out.title), title);
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);
            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) break;
                appendSnapLine(out, items[idx] ? items[idx] : "");
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::WIFI_SPECTRUM: {
            copyTruncated(out.screen, sizeof(out.screen), "WIFI_SPECTRUM");
            copyTruncated(out.title, sizeof(out.title), "SPECTRUM");
            const uint8_t bestCh = (_wifiMod != nullptr) ? _wifiMod->cleanestChannel() : 1u;
            std::snprintf(out.rightTag, sizeof(out.rightTag), "Best:C%u", static_cast<unsigned>(bestCh));
            appendSnapLine(out, "< Back");
            appendSnapLine(out, "Rescan Air");
            if (_wifiMod != nullptr) {
                WifiChannelStat stats[WifiModule::NUM_CHANNELS] = {};
                _wifiMod->computeChannelStats(stats);
                std::snprintf(line, sizeof(line), "C1:%u C6:%u C11:%u",
                              static_cast<unsigned>(stats[0].apCount),
                              static_cast<unsigned>(stats[5].apCount),
                              static_cast<unsigned>(stats[10].apCount));
                appendSnapLine(out, line);
            }
            out.selectedRow = static_cast<int8_t>(_subCursor < 2U ? _subCursor : 0);
            break;
        }
        case Screen::WIFI_SNORTY: {
            copyTruncated(out.screen, sizeof(out.screen), "WIFI_SNORTY");
            copyTruncated(out.title, sizeof(out.title), "SNORTY");
            if (_wifiMod != nullptr && _wifiMod->apCount() > 0) {
                std::snprintf(out.rightTag, sizeof(out.rightTag), "%lddBm",
                              static_cast<long>(_wifiMod->snortyTargetRssi()));
            } else {
                copyTruncated(out.rightTag, sizeof(out.rightTag), "WAIT");
            }
            appendSnapLine(out, "< Back");
            appendSnapLine(out, "Next AP");
            appendSnapLine(out, "Scan Air");
            if (_wifiMod != nullptr) {
                std::snprintf(line, sizeof(line), "%.14s %.1fm %s", _wifiMod->snortyTargetSsid(),
                              static_cast<double>(_wifiMod->snortyTargetDistanceM()),
                              WifiModule::authLabel(_wifiMod->snortyTargetAuth()));
                appendSnapLine(out, line);
                appendSnapLine(out, _wifiMod->snortyCurrentLine());
            }
            out.selectedRow = static_cast<int8_t>(_subCursor < 3U ? _subCursor : 0);
            break;
        }
        case Screen::WIFI_WPS_CHOICE: {
            copyTruncated(out.screen, sizeof(out.screen), "WIFI_WPS_CHOICE");
            copyTruncated(out.title, sizeof(out.title), "WPS RESULT");
            copyTruncated(out.rightTag, sizeof(out.rightTag),
                          (_wifiMod && _wifiMod->wpsResult().valid) ? "OK" : "EMPTY");
            appendSnapLine(out, "< Back");
            appendSnapLine(out, "Show on Display");
            appendSnapLine(out, "Open in Web UI");
            appendSnapLine(out, "Clear & Exit");
            if (_showWpsSecretOnOled && _wifiMod != nullptr && _wifiMod->wpsResult().valid) {
                const WifiWpsResult& r = _wifiMod->wpsResult();
                if (r.savedToSd) {
                    std::snprintf(line, sizeof(line), "SD:%s", r.sdPath);
                } else {
                    std::snprintf(line, sizeof(line), "%s / %s", r.ssid, r.pass);
                }
                appendSnapLine(out, line);
            }
            out.selectedRow = static_cast<int8_t>(_subCursor < 4U ? _subCursor : 0);
            break;
        }
        case Screen::WIFI_AP_AUDIT: {
            copyTruncated(out.screen, sizeof(out.screen), "WIFI_AP_AUDIT");
            copyTruncated(out.title, sizeof(out.title), "AP AUDIT");
            const size_t apCnt = (_wifiMod != nullptr) ? _wifiMod->apCount() : 0;
            std::snprintf(out.rightTag, sizeof(out.rightTag), "%u APs", static_cast<unsigned>(apCnt));
            const size_t totalItems = 1U + apCnt;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);
            const WifiApRecord* aps = (_wifiMod != nullptr) ? _wifiMod->apRecords() : nullptr;
            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) break;
                if (idx == 0) {
                    appendSnapLine(out, "< Back");
                } else if (aps != nullptr) {
                    const WifiApRecord& a = aps[idx - 1U];
                    std::snprintf(line, sizeof(line), "%.12s %.0fm %s", a.ssid,
                                  static_cast<double>(WifiModule::estimateDistanceMeters(a.rssi)),
                                  WifiModule::authLabel(a.authMode));
                    appendSnapLine(out, line);
                }
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::WIFI_PROBES: {
            copyTruncated(out.screen, sizeof(out.screen), "WIFI_PROBES");
            copyTruncated(out.title, sizeof(out.title), "PROBES");
            std::unique_ptr<WifiClientProbe[]> probes(new WifiClientProbe[WifiModule::MAX_CLIENTS]());
            const size_t cnt = (_wifiMod != nullptr && probes) ? _wifiMod->copyClientProbes(probes.get(), WifiModule::MAX_CLIENTS) : 0;
            std::snprintf(out.rightTag, sizeof(out.rightTag), "%u", static_cast<unsigned>(cnt));
            const size_t totalItems = 1U + cnt;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);
            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) break;
                if (idx == 0) appendSnapLine(out, "< Back");
                else {
                    std::snprintf(line, sizeof(line), "%s>%.12s", probes[idx - 1U].mac + 9,
                                  probes[idx - 1U].probedSsid[0] ? probes[idx - 1U].probedSsid : "*");
                    appendSnapLine(out, line);
                }
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::WIFI_LAN_HOSTS: {
            copyTruncated(out.screen, sizeof(out.screen), "WIFI_LAN_HOSTS");
            copyTruncated(out.title, sizeof(out.title), "LAN HOSTS");
            std::unique_ptr<WifiLanHost[]> hosts(new WifiLanHost[WifiModule::MAX_LAN_HOSTS]());
            const size_t cnt = (_wifiMod != nullptr && hosts) ? _wifiMod->copyLanHosts(hosts.get(), WifiModule::MAX_LAN_HOSTS) : 0;
            std::snprintf(out.rightTag, sizeof(out.rightTag), "%u UP", static_cast<unsigned>(cnt));
            const size_t totalItems = 1U + cnt;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);
            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) break;
                if (idx == 0) appendSnapLine(out, "< Back");
                else {
                    std::snprintf(line, sizeof(line), "%s (%uP)", hosts[idx - 1U].ip,
                                  static_cast<unsigned>(hosts[idx - 1U].portCount));
                    appendSnapLine(out, line);
                }
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::SETTINGS_MENU: {
            copyTruncated(out.screen, sizeof(out.screen), "SETTINGS_MENU");
            copyTruncated(out.title, sizeof(out.title), "SETTINGS");
            const bool rgbOn = (_config != nullptr) ? _config->rgbLedEnabled() : true;
            char rgbLabel[16] = {};
            std::snprintf(rgbLabel, sizeof(rgbLabel), "RGB:%s", rgbOn ? "ON" : "OFF");
            const char* kRows[] = {"< Back", "Sleep Timer", "Brightness", rgbLabel, "Animations", "Modules", "Pins"};
            const size_t cur = (_subCursor < 7U) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);
            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= 7U) break;
                appendSnapLine(out, kRows[idx]);
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::SETTINGS_BRIGHTNESS: {
            copyTruncated(out.screen, sizeof(out.screen), "SETTINGS_BRIGHTNESS");
            copyTruncated(out.title, sizeof(out.title), "BRIGHTNESS");
            const uint8_t curB = (_config != nullptr) ? _config->displayBrightness() : 255U;
            const uint8_t curPct = static_cast<uint8_t>((static_cast<uint16_t>(curB) * 100U) / 255U);
            std::snprintf(out.rightTag, sizeof(out.rightTag), "%u%%", static_cast<unsigned>(curPct));
            const size_t totalItems = 1U + kBrightnessPresetCount;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);
            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) break;
                if (idx == 0) {
                    appendSnapLine(out, "< Back");
                } else {
                    const uint8_t lvl = kBrightnessLevels[idx - 1U];
                    std::snprintf(line, sizeof(line), "%s%s", (lvl == curB) ? "*" : " ", kBrightnessLabels[idx - 1U]);
                    appendSnapLine(out, line);
                }
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::SETTINGS_SLEEP: {
            copyTruncated(out.screen, sizeof(out.screen), "SETTINGS_SLEEP");
            copyTruncated(out.title, sizeof(out.title), "SLEEP");
            const uint16_t curSec = (_config != nullptr) ? _config->sleepTimeoutSec() : 30U;
            formatSleepTimeoutTag(curSec, out.rightTag, sizeof(out.rightTag));
            const size_t totalItems = 1U + kSleepPresetCount + 1U;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);

            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                if (idx == 0) {
                    std::snprintf(line, sizeof(line), "< Back");
                } else if (idx <= kSleepPresetCount) {
                    const uint16_t sec = kSleepPresetsSec[idx - 1U];
                    char tag[12] = {};
                    formatSleepTimeoutTag(sec, tag, sizeof(tag));
                    std::snprintf(line, sizeof(line), "%s%s", (sec == curSec) ? "*" : " ", tag);
                } else {
                    std::snprintf(line, sizeof(line), "Sleep Now");
                }
                appendSnapLine(out, line);
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::MASCOT_THEATER: {
            copyTruncated(out.screen, sizeof(out.screen), "MASCOT_THEATER");
            copyTruncated(out.title, sizeof(out.title), "ANIMATIONS");
            const size_t scCount = MascotAnimator::scenarioCount();
            const size_t totalItems = 2U + scCount;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);
            std::snprintf(out.rightTag, sizeof(out.rightTag), "%u/%u",
                          static_cast<unsigned>(cur + 1U), static_cast<unsigned>(totalItems));

            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                if (idx == 0) appendSnapLine(out, "< Back");
                else if (idx == 1) appendSnapLine(out, "Auto Mode");
                else appendSnapLine(out, MascotAnimator::scenarioMeta(idx - 2U).statusText);
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::SETTINGS_MODULES: {
            copyTruncated(out.screen, sizeof(out.screen), "SETTINGS_MODULES");
            copyTruncated(out.title, sizeof(out.title), "MODULES");
            copyTruncated(out.rightTag, sizeof(out.rightTag), "CFG");
            IModule* mods[ModuleRegistry::MAX_MODULES] = {nullptr};
            const size_t modCount = allModulesSnapshot(mods, ModuleRegistry::MAX_MODULES);
            const size_t totalItems = 1U + modCount;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);

            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                if (idx == 0) {
                    std::snprintf(line, sizeof(line), "< Back");
                } else {
                    IModule* m = mods[idx - 1U];
                    std::snprintf(line, sizeof(line), "[%c]%s", m->isEnabled() ? 'x' : ' ', m->id());
                }
                appendSnapLine(out, line);
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::SETTINGS_PINS: {
            copyTruncated(out.screen, sizeof(out.screen), "SETTINGS_PINS");
            copyTruncated(out.title, sizeof(out.title), "PINS");
            copyTruncated(out.rightTag, sizeof(out.rightTag), "N16R8");
            const size_t totalItems = 1U + kEditablePinCount + 1U;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            size_t scroll = _subScroll;
            adjustScroll(cur, kSnapRows, scroll);

            for (size_t row = 0; row < kSnapRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                if (idx == 0) {
                    std::snprintf(line, sizeof(line), "< Back");
                } else if (idx <= kEditablePinCount) {
                    int8_t gpio = -1;
                    if (_config != nullptr) {
                        _config->getSinglePin(kEditablePinSignals[idx - 1U], gpio);
                    }
                    std::snprintf(line, sizeof(line), "%s:%d",
                                  kEditablePinSignals[idx - 1U], static_cast<int>(gpio));
                } else {
                    std::snprintf(line, sizeof(line), "Reset Def");
                }
                appendSnapLine(out, line);
            }
            out.selectedRow = static_cast<int8_t>(cur - scroll);
            break;
        }
        case Screen::PIN_EDIT: {
            const size_t safePinIdx = (_selectedPinIndex < kEditablePinCount) ? _selectedPinIndex : 0;
            const char* sig = kEditablePinSignals[safePinIdx];
            copyTruncated(out.screen, sizeof(out.screen), "PIN_EDIT");
            copyTruncated(out.title, sizeof(out.title), "EDIT PIN");
            copyTruncated(out.rightTag, sizeof(out.rightTag), sig);
            appendSnapLine(out, "< Back");
            if (_candidateGpio < 0) {
                std::snprintf(line, sizeof(line), "Save: OFF");
            } else {
                std::snprintf(line, sizeof(line), "Save: G%d", static_cast<int>(_candidateGpio));
            }
            appendSnapLine(out, line);
            appendSnapLine(out, "GPIO -1");
            appendSnapLine(out, "GPIO +1");
            out.selectedRow = static_cast<int8_t>(_subCursor < 4U ? _subCursor : 0);
            break;
        }
    }
}
