#include "ui/mascot_animator.h"

namespace {

char asciiLower(char ch) {
    if (ch >= 'A' && ch <= 'Z') {
        return static_cast<char>(ch - 'A' + 'a');
    }
    return ch;
}

bool equalsIgnoreCase(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (asciiLower(*a) != asciiLower(*b)) {
            return false;
        }
        ++a;
        ++b;
    }
    return (*a == '\0' && *b == '\0');
}

MascotScenario sanitizeScenario(MascotScenario sc) {
    const size_t idx = static_cast<size_t>(sc);
    if (idx >= MASCOT_SCENARIO_COUNT) {
        return MascotScenario::IDLE_CHILL;
    }
    return sc;
}

}  // namespace

void MascotAnimator::init(uint32_t nowMs, bool playBootSplash) {
    _lastNowMs = nowMs;
    _lastFrameMs = nowMs;
    _frameIndex = 0;
    _sleeping = false;
    _webUiActive = false;
    _hasActiveModule = false;
    _activeModule = MascotScenario::IDLE_CHILL;
    _hasManualScenario = false;
    _manualScenario = MascotScenario::IDLE_CHILL;
    _menuPreviewActive = false;
    _menuPreviewScenario = MascotScenario::IDLE_CHILL;
    _initialized = true;

    if (playBootSplash) {
        _current = MascotScenario::BOOT_SPLASH;
        _oneShot = true;
    } else {
        _current = MascotScenario::IDLE_CHILL;
        _oneShot = false;
    }
    _dirty = true;
}

bool MascotAnimator::update(uint32_t nowMs) {
    if (!_initialized) {
        init(nowMs, true);
        return true;
    }

    _lastNowMs = nowMs;
    const MascotScenarioMeta& meta = getMascotScenarioMeta(_current);
    const uint32_t fps = (meta.fps > 0) ? static_cast<uint32_t>(meta.fps) : 4u;
    const uint32_t intervalMs = 1000u / fps;
    const uint32_t elapsed = nowMs - _lastFrameMs;

    if (elapsed < intervalMs) {
        return false;
    }

    _lastFrameMs = nowMs;
    const uint8_t nextFrame = static_cast<uint8_t>(_frameIndex + 1u);

    if (nextFrame >= meta.frameCount) {
        if (_oneShot) {
            const MascotScenario fallback = resolveFallbackScenario();
            _oneShot = false;
            _current = fallback;
            _frameIndex = 0;
        } else {
            _frameIndex = 0;
        }
    } else {
        _frameIndex = nextFrame;
    }

    _dirty = true;
    return true;
}

void MascotAnimator::setScenario(MascotScenario sc) {
    const MascotScenario safe = sanitizeScenario(sc);
    const MascotScenarioMeta& meta = getMascotScenarioMeta(safe);
    setScenario(safe, meta.defaultOneShot);
}

void MascotAnimator::setScenario(MascotScenario sc, bool oneShot) {
    if (!_initialized) {
        init(0, false);
    }
    const MascotScenario safe = sanitizeScenario(sc);
    if (!oneShot) {
        _hasManualScenario = (safe != MascotScenario::IDLE_CHILL);
        _manualScenario = safe;
    }
    transitionTo(safe, oneShot, oneShot);
}

void MascotAnimator::playTransitionThenLoop(MascotScenario transientSc, MascotScenario loopSc) {
    if (!_initialized) {
        init(0, false);
    }
    _menuPreviewActive = true;
    _menuPreviewScenario = sanitizeScenario(loopSc);
    transitionTo(sanitizeScenario(transientSc), true, true);
}

void MascotAnimator::setMenuPreview(bool active, MascotScenario loopSc) {
    if (!_initialized) {
        init(0, false);
    }
    _menuPreviewActive = active;
    _menuPreviewScenario = sanitizeScenario(loopSc);
    if (!active) {
        if (!_oneShot) {
            transitionTo(resolveFallbackScenario(), false, false);
        }
        return;
    }
    if (!_oneShot) {
        transitionTo(_menuPreviewScenario, false, false);
    }
}

bool MascotAnimator::isMenuPreview() const {
    return _menuPreviewActive;
}

