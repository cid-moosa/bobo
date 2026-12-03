#include "ui/serial_cli.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <Esp.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#endif

namespace {

constexpr const char* kPinSignalList[] = {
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

void appendFmt(char* buf, size_t bufLen, size_t& offset, const char* fmt, ...) {
    if (buf == nullptr || bufLen == 0 || offset >= bufLen - 1) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    const int n = std::vsnprintf(buf + offset, bufLen - offset, fmt, ap);
    va_end(ap);
    if (n <= 0) {
        return;
    }
    const size_t avail = bufLen - 1 - offset;
    offset += (static_cast<size_t>(n) < avail) ? static_cast<size_t>(n) : avail;
}

const char* skipSpaces(const char* p) {
    if (p == nullptr) {
        return "";
    }
    while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) {
        ++p;
    }
    return p;
}

const char* nextToken(const char* p, char* tok, size_t tokLen) {
    p = skipSpaces(p);
    size_t idx = 0;
    while (*p != '\0' && !std::isspace(static_cast<unsigned char>(*p))) {
        if (tok != nullptr && idx + 1 < tokLen) {
            tok[idx++] = *p;
        }
        ++p;
    }
    if (tok != nullptr && tokLen > 0) {
        tok[idx] = '\0';
    }
    return skipSpaces(p);
}

bool equalsIgnoreCase(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (std::tolower(static_cast<unsigned char>(*a)) !=
            std::tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return (*a == '\0' && *b == '\0');
}

bool parseSignedInt(const char* s, int& outVal) {
    if (s == nullptr || s[0] == '\0') {
        return false;
    }
    char* endPtr = nullptr;
    const long v = std::strtol(s, &endPtr, 10);
    if (endPtr == s || *skipSpaces(endPtr) != '\0') {
        return false;
    }
    if (v < -128 || v > 127) {
        return false;
    }
    outVal = static_cast<int>(v);
    return true;
}

}  // namespace

#if !defined(UNIT_TEST) && defined(ARDUINO)
void SerialCli::init(Stream& io,
                     ModuleRegistry& registry,
                     ConfigManager& config,
                     WebUiLifecycle& webUi,
                     MascotAnimator& mascot,
                     const UiModuleControl* controls,
                     size_t controlCount) {
    _io = &io;
    init(registry, config, webUi, mascot, controls, controlCount);
}
#endif

void SerialCli::init(ModuleRegistry& registry,
                     ConfigManager& config,
                     WebUiLifecycle& webUi,
                     MascotAnimator& mascot,
                     const UiModuleControl* controls,
                     size_t controlCount) {
    _registry = &registry;
    _config = &config;
    _webUi = &webUi;
    _mascot = &mascot;
    setControls(controls, controlCount);
    _lineLen = 0;
    _lineBuf[0] = '\0';
    _discardUntilEol = false;
}

void SerialCli::setControls(const UiModuleControl* controls, size_t controlCount) {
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

void SerialCli::setTelemetry(const SystemTelemetry& telemetry) {
    _telemetry = telemetry;
}

void SerialCli::setStateMutex(void* mutexHandle) {
    _stateMutex = mutexHandle;
}

void SerialCli::setBusManager(BusManager* bus) {
    _bus = bus;
}

void SerialCli::setRebootCallback(RebootCallback cb, void* ctx) {
    _rebootCb = cb;
    _rebootCtx = ctx;
}

bool SerialCli::lockState() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_stateMutex != nullptr) {
        return xSemaphoreTake(static_cast<SemaphoreHandle_t>(_stateMutex),
                              pdMS_TO_TICKS(50)) == pdTRUE;
    }
#endif
    return true;
}

void SerialCli::unlockState() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_stateMutex != nullptr) {
        xSemaphoreGive(static_cast<SemaphoreHandle_t>(_stateMutex));
    }
#endif
}

