#include "modules/ble_module.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>

#if ENABLE_MODULE_BLE

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <NimBLECharacteristic.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include <NimBLEServer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#endif

namespace {

#if !defined(UNIT_TEST) && defined(ARDUINO)
void copyTrunc(char* dst, size_t dstLen, const char* src) {
    if (dst == nullptr || dstLen == 0) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, dstLen, "%s", src);
}

constexpr uint32_t BLE_ADV_ROTATE_MS = 250;
constexpr uint32_t BLE_HID_KEY_STEP_MS = 35;
constexpr uint32_t BLE_HID_HOLD_MS = 15;

struct AppleContinuityPayload {
    uint8_t len;
    uint8_t bytes[29];
};

const AppleContinuityPayload kApplePayloads[] = {
    {29, {0x4C, 0x00, 0x07, 0x19, 0x07, 0x0E, 0x20, 0x75, 0xAA, 0x30, 0x01, 0x00, 0x00, 0x45, 0x12,
          0x12, 0x12, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {29, {0x4C, 0x00, 0x07, 0x19, 0x07, 0x0A, 0x20, 0x62, 0xAA, 0x30, 0x01, 0x00, 0x00, 0x45, 0x12,
          0x12, 0x12, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {29, {0x4C, 0x00, 0x07, 0x19, 0x07, 0x0C, 0x20, 0x75, 0xAA, 0x30, 0x01, 0x00, 0x00, 0x45, 0x12,
          0x12, 0x12, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {11, {0x4C, 0x00, 0x0F, 0x05, 0xC0, 0x01, 0x60, 0x4C, 0x95, 0x00, 0x00}},
    {11, {0x4C, 0x00, 0x0F, 0x05, 0xC0, 0x0A, 0x60, 0x4C, 0x95, 0x00, 0x00}},
};

constexpr uint8_t BLE_KEY_NONE = 0x00;
constexpr uint8_t BLE_KEY_MOD_LSHIFT = 0x02;

constexpr uint8_t kHidKeyboardReportMap[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x06,        // Usage (Keyboard)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x01,        //   Report ID (1)
    0x05, 0x07,        //   Usage Page (Key Codes)
    0x19, 0xE0,        //   Usage Minimum (Left Control)
    0x29, 0xE7,        //   Usage Maximum (Right GUI)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, 0x08,        //   Report Count (8)
    0x81, 0x02,        //   Input (Data, Variable, Absolute)
    0x95, 0x01,        //   Report Count (1)
    0x75, 0x08,        //   Report Size (8)
    0x81, 0x01,        //   Input (Constant)
    0x95, 0x05,        //   Report Count (5)
    0x75, 0x01,        //   Report Size (1)
    0x05, 0x08,        //   Usage Page (LEDs)
    0x19, 0x01,        //   Usage Minimum (Num Lock)
    0x29, 0x05,        //   Usage Maximum (Kana)
    0x91, 0x02,        //   Output (Data, Variable, Absolute)
    0x95, 0x01,        //   Report Count (1)
    0x75, 0x03,        //   Report Size (3)
    0x91, 0x01,        //   Output (Constant)
    0x95, 0x06,        //   Report Count (6)
    0x75, 0x08,        //   Report Size (8)
    0x15, 0x00,        //   Logical Minimum (0)
    0x26, 0xE7, 0x00,  //   Logical Maximum (0xE7)
    0x05, 0x07,        //   Usage Page (Key Codes)
    0x19, 0x00,        //   Usage Minimum (0)
    0x2A, 0xE7, 0x00,  //   Usage Maximum (0xE7)
    0x81, 0x00,        //   Input (Data, Array, Absolute)
    0xC0               // End Collection
};

struct AsciiHidMapEntry {
    uint8_t keycode;
    uint8_t modifiers;
};

// ASCII 0x20 (' ') .. 0x7E ('~') -> US HID usage + Left Shift mask
constexpr AsciiHidMapEntry kUsAsciiKeymap[95] = {
    {0x2C, 0},                  // ' '
    {0x1E, BLE_KEY_MOD_LSHIFT}, // !
    {0x34, BLE_KEY_MOD_LSHIFT}, // "
    {0x20, BLE_KEY_MOD_LSHIFT}, // #
    {0x21, BLE_KEY_MOD_LSHIFT}, // $
    {0x22, BLE_KEY_MOD_LSHIFT}, // %
    {0x24, BLE_KEY_MOD_LSHIFT}, // &
    {0x34, 0},                  // '
    {0x26, BLE_KEY_MOD_LSHIFT}, // (
    {0x27, BLE_KEY_MOD_LSHIFT}, // )
    {0x25, BLE_KEY_MOD_LSHIFT}, // *
    {0x2E, BLE_KEY_MOD_LSHIFT}, // +
    {0x36, 0},                  // ,
    {0x2D, 0},                  // -
    {0x37, 0},                  // .
    {0x38, 0},                  // /
    {0x27, 0},                  // 0
    {0x1E, 0},                  // 1
    {0x1F, 0},                  // 2
    {0x20, 0},                  // 3
    {0x21, 0},                  // 4
    {0x22, 0},                  // 5
    {0x23, 0},                  // 6
    {0x24, 0},                  // 7
    {0x25, 0},                  // 8
    {0x26, 0},                  // 9
    {0x33, BLE_KEY_MOD_LSHIFT}, // :
    {0x33, 0},                  // ;
    {0x36, BLE_KEY_MOD_LSHIFT}, // <
    {0x2E, 0},                  // =
    {0x37, BLE_KEY_MOD_LSHIFT}, // >
    {0x38, BLE_KEY_MOD_LSHIFT}, // ?
    {0x1F, BLE_KEY_MOD_LSHIFT}, // @
    {0x04, BLE_KEY_MOD_LSHIFT}, // A
    {0x05, BLE_KEY_MOD_LSHIFT}, // B
    {0x06, BLE_KEY_MOD_LSHIFT}, // C
    {0x07, BLE_KEY_MOD_LSHIFT}, // D
    {0x08, BLE_KEY_MOD_LSHIFT}, // E
    {0x09, BLE_KEY_MOD_LSHIFT}, // F
    {0x0A, BLE_KEY_MOD_LSHIFT}, // G
    {0x0B, BLE_KEY_MOD_LSHIFT}, // H
    {0x0C, BLE_KEY_MOD_LSHIFT}, // I
    {0x0D, BLE_KEY_MOD_LSHIFT}, // J
    {0x0E, BLE_KEY_MOD_LSHIFT}, // K
    {0x0F, BLE_KEY_MOD_LSHIFT}, // L
    {0x10, BLE_KEY_MOD_LSHIFT}, // M
    {0x11, BLE_KEY_MOD_LSHIFT}, // N
    {0x12, BLE_KEY_MOD_LSHIFT}, // O
    {0x13, BLE_KEY_MOD_LSHIFT}, // P
    {0x14, BLE_KEY_MOD_LSHIFT}, // Q
    {0x15, BLE_KEY_MOD_LSHIFT}, // R
    {0x16, BLE_KEY_MOD_LSHIFT}, // S
    {0x17, BLE_KEY_MOD_LSHIFT}, // T
    {0x18, BLE_KEY_MOD_LSHIFT}, // U
    {0x19, BLE_KEY_MOD_LSHIFT}, // V
    {0x1A, BLE_KEY_MOD_LSHIFT}, // W
    {0x1B, BLE_KEY_MOD_LSHIFT}, // X
    {0x1C, BLE_KEY_MOD_LSHIFT}, // Y
    {0x1D, BLE_KEY_MOD_LSHIFT}, // Z
    {0x2F, 0},                  // [
    {0x31, 0},                  // backslash
    {0x30, 0},                  // ]
    {0x23, BLE_KEY_MOD_LSHIFT}, // ^
    {0x2D, BLE_KEY_MOD_LSHIFT}, // _
    {0x35, 0},                  // `
    {0x04, 0},                  // a
    {0x05, 0},                  // b
    {0x06, 0},                  // c
    {0x07, 0},                  // d
    {0x08, 0},                  // e
    {0x09, 0},                  // f
    {0x0A, 0},                  // g
    {0x0B, 0},                  // h
    {0x0C, 0},                  // i
    {0x0D, 0},                  // j
    {0x0E, 0},                  // k
    {0x0F, 0},                  // l
    {0x10, 0},                  // m
    {0x11, 0},                  // n
    {0x12, 0},                  // o
    {0x13, 0},                  // p
    {0x14, 0},                  // q
    {0x15, 0},                  // r
    {0x16, 0},                  // s
    {0x17, 0},                  // t
    {0x18, 0},                  // u
    {0x19, 0},                  // v
    {0x1A, 0},                  // w
    {0x1B, 0},                  // x
    {0x1C, 0},                  // y
    {0x1D, 0},                  // z
    {0x2F, BLE_KEY_MOD_LSHIFT}, // {
    {0x31, BLE_KEY_MOD_LSHIFT}, // |
    {0x30, BLE_KEY_MOD_LSHIFT}, // }
    {0x35, BLE_KEY_MOD_LSHIFT}, // ~
};

uint8_t lookupHidKey(char c, uint8_t* outMod) {
    uint8_t mod = 0;
    uint8_t kc = BLE_KEY_NONE;
    if (c == '\n' || c == '\r') {
        kc = 0x28;
    } else if (c == '\t') {
        kc = 0x2B;
    } else if (c == '\b') {
        kc = 0x2A;
    } else if (c >= 0x20 && c <= 0x7E) {
        const AsciiHidMapEntry& e = kUsAsciiKeymap[static_cast<size_t>(c - 0x20)];
        kc = e.keycode;
        mod = e.modifiers;
    }
    if (outMod != nullptr) {
        *outMod = mod;
    }
    return kc;
}

class SentinelBleHidKeyboard {
  public:
    SentinelBleHidKeyboard(const char* name, const char* manufacturer, uint8_t batteryPct)
        : _deviceName(name ? name : "BOBO-S3 KB"),
          _manufacturer(manufacturer ? manufacturer : "BOBO"),
          _batteryPct(batteryPct > 100 ? 100 : batteryPct),
          _serverCb(*this),
          _ledCb(*this) {}

    ~SentinelBleHidKeyboard() { kill(); }

    bool begin() {
        if (_active) {
            return true;
        }
        if (!NimBLEDevice::isInitialized()) {
            _server = nullptr;
            _hid = nullptr;
            _inputReport = nullptr;
            _outputReport = nullptr;
            if (!NimBLEDevice::init(_deviceName)) {
                return false;
            }
        }
        if (_server == nullptr) {
            NimBLEDevice::setSecurityAuth(true, false, true);
            NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
            NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
            NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
            _server = NimBLEDevice::createServer();
            if (_server == nullptr) {
                return false;
            }
            _server->setCallbacks(_serverCb);

            _hid = new NimBLEHIDDevice(_server);
            if (_hid == nullptr) {
                return false;
            }
            _hid->setManufacturer(_manufacturer);
            _hid->setPnp(0x01, 0x02E5, 0x0001, 0x0100);
            _hid->setHidInfo(0x00, 0x01);
            _hid->setReportMap(const_cast<uint8_t*>(kHidKeyboardReportMap), sizeof(kHidKeyboardReportMap));
            _inputReport = _hid->getInputReport(1);
            _outputReport = _hid->getOutputReport(1);
            if (_outputReport != nullptr) {
                _outputReport->setCallbacks(_ledCb);
            }
            _hid->setBatteryLevel(_batteryPct);
            _server->start();
        }

        NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
        if (adv == nullptr || _hid == nullptr) {
            return false;
        }
        adv->stop();
        adv->clearData();
        adv->setAppearance(HID_KEYBOARD);
        adv->addServiceUUID(_hid->getHidService()->getUUID());
        adv->addServiceUUID(_hid->getBatteryService()->getUUID());
        adv->setPreferredParams(0x10, 0x20);
        adv->enableScanResponse(true);
        NimBLEAdvertisementData scanResp;
        scanResp.setName(_deviceName);
        adv->setScanResponseData(scanResp);
        _active = true;
        return adv->start();
    }

    void end() {
        _active = false;
        if (NimBLEDevice::isInitialized()) {
            NimBLEDevice::stopAdvertising();
        }
        _connected = false;
        _paired = false;
    }

    void kill() {
        releaseAll();
        end();
        delete _hid;
        _hid = nullptr;
        _inputReport = nullptr;
        _outputReport = nullptr;
        _server = nullptr;
    }

    bool isConnected() const { return _connected; }
    bool isPaired() const { return _paired; }

    void press(uint8_t keycode, uint8_t modifiers) {
        if (!_active || !_connected || _inputReport == nullptr) {
            return;
        }
        uint8_t report[8] = {modifiers, 0, keycode, 0, 0, 0, 0, 0};
        _inputReport->setValue(report, sizeof(report));
        _inputReport->notify();
    }

    void releaseAll() {
        if (!_active || !_connected || _inputReport == nullptr) {
            return;
        }
        static const uint8_t emptyReport[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        _inputReport->setValue(emptyReport, sizeof(emptyReport));
        _inputReport->notify();
    }

  private:
    class ServerCallbacks final : public NimBLEServerCallbacks {
      public:
        explicit ServerCallbacks(SentinelBleHidKeyboard& owner) : _owner(owner) {}
        void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
            _owner._connected = true;
            _owner._paired = connInfo.isEncrypted();
            if (pServer != nullptr) {
                pServer->updateConnParams(connInfo.getConnHandle(), 12, 24, 0, 200);
            }
        }
        void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override {
            (void)pServer;
            (void)connInfo;
            (void)reason;
            _owner._connected = false;
            _owner._paired = false;
            if (_owner._active) {
                NimBLEDevice::startAdvertising();
            }
        }
        void onAuthenticationComplete(NimBLEConnInfo& connInfo) override {
            _owner._paired = connInfo.isEncrypted();
        }

      private:
        SentinelBleHidKeyboard& _owner;
    };

    class LedCallbacks final : public NimBLECharacteristicCallbacks {
      public:
        explicit LedCallbacks(SentinelBleHidKeyboard& owner) : _owner(owner) {}
        uint8_t onWrite(NimBLECharacteristic* pCharacteristic,
                        NimBLEAttValue& value,
                        NimBLEConnInfo& connInfo) override {
            (void)pCharacteristic;
            (void)connInfo;
            if (value.size() >= 1) {
                _owner._ledMask = value.data()[0];
            }
            return NimBLEGattStatus::Success;
        }

      private:
        SentinelBleHidKeyboard& _owner;
    };

    std::string _deviceName;
    std::string _manufacturer;
    uint8_t _batteryPct = 100;
    NimBLEServer* _server = nullptr;
    NimBLEHIDDevice* _hid = nullptr;
    NimBLECharacteristic* _inputReport = nullptr;
    NimBLECharacteristic* _outputReport = nullptr;
    ServerCallbacks _serverCb;
    LedCallbacks _ledCb;
    volatile bool _active = false;
    volatile bool _connected = false;
    volatile bool _paired = false;
    volatile uint8_t _ledMask = 0;
};
#endif

}  // namespace

#if !defined(UNIT_TEST) && defined(ARDUINO)
class SentinelBleScanCallbacks final : public NimBLEScanCallbacks {
  public:
    explicit SentinelBleScanCallbacks(BleModule* owner) : _owner(owner) {}
    void onDiscovered(const NimBLEAdvertisedDevice* advertisedDevice) override { (void)advertisedDevice; }
    void onResult(const NimBLEAdvertisedDevice* advertisedDevice) override;
    void onScanEnd(const NimBLEScanResults& scanResults, int reason) override;

  private:
    BleModule* _owner;
};
#endif

struct BleModule::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    SentinelBleScanCallbacks* scanCb = nullptr;
    SentinelBleHidKeyboard* kbd = nullptr;
    bool scanEndedFlag = false;
    uint32_t scanStartMs = 0;
    uint32_t scanDurationMs = 8000;
    uint32_t lastAdvStepMs = 0;
    uint8_t advPayloadIdx = 0;
    std::string hidQueue;
    size_t hidCursor = 0;
    bool hidKeyPressed = false;
    uint32_t lastHidStepMs = 0;
    static constexpr size_t RX_CAP = 16;
    BleDeviceRecord rxQueue[RX_CAP] = {};
    size_t rxHead = 0;
    size_t rxTail = 0;
    size_t rxCount = 0;
#else
    uint8_t unused = 0;
#endif
};

#if !defined(UNIT_TEST) && defined(ARDUINO)
void SentinelBleScanCallbacks::onResult(const NimBLEAdvertisedDevice* advertisedDevice) {
    if (_owner == nullptr || advertisedDevice == nullptr || _owner->_impl == nullptr) {
        return;
    }
    BleDeviceRecord rec{};
    copyTrunc(rec.address, sizeof(rec.address), advertisedDevice->getAddress().toString().c_str());
    if (advertisedDevice->haveName()) {
        copyTrunc(rec.name, sizeof(rec.name), advertisedDevice->getName().c_str());
    } else {
        copyTrunc(rec.name, sizeof(rec.name), "<unknown>");
    }
    rec.rssi = advertisedDevice->getRSSI();
    rec.connectable = advertisedDevice->isConnectable();
    if (advertisedDevice->haveManufacturerData()) {
        const std::string mfg = advertisedDevice->getManufacturerData();
        if (mfg.size() >= 2u) {
            rec.hasMfg = true;
            rec.mfgId = static_cast<uint16_t>(static_cast<uint8_t>(mfg[0]) |
                                              (static_cast<uint16_t>(static_cast<uint8_t>(mfg[1])) << 8u));
        }
    }

    BleModule::Impl* impl = _owner->_impl;
    portENTER_CRITICAL(&impl->lock);
    if (impl->rxCount < BleModule::Impl::RX_CAP) {
        impl->rxQueue[impl->rxHead] = rec;
        impl->rxHead = (impl->rxHead + 1u) % BleModule::Impl::RX_CAP;
        impl->rxCount++;
    }
    portEXIT_CRITICAL(&impl->lock);
}

void SentinelBleScanCallbacks::onScanEnd(const NimBLEScanResults& scanResults, int reason) {
    (void)scanResults;
    (void)reason;
    if (_owner != nullptr && _owner->_impl != nullptr) {
        _owner->_impl->scanEndedFlag = true;
    }
}
#endif

BleModule::BleModule() {
    _impl = new Impl();
}

BleModule::~BleModule() {
    stopAllModes();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr) {
        if (_impl->kbd != nullptr) {
            _impl->kbd->kill();
            delete _impl->kbd;
            _impl->kbd = nullptr;
        }
        delete _impl->scanCb;
        _impl->scanCb = nullptr;
    }
#endif
    delete _impl;
    _impl = nullptr;
}

bool BleModule::init() {
    if (_impl == nullptr) {
        _impl = new Impl();
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr && _impl->scanCb == nullptr) {
        _impl->scanCb = new SentinelBleScanCallbacks(this);
    }
    _connected = true;
#else
    _connected = false;
#endif
    _initialized = true;
    return _connected;
}

void BleModule::setEnabled(bool en) {
    _enabled = en;
    if (!en) {
        stopAllModes();
    }
}

bool BleModule::isConnected() const {
    return _connected;
}

bool BleModule::isBusy() const {
    return _scanning || _advSpamActive || _hidActive;
}

void BleModule::stopAllModes() {
    stopScan();
    stopContinuityAdv();
    stopHidMode();
}

bool BleModule::startScan(uint32_t durationMs) {
    if (!_enabled || !_connected || _impl == nullptr) {
        return false;
    }
    stopContinuityAdv();
    stopHidMode();

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!NimBLEDevice::isInitialized()) {
        NimBLEDevice::init("BOBO-S3");
    }
    NimBLEScan* pScan = NimBLEDevice::getScan();
    if (pScan == nullptr || _impl->scanCb == nullptr) {
        _lastError = -1;
        return false;
    }

    _deviceCount = 0;
    portENTER_CRITICAL(&_impl->lock);
    _impl->rxHead = 0;
    _impl->rxTail = 0;
    _impl->rxCount = 0;
    portEXIT_CRITICAL(&_impl->lock);
    _impl->scanEndedFlag = false;

    pScan->setCallbacks(*_impl->scanCb, false);
    pScan->setActiveScan(true);
    pScan->setInterval(100);
    pScan->setWindow(80);
    pScan->setMaxResults(MAX_DEVICES);

    _impl->scanDurationMs = (durationMs > 0) ? durationMs : 8000u;
    if (!pScan->start(_impl->scanDurationMs, false, true)) {
        _lastError = -2;
        return false;
    }
    _scanning = true;
    _impl->scanStartMs = millis();
    return true;
#else
    (void)durationMs;
    return false;
#endif
}

void BleModule::stopScan() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_scanning && NimBLEDevice::isInitialized()) {
        NimBLEScan* pScan = NimBLEDevice::getScan();
        if (pScan != nullptr && pScan->isScanning()) {
            pScan->stop();
        }
    }
#endif
    _scanning = false;
}