bool MascotAnimator::triggerFromModule(const char* modId, bool active) {
    if (!_initialized) {
        init(0, false);
    }

    if (modId == nullptr || modId[0] == '\0') {
        if (!active) {
            _hasActiveModule = false;
            _activeModule = MascotScenario::IDLE_CHILL;
            if (!_oneShot) {
                transitionTo(resolveFallbackScenario(), false, false);
            }
            return true;
        }
        return false;
    }

    MascotScenario mapped = MascotScenario::IDLE_CHILL;
    bool isEventOneShot = false;
    bool recognized = true;

    if (equalsIgnoreCase(modId, "wifi") || equalsIgnoreCase(modId, "wifi_scan")) {
        mapped = MascotScenario::SCAN_WIFI;
    } else if (equalsIgnoreCase(modId, "snorty") || equalsIgnoreCase(modId, "snorty_scan")) {
        mapped = MascotScenario::SNORTY_SCAN;
    } else if (equalsIgnoreCase(modId, "snorty_audit")) {
        mapped = MascotScenario::SNORTY_AUDIT;
    } else if (equalsIgnoreCase(modId, "snorty_happy")) {
        mapped = MascotScenario::SNORTY_HAPPY;
    } else if (equalsIgnoreCase(modId, "wps") || equalsIgnoreCase(modId, "wps_pbc")) {
        mapped = MascotScenario::WPS_PAIRING;
    } else if (equalsIgnoreCase(modId, "deauth") || equalsIgnoreCase(modId, "deauth_alert")) {
        mapped = MascotScenario::DEAUTH_ALERT;
    } else if (equalsIgnoreCase(modId, "lan") || equalsIgnoreCase(modId, "lan_scan")) {
        mapped = MascotScenario::LAN_SCAN;
    } else if (equalsIgnoreCase(modId, "portal") || equalsIgnoreCase(modId, "captive")) {
        mapped = MascotScenario::PORTAL_LURE;
    } else if (equalsIgnoreCase(modId, "ble") || equalsIgnoreCase(modId, "bluetooth")) {
        mapped = MascotScenario::SCAN_BLE;
    } else if (equalsIgnoreCase(modId, "nrf24")) {
        mapped = MascotScenario::RF_NRF24;
    } else if (equalsIgnoreCase(modId, "subghz") || equalsIgnoreCase(modId, "cc1101") ||
               equalsIgnoreCase(modId, "rf")) {
        mapped = MascotScenario::RF_TX_SUBGHZ;
    } else if (equalsIgnoreCase(modId, "ir") || equalsIgnoreCase(modId, "infrared")) {
        mapped = MascotScenario::IR_BLAST;
    } else if (equalsIgnoreCase(modId, "nfc") || equalsIgnoreCase(modId, "pn532") ||
               equalsIgnoreCase(modId, "rfid")) {
        mapped = MascotScenario::NFC_READ;
    } else if (equalsIgnoreCase(modId, "usbhid") || equalsIgnoreCase(modId, "usb_hid") ||
               equalsIgnoreCase(modId, "badusb") || equalsIgnoreCase(modId, "hid")) {
        mapped = MascotScenario::USB_HID;
    } else if (equalsIgnoreCase(modId, "gps") || equalsIgnoreCase(modId, "wardrive")) {
        mapped = MascotScenario::GPS_SEARCH;
    } else if (equalsIgnoreCase(modId, "settings")) {
        mapped = MascotScenario::SETTINGS_GEAR;
    } else if (equalsIgnoreCase(modId, "files") || equalsIgnoreCase(modId, "sd")) {
        mapped = MascotScenario::FILES_BROWSE;
    } else if (equalsIgnoreCase(modId, "cli") || equalsIgnoreCase(modId, "terminal")) {
        mapped = MascotScenario::CLI_TERMINAL;
    } else if (equalsIgnoreCase(modId, "webui") || equalsIgnoreCase(modId, "web_ui")) {
        _webUiActive = active;
        return true;
    } else if (equalsIgnoreCase(modId, "success") || equalsIgnoreCase(modId, "ok")) {
        mapped = MascotScenario::SUCCESS_HAPPY;
        isEventOneShot = true;
    } else if (equalsIgnoreCase(modId, "error") || equalsIgnoreCase(modId, "alert")) {
        mapped = MascotScenario::ALERT_ERROR;
        isEventOneShot = true;
    } else {
        recognized = false;
    }

    if (!recognized) {
        return false;
    }

    _hasManualScenario = false;

    if (isEventOneShot) {
        if (active) {
            transitionTo(mapped, true, true);
        }
        return true;
    }

    if (active) {
        _hasActiveModule = true;
        _activeModule = mapped;
        if (!_menuPreviewActive) {
            transitionTo(mapped, false, false);
        }
    } else {
        if (_hasActiveModule && _activeModule == mapped) {
            _hasActiveModule = false;
            _activeModule = MascotScenario::IDLE_CHILL;
        }
        if (!_oneShot && !_menuPreviewActive) {
            transitionTo(resolveFallbackScenario(), false, false);
        }
    }
    return true;
}