const UiModuleControl* SerialCli::findControl(const char* id) const {
    if (id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (size_t i = 0; i < _controlCount; ++i) {
        if (_controls[i].module != nullptr && _controls[i].module->id() != nullptr &&
            equalsIgnoreCase(_controls[i].module->id(), id)) {
            return &_controls[i];
        }
    }
    return nullptr;
}

void SerialCli::update() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_io == nullptr) {
        return;
    }
    size_t budget = 64;
    while (_io->available() > 0 && budget-- > 0) {
        const int raw = _io->read();
        if (raw < 0) {
            break;
        }
        const char c = static_cast<char>(raw);
        if (c == '\r' || c == '\n') {
            if (_discardUntilEol) {
                _discardUntilEol = false;
                _lineLen = 0;
                _lineBuf[0] = '\0';
                _io->println(F("[ERR] Command too long"));
                continue;
            }
            if (_lineLen > 0) {
                _lineBuf[_lineLen] = '\0';
                char out[1536] = {};
                processCommand(_lineBuf, out, sizeof(out));
                if (out[0] != '\0') {
                    _io->print(out);
                }
                _io->print(F("bobo> "));
                _lineLen = 0;
                _lineBuf[0] = '\0';
            }
            continue;
        }
        if (_discardUntilEol) {
            continue;
        }
        if (c == '\b' || c == 0x7F) {
            if (_lineLen > 0) {
                --_lineLen;
                _lineBuf[_lineLen] = '\0';
            }
            continue;
        }
        if (static_cast<unsigned char>(c) < 0x20) {
            continue;
        }
        if (_lineLen + 1 < sizeof(_lineBuf)) {
            _lineBuf[_lineLen++] = c;
            _lineBuf[_lineLen] = '\0';
        } else {
            _discardUntilEol = true;
        }
    }
#endif
}

bool SerialCli::processCommand(const char* line, char* outBuf, size_t outBufLen) {
    if (outBuf != nullptr && outBufLen > 0) {
        outBuf[0] = '\0';
    }
    if (line == nullptr) {
        return false;
    }

    char cmd[32] = {};
    const char* rest = nextToken(line, cmd, sizeof(cmd));
    if (cmd[0] == '\0') {
        return true;
    }

    if (equalsIgnoreCase(cmd, "help") || std::strcmp(cmd, "?") == 0) {
        return handleHelp(outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "status")) {
        return handleStatus(outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "modules")) {
        return handleModules(outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "mod")) {
        return handleModCommand(rest, outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "pins")) {
        return handlePins(outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "pin")) {
        char sub[16] = {};
        const char* subArgs = nextToken(rest, sub, sizeof(sub));
        if (equalsIgnoreCase(sub, "set")) {
            return handlePinSet(subArgs, outBuf, outBufLen);
        }
        if (equalsIgnoreCase(sub, "reset")) {
            return handlePinReset(outBuf, outBufLen);
        }
        std::snprintf(outBuf, outBufLen, "Usage: pin set <sig> <gpio> | pin reset\n");
        return false;
    }
    if (equalsIgnoreCase(cmd, "save")) {
        return handleSave(outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "reboot")) {
        return handleReboot(outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "webui")) {
        return handleWebUi(rest, outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "mascot")) {
        return handleMascot(rest, outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "sleep")) {
        return handleSleep(rest, outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "brightness") || equalsIgnoreCase(cmd, "bright")) {
        return handleBrightness(rest, outBuf, outBufLen);
    }
    if (equalsIgnoreCase(cmd, "rgb") || equalsIgnoreCase(cmd, "led")) {
        return handleRgb(rest, outBuf, outBufLen);
    }

    std::snprintf(outBuf, outBufLen, "Unknown command '%s'. Type 'help'.\n", cmd);
    return false;
}