bool BleModule::startContinuityAdv() {
    if (!_enabled || !_connected || _impl == nullptr) {
        return false;
    }
    stopScan();
    stopHidMode();

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!NimBLEDevice::isInitialized()) {
        NimBLEDevice::init("BOBO-S3");
    }
    _advSpamActive = true;
    _impl->lastAdvStepMs = millis() - BLE_ADV_ROTATE_MS;
    stepContinuityAdv(millis());
    return true;
#else
    return false;
#endif
}

void BleModule::stopContinuityAdv() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_advSpamActive && NimBLEDevice::isInitialized()) {
        NimBLEDevice::stopAdvertising();
    }
#endif
    _advSpamActive = false;
}

bool BleModule::startHidMode() {
    if (!_enabled || !_connected || _impl == nullptr) {
        return false;
    }
    stopScan();
    stopContinuityAdv();

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl->kbd == nullptr) {
        if (NimBLEDevice::isInitialized()) {
            NimBLEDevice::deinit(true);
        }
        _impl->kbd = new SentinelBleHidKeyboard("BOBO-S3 KB", "BOBO", 100);
        if (_impl->kbd == nullptr) {
            _lastError = -3;
            return false;
        }
    }
    if (!_impl->kbd->begin()) {
        _lastError = -4;
        return false;
    }
    _hidActive = true;
    return true;
