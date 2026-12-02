#include "ui/display_menu.h"

#include <cstdio>
#include <cstring>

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

size_t computeVisibleRows(uint16_t height, uint8_t headerPx, uint8_t rowHeightPx) {
    if (height <= headerPx + rowHeightPx) {
        return 1;
    }
    const size_t rows = static_cast<size_t>((height - headerPx) / rowHeightPx);
    return rows > 0 ? rows : 1;
}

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
    _cursor = 0;
    _scrollOffset = 0;
    _subCursor = 0;
    _subScroll = 0;
    _selectedModId[0] = '\0';
    _selectedPinIndex = 0;
    _candidateGpio = -1;
    _feedback[0] = '\0';
    _feedbackUntilMs = 0;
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
}

void DisplayMenu::forceRedraw() {
    _dirty = true;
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

void DisplayMenu::update(uint32_t nowMs) {
    bool needRender = false;
    if (lockState()) {
        _lastNowMs = nowMs;

        if (_feedback[0] != '\0' && static_cast<int32_t>(nowMs - _feedbackUntilMs) >= 0) {
            _feedback[0] = '\0';
            _dirty = true;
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

        if (_mascot != nullptr && _mascot->isDirty()) {
            if (_screen == Screen::HOME || _screen == Screen::MASCOT_THEATER) {
                _dirty = true;
            }
            _mascot->clearDirty();
        }

        if (static_cast<uint32_t>(nowMs - _lastPeriodicRenderMs) >= TELEMETRY_REFRESH_MS) {
            _lastPeriodicRenderMs = nowMs;
            if (_screen == Screen::HOME || _screen == Screen::MODULE_DETAIL) {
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
    unlockState();
#if defined(UNIT_TEST) || !defined(ARDUINO)
    render();
#endif
    return true;
}

void DisplayMenu::handleEvent(NavEvent ev, uint32_t nowMs) {
    _lastNowMs = nowMs;
    if (ev == NavEvent::NONE) {
        return;
    }

    switch (_screen) {
        case Screen::HOME: handleHomeEvent(ev); break;
        case Screen::MAIN_MENU: handleMainMenuEvent(ev); break;
        case Screen::MODULE_DETAIL: handleModuleDetailEvent(ev); break;
        case Screen::MASCOT_THEATER: handleMascotTheaterEvent(ev); break;
        case Screen::SETTINGS_MODULES: handleSettingsModulesEvent(ev); break;
        case Screen::SETTINGS_PINS: handleSettingsPinsEvent(ev); break;
        case Screen::PIN_EDIT: handlePinEditEvent(ev); break;
    }
    _dirty = true;
}

void DisplayMenu::handleHomeEvent(NavEvent ev) {
    if (ev == NavEvent::SELECT || ev == NavEvent::LONG_SELECT ||
        ev == NavEvent::UP || ev == NavEvent::DOWN) {
        _screen = Screen::MAIN_MENU;
        _cursor = 0;
        _scrollOffset = 0;
    }
}

void DisplayMenu::handleMainMenuEvent(NavEvent ev) {
    IModule* visible[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t visCount = visibleModulesSnapshot(visible, ModuleRegistry::MAX_MODULES);
    const size_t totalItems = visCount + 5U;  // Theater, Modules, Pins, WebUI, Back

    if (ev == NavEvent::BACK) {
        _screen = Screen::HOME;
        return;
    }
    if (ev == NavEvent::UP) {
        _cursor = (_cursor == 0) ? (totalItems - 1) : (_cursor - 1);
        return;
    }
    if (ev == NavEvent::DOWN || (ev == NavEvent::LONG_SELECT && !hasAltNavigation())) {
        _cursor = (_cursor + 1) % totalItems;
        return;
    }
    if (ev == NavEvent::LONG_SELECT && hasAltNavigation()) {
        _screen = Screen::HOME;
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_cursor < visCount) {
        IModule* selected = visible[_cursor];
        if (selected != nullptr && selected->id() != nullptr) {
            copyTruncated(_selectedModId, sizeof(_selectedModId), selected->id());
            _subCursor = 0;
            _subScroll = 0;
            _screen = Screen::MODULE_DETAIL;
        }
        return;
    }

    const size_t sysIdx = _cursor - visCount;
    if (sysIdx == 0) {
        _subCursor = (_mascot != nullptr) ? static_cast<size_t>(_mascot->currentScenario()) : 0;
        _subScroll = 0;
        _screen = Screen::MASCOT_THEATER;
    } else if (sysIdx == 1) {
        _subCursor = 0;
        _subScroll = 0;
        _screen = Screen::SETTINGS_MODULES;
    } else if (sysIdx == 2) {
        _subCursor = 0;
        _subScroll = 0;
        _screen = Screen::SETTINGS_PINS;
    } else if (sysIdx == 3) {
        if (_webUi != nullptr) {
            if (_webUi->isActive()) {
                _webUi->requestDisable();
                setFeedback("Web UI stopped", _lastNowMs);
            } else {
                const bool ok = _webUi->requestEnable(WebUiTriggerSource::FROM_DISPLAY_MENU);
                setFeedback(ok ? "Web UI started" : "Web UI blocked", _lastNowMs);
            }
        }
    } else {
        _screen = Screen::HOME;
    }
}

void DisplayMenu::handleModuleDetailEvent(NavEvent ev) {
    if (ev == NavEvent::BACK) {
        _screen = Screen::MAIN_MENU;
        return;
    }

    const UiModuleControl* ctrl = findControl(_selectedModId);
    const size_t actCount = (ctrl != nullptr && ctrl->actionCount != nullptr)
                                ? ctrl->actionCount(ctrl->ctx)
                                : 0;
    const size_t totalItems = actCount + 1U;  // Actions + Back

    if (ev == NavEvent::UP) {
        _subCursor = (_subCursor == 0) ? (totalItems - 1) : (_subCursor - 1);
        return;
    }
    if (ev == NavEvent::DOWN || (ev == NavEvent::LONG_SELECT && !hasAltNavigation())) {
        _subCursor = (_subCursor + 1) % totalItems;
        return;
    }
    if (ev == NavEvent::LONG_SELECT && hasAltNavigation()) {
        _screen = Screen::MAIN_MENU;
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor >= actCount) {
        _screen = Screen::MAIN_MENU;
        return;
    }

    if (ctrl != nullptr && ctrl->triggerAction != nullptr) {
        char msg[64] = {};
        const bool ok = ctrl->triggerAction(ctrl->ctx, _subCursor, msg, sizeof(msg));
        if (msg[0] != '\0') {
            setFeedback(msg, _lastNowMs);
        } else {
            setFeedback(ok ? "Action OK" : "Action failed", _lastNowMs);
        }
    }
}

void DisplayMenu::handleMascotTheaterEvent(NavEvent ev) {
    const size_t scCount = MascotAnimator::scenarioCount();
    const size_t totalItems = scCount + 2U;  // 13 scenarios + Auto Mode + Back

    if (ev == NavEvent::BACK) {
        _screen = Screen::MAIN_MENU;
        return;
    }
    if (ev == NavEvent::UP) {
        _subCursor = (_subCursor == 0) ? (totalItems - 1) : (_subCursor - 1);
    } else if (ev == NavEvent::DOWN || (ev == NavEvent::LONG_SELECT && !hasAltNavigation())) {
        _subCursor = (_subCursor + 1) % totalItems;
    } else if (ev == NavEvent::LONG_SELECT && hasAltNavigation()) {
        _screen = Screen::MAIN_MENU;
        return;
    } else if (ev == NavEvent::SELECT) {
        if (_subCursor == scCount) {
            if (_mascot != nullptr) {
                const bool webActive = (_webUi != nullptr) ? _webUi->isActive() : false;
                _mascot->setSystemState(_telemetry.lowBattery, webActive);
            }
            setFeedback("Mascot: AUTO", _lastNowMs);
            return;
        }
        if (_subCursor > scCount) {
            _screen = Screen::MAIN_MENU;
            return;
        }
    } else {
        return;
    }

    if (_subCursor < scCount && _mascot != nullptr) {
        const MascotScenarioMeta& meta = MascotAnimator::scenarioMeta(_subCursor);
        _mascot->setScenario(meta.id, false);
        if (ev == NavEvent::SELECT) {
            setFeedback(meta.statusText, _lastNowMs);
        }
    }
}

void DisplayMenu::handleSettingsModulesEvent(NavEvent ev) {
    IModule* mods[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t modCount = allModulesSnapshot(mods, ModuleRegistry::MAX_MODULES);
    const size_t totalItems = modCount + 1U;  // Modules + Back

    if (ev == NavEvent::BACK) {
        _screen = Screen::MAIN_MENU;
        return;
    }
    if (ev == NavEvent::UP) {
        _subCursor = (_subCursor == 0) ? (totalItems - 1) : (_subCursor - 1);
        return;
    }
    if (ev == NavEvent::DOWN || (ev == NavEvent::LONG_SELECT && !hasAltNavigation())) {
        _subCursor = (_subCursor + 1) % totalItems;
        return;
    }
    if (ev == NavEvent::LONG_SELECT && hasAltNavigation()) {
        _screen = Screen::MAIN_MENU;
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor >= modCount) {
        _screen = Screen::MAIN_MENU;
        return;
    }

    IModule* target = mods[_subCursor];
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
}

void DisplayMenu::handleSettingsPinsEvent(NavEvent ev) {
    const size_t totalItems = kEditablePinCount + 2U;  // Pins + Reset Defaults + Back

    if (ev == NavEvent::BACK) {
        _screen = Screen::MAIN_MENU;
        return;
    }
    if (ev == NavEvent::UP) {
        _subCursor = (_subCursor == 0) ? (totalItems - 1) : (_subCursor - 1);
        return;
    }
    if (ev == NavEvent::DOWN || (ev == NavEvent::LONG_SELECT && !hasAltNavigation())) {
        _subCursor = (_subCursor + 1) % totalItems;
        return;
    }
    if (ev == NavEvent::LONG_SELECT && hasAltNavigation()) {
        _screen = Screen::MAIN_MENU;
        return;
    }
    if (ev != NavEvent::SELECT) {
        return;
    }

    if (_subCursor < kEditablePinCount) {
        _selectedPinIndex = _subCursor;
        int8_t curGpio = -1;
        if (_config != nullptr) {
            _config->getSinglePin(kEditablePinSignals[_selectedPinIndex], curGpio);
        }
        _candidateGpio = curGpio;
        _screen = Screen::PIN_EDIT;
    } else if (_subCursor == kEditablePinCount) {
        if (_config != nullptr) {
            _config->resetToDefaults();
            _config->save();
        }
        setFeedback("Pins reset to defaults", _lastNowMs);
    } else {
        _screen = Screen::MAIN_MENU;
    }
}

void DisplayMenu::handlePinEditEvent(NavEvent ev) {
    if (ev == NavEvent::BACK) {
        _screen = Screen::SETTINGS_PINS;
        return;
    }
    if (ev == NavEvent::UP) {
        _candidateGpio = (_candidateGpio <= -1) ? 48 : static_cast<int8_t>(_candidateGpio - 1);
        return;
    }
    if (ev == NavEvent::DOWN || (ev == NavEvent::LONG_SELECT && !hasAltNavigation())) {
        _candidateGpio = (_candidateGpio >= 48) ? -1 : static_cast<int8_t>(_candidateGpio + 1);
        return;
    }
    if (ev == NavEvent::LONG_SELECT && hasAltNavigation()) {
        _screen = Screen::SETTINGS_PINS;
        return;
    }
    if (ev != NavEvent::SELECT || _config == nullptr) {
        return;
    }

    const char* sig = kEditablePinSignals[_selectedPinIndex];
    const PinValidationResult res = _config->setSinglePin(sig, _candidateGpio);
    if (!res.valid) {
        setFeedback(res.message[0] != '\0' ? res.message : "Guardrail rejected", _lastNowMs);
        return;
    }
    const bool saved = _config->save();
    setFeedback(saved ? "Saved! Reboot to apply" : "Updated in RAM", _lastNowMs);
    _screen = Screen::SETTINGS_PINS;
}

void DisplayMenu::drawHeader(const char* title, const char* rightTag) {
    if (_display == nullptr) {
        return;
    }
    const uint16_t w = _display->width();
    const uint8_t scale = (w >= 200) ? 2 : 1;
    const int16_t lineY = (scale >= 2) ? 20 : 11;

    _display->drawText(2, 1, title != nullptr ? title : "SENTINEL", scale, false);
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
    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200 && h >= 120);

    char rightTag[20] = {};
    if (_telemetry.batteryMv > 0) {
        std::snprintf(rightTag, sizeof(rightTag), "%u%%", static_cast<unsigned>(_telemetry.batteryPct));
    } else {
        std::snprintf(rightTag, sizeof(rightTag), "%s",
                      (_webUi != nullptr && _webUi->isActive()) ? "WEB" : "S3");
    }
    drawHeader("SENTINEL", rightTag);

    const uint8_t* bmp = (_mascot != nullptr) ? _mascot->currentFrameBitmap() : nullptr;
    const uint16_t mw = (_mascot != nullptr) ? _mascot->width() : 64;
    const uint16_t mh = (_mascot != nullptr) ? _mascot->height() : 48;
    const char* mLine = (_mascot != nullptr) ? _mascot->statusLine() : "SENTI";

    const int16_t xbmY = large ? 28 : 14;
    const int16_t xbmX = large ? 8 : 0;
    if (bmp != nullptr) {
        _display->drawXbm(xbmX, xbmY, static_cast<int16_t>(mw), static_cast<int16_t>(mh), bmp);
    }

    IModule* vis[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t visCount = visibleModulesSnapshot(vis, ModuleRegistry::MAX_MODULES);
    const size_t totalCount = (_registry != nullptr) ? _registry->count() : 0;
    const bool webOn = (_webUi != nullptr) && _webUi->isActive();
    const uint32_t clients = (_webUi != nullptr) ? _webUi->activeClients() : 0;

    const int16_t infoX = large ? 84 : 66;
    const int16_t stepY = large ? 18 : 11;
    int16_t y = large ? 28 : 15;

    char line[36] = {};
    _display->drawText(infoX, y, mLine, 1, false);
    y += stepY;

    std::snprintf(line, sizeof(line), "MOD:%u/%u",
                  static_cast<unsigned>(visCount), static_cast<unsigned>(totalCount));
    _display->drawText(infoX, y, line, 1, false);
    y += stepY;

    if (webOn) {
        std::snprintf(line, sizeof(line), "WEB:ON(%lu)", static_cast<unsigned long>(clients));
    } else {
        std::snprintf(line, sizeof(line), "WEB:OFF");
    }
    _display->drawText(infoX, y, line, 1, false);
    y += stepY;

    if (_telemetry.psramTotalKb > 0) {
        std::snprintf(line, sizeof(line), "PSR:%luK", static_cast<unsigned long>(_telemetry.psramFreeKb));
    } else {
        std::snprintf(line, sizeof(line), "[SEL]MENU");
    }
    _display->drawText(infoX, y, line, 1, false);

    if (large) {
        _display->drawHLine(0, static_cast<int16_t>(h - 28), static_cast<int16_t>(w));
        if (webOn && _telemetry.webUiUrl[0] != '\0') {
            _display->drawText(4, static_cast<int16_t>(h - 24), _telemetry.webUiUrl, 1, false);
        }
        _display->drawText(4, static_cast<int16_t>(h - 13),
                           hasAltNavigation() ? "UP/DN Nav  SEL Open" : "SEL Menu  2x Back",
                           1, false);
    }
}

void DisplayMenu::renderMainMenu() {
    IModule* visible[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t visCount = visibleModulesSnapshot(visible, ModuleRegistry::MAX_MODULES);
    const size_t totalItems = visCount + 5U;

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const uint8_t headerPx = (w >= 200) ? 24 : 13;
    const uint8_t rowH = (w >= 200) ? 18 : 11;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);

    if (_cursor >= totalItems) {
        _cursor = 0;
    }
    adjustScroll(_cursor, visRows, _scrollOffset);

    char countTag[16] = {};
    std::snprintf(countTag, sizeof(countTag), "%u/%u",
                  static_cast<unsigned>(_cursor + 1), static_cast<unsigned>(totalItems));
    drawHeader("MENU", countTag);

    const bool webOn = (_webUi != nullptr) && _webUi->isActive();
    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _scrollOffset + row;
        if (idx >= totalItems) {
            break;
        }

        char label[32] = {};
        if (idx < visCount) {
            const UiModuleControl* ctrl = findControl(visible[idx]->id());
            const bool busy = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
            std::snprintf(label, sizeof(label), "%s%s", visible[idx]->name(), busy ? " *" : "");
        } else {
            const size_t sysIdx = idx - visCount;
            if (sysIdx == 0) {
                std::snprintf(label, sizeof(label), "Mascot Theater");
            } else if (sysIdx == 1) {
                std::snprintf(label, sizeof(label), "Settings: Modules");
            } else if (sysIdx == 2) {
                std::snprintf(label, sizeof(label), "Settings: Pins");
            } else if (sysIdx == 3) {
                std::snprintf(label, sizeof(label), "Web UI: %s", webOn ? "ON" : "OFF");
            } else {
                std::snprintf(label, sizeof(label), "< Back");
            }
        }

        const int16_t y = static_cast<int16_t>(headerPx + row * rowH);
        const bool selected = (idx == _cursor);
        _display->drawText(2, y, label, 1, selected);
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

    const ModuleStatus st = mod->status();
    const bool busy = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
    drawHeader(mod->name(), busy ? "BUSY" : "RDY");

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const uint8_t rowH = (w >= 200) ? 18 : 11;
    const uint8_t listStart = (w >= 200) ? 46 : 25;

    _display->drawText(2, (w >= 200) ? 24 : 13, st.summary[0] ? st.summary : "Ready", 1, false);

    const size_t actCount = (ctrl != nullptr && ctrl->actionCount != nullptr)
                                ? ctrl->actionCount(ctrl->ctx)
                                : 0;
    const size_t totalItems = actCount + 1U;
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }

    const size_t visRows = computeVisibleRows(h, listStart + (_feedback[0] ? rowH : 0), rowH);
    adjustScroll(_subCursor, visRows, _subScroll);

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        const char* lbl = (idx < actCount && ctrl != nullptr && ctrl->actionLabel != nullptr)
                              ? ctrl->actionLabel(ctrl->ctx, idx)
                              : "< Back";
        const int16_t y = static_cast<int16_t>(listStart + row * rowH);
        _display->drawText(2, y, lbl != nullptr ? lbl : "Action", 1, idx == _subCursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderMascotTheater() {
    const size_t scCount = MascotAnimator::scenarioCount();
    const size_t totalItems = scCount + 2U;
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }

    drawHeader("THEATER");

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const bool large = (w >= 200);
    const int16_t xbmY = large ? 28 : 14;

    if (_mascot != nullptr && _mascot->currentFrameBitmap() != nullptr) {
        _display->drawXbm(0, xbmY,
                          static_cast<int16_t>(_mascot->width()),
                          static_cast<int16_t>(_mascot->height()),
                          _mascot->currentFrameBitmap());
    }

    const int16_t rx = 66;
    const int16_t stepY = large ? 18 : 11;
    int16_t y = large ? 28 : 15;

    if (_subCursor < scCount) {
        const MascotScenarioMeta& meta = MascotAnimator::scenarioMeta(_subCursor);
        _display->drawText(rx, y, meta.statusText, 1, true);
        y += stepY;
        _display->drawText(rx, y, meta.name, 1, false);
        y += stepY;
        _display->drawText(rx, y, meta.defaultOneShot ? "ONE-SHOT" : "LOOP", 1, false);
    } else if (_subCursor == scCount) {
        _display->drawText(rx, y, "AUTO MODE", 1, true);
        y += stepY;
        _display->drawText(rx, y, "System", 1, false);
    } else {
        _display->drawText(rx, y, "< Back", 1, true);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(rx, static_cast<int16_t>(h - stepY), _feedback, 1, false);
    }
}

void DisplayMenu::renderSettingsModules() {
    IModule* mods[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t modCount = allModulesSnapshot(mods, ModuleRegistry::MAX_MODULES);
    const size_t totalItems = modCount + 1U;
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const uint8_t headerPx = (w >= 200) ? 24 : 13;
    const uint8_t rowH = (w >= 200) ? 18 : 11;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    adjustScroll(_subCursor, visRows, _subScroll);

    drawHeader("MODULES", "CFG");

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        char line[32] = {};
        if (idx < modCount) {
            IModule* m = mods[idx];
            std::snprintf(line, sizeof(line), "[%c]%c %s",
                          m->isEnabled() ? 'x' : ' ',
                          m->isConnected() ? '*' : '-',
                          m->id());
        } else {
            std::snprintf(line, sizeof(line), "< Back");
        }
        const int16_t y = static_cast<int16_t>(headerPx + row * rowH);
        _display->drawText(2, y, line, 1, idx == _subCursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderSettingsPins() {
    const size_t totalItems = kEditablePinCount + 2U;
    if (_subCursor >= totalItems) {
        _subCursor = 0;
    }

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const uint8_t headerPx = (w >= 200) ? 24 : 13;
    const uint8_t rowH = (w >= 200) ? 18 : 11;
    const size_t visRows = computeVisibleRows(h, headerPx + (_feedback[0] ? rowH : 0), rowH);
    adjustScroll(_subCursor, visRows, _subScroll);

    drawHeader("PINS", "N16R8");

    for (size_t row = 0; row < visRows; ++row) {
        const size_t idx = _subScroll + row;
        if (idx >= totalItems) {
            break;
        }
        char line[32] = {};
        if (idx < kEditablePinCount) {
            int8_t gpio = -1;
            if (_config != nullptr) {
                _config->getSinglePin(kEditablePinSignals[idx], gpio);
            }
            std::snprintf(line, sizeof(line), "%s:%d", kEditablePinSignals[idx], static_cast<int>(gpio));
        } else if (idx == kEditablePinCount) {
            std::snprintf(line, sizeof(line), "Reset Defaults");
        } else {
            std::snprintf(line, sizeof(line), "< Back");
        }
        const int16_t y = static_cast<int16_t>(headerPx + row * rowH);
        _display->drawText(2, y, line, 1, idx == _subCursor);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - rowH), _feedback, 1, true);
    }
}

void DisplayMenu::renderPinEdit() {
    const char* sig = kEditablePinSignals[_selectedPinIndex];
    drawHeader("EDIT PIN", sig);

    const uint16_t w = _display->width();
    const uint16_t h = _display->height();
    const int16_t stepY = (w >= 200) ? 18 : 11;
    int16_t y = (w >= 200) ? 28 : 14;

    int8_t savedGpio = -1;
    if (_config != nullptr) {
        _config->getSinglePin(sig, savedGpio);
    }

    char line[40] = {};
    std::snprintf(line, sizeof(line), "Signal: %s (now %d)", sig, static_cast<int>(savedGpio));
    _display->drawText(2, y, line, 1, false);
    y += stepY;

    if (_candidateGpio < 0) {
        std::snprintf(line, sizeof(line), "New: UNASSIGNED (-1)");
    } else {
        std::snprintf(line, sizeof(line), "New: GPIO %d", static_cast<int>(_candidateGpio));
    }
    _display->drawText(2, y, line, 1, true);
    y += stepY;

    const PinValidationResult probe = (_candidateGpio == -1)
                                          ? PinValidationResult{}
                                          : PinGuardrails::validatePin(_candidateGpio, PinRole::GPIO_OUTPUT);
    if (_candidateGpio == -1) {
        _display->drawText(2, y, "Guardrail: OK (off)", 1, false);
    } else if (_candidateGpio == 0 && std::strcmp(sig, "btnSel") == 0) {
        _display->drawText(2, y, "Guardrail: OK (BTN0)", 1, false);
    } else if (probe.valid) {
        _display->drawText(2, y, "Guardrail: Safe GPIO", 1, false);
    } else {
        _display->drawText(2, y, probe.message, 1, false);
    }

    if (_feedback[0] != '\0') {
        _display->drawText(2, static_cast<int16_t>(h - stepY), _feedback, 1, true);
    } else {
        _display->drawText(2, static_cast<int16_t>(h - stepY),
                           hasAltNavigation() ? "UP/DN Val  SEL Save" : "HOLD Step  SEL Save",
                           1, false);
    }
}

void DisplayMenu::exportSnapshot(DisplayScreenSnapshot& out) const {
    out = DisplayScreenSnapshot{};
    out.selectedRow = -1;
    copyTruncated(out.feedback, sizeof(out.feedback), _feedback);

    char line[64] = {};
    const bool webOn = (_webUi != nullptr) && _webUi->isActive();

    switch (_screen) {
        case Screen::HOME: {
            copyTruncated(out.screen, sizeof(out.screen), "HOME");
            copyTruncated(out.title, sizeof(out.title), "SENTINEL");
            if (_telemetry.batteryMv > 0) {
                std::snprintf(out.rightTag, sizeof(out.rightTag), "%u%%",
                              static_cast<unsigned>(_telemetry.batteryPct));
            } else {
                copyTruncated(out.rightTag, sizeof(out.rightTag), webOn ? "WEB" : "S3");
            }

            const char* mLine = (_mascot != nullptr) ? _mascot->statusLine() : "SENTI";
            appendSnapLine(out, mLine);

            IModule* vis[ModuleRegistry::MAX_MODULES] = {nullptr};
            const size_t visCount = visibleModulesSnapshot(vis, ModuleRegistry::MAX_MODULES);
            const size_t totalCount = (_registry != nullptr) ? _registry->count() : 0;
            std::snprintf(line, sizeof(line), "MOD:%u/%u",
                          static_cast<unsigned>(visCount), static_cast<unsigned>(totalCount));
            appendSnapLine(out, line);

            const uint32_t clients = (_webUi != nullptr) ? _webUi->activeClients() : 0;
            if (webOn) {
                std::snprintf(line, sizeof(line), "WEB:ON(%lu)", static_cast<unsigned long>(clients));
            } else {
                std::snprintf(line, sizeof(line), "WEB:OFF");
            }
            appendSnapLine(out, line);

            if (_telemetry.psramTotalKb > 0) {
                std::snprintf(line, sizeof(line), "PSR:%luK",
                              static_cast<unsigned long>(_telemetry.psramFreeKb));
            } else {
                std::snprintf(line, sizeof(line), "[SEL]MENU");
            }
            appendSnapLine(out, line);

            if (webOn && _telemetry.webUiUrl[0] != '\0') {
                appendSnapLine(out, _telemetry.webUiUrl);
            }
            appendSnapLine(out, hasAltNavigation() ? "UP/DN Nav  SEL Open" : "SEL Menu  2x Back");
            break;
        }
        case Screen::MAIN_MENU: {
            copyTruncated(out.screen, sizeof(out.screen), "MAIN_MENU");
            copyTruncated(out.title, sizeof(out.title), "MENU");
            IModule* visible[ModuleRegistry::MAX_MODULES] = {nullptr};
            const size_t visCount = visibleModulesSnapshot(visible, ModuleRegistry::MAX_MODULES);
            const size_t totalItems = visCount + 5U;
            const size_t cur = (_cursor < totalItems) ? _cursor : 0;
            const size_t visRows = 7U;
            size_t scroll = _scrollOffset;
            adjustScroll(cur, visRows, scroll);

            std::snprintf(out.rightTag, sizeof(out.rightTag), "%u/%u",
                          static_cast<unsigned>(cur + 1U), static_cast<unsigned>(totalItems));

            for (size_t row = 0; row < visRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                if (idx < visCount) {
                    const UiModuleControl* ctrl = findControl(visible[idx]->id());
                    const bool busy = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
                    std::snprintf(line, sizeof(line), "%s%s", visible[idx]->name(), busy ? " *" : "");
                } else {
                    const size_t sysIdx = idx - visCount;
                    if (sysIdx == 0) {
                        std::snprintf(line, sizeof(line), "Mascot Theater");
                    } else if (sysIdx == 1) {
                        std::snprintf(line, sizeof(line), "Settings: Modules");
                    } else if (sysIdx == 2) {
                        std::snprintf(line, sizeof(line), "Settings: Pins");
                    } else if (sysIdx == 3) {
                        std::snprintf(line, sizeof(line), "Web UI: %s", webOn ? "ON" : "OFF");
                    } else {
                        std::snprintf(line, sizeof(line), "< Back");
                    }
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
                appendSnapLine(out, "Module unavailable");
                appendSnapLine(out, "< Back");
                out.selectedRow = 1;
                break;
            }
            const ModuleStatus st = mod->status();
            const bool busy = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
            copyTruncated(out.title, sizeof(out.title), mod->name());
            copyTruncated(out.rightTag, sizeof(out.rightTag), busy ? "BUSY" : "RDY");
            appendSnapLine(out, st.summary[0] ? st.summary : "Ready");

            const size_t actCount = (ctrl != nullptr && ctrl->actionCount != nullptr)
                                        ? ctrl->actionCount(ctrl->ctx)
                                        : 0;
            const size_t totalItems = actCount + 1U;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            const size_t visRows = 6U;
            size_t scroll = _subScroll;
            adjustScroll(cur, visRows, scroll);

            for (size_t row = 0; row < visRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                const char* lbl = (idx < actCount && ctrl != nullptr && ctrl->actionLabel != nullptr)
                                      ? ctrl->actionLabel(ctrl->ctx, idx)
                                      : "< Back";
                appendSnapLine(out, lbl != nullptr ? lbl : "Action");
            }
            out.selectedRow = static_cast<int8_t>(1U + (cur - scroll));
            break;
        }
        case Screen::MASCOT_THEATER: {
            copyTruncated(out.screen, sizeof(out.screen), "MASCOT_THEATER");
            copyTruncated(out.title, sizeof(out.title), "THEATER");
            out.rightTag[0] = '\0';

            const size_t scCount = MascotAnimator::scenarioCount();
            const size_t totalItems = scCount + 2U;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            if (cur < scCount) {
                const MascotScenarioMeta& meta = MascotAnimator::scenarioMeta(cur);
                appendSnapLine(out, meta.statusText);
                appendSnapLine(out, meta.name);
                appendSnapLine(out, meta.defaultOneShot ? "ONE-SHOT" : "LOOP");
            } else if (cur == scCount) {
                appendSnapLine(out, "AUTO MODE");
                appendSnapLine(out, "System");
            } else {
                appendSnapLine(out, "< Back");
            }
            out.selectedRow = 0;
            break;
        }
        case Screen::SETTINGS_MODULES: {
            copyTruncated(out.screen, sizeof(out.screen), "SETTINGS_MODULES");
            copyTruncated(out.title, sizeof(out.title), "MODULES");
            copyTruncated(out.rightTag, sizeof(out.rightTag), "CFG");

            IModule* mods[ModuleRegistry::MAX_MODULES] = {nullptr};
            const size_t modCount = allModulesSnapshot(mods, ModuleRegistry::MAX_MODULES);
            const size_t totalItems = modCount + 1U;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            const size_t visRows = 7U;
            size_t scroll = _subScroll;
            adjustScroll(cur, visRows, scroll);

            for (size_t row = 0; row < visRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                if (idx < modCount) {
                    IModule* m = mods[idx];
                    std::snprintf(line, sizeof(line), "[%c]%c %s",
                                  m->isEnabled() ? 'x' : ' ',
                                  m->isConnected() ? '*' : '-',
                                  m->id());
                } else {
                    std::snprintf(line, sizeof(line), "< Back");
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

            const size_t totalItems = kEditablePinCount + 2U;
            const size_t cur = (_subCursor < totalItems) ? _subCursor : 0;
            const size_t visRows = 7U;
            size_t scroll = _subScroll;
            adjustScroll(cur, visRows, scroll);

            for (size_t row = 0; row < visRows; ++row) {
                const size_t idx = scroll + row;
                if (idx >= totalItems) {
                    break;
                }
                if (idx < kEditablePinCount) {
                    int8_t gpio = -1;
                    if (_config != nullptr) {
                        _config->getSinglePin(kEditablePinSignals[idx], gpio);
                    }
                    std::snprintf(line, sizeof(line), "%s:%d",
                                  kEditablePinSignals[idx], static_cast<int>(gpio));
                } else if (idx == kEditablePinCount) {
                    std::snprintf(line, sizeof(line), "Reset Defaults");
                } else {
                    std::snprintf(line, sizeof(line), "< Back");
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

            int8_t savedGpio = -1;
            if (_config != nullptr) {
                _config->getSinglePin(sig, savedGpio);
            }
            std::snprintf(line, sizeof(line), "Signal: %s (now %d)", sig, static_cast<int>(savedGpio));
            appendSnapLine(out, line);

            if (_candidateGpio < 0) {
                std::snprintf(line, sizeof(line), "New: UNASSIGNED (-1)");
            } else {
                std::snprintf(line, sizeof(line), "New: GPIO %d", static_cast<int>(_candidateGpio));
            }
            appendSnapLine(out, line);

            const PinValidationResult probe = (_candidateGpio == -1)
                                                  ? PinValidationResult{}
                                                  : PinGuardrails::validatePin(_candidateGpio, PinRole::GPIO_OUTPUT);
            if (_candidateGpio == -1) {
                appendSnapLine(out, "Guardrail: OK (off)");
            } else if (_candidateGpio == 0 && std::strcmp(sig, "btnSel") == 0) {
                appendSnapLine(out, "Guardrail: OK (BTN0)");
            } else if (probe.valid) {
                appendSnapLine(out, "Guardrail: Safe GPIO");
            } else {
                appendSnapLine(out, probe.message);
            }

            appendSnapLine(out, hasAltNavigation() ? "UP/DN Val  SEL Save" : "HOLD Step  SEL Save");
            out.selectedRow = 1;
            break;
        }
    }
}