bool SerialCli::handleHelp(char* outBuf, size_t outBufLen) const {
    size_t off = 0;
    appendFmt(outBuf, outBufLen, off,
              "BOBO-S3 Serial CLI Commands:\n"
              "  help                    Show this command list\n"
              "  status                  Show system, buses, WebUI, and BOBO status\n"
              "  modules                 List all modules (enabled/connected/status)\n"
              "  mod enable <id>         Enable module by ID\n"
              "  mod disable <id>        Disable module by ID\n"
              "  mod cmd <id> <args>     Execute module command\n"
              "  pins                    Show N16R8 GPIO assignments\n"
              "  pin set <sig> <gpio>    Update GPIO (-1..48) via PinGuardrails\n"
              "  pin reset               Reset pins/config to safe N16R8 defaults\n"
              "  save                    Persist configuration to NVS & LittleFS\n"
              "  reboot                  Restart ESP32-S3\n"
              "  webui on | off          Toggle Web UI (headless only when display absent)\n"
              "  sleep [sec|never|now|wake] Configure BOBO sleep timeout or state\n"
              "  brightness [10..255]    Set display contrast/backlight\n"
              "  rgb [on|off]            Enable/disable onboard RGB LED\n"
              "  mascot list             List all 28 BOBO scenarios\n"
              "  mascot play <name>      Play BOBO scenario\n"
              "  mascot auto             Return BOBO to automatic state mode\n");
    return true;
}