#else
    return false;
#endif
}

void BleModule::stopHidMode() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr && _impl->kbd != nullptr && _hidActive) {
        _impl->kbd->releaseAll();
        _impl->kbd->end();
        _impl->hidQueue.clear();
        _impl->hidCursor = 0;
        _impl->hidKeyPressed = false;
    }
#endif
    _hidActive = false;
}

bool BleModule::queueHidText(const char* text, bool pressEnter) {
    if (!_hidActive || _impl == nullptr || text == nullptr) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    _impl->hidQueue += text;
    if (pressEnter) {
        _impl->hidQueue.push_back('\n');
    }
    return true;
#else
    (void)pressEnter;
    return false;
#endif
}

void BleModule::stepContinuityAdv(uint32_t nowMs) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_advSpamActive || _impl == nullptr || (nowMs - _impl->lastAdvStepMs) < BLE_ADV_ROTATE_MS) {
        return;
    }
    _impl->lastAdvStepMs = nowMs;

    NimBLEAdvertising* pAdv = NimBLEDevice::getAdvertising();
    if (pAdv == nullptr) {
        return;
    }
    pAdv->stop();

    const size_t count = sizeof(kApplePayloads) / sizeof(kApplePayloads[0]);
    const AppleContinuityPayload& p = kApplePayloads[_impl->advPayloadIdx % count];
    _impl->advPayloadIdx = static_cast<uint8_t>((_impl->advPayloadIdx + 1u) % count);

    NimBLEAdvertisementData advData;
    advData.setFlags(0x06);
    advData.setManufacturerData(p.bytes, p.len);
    pAdv->clearData();
    pAdv->setAdvertisementData(advData);
    pAdv->setDiscoverableMode(BLE_GAP_DISC_MODE_GEN);
    pAdv->setConnectableMode(BLE_GAP_CONN_MODE_NON);
    if (pAdv->start(0)) {
        _advSentCount++;
    }
