#include "config_manager.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if !defined(UNIT_TEST)
#include <LittleFS.h>
#include <Preferences.h>
#endif

namespace {

constexpr size_t kMaxConfigJsonBytes = 8192;
constexpr int kMaxJsonDepth = 16;
#if !defined(UNIT_TEST)
constexpr const char* kNvsConfigKey = "cfg_json";  // 8 chars <= 15 char NVS limit
#endif

struct PinJsonField {
    const char* camel;
    const char* snake;
    const char* normalized;
    int8_t PinConfig::* member;
};

constexpr PinJsonField kPinFields[] = {
    {"spi2Mosi", "spi2_mosi", "spi2mosi", &PinConfig::spi2Mosi},
    {"spi2Sck", "spi2_sck", "spi2sck", &PinConfig::spi2Sck},
    {"spi2Miso", "spi2_miso", "spi2miso", &PinConfig::spi2Miso},
    {"tftCs", "tft_cs", "tftcs", &PinConfig::tftCs},
    {"tftDc", "tft_dc", "tftdc", &PinConfig::tftDc},
    {"tftRst", "tft_rst", "tftrst", &PinConfig::tftRst},
    {"tftBl", "tft_bl", "tftbl", &PinConfig::tftBl},
    {"sdCs", "sd_cs", "sdcs", &PinConfig::sdCs},
    {"touchCs", "touch_cs", "touchcs", &PinConfig::touchCs},
    {"spi3Miso", "spi3_miso", "spi3miso", &PinConfig::spi3Miso},
    {"spi3Sck", "spi3_sck", "spi3sck", &PinConfig::spi3Sck},
    {"spi3Mosi", "spi3_mosi", "spi3mosi", &PinConfig::spi3Mosi},
    {"cc1101Cs", "cc1101_cs", "cc1101cs", &PinConfig::cc1101Cs},
    {"cc1101Gdo0", "cc1101_gdo0", "cc1101gdo0", &PinConfig::cc1101Gdo0},
    {"cc1101Gdo2", "cc1101_gdo2", "cc1101gdo2", &PinConfig::cc1101Gdo2},
    {"nrf24Csn", "nrf24_csn", "nrf24csn", &PinConfig::nrf24Csn},
    {"nrf24Ce", "nrf24_ce", "nrf24ce", &PinConfig::nrf24Ce},
    {"i2cSda", "i2c_sda", "i2csda", &PinConfig::i2cSda},
    {"i2cScl", "i2c_scl", "i2cscl", &PinConfig::i2cScl},
    {"gpsTx", "gps_tx", "gpstx", &PinConfig::gpsTx},
    {"gpsRx", "gps_rx", "gpsrx", &PinConfig::gpsRx},
    {"irRx", "ir_rx", "irrx", &PinConfig::irRx},
    {"irTx", "ir_tx", "irtx", &PinConfig::irTx},
    {"rgbLed", "rgb_led", "rgbled", &PinConfig::rgbLed},
    {"batAdc", "bat_adc", "batadc", &PinConfig::batAdc},
    {"btnSel", "btn_sel", "btnsel", &PinConfig::btnSel},
    {"btnUp", "btn_up", "btnup", &PinConfig::btnUp},
    {"btnDown", "btn_down", "btndown", &PinConfig::btnDown},
    {"encA", "enc_a", "enca", &PinConfig::encA},
    {"encB", "enc_b", "encb", &PinConfig::encB},
    {"nfcSpiCs", "nfc_spi_cs", "nfcspics", &PinConfig::nfcSpiCs},
    {"nfcIrq", "nfc_irq", "nfcirq", &PinConfig::nfcIrq},
    {"nfcRst", "nfc_rst", "nfcrst", &PinConfig::nfcRst},
};

struct ModuleField {
    const char* id;
    const char* alias;
    bool ModuleEnableConfig::* member;
};

constexpr ModuleField kModuleFields[] = {
    {"wifi", nullptr, &ModuleEnableConfig::wifi},
    {"portal", nullptr, &ModuleEnableConfig::portal},
    {"ble", nullptr, &ModuleEnableConfig::ble},
    {"nrf24", nullptr, &ModuleEnableConfig::nrf24},
    {"subghz", nullptr, &ModuleEnableConfig::subghz},
    {"ir", nullptr, &ModuleEnableConfig::ir},
    {"nfc", nullptr, &ModuleEnableConfig::nfc},
    {"usbhid", "usb_hid", &ModuleEnableConfig::usbhid},
    {"gps", nullptr, &ModuleEnableConfig::gps},
    {"webui", nullptr, &ModuleEnableConfig::webui},
    {"display", nullptr, &ModuleEnableConfig::display},
};

const PinJsonField* findPinByJsonKey(const std::string& key) {
    for (const auto& f : kPinFields) {
        if (key == f.camel || key == f.snake) {
            return &f;
        }
    }
    if (key == "i2c0Sda" || key == "i2c0_sda") {
        return findPinByJsonKey("i2cSda");
    }
    if (key == "i2c0Scl" || key == "i2c0_scl") {
        return findPinByJsonKey("i2cScl");
    }
    return nullptr;
}

std::string normalizePinKey(const char* name) {
    std::string out;
    if (name == nullptr) {
        return out;
    }
    for (const char* p = name; *p != '\0'; ++p) {
        if (*p == '_' || *p == '-' || *p == ' ') {
            continue;
        }
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
    }
    if (out == "i2c0sda") {
        return "i2csda";
    }
    if (out == "i2c0scl") {
        return "i2cscl";
    }
    return out;
}

const PinJsonField* findPinFlexible(const char* name) {
    const std::string norm = normalizePinKey(name);
    if (norm.empty()) {
        return nullptr;
    }
    for (const auto& f : kPinFields) {
        if (norm == f.normalized) {
            return &f;
        }
    }
    return nullptr;
}

const ModuleField* findModuleField(const char* id) {
    if (id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (const auto& m : kModuleFields) {
        if (std::strcmp(id, m.id) == 0 ||
            (m.alias != nullptr && std::strcmp(id, m.alias) == 0)) {
            return &m;
        }
    }
    return nullptr;
}

class JsonReader {
  public:
    JsonReader(const char* data, size_t len) : _data(data), _len(len), _pos(0) {}

    void skipWs() {
        while (_pos < _len) {
            const char c = _data[_pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++_pos;
            } else {
                break;
            }
        }
    }

    bool eof() const { return _pos >= _len; }

    bool consume(char expected) {
        skipWs();
        if (_pos < _len && _data[_pos] == expected) {
            ++_pos;
            return true;
        }
        return false;
    }

    char peek() {
        skipWs();
        return (_pos < _len) ? _data[_pos] : '\0';
    }

    bool parseString(std::string& out) {
        skipWs();
        if (_pos >= _len || _data[_pos] != '"') {
            return false;
        }
        ++_pos;
        out.clear();
        while (_pos < _len) {
            const unsigned char c = static_cast<unsigned char>(_data[_pos++]);
            if (c == '"') {
                return true;
            }
            if (c < 0x20) {
                return false;
            }
            if (c == '\\') {
                if (_pos >= _len) {
                    return false;
                }
                const char esc = _data[_pos++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (_pos + 4 > _len) {
                            return false;
                        }
                        uint32_t cp = 0;
                        for (int i = 0; i < 4; ++i) {
                            const char h = _data[_pos++];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') {
                                cp |= static_cast<uint32_t>(h - '0');
                            } else if (h >= 'a' && h <= 'f') {
                                cp |= static_cast<uint32_t>(10 + (h - 'a'));
                            } else if (h >= 'A' && h <= 'F') {
                                cp |= static_cast<uint32_t>(10 + (h - 'A'));
                            } else {
                                return false;
                            }
                        }
                        out.push_back(static_cast<char>(cp & 0x7F));
                        break;
                    }
                    default:
                        return false;
                }
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        return false;
    }

    bool parseInt64(int64_t& out) {
        skipWs();
        if (_pos >= _len) {
            return false;
        }
        const size_t start = _pos;
        bool neg = false;
        if (_data[_pos] == '-') {
            neg = true;
            ++_pos;
        }
        if (_pos >= _len || !std::isdigit(static_cast<unsigned char>(_data[_pos]))) {
            _pos = start;
            return false;
        }
        if (_data[_pos] == '0' && (_pos + 1 < _len) &&
            std::isdigit(static_cast<unsigned char>(_data[_pos + 1]))) {
            _pos = start;
            return false;
        }
        uint64_t acc = 0;
        while (_pos < _len && std::isdigit(static_cast<unsigned char>(_data[_pos]))) {
            const uint64_t d = static_cast<uint64_t>(_data[_pos] - '0');
            if (acc > (9223372036854775807ULL - d) / 10ULL) {
                _pos = start;
                return false;
            }
            acc = acc * 10ULL + d;
            ++_pos;
        }
        if (_pos < _len && (_data[_pos] == '.' || _data[_pos] == 'e' || _data[_pos] == 'E')) {
            _pos = start;
            return false;
        }
        out = neg ? -static_cast<int64_t>(acc) : static_cast<int64_t>(acc);
        return true;
    }

    bool parseBool(bool& out) {
        skipWs();
        if (_pos + 4 <= _len && std::memcmp(_data + _pos, "true", 4) == 0) {
            _pos += 4;
            out = true;
            return true;
        }
        if (_pos + 5 <= _len && std::memcmp(_data + _pos, "false", 5) == 0) {
            _pos += 5;
            out = false;
            return true;
        }
        return false;
    }

    bool skipValue(int depth = 0) {
        if (depth > kMaxJsonDepth) {
            return false;
        }
        skipWs();
        if (_pos >= _len) {
            return false;
        }
        const char c = _data[_pos];
        if (c == '"') {
            std::string tmp;
            return parseString(tmp);
        }
        if (c == '{') {
            ++_pos;
            if (consume('}')) {
                return true;
            }
            while (true) {
                std::string k;
                if (!parseString(k) || !consume(':') || !skipValue(depth + 1)) {
                    return false;
                }
                if (consume('}')) {
                    return true;
                }
                if (!consume(',')) {
                    return false;
                }
            }
        }
        if (c == '[') {
            ++_pos;
            if (consume(']')) {
                return true;
            }
            while (true) {
                if (!skipValue(depth + 1)) {
                    return false;
                }
                if (consume(']')) {
                    return true;
                }
                if (!consume(',')) {
                    return false;
                }
            }
        }
        if (c == 't' && _pos + 4 <= _len && std::memcmp(_data + _pos, "true", 4) == 0) {
            _pos += 4;
            return true;
        }
        if (c == 'f' && _pos + 5 <= _len && std::memcmp(_data + _pos, "false", 5) == 0) {
            _pos += 5;
            return true;
        }
        if (c == 'n' && _pos + 4 <= _len && std::memcmp(_data + _pos, "null", 4) == 0) {
            _pos += 4;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return skipNumber();
        }
        return false;
    }

  private:
    bool skipNumber() {
        if (_pos < _len && _data[_pos] == '-') {
            ++_pos;
        }
        if (_pos >= _len || !std::isdigit(static_cast<unsigned char>(_data[_pos]))) {
            return false;
        }
        if (_data[_pos] == '0') {
            ++_pos;
        } else {
            while (_pos < _len && std::isdigit(static_cast<unsigned char>(_data[_pos]))) {
                ++_pos;
            }
        }
        if (_pos < _len && _data[_pos] == '.') {
            ++_pos;
            if (_pos >= _len || !std::isdigit(static_cast<unsigned char>(_data[_pos]))) {
                return false;
            }
            while (_pos < _len && std::isdigit(static_cast<unsigned char>(_data[_pos]))) {
                ++_pos;
            }
        }
        if (_pos < _len && (_data[_pos] == 'e' || _data[_pos] == 'E')) {
            ++_pos;
            if (_pos < _len && (_data[_pos] == '+' || _data[_pos] == '-')) {
                ++_pos;
            }
            if (_pos >= _len || !std::isdigit(static_cast<unsigned char>(_data[_pos]))) {
                return false;
            }
            while (_pos < _len && std::isdigit(static_cast<unsigned char>(_data[_pos]))) {
                ++_pos;
            }
        }
        return true;
    }

    const char* _data;
    size_t _len;
    size_t _pos;
};

bool parsePinsObject(JsonReader& reader, PinConfig& pins) {
    if (!reader.consume('{')) {
        return false;
    }
    if (reader.consume('}')) {
        return true;
    }
    while (true) {
        std::string key;
        if (!reader.parseString(key) || !reader.consume(':')) {
            return false;
        }
        const PinJsonField* field = findPinByJsonKey(key);
        if (field == nullptr) {
            return false;
        }
        int64_t val = 0;
        if (!reader.parseInt64(val) || val < -128 || val > 127) {
            return false;
        }
        pins.*(field->member) = static_cast<int8_t>(val);
        if (reader.consume('}')) {
            return true;
        }
        if (!reader.consume(',')) {
            return false;
        }
    }
}

bool parseModulesObject(JsonReader& reader, ModuleEnableConfig& modules) {
    if (!reader.consume('{')) {
        return false;
    }
    if (reader.consume('}')) {
        return true;
    }
    while (true) {
        std::string key;
        if (!reader.parseString(key) || !reader.consume(':')) {
            return false;
        }
        const ModuleField* field = findModuleField(key.c_str());
        if (field == nullptr) {
            return false;
        }
        bool enabled = false;
        if (!reader.parseBool(enabled)) {
            return false;
        }
        modules.*(field->member) = enabled;
        if (reader.consume('}')) {
            return true;
        }
        if (!reader.consume(',')) {
            return false;
        }
    }
}

#if !defined(UNIT_TEST)
class Esp32ConfigBackend final : public IConfigBackend {
  public:
    bool ensureFsMounted() {
        if (_fsMounted) {
            return true;
        }
        _fsMounted = LittleFS.begin(true, "/littlefs", 10,
                                    SentinelConfig::CONFIG_FS_PARTITION);
        return _fsMounted;
    }

    bool loadJson(std::string& outJson) override {
        outJson.clear();
        if (ensureFsMounted() && LittleFS.exists(SentinelConfig::CONFIG_FILE_PATH)) {
            File file = LittleFS.open(SentinelConfig::CONFIG_FILE_PATH, "r");
            if (file) {
                const size_t sz = file.size();
                if (sz > 0 && sz < kMaxConfigJsonBytes) {
                    outJson.resize(sz);
                    const size_t readBytes =
                        file.read(reinterpret_cast<uint8_t*>(&outJson[0]), sz);
                    file.close();
                    if (readBytes == sz) {
                        return true;
                    }
                    outJson.clear();
                } else {
                    file.close();
                }
            }
        }

        Preferences prefs;
        if (prefs.begin(SentinelConfig::CONFIG_NVS_NAMESPACE, true)) {
            if (prefs.isKey(kNvsConfigKey)) {
                String stored = prefs.getString(kNvsConfigKey, "");
                prefs.end();
                if (stored.length() > 0 && stored.length() < kMaxConfigJsonBytes) {
                    outJson.assign(stored.c_str(), stored.length());
                    return true;
                }
            } else {
                prefs.end();
            }
        }
        return false;
    }

    bool saveJson(const std::string& json) override {
        if (json.empty() || json.size() >= kMaxConfigJsonBytes) {
            return false;
        }

        bool nvsOk = false;
        Preferences prefs;
        if (prefs.begin(SentinelConfig::CONFIG_NVS_NAMESPACE, false)) {
            const size_t written = prefs.putString(kNvsConfigKey, json.c_str());
            prefs.end();
            nvsOk = (written == json.size());
        }

        bool fsOk = false;
        if (ensureFsMounted()) {
            File file = LittleFS.open(SentinelConfig::CONFIG_FILE_PATH, "w");
            if (file) {
                const size_t written = file.write(
                    reinterpret_cast<const uint8_t*>(json.data()), json.size());
                file.close();
                fsOk = (written == json.size());
            }
        }

        return nvsOk || fsOk;
    }

    bool clear() override {
        bool ok = false;
        Preferences prefs;
        if (prefs.begin(SentinelConfig::CONFIG_NVS_NAMESPACE, false)) {
            ok = prefs.clear();
            prefs.end();
        }
        if (ensureFsMounted() && LittleFS.exists(SentinelConfig::CONFIG_FILE_PATH)) {
            ok = LittleFS.remove(SentinelConfig::CONFIG_FILE_PATH) || ok;
        }
        return ok;
    }

  private:
    bool _fsMounted = false;
};
#endif

IConfigBackend* defaultBackend() {
#if defined(UNIT_TEST)
    static InMemoryConfigBackend s_sharedBackend(true);
    return &s_sharedBackend;
#else
    static Esp32ConfigBackend s_esp32Backend;
    return &s_esp32Backend;
#endif
}

}  // namespace

ModuleEnableConfig ModuleEnableConfig::defaults() {
    return ModuleEnableConfig{};
}

FirmwareConfig FirmwareConfig::defaults() {
    return FirmwareConfig{};
}

std::string InMemoryConfigBackend::s_sharedJson;

InMemoryConfigBackend::InMemoryConfigBackend(bool useSharedStore)
    : _useSharedStore(useSharedStore) {}

bool InMemoryConfigBackend::loadJson(std::string& outJson) {
    const std::string& src = _useSharedStore ? s_sharedJson : _localJson;
    if (src.empty()) {
        outJson.clear();
        return false;
    }
    outJson = src;
    return true;
}

bool InMemoryConfigBackend::saveJson(const std::string& json) {
    if (json.empty() || json.size() >= kMaxConfigJsonBytes) {
        return false;
    }
    if (_useSharedStore) {
        s_sharedJson = json;
    } else {
        _localJson = json;
    }
    return true;
}

bool InMemoryConfigBackend::clear() {
    if (_useSharedStore) {
        s_sharedJson.clear();
    } else {
        _localJson.clear();
    }
    return true;
}

void InMemoryConfigBackend::resetSharedStore() {
    s_sharedJson.clear();
}

ConfigManager& ConfigManager::instance() {
    static ConfigManager inst;
    return inst;
}

ConfigManager::ConfigManager()
    : _backend(defaultBackend()), _config(FirmwareConfig::defaults()) {}

ConfigManager::ConfigManager(IConfigBackend* backend)
    : _backend(backend != nullptr ? backend : defaultBackend()),
      _config(FirmwareConfig::defaults()) {}

bool ConfigManager::init() {
    _initialized = true;
    if (!load()) {
        _config = FirmwareConfig::defaults();
        save();
    }
    return true;
}

bool ConfigManager::load() {
    if (_backend == nullptr) {
        _config = FirmwareConfig::defaults();
        return false;
    }
    std::string raw;
    if (!_backend->loadJson(raw)) {
        _config = FirmwareConfig::defaults();
        return false;
    }
    FirmwareConfig parsed = FirmwareConfig::defaults();
    if (!parseJson(raw.data(), raw.size(), parsed)) {
        _config = FirmwareConfig::defaults();
        return false;
    }
    _config = parsed;
    return true;
}

bool ConfigManager::save() {
    if (_backend == nullptr) {
        return false;
    }
    if (!PinGuardrails::validateConfig(_config.pins).valid) {
        return false;
    }
    const std::string serialized = serializeJson(_config);
    if (serialized.empty() || serialized.size() >= kMaxConfigJsonBytes) {
        return false;
    }
    return _backend->saveJson(serialized);
}

bool ConfigManager::resetToDefaults() {
    _config = FirmwareConfig::defaults();
    return true;
}

bool ConfigManager::factoryReset() {
    _config = FirmwareConfig::defaults();
    if (_backend != nullptr) {
        _backend->clear();
    }
    return save();
}

const FirmwareConfig& ConfigManager::config() const { return _config; }
const PinConfig& ConfigManager::pinConfig() const { return _config.pins; }
const PinConfig& ConfigManager::getPinConfig() const { return _config.pins; }
const PinConfig& ConfigManager::pins() const { return _config.pins; }
const ModuleEnableConfig& ConfigManager::modules() const { return _config.modules; }
uint32_t ConfigManager::i2cFreqHz() const { return _config.i2cFreqHz; }
uint32_t ConfigManager::webUiIdleOffMs() const { return _config.webUiIdleOffMs; }
uint16_t ConfigManager::sleepTimeoutSec() const { return _config.sleepTimeoutSec; }
uint8_t ConfigManager::displayBrightness() const { return _config.displayBrightness; }
bool ConfigManager::rgbLedEnabled() const { return _config.rgbLedEnabled; }

PinValidationResult ConfigManager::setPinConfig(const PinConfig& newPins) {
    PinValidationResult res = PinGuardrails::validateConfig(newPins);
    if (res.valid) {
        _config.pins = newPins;
    }
    return res;
}

PinValidationResult ConfigManager::setPins(const PinConfig& newPins) {
    return setPinConfig(newPins);
}

PinValidationResult ConfigManager::setSinglePin(const char* signalName, int8_t gpio) {
    const PinJsonField* field = findPinFlexible(signalName);
    if (field == nullptr) {
        PinValidationResult err;
        err.valid = false;
        err.code = PinErrorCode::OUT_OF_RANGE;
        err.offendingPin = gpio;
        err.signalA = signalName;
        std::snprintf(err.message, sizeof(err.message), "Unknown pin signal");
        return err;
    }
    PinConfig candidate = _config.pins;
    candidate.*(field->member) = gpio;
    PinValidationResult res = PinGuardrails::validateConfig(candidate);
    if (res.valid) {
        _config.pins = candidate;
    }
    return res;
}

bool ConfigManager::getSinglePin(const char* signalName, int8_t& outGpio) const {
    const PinJsonField* field = findPinFlexible(signalName);
    if (field == nullptr) {
        return false;
    }
    outGpio = _config.pins.*(field->member);
    return true;
}

bool ConfigManager::setModuleEnabled(const char* moduleId, bool enabled) {
    const ModuleField* field = findModuleField(moduleId);
    if (field == nullptr) {
        return false;
    }
    _config.modules.*(field->member) = enabled;
    return true;
}

bool ConfigManager::isModuleEnabled(const char* moduleId) const {
    const ModuleField* field = findModuleField(moduleId);
    if (field == nullptr) {
        return false;
    }
    return _config.modules.*(field->member);
}

bool ConfigManager::setI2cFreqHz(uint32_t freqHz) {
    if (freqHz < 10000U || freqHz > 1000000U) {
        return false;
    }
    _config.i2cFreqHz = freqHz;
    return true;
}

bool ConfigManager::setSleepTimeoutSec(uint16_t seconds) {
    if (seconds > SentinelConfig::MAX_SLEEP_TIMEOUT_SEC) {
        return false;
    }
    _config.sleepTimeoutSec = seconds;
    return true;
}

bool ConfigManager::setDisplayBrightness(uint8_t level) {
    if (level < SentinelConfig::MIN_DISPLAY_BRIGHTNESS) {
        return false;
    }
    _config.displayBrightness = level;
    return true;
}

bool ConfigManager::setRgbLedEnabled(bool enabled) {
    _config.rgbLedEnabled = enabled;
    return true;
}

std::string ConfigManager::toJson() const {
    return serializeJson(_config);
}

bool ConfigManager::fromJson(const std::string& json) {
    return fromJson(json.c_str());
}

bool ConfigManager::fromJson(const char* json) {
    if (json == nullptr) {
        return false;
    }
    FirmwareConfig candidate = FirmwareConfig::defaults();
    if (!parseJson(json, std::strlen(json), candidate)) {
        return false;
    }
    _config = candidate;
    return true;
}

std::string ConfigManager::serializeJson(const FirmwareConfig& cfg) {
    std::string out;
    out.reserve(1024);

    char numBuf[32];
    std::snprintf(numBuf, sizeof(numBuf), "%u", static_cast<unsigned>(cfg.schemaVersion));
    out += "{\"schemaVersion\":";
    out += numBuf;

    std::snprintf(numBuf, sizeof(numBuf), "%lu", static_cast<unsigned long>(cfg.i2cFreqHz));
    out += ",\"i2cFreqHz\":";
    out += numBuf;

    std::snprintf(numBuf, sizeof(numBuf), "%lu", static_cast<unsigned long>(cfg.webUiIdleOffMs));
    out += ",\"webUiIdleOffMs\":";
    out += numBuf;

    std::snprintf(numBuf, sizeof(numBuf), "%u", static_cast<unsigned>(cfg.sleepTimeoutSec));
    out += ",\"sleepTimeoutSec\":";
    out += numBuf;

    std::snprintf(numBuf, sizeof(numBuf), "%u", static_cast<unsigned>(cfg.displayBrightness));
    out += ",\"displayBrightness\":";
    out += numBuf;

    out += ",\"rgbLedEnabled\":";
    out += cfg.rgbLedEnabled ? "true" : "false";

    out += ",\"pins\":{";
    constexpr size_t nPins = sizeof(kPinFields) / sizeof(kPinFields[0]);
    for (size_t i = 0; i < nPins; ++i) {
        if (i > 0) {
            out.push_back(',');
        }
        std::snprintf(numBuf, sizeof(numBuf), "%d",
                      static_cast<int>(cfg.pins.*(kPinFields[i].member)));
        out.push_back('"');
        out += kPinFields[i].camel;
        out += "\":";
        out += numBuf;
    }
    out += "}";

    out += ",\"modules\":{";
    constexpr size_t nMods = sizeof(kModuleFields) / sizeof(kModuleFields[0]);
    for (size_t i = 0; i < nMods; ++i) {
        if (i > 0) {
            out.push_back(',');
        }
        out.push_back('"');
        out += kModuleFields[i].id;
        out += "\":";
        out += (cfg.modules.*(kModuleFields[i].member)) ? "true" : "false";
    }
    out += "}}";
    return out;
}

bool ConfigManager::parseJson(const char* json, size_t len, FirmwareConfig& outCfg) {
    if (json == nullptr || len == 0 || len >= kMaxConfigJsonBytes) {
        return false;
    }

    FirmwareConfig candidate = FirmwareConfig::defaults();
    JsonReader reader(json, len);
    if (!reader.consume('{')) {
        return false;
    }

    if (!reader.consume('}')) {
        while (true) {
            std::string key;
            if (!reader.parseString(key) || !reader.consume(':')) {
                return false;
            }
            if (key == "schemaVersion" || key == "schema_version") {
                int64_t val = 0;
                if (!reader.parseInt64(val) || val < 1 || val > 65535) {
                    return false;
                }
                candidate.schemaVersion = static_cast<uint16_t>(val);
            } else if (key == "i2cFreqHz" || key == "i2c_freq_hz") {
                int64_t val = 0;
                if (!reader.parseInt64(val) || val < 10000 || val > 1000000) {
                    return false;
                }
                candidate.i2cFreqHz = static_cast<uint32_t>(val);
            } else if (key == "webUiIdleOffMs" || key == "web_ui_idle_off_ms") {
                int64_t val = 0;
                if (!reader.parseInt64(val) || val < 0 || val > 86400000LL) {
                    return false;
                }
                candidate.webUiIdleOffMs = static_cast<uint32_t>(val);
            } else if (key == "sleepTimeoutSec" || key == "sleep_timeout_sec") {
                int64_t val = 0;
                if (!reader.parseInt64(val) || val < 0 ||
                    val > static_cast<int64_t>(SentinelConfig::MAX_SLEEP_TIMEOUT_SEC)) {
                    return false;
                }
                candidate.sleepTimeoutSec = static_cast<uint16_t>(val);
            } else if (key == "displayBrightness" || key == "display_brightness") {
                int64_t val = 0;
                if (!reader.parseInt64(val) || val < SentinelConfig::MIN_DISPLAY_BRIGHTNESS || val > 255) {
                    return false;
                }
                candidate.displayBrightness = static_cast<uint8_t>(val);
            } else if (key == "rgbLedEnabled" || key == "rgb_led_enabled") {
                bool bVal = true;
                if (!reader.parseBool(bVal)) {
                    return false;
                }
                candidate.rgbLedEnabled = bVal;
            } else if (key == "pins") {
                if (!parsePinsObject(reader, candidate.pins)) {
                    return false;
                }
            } else if (key == "modules") {
                if (!parseModulesObject(reader, candidate.modules)) {
                    return false;
                }
            } else {
                if (!reader.skipValue()) {
                    return false;
                }
            }

            if (reader.consume('}')) {
                break;
            }
            if (!reader.consume(',')) {
                return false;
            }
        }
    }

    reader.skipWs();
    if (!reader.eof()) {
        return false;
    }
    if (!PinGuardrails::validateConfig(candidate.pins).valid) {
        return false;
    }

    outCfg = candidate;
    return true;
}