bool SerialCli::handleStatus(char* outBuf, size_t outBufLen) const {
    size_t off = 0;
    IModule* visible[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t visCount = (_registry != nullptr)
                                ? _registry->getVisibleModules(visible, ModuleRegistry::MAX_MODULES)
                                : 0;
    const size_t totalCount = (_registry != nullptr) ? _registry->count() : 0;

    appendFmt(outBuf, outBufLen, off, "%s v%s (%s)\n",
              SENTINEL_FW_NAME, SENTINEL_FW_VERSION, SENTINEL_HW_TARGET);
#if !defined(UNIT_TEST) && defined(ARDUINO)
    appendFmt(outBuf, outBufLen, off, "Chip: %s @ %luMHz | PSRAM: %lu/%luKB | Heap: %luKB\n",
              ESP.getChipModel(),
              static_cast<unsigned long>(ESP.getCpuFreqMHz()),
              static_cast<unsigned long>(ESP.getFreePsram() / 1024UL),
              static_cast<unsigned long>(ESP.getPsramSize() / 1024UL),
              static_cast<unsigned long>(ESP.getFreeHeap() / 1024UL));
#else
    appendFmt(outBuf, outBufLen, off, "PSRAM: %lu/%luKB | Heap: %luKB\n",
              static_cast<unsigned long>(_telemetry.psramFreeKb),
              static_cast<unsigned long>(_telemetry.psramTotalKb),
              static_cast<unsigned long>(_telemetry.heapFreeKb));
#endif
    if (_bus != nullptr) {
        appendFmt(outBuf, outBufLen, off, "Buses: SPI2=%s SPI3=%s I2C0=%s\n",
                  _bus->isInitialized(BusId::SPI2_FSPI) ? "OK" : "OFF",
                  _bus->isInitialized(BusId::SPI3_HSPI) ? "OK" : "OFF",
                  _bus->isInitialized(BusId::I2C0_WIRE) ? "OK" : "OFF");
    }
    if (_webUi != nullptr) {
        appendFmt(outBuf, outBufLen, off, "WebUI: %s | Display=%s | Clients=%lu | URL=%s\n",
                  _webUi->isActive() ? "ON" : "OFF",
                  _webUi->isDisplayConnected() ? "CONNECTED" : "HEADLESS",
                  static_cast<unsigned long>(_webUi->activeClients()),
                  _telemetry.webUiUrl[0] ? _telemetry.webUiUrl : "n/a");
    }
    if (_mascot != nullptr) {
        appendFmt(outBuf, outBufLen, off, "Mascot: %s (%s) | Modules: %u/%u visible\n",
                  _mascot->scenarioMeta().name,
                  _mascot->statusLine(),
                  static_cast<unsigned>(visCount),
                  static_cast<unsigned>(totalCount));
    }
    const uint16_t sleepSec = (_config != nullptr) ? _config->sleepTimeoutSec() : _telemetry.sleepTimeoutSec;
    const uint8_t dispBright = (_config != nullptr) ? _config->displayBrightness() : 255;
    const bool rgbOn = (_config != nullptr) ? _config->rgbLedEnabled() : true;
    appendFmt(outBuf, outBufLen, off, "Sleep: %s (%us timeout) | Bright: %u/255 | RGB: %s\n",
              (_mascot != nullptr && _mascot->isSleeping()) ? "SLEEPING" : "AWAKE",
              static_cast<unsigned>(sleepSec), static_cast<unsigned>(dispBright), rgbOn ? "ON" : "OFF");
    return true;
}

bool SerialCli::handleModules(char* outBuf, size_t outBufLen) const {
    if (_registry == nullptr) {
        std::snprintf(outBuf, outBufLen, "[ERR] ModuleRegistry unavailable\n");
        return false;
    }
    IModule* mods[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t n = _registry->getAllModules(mods, ModuleRegistry::MAX_MODULES);
    size_t off = 0;
    appendFmt(outBuf, outBufLen, off, "Modules (%u registered):\n", static_cast<unsigned>(n));
    for (size_t i = 0; i < n; ++i) {
        IModule* m = mods[i];
        const ModuleStatus st = m->status();
        const UiModuleControl* ctrl = findControl(m->id());
        const bool busy = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
        appendFmt(outBuf, outBufLen, off, "  %-8s | %-18s | en=%d conn=%d busy=%d | %s\n",
                  m->id(), m->name(),
                  m->isEnabled() ? 1 : 0,
                  m->isConnected() ? 1 : 0,
                  busy ? 1 : 0,
                  st.summary);
    }
    return true;
}

bool SerialCli::handleModCommand(const char* args, char* outBuf, size_t outBufLen) {
    if (_registry == nullptr || _config == nullptr) {
        return false;
    }
    char sub[16] = {};
    char id[24] = {};
    const char* rest = nextToken(args, sub, sizeof(sub));
    rest = nextToken(rest, id, sizeof(id));

    if (equalsIgnoreCase(sub, "enable") || equalsIgnoreCase(sub, "disable")) {
        if (id[0] == '\0') {
            std::snprintf(outBuf, outBufLen, "Usage: mod %s <id>\n", sub);
            return false;
        }
        const bool enable = equalsIgnoreCase(sub, "enable");
        if (!lockState()) {
            return false;
        }
        const bool cfgOk = _config->setModuleEnabled(id, enable);
        const bool regOk = _registry->setModuleEnabled(id, enable);
        IModule* mod = _registry->findModule(id);
        if (enable && mod != nullptr && mod->status().state == ModuleState::UNINITIALIZED) {
            mod->init();
        }
        if (!enable && _mascot != nullptr) {
            _mascot->triggerFromModule(id, false);
        }
        unlockState();
        if (!cfgOk && !regOk) {
            std::snprintf(outBuf, outBufLen, "[ERR] Unknown module '%s'\n", id);
            return false;
        }
        std::snprintf(outBuf, outBufLen, "[OK] Module '%s' %s (run 'save' to persist)\n",
                      id, enable ? "enabled" : "disabled");
        return true;
    }

    if (equalsIgnoreCase(sub, "cmd")) {
        if (id[0] == '\0') {
            std::snprintf(outBuf, outBufLen, "Usage: mod cmd <id> <args>\n");
            return false;
        }
        IModule* mod = _registry->findModule(id);
        const UiModuleControl* ctrl = findControl(id);
        if (mod == nullptr || ctrl == nullptr || ctrl->executeCommand == nullptr) {
            std::snprintf(outBuf, outBufLen, "[ERR] Module '%s' not found\n", id);
            return false;
        }
        if (!mod->isEnabled() || !mod->isConnected()) {
            std::snprintf(outBuf, outBufLen, "[ERR] Module '%s' unavailable (en=%d conn=%d)\n",
                          id, mod->isEnabled() ? 1 : 0, mod->isConnected() ? 1 : 0);
            return false;
        }
        char msg[192] = {};
        if (!lockState()) {
            return false;
        }
        const bool ok = ctrl->executeCommand(ctrl->ctx, rest, msg, sizeof(msg));
        unlockState();
        std::snprintf(outBuf, outBufLen, "[%s] %s\n", ok ? "OK" : "ERR",
                      msg[0] ? msg : (ok ? "Executed" : "Command failed"));
        return ok;
    }

    std::snprintf(outBuf, outBufLen, "Usage: mod enable <id> | mod disable <id> | mod cmd <id> <args>\n");
    return false;
}

bool SerialCli::handlePins(char* outBuf, size_t outBufLen) const {
    if (_config == nullptr) {
        return false;
    }
    size_t off = 0;
    appendFmt(outBuf, outBufLen, off, "N16R8 Pin Assignments (-1 = unassigned):\n");
    for (const char* sig : kPinSignalList) {
        int8_t gpio = -1;
        _config->getSinglePin(sig, gpio);
        appendFmt(outBuf, outBufLen, off, "  %-12s = %d\n", sig, static_cast<int>(gpio));
    }
    return true;
}

bool SerialCli::handlePinSet(const char* args, char* outBuf, size_t outBufLen) {
    if (_config == nullptr) {
        return false;
    }
    char sig[24] = {};
    char valStr[16] = {};
    const char* rest = nextToken(args, sig, sizeof(sig));
    nextToken(rest, valStr, sizeof(valStr));

    int gpioInt = -1;
    if (sig[0] == '\0' || !parseSignedInt(valStr, gpioInt)) {
        std::snprintf(outBuf, outBufLen, "Usage: pin set <sig> <gpio>\n");
        return false;
    }

    if (!lockState()) {
        return false;
    }
    const PinValidationResult res = _config->setSinglePin(sig, static_cast<int8_t>(gpioInt));
    unlockState();
    if (!res.valid) {
        std::snprintf(outBuf, outBufLen, "[REJECTED] %s\n",
                      res.message[0] ? res.message : "Guardrail violation");
        return false;
    }
    std::snprintf(outBuf, outBufLen, "[OK] %s = GPIO %d (run 'save' & 'reboot' to apply)\n",
                  sig, gpioInt);
    return true;
}

bool SerialCli::handlePinReset(char* outBuf, size_t outBufLen) {
    if (_config == nullptr) {
        return false;
    }
    if (!lockState()) {
        return false;
    }
    _config->resetToDefaults();
    unlockState();
    std::snprintf(outBuf, outBufLen, "[OK] Pinout reset to safe N16R8 defaults (run 'save')\n");
    return true;
}

bool SerialCli::handleSave(char* outBuf, size_t outBufLen) {
    if (_config == nullptr) {
        return false;
    }
    if (!lockState()) {
        return false;
    }
    const bool ok = _config->save();
    unlockState();
    std::snprintf(outBuf, outBufLen, "%s\n",
                  ok ? "[OK] Configuration saved to NVS & LittleFS" : "[ERR] Config save failed");
    return ok;
}

bool SerialCli::handleReboot(char* outBuf, size_t outBufLen) {
    std::snprintf(outBuf, outBufLen, "[REBOOT] Restarting ESP32-S3...\n");
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_io != nullptr) {
        _io->print(outBuf);
        _io->flush();
        outBuf[0] = '\0';
    }
    if (_rebootCb != nullptr) {
        _rebootCb(_rebootCtx);
    } else {
        ESP.restart();
    }
#else
    if (_rebootCb != nullptr) {
        _rebootCb(_rebootCtx);
    }
#endif
    return true;
}

bool SerialCli::handleWebUi(const char* args, char* outBuf, size_t outBufLen) {
    if (_webUi == nullptr) {
        return false;
    }
    char sub[16] = {};
    nextToken(args, sub, sizeof(sub));

    if (equalsIgnoreCase(sub, "on")) {
        if (!lockState()) {
            return false;
        }
        const bool ok = _webUi->requestEnable(WebUiTriggerSource::FROM_SERIAL_CLI);
        unlockState();
        if (!ok) {
            std::snprintf(outBuf, outBufLen,
                          "[REJECTED] Display connected: enable Web UI from Display Menu only.\n");
            return false;
        }
        std::snprintf(outBuf, outBufLen,
                      "[OK] Web UI enabled (auto-OFF when active clients drop to 0).\n");
        return true;
    }
    if (equalsIgnoreCase(sub, "off")) {
        if (!lockState()) {
            return false;
        }
        _webUi->requestDisable();
        unlockState();
        std::snprintf(outBuf, outBufLen, "[OK] Web UI disabled.\n");
        return true;
    }

    std::snprintf(outBuf, outBufLen, "Usage: webui on | webui off\n");
    return false;
}

bool SerialCli::handleMascot(const char* args, char* outBuf, size_t outBufLen) {
    if (_mascot == nullptr) {
        return false;
    }
    char sub[16] = {};
    char arg[32] = {};
    const char* rest = nextToken(args, sub, sizeof(sub));
    nextToken(rest, arg, sizeof(arg));

    if (equalsIgnoreCase(sub, "list")) {
        size_t off = 0;
        const size_t n = MascotAnimator::scenarioCount();
        appendFmt(outBuf, outBufLen, off, "BOBO Mascot Scenarios (%u):\n", static_cast<unsigned>(n));
        for (size_t i = 0; i < n; ++i) {
            const MascotScenarioMeta& m = MascotAnimator::scenarioMeta(i);
            appendFmt(outBuf, outBufLen, off, "  %2u. %-14s (%uf @%ufps %s) -> %s\n",
                      static_cast<unsigned>(i), m.name,
                      static_cast<unsigned>(m.frameCount),
                      static_cast<unsigned>(m.fps),
                      m.defaultOneShot ? "1-shot" : "loop",
                      m.statusText);
        }
        return true;
    }

    if (equalsIgnoreCase(sub, "play")) {
        MascotScenario sc = MascotScenario::IDLE_CHILL;
        if (!MascotAnimator::findScenario(arg, sc)) {
            std::snprintf(outBuf, outBufLen, "[ERR] Unknown scenario '%s'. Use 'mascot list'.\n", arg);
            return false;
        }
        if (!lockState()) {
            return false;
        }
        _mascot->setScenario(sc);
        const char* statusTxt = _mascot->statusLine();
        unlockState();
        std::snprintf(outBuf, outBufLen, "[OK] Playing BOBO scenario '%s' (%s)\n",
                      MascotAnimator::scenarioMeta(sc).name, statusTxt);
        return true;
    }

    if (equalsIgnoreCase(sub, "auto")) {
        if (!lockState()) {
            return false;
        }
        const bool webOn = (_webUi != nullptr) && _webUi->isActive();
        _mascot->setMenuPreview(false);
        _mascot->setSleeping(false);
        _mascot->setSystemState(false, webOn);
        const char* statusTxt = _mascot->statusLine();
        unlockState();
        std::snprintf(outBuf, outBufLen, "[OK] BOBO returned to auto mode (%s)\n", statusTxt);
        return true;
    }

    std::snprintf(outBuf, outBufLen, "Usage: mascot list | mascot play <name> | mascot auto\n");
    return false;
}

bool SerialCli::handleSleep(const char* args, char* outBuf, size_t outBufLen) {
    if (_config == nullptr || _mascot == nullptr) {
        return false;
    }
    char arg[24] = {};
    nextToken(args, arg, sizeof(arg));

    if (arg[0] == '\0') {
        const uint16_t sec = _config->sleepTimeoutSec();
        std::snprintf(outBuf, outBufLen, "Sleep timeout: %us (%s) | State: %s\n",
                      static_cast<unsigned>(sec),
                      sec == 0 ? "NEVER" : "ACTIVE",
                      _mascot->isSleeping() ? "SLEEPING" : "AWAKE");
        return true;
    }
    if (equalsIgnoreCase(arg, "now")) {
        if (!lockState()) {
            return false;
        }
        _mascot->setMenuPreview(false);
        _mascot->setSleeping(true);
        unlockState();
        std::snprintf(outBuf, outBufLen, "[OK] BOBO is now SLEEPING.\n");
        return true;
    }
    if (equalsIgnoreCase(arg, "wake") || equalsIgnoreCase(arg, "awake")) {
        if (!lockState()) {
            return false;
        }
        _mascot->setSleeping(false);
        unlockState();
        std::snprintf(outBuf, outBufLen, "[OK] BOBO awakened to IDLE_CHILL.\n");
        return true;
    }

    uint16_t secVal = 0;
    if (equalsIgnoreCase(arg, "never") || equalsIgnoreCase(arg, "off")) {
        secVal = 0;
    } else {
        char* endPtr = nullptr;
        const long parsed = std::strtol(arg, &endPtr, 10);
        if (endPtr == arg || *skipSpaces(endPtr) != '\0' || parsed < 0 ||
            parsed > static_cast<long>(SentinelConfig::MAX_SLEEP_TIMEOUT_SEC)) {
            std::snprintf(outBuf, outBufLen,
                          "Usage: sleep | sleep <0..%u|never|now|wake>\n",
                          static_cast<unsigned>(SentinelConfig::MAX_SLEEP_TIMEOUT_SEC));
            return false;
        }
        secVal = static_cast<uint16_t>(parsed);
    }

    if (!lockState()) {
        return false;
    }
    const bool ok = _config->setSleepTimeoutSec(secVal) && _config->save();
    if (secVal == 0) {
        _mascot->setSleeping(false);
    }
    unlockState();
    if (!ok) {
        std::snprintf(outBuf, outBufLen, "[ERR] Failed saving sleep timeout.\n");
        return false;
    }
    std::snprintf(outBuf, outBufLen, "[OK] Sleep timeout saved: %us (%s).\n",
                  static_cast<unsigned>(secVal), secVal == 0 ? "NEVER" : "AUTO");
    return true;
}

bool SerialCli::handleBrightness(const char* args, char* outBuf, size_t outBufLen) {
    if (_config == nullptr) {
        return false;
    }
    char arg[24] = {};
    nextToken(args, arg, sizeof(arg));
    if (arg[0] == '\0') {
        const uint8_t b = _config->displayBrightness();
        std::snprintf(outBuf, outBufLen, "Display brightness: %u/255 (%u%%)\n",
                      static_cast<unsigned>(b), static_cast<unsigned>((b * 100U) / 255U));
        return true;
    }
    char* endPtr = nullptr;
    const long parsed = std::strtol(arg, &endPtr, 10);
    if (endPtr == arg || *skipSpaces(endPtr) != '\0' ||
        parsed < static_cast<long>(SentinelConfig::MIN_DISPLAY_BRIGHTNESS) || parsed > 255L) {
        std::snprintf(outBuf, outBufLen, "Usage: brightness | brightness <%u..255>\n",
                      static_cast<unsigned>(SentinelConfig::MIN_DISPLAY_BRIGHTNESS));
        return false;
    }
    if (!lockState()) {
        return false;
    }
    const bool ok = _config->setDisplayBrightness(static_cast<uint8_t>(parsed)) && _config->save();
    unlockState();
    if (!ok) {
        std::snprintf(outBuf, outBufLen, "[ERR] Failed saving display brightness.\n");
        return false;
    }
    std::snprintf(outBuf, outBufLen, "[OK] Display brightness saved: %ld/255.\n", parsed);
    return true;
}

bool SerialCli::handleRgb(const char* args, char* outBuf, size_t outBufLen) {
    if (_config == nullptr) {
        return false;
    }
    char arg[16] = {};
    nextToken(args, arg, sizeof(arg));
    if (arg[0] == '\0') {
        std::snprintf(outBuf, outBufLen, "RGB LED: %s\n", _config->rgbLedEnabled() ? "ON" : "OFF");
        return true;
    }
    bool en = true;
    if (equalsIgnoreCase(arg, "on") || equalsIgnoreCase(arg, "1") || equalsIgnoreCase(arg, "true")) {
        en = true;
    } else if (equalsIgnoreCase(arg, "off") || equalsIgnoreCase(arg, "0") || equalsIgnoreCase(arg, "false")) {
        en = false;
    } else {
        std::snprintf(outBuf, outBufLen, "Usage: rgb | rgb <on|off>\n");
        return false;
    }
    if (!lockState()) {
        return false;
    }
    const bool ok = _config->setRgbLedEnabled(en) && _config->save();
    unlockState();
    if (!ok) {
        std::snprintf(outBuf, outBufLen, "[ERR] Failed saving RGB LED state.\n");
        return false;
    }
    std::snprintf(outBuf, outBufLen, "[OK] RGB LED saved: %s.\n", en ? "ON" : "OFF");
    return true;
}