#else
    (void)nowMs;
#endif
}

void BleModule::stepHidTyping(uint32_t nowMs) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_hidActive || _impl == nullptr || _impl->kbd == nullptr) {
        return;
    }
    if (_impl->hidKeyPressed) {
        if ((nowMs - _impl->lastHidStepMs) >= BLE_HID_HOLD_MS) {
            _impl->kbd->releaseAll();
            _impl->hidKeyPressed = false;
            _impl->lastHidStepMs = nowMs;
        }
        return;
    }
    if (_impl->hidCursor >= _impl->hidQueue.size()) {
        if (!_impl->hidQueue.empty()) {
            _impl->hidQueue.clear();
            _impl->hidCursor = 0;
        }
        return;
    }
    if (!_impl->kbd->isPaired() && !_impl->kbd->isConnected()) {
        return;
    }
    if ((nowMs - _impl->lastHidStepMs) < BLE_HID_KEY_STEP_MS) {
        return;
    }

    const char c = _impl->hidQueue[_impl->hidCursor++];
    uint8_t mod = 0;
    const uint8_t kc = lookupHidKey(c, &mod);
    if (kc != BLE_KEY_NONE) {
        _impl->kbd->press(kc, mod);
        _impl->hidKeyPressed = true;
    }
    _impl->lastHidStepMs = nowMs;