void MascotAnimator::setSystemState(bool sleeping, bool webUiActive) {
    if (!_initialized) {
        init(0, false);
    }

    _sleeping = sleeping;
    _webUiActive = webUiActive;
    _hasManualScenario = false;

    if (!_oneShot && !_hasActiveModule && !_menuPreviewActive) {
        transitionTo(resolveFallbackScenario(), false, false);
    }
}

void MascotAnimator::setSleeping(bool sleeping) {
    if (!_initialized) {
        init(0, false);
    }
    if (_sleeping == sleeping) {
        return;
    }
    _sleeping = sleeping;
    if (!_oneShot && !_hasActiveModule && !_menuPreviewActive) {
        transitionTo(resolveFallbackScenario(), false, false);
    }
}

void MascotAnimator::setWebUiActive(bool webUiActive) {
    _webUiActive = webUiActive;
}

MascotScenario MascotAnimator::currentScenario() const {
    return _current;
}

MascotScenario MascotAnimator::nextScenario() const {
    return resolveFallbackScenario();
}

const uint8_t* MascotAnimator::currentFrameBitmap() const {
    const MascotScenarioMeta& meta = getMascotScenarioMeta(_current);
    const uint8_t safeIdx = (_frameIndex < meta.frameCount) ? _frameIndex : 0u;
    return meta.frames[safeIdx];
}

uint8_t MascotAnimator::currentFrameIndex() const {
    return _frameIndex;
}

uint16_t MascotAnimator::width() const {
    return getMascotScenarioMeta(_current).width;
}

uint16_t MascotAnimator::height() const {
    return getMascotScenarioMeta(_current).height;
}

const char* MascotAnimator::statusLine() const {
    return getMascotScenarioMeta(_current).statusText;
}

bool MascotAnimator::isOneShot() const {
    return _oneShot;
}

bool MascotAnimator::isSleeping() const {
    return _sleeping;
}

bool MascotAnimator::isLowBattery() const {
    return _sleeping;
}

bool MascotAnimator::isWebUiActive() const {
    return _webUiActive;
}

bool MascotAnimator::hasActiveModule() const {
    return _hasActiveModule;
}

bool MascotAnimator::isDirty() const {
    return _dirty;
}

void MascotAnimator::clearDirty() {
    _dirty = false;
}

const MascotScenarioMeta& MascotAnimator::scenarioMeta() const {
    return getMascotScenarioMeta(_current);
}

const MascotScenarioMeta& MascotAnimator::scenarioMeta(MascotScenario sc) {
    return getMascotScenarioMeta(sc);
}

const MascotScenarioMeta& MascotAnimator::scenarioMeta(size_t index) {
    if (index >= MASCOT_SCENARIO_COUNT) {
        return getMascotScenarioMeta(MascotScenario::IDLE_CHILL);
    }
    return kMascotScenarios[index];
}