#else
    (void)nowMs;
#endif
}

void BleModule::update() {
    if (!_enabled || !_initialized || _impl == nullptr) {
        return;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    const uint32_t now = millis();

    for (size_t drained = 0; drained < Impl::RX_CAP; ++drained) {
        BleDeviceRecord rec{};
        bool got = false;
        portENTER_CRITICAL(&_impl->lock);
        if (_impl->rxCount > 0) {
            rec = _impl->rxQueue[_impl->rxTail];
            _impl->rxTail = (_impl->rxTail + 1u) % Impl::RX_CAP;
            _impl->rxCount--;
            got = true;
        }
        portEXIT_CRITICAL(&_impl->lock);
        if (!got) {
            break;
        }

        bool updated = false;
        for (size_t i = 0; i < _deviceCount; ++i) {
            if (strcmp(_devices[i].address, rec.address) == 0) {
                _devices[i] = rec;
                updated = true;
                break;
            }
        }
        if (!updated && _deviceCount < MAX_DEVICES) {
            _devices[_deviceCount++] = rec;
        }
    }

    if (_scanning) {
        if (_impl->scanEndedFlag || ((now - _impl->scanStartMs) >= (_impl->scanDurationMs + 500u))) {
            stopScan();
        }
    }
    if (_advSpamActive) {
        stepContinuityAdv(now);
    }
    if (_hidActive) {
        stepHidTyping(now);
    }
#endif
}

ModuleStatus BleModule::status() const {
    ModuleStatus st;
    st.connected = _connected;
    st.enabled = _enabled;
    st.active = isBusy();
    st.lastError = _lastError;
    if (!_enabled) {
        st.state = ModuleState::STATE_DISABLED;
        snprintf(st.summary, sizeof(st.summary), "disabled");
    } else if (!_connected) {
        st.state = ModuleState::DISCONNECTED;
        snprintf(st.summary, sizeof(st.summary), "BLE radio unavailable");
    } else if (_scanning) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "BLE Scan found:%lu", static_cast<unsigned long>(_deviceCount));
    } else if (_advSpamActive) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "BLE Adv sent:%lu", static_cast<unsigned long>(_advSentCount));
    } else if (_hidActive) {
        st.state = ModuleState::ACTIVE;
#if !defined(UNIT_TEST) && defined(ARDUINO)
        const bool paired = (_impl != nullptr && _impl->kbd != nullptr &&
                             (_impl->kbd->isPaired() || _impl->kbd->isConnected()));
        snprintf(st.summary, sizeof(st.summary), "BLE HID %s", paired ? "PAIRED" : "WAIT_PAIR");
#else
        snprintf(st.summary, sizeof(st.summary), "BLE HID Active");
#endif
    } else {
        st.state = ModuleState::READY;
        snprintf(st.summary, sizeof(st.summary), "Ready devs:%lu", static_cast<unsigned long>(_deviceCount));
    }
    return st;
}