const MascotScenarioMeta* MascotAnimator::findScenario(const char* name) {
    if (name == nullptr || name[0] == '\0') {
        return nullptr;
    }

    for (size_t i = 0; i < MASCOT_SCENARIO_COUNT; ++i) {
        if (equalsIgnoreCase(kMascotScenarios[i].name, name) ||
            equalsIgnoreCase(kMascotScenarios[i].statusText, name)) {
            return &kMascotScenarios[i];
        }
    }

    // Friendly shorthand aliases
    struct AliasEntry {
        const char* alias;
        MascotScenario sc;
    };
    static constexpr AliasEntry kAliases[] = {
        {"boot", MascotScenario::BOOT_SPLASH},
        {"bobo_boot", MascotScenario::BOOT_SPLASH},
        {"idle", MascotScenario::IDLE_CHILL},
        {"bobo", MascotScenario::IDLE_CHILL},
        {"bobo_idle", MascotScenario::IDLE_CHILL},
        {"sleep", MascotScenario::SLEEP},
        {"bobo_sleep", MascotScenario::SLEEP},
        {"sleeping", MascotScenario::SLEEP},
        {"sleep_lowbat", MascotScenario::SLEEP},
        {"lowbat", MascotScenario::SLEEP},
        {"hop_next", MascotScenario::MENU_HOP_NEXT},
        {"next", MascotScenario::MENU_HOP_NEXT},
        {"hop_prev", MascotScenario::MENU_HOP_PREV},
        {"prev", MascotScenario::MENU_HOP_PREV},
        {"select", MascotScenario::OPTION_SELECT},
        {"back", MascotScenario::MENU_BACK},
        {"wifi", MascotScenario::SCAN_WIFI},
        {"portal", MascotScenario::PORTAL_LURE},
        {"captive", MascotScenario::PORTAL_LURE},
        {"ble", MascotScenario::SCAN_BLE},
        {"nrf24", MascotScenario::RF_NRF24},
        {"subghz", MascotScenario::RF_TX_SUBGHZ},
        {"rf", MascotScenario::RF_TX_SUBGHZ},
        {"ir", MascotScenario::IR_BLAST},
        {"nfc", MascotScenario::NFC_READ},
        {"usbhid", MascotScenario::USB_HID},
        {"usb_hid", MascotScenario::USB_HID},
        {"badusb", MascotScenario::USB_HID},
        {"gps", MascotScenario::GPS_SEARCH},
        {"settings", MascotScenario::SETTINGS_GEAR},
        {"webui", MascotScenario::WEBUI_ONLINE},
        {"files", MascotScenario::FILES_BROWSE},
        {"sd", MascotScenario::FILES_BROWSE},
        {"cli", MascotScenario::CLI_TERMINAL},
        {"terminal", MascotScenario::CLI_TERMINAL},
        {"success", MascotScenario::SUCCESS_HAPPY},
        {"happy", MascotScenario::SUCCESS_HAPPY},
        {"alert", MascotScenario::ALERT_ERROR},
        {"error", MascotScenario::ALERT_ERROR},
        {"snorty", MascotScenario::SNORTY_SCAN},
        {"snorty_scan", MascotScenario::SNORTY_SCAN},
        {"snorty_audit", MascotScenario::SNORTY_AUDIT},
        {"snorty_happy", MascotScenario::SNORTY_HAPPY},
        {"oink", MascotScenario::SNORTY_HAPPY},
        {"wps", MascotScenario::WPS_PAIRING},
        {"wps_pbc", MascotScenario::WPS_PAIRING},
        {"deauth", MascotScenario::DEAUTH_ALERT},
        {"jam", MascotScenario::DEAUTH_ALERT},
        {"lan", MascotScenario::LAN_SCAN},
        {"hosts", MascotScenario::LAN_SCAN},
    };
    for (const auto& entry : kAliases) {
        if (equalsIgnoreCase(entry.alias, name)) {
            return &kMascotScenarios[static_cast<size_t>(entry.sc)];
        }
    }

    return nullptr;
}

bool MascotAnimator::findScenario(const char* name, MascotScenario& outScenario) {
    const MascotScenarioMeta* meta = findScenario(name);
    if (meta == nullptr) {
        return false;
    }
    outScenario = meta->id;
    return true;
}

MascotScenario MascotAnimator::resolveFallbackScenario() const {
    if (_menuPreviewActive) {
        return _menuPreviewScenario;
    }
    if (_hasActiveModule) {
        return _activeModule;
    }
    if (_hasManualScenario) {
        return _manualScenario;
    }
    if (_sleeping) {
        return MascotScenario::SLEEP;
    }
    return MascotScenario::IDLE_CHILL;
}

void MascotAnimator::transitionTo(MascotScenario sc, bool oneShot, bool forceReset) {
    if (_current == sc && _oneShot == oneShot && !forceReset) {
        return;
    }
    _current = sc;
    _oneShot = oneShot;
    _frameIndex = 0;
    _lastFrameMs = _lastNowMs;
    _dirty = true;
}