size_t BleModule::actionCount() const {
    return 4;
}

const char* BleModule::actionLabel(size_t idx) const {
    switch (idx) {
        case 0:
            return "BLE Scan";
        case 1:
            return _advSpamActive ? "Stop Adv" : "Continuity Adv";
        case 2:
            return _hidActive ? "Stop BLE HID" : "BLE HID Mode";
        case 3:
            return "Stop BLE";
        default:
            return "";
    }
}

bool BleModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    bool ok = false;
    switch (idx) {
        case 0:
            ok = startScan(8000);
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "BLE 5.0 scan started (8s)" : "BLE scan failed");
            }
            return ok;
        case 1:
            if (_advSpamActive) {
                stopContinuityAdv();
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "Continuity advertising stopped");
                }
                return true;
            }
            ok = startContinuityAdv();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Continuity adv rotating" : "Continuity adv failed");
            }
            return ok;
        case 2:
            if (_hidActive) {
                stopHidMode();
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "BLE HID stopped");
                }
                return true;
            }
            ok = startHidMode();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "BLE HID Keyboard advertising" : "BLE HID failed");
            }
            return ok;
        case 3:
            stopAllModes();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "BLE idle");
            }
            return true;
        default:
            return false;
    }
}

bool BleModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    if (cmd == nullptr) {
        return false;
    }
    while (*cmd == ' ' || *cmd == '\t') {
        ++cmd;
    }
    if (strcmp(cmd, "scan") == 0) {
        return triggerAction(0, outMsg, outLen);
    }
    if (strcmp(cmd, "adv") == 0) {
        const bool ok = startContinuityAdv();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "Continuity adv started" : "Adv failed");
        }
        return ok;
    }
    if (strcmp(cmd, "hid start") == 0 || strcmp(cmd, "hid") == 0) {
        const bool ok = startHidMode();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "BLE HID ready" : "BLE HID failed");
        }
        return ok;
    }
    if (strncmp(cmd, "hid type ", 9) == 0) {
        const bool ok = queueHidText(cmd + 9, true);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "Queued BLE HID text" : "Start BLE HID mode first");
        }
        return ok;
    }
    if (strcmp(cmd, "hid enter") == 0) {
        const bool ok = queueHidText("", true);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "Queued ENTER" : "Start BLE HID mode first");
        }
        return ok;
    }
    if (strcmp(cmd, "list") == 0) {
        if (outMsg != nullptr && outLen > 0) {
            if (_deviceCount == 0) {
                snprintf(outMsg, outLen, "No BLE devices scanned");
            } else {
                snprintf(outMsg, outLen, "BLE:%lu top:%.18s (%ddBm)", static_cast<unsigned long>(_deviceCount),
                         _devices[0].name, static_cast<int>(_devices[0].rssi));
            }
        }
        return true;
    }
    if (strcmp(cmd, "audit") == 0) {
        if (outMsg != nullptr && outLen > 0) {
            if (_deviceCount == 0) {
                snprintf(outMsg, outLen, "BLE empty; run 'ble scan'");
            } else {
                const float expVal = (-59.0f - static_cast<float>(_devices[0].rssi)) / 20.0f;
                float dist = powf(10.0f, expVal);
                if (dist < 0.1f) dist = 0.1f;
                if (dist > 999.0f) dist = 999.0f;
                snprintf(outMsg, outLen, "BLE:%lu top:%.16s %.1fm rssi:%d", static_cast<unsigned long>(_deviceCount),
                         _devices[0].name, static_cast<double>(dist), static_cast<int>(_devices[0].rssi));
            }
        }
        return true;
    }
    if (strcmp(cmd, "devices_json") == 0) {
        if (outMsg != nullptr && outLen > 2) {
            size_t pos = 0;
            pos += static_cast<size_t>(snprintf(outMsg + pos, outLen - pos, "["));
            for (size_t i = 0; i < _deviceCount && pos + 96 < outLen; ++i) {
                char safeName[36] = {};
                size_t si = 0;
                for (size_t k = 0; _devices[i].name[k] != '\0' && si + 1 < sizeof(safeName); ++k) {
                    const char ch = _devices[i].name[k];
                    safeName[si++] = (ch == '"' || ch == '\\' || static_cast<unsigned char>(ch) < 32u) ? '_' : ch;
                }
                safeName[si] = '\0';
                const float expVal = (-59.0f - static_cast<float>(_devices[i].rssi)) / 20.0f;
                float dist = powf(10.0f, expVal);
                if (dist < 0.1f) dist = 0.1f;
                if (dist > 999.0f) dist = 999.0f;
                const char* vendor = "Unknown";
                if (_devices[i].hasMfg) {
                    switch (_devices[i].mfgId) {
                        case 0x004Cu: vendor = "Apple"; break;
                        case 0x0006u: vendor = "Microsoft"; break;
                        case 0x0075u: vendor = "Samsung"; break;
                        case 0x00E0u: vendor = "Google"; break;
                        case 0x0059u: vendor = "Nordic"; break;
                        case 0x02E5u: vendor = "Espressif"; break;
                        default: vendor = "Custom"; break;
                    }
                }
                pos += static_cast<size_t>(snprintf(
                    outMsg + pos, outLen - pos,
                    "%s{\"addr\":\"%.17s\",\"name\":\"%s\",\"rssi\":%d,\"distM\":%.1f,\"conn\":%s,\"mfg\":%u,\"vendor\":\"%s\"}",
                    (i > 0) ? "," : "", _devices[i].address, safeName, static_cast<int>(_devices[i].rssi),
                    static_cast<double>(dist), _devices[i].connectable ? "true" : "false",
                    static_cast<unsigned>(_devices[i].hasMfg ? _devices[i].mfgId : 0u), vendor));
            }
            if (pos + 2 <= outLen) {
                snprintf(outMsg + pos, outLen - pos, "]");
            }
        }
        return true;
    }
    if (strcmp(cmd, "stop") == 0) {
        return triggerAction(3, outMsg, outLen);
    }

    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Cmds: scan|adv|hid start|hid type <txt>|hid enter|list|audit|stop");
    }
    return false;
}

#else

BleModule::BleModule() = default;
BleModule::~BleModule() = default;
bool BleModule::init() {
    _enabled = false;
    return false;
}
void BleModule::update() {}
ModuleStatus BleModule::status() const {
    ModuleStatus st;
    st.state = ModuleState::STATE_DISABLED;
    snprintf(st.summary, sizeof(st.summary), "compile-time disabled");
    return st;
}
void BleModule::setEnabled(bool en) {
    (void)en;
    _enabled = false;
}
bool BleModule::isConnected() const { return false; }
bool BleModule::isBusy() const { return false; }
size_t BleModule::actionCount() const { return 0; }
const char* BleModule::actionLabel(size_t idx) const {
    (void)idx;
    return "";
}
bool BleModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    (void)idx;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "BLE disabled");
    }
    return false;
}
bool BleModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    (void)cmd;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "BLE disabled");
    }
    return false;
}

#endif
