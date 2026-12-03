#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <unity.h>

// ----------------------------------------------------------------------------
// Header Availability Detection (__has_include)
// ----------------------------------------------------------------------------
#if defined(__has_include)
#if __has_include("pins.h")
#define E2E_HAS_PINS_H 1
#include "pins.h"
#else
#define E2E_HAS_PINS_H 0
#endif

#if __has_include("config.h")
#define E2E_HAS_CONFIG_H 1
#include "config.h"
#else
#define E2E_HAS_CONFIG_H 0
#endif

#if __has_include("pin_guardrails.h")
#define E2E_HAS_PIN_GUARDRAILS_H 1
#include "pin_guardrails.h"
#else
#define E2E_HAS_PIN_GUARDRAILS_H 0
#endif

#if __has_include("config_manager.h")
#define E2E_HAS_CONFIG_MANAGER_H 1
#include "config_manager.h"
#else
#define E2E_HAS_CONFIG_MANAGER_H 0
#endif

#if __has_include("module_interface.h")
#define E2E_HAS_MODULE_INTERFACE_H 1
#include "module_interface.h"
#else
#define E2E_HAS_MODULE_INTERFACE_H 0
#endif

#if __has_include("module_registry.h")
#define E2E_HAS_MODULE_REGISTRY_H 1
#include "module_registry.h"
#else
#define E2E_HAS_MODULE_REGISTRY_H 0
#endif

#if __has_include("ui/web_ui_lifecycle.h")
#define E2E_HAS_WEB_UI_LIFECYCLE_H 1
#include "ui/web_ui_lifecycle.h"
#else
#define E2E_HAS_WEB_UI_LIFECYCLE_H 0
#endif
#else
#define E2E_HAS_PINS_H 0
#define E2E_HAS_CONFIG_H 0
#define E2E_HAS_PIN_GUARDRAILS_H 0
#define E2E_HAS_CONFIG_MANAGER_H 0
#define E2E_HAS_MODULE_INTERFACE_H 0
#define E2E_HAS_MODULE_REGISTRY_H 0
#define E2E_HAS_WEB_UI_LIFECYCLE_H 0
#endif

// Fail loudly with clear diagnostic when target M1-M4 header is pending
#define E2E_REQUIRE_HEADER(flag, header_name)                                   \
    do {                                                                        \
        if (!(flag)) {                                                          \
            TEST_FAIL_MESSAGE("Missing include/" header_name                    \
                              " (M1/M4 artifact pending)");                     \
            return;                                                             \
        }                                                                       \
    } while (0)

namespace e2e_bridge {

// Priority tags for deterministic C++17 SFINAE overload resolution
struct Tag0 {};
struct Tag1 : Tag0 {};
struct Tag2 : Tag1 {};
struct Tag3 : Tag2 {};
struct Tag4 : Tag3 {};
using BestMatch = Tag4;

// ----------------------------------------------------------------------------
// Generic Result / Field SFINAE Adapters
// ----------------------------------------------------------------------------
template <typename T>
inline auto extractBoolOk(const T& res, Tag4)
    -> decltype(static_cast<bool>(res.valid)) {
    return static_cast<bool>(res.valid);
}

template <typename T>
inline auto extractBoolOk(const T& res, Tag3)
    -> decltype(static_cast<bool>(res.ok)) {
    return static_cast<bool>(res.ok);
}

template <typename T>
inline auto extractBoolOk(const T& res, Tag2)
    -> decltype(static_cast<bool>(res.allowed)) {
    return static_cast<bool>(res.allowed);
}

template <typename T>
inline auto extractBoolOk(const T& res, Tag1)
    -> decltype(static_cast<bool>(res.success)) {
    return static_cast<bool>(res.success);
}

template <typename T>
inline bool extractBoolOk(const T& res, Tag0) {
    if constexpr (std::is_convertible_v<T, bool>) {
        return static_cast<bool>(res);
    }
    return false;
}

template <typename T>
inline bool isResultOk(const T& res) {
    return extractBoolOk(res, BestMatch{});
}

template <typename T>
inline auto extractResultReason(const T& res, Tag3)
    -> decltype(std::string(res.reason)) {
    return std::string(res.reason);
}

template <typename T>
inline auto extractResultReason(const T& res, Tag2)
    -> decltype(std::string(res.message)) {
    return std::string(res.message);
}

template <typename T>
inline auto extractResultReason(const T& res, Tag1)
    -> decltype(std::string(res.error)) {
    return std::string(res.error);
}

template <typename T>
inline std::string extractResultReason(const T&, Tag0) {
    return "";
}

// ----------------------------------------------------------------------------
// PinGuardrails Adapters (active when include/pin_guardrails.h is present)
// ----------------------------------------------------------------------------
#if E2E_HAS_PIN_GUARDRAILS_H

template <typename R>
inline auto pickInputRoleImpl(Tag4) -> decltype(R::INPUT_BUTTON) {
    return R::INPUT_BUTTON;
}
template <typename R>
inline auto pickInputRoleImpl(Tag3) -> decltype(R::InputButton) {
    return R::InputButton;
}
template <typename R>
inline auto pickInputRoleImpl(Tag2) -> decltype(R::INPUT) {
    return R::INPUT;
}
template <typename R>
inline auto pickInputRoleImpl(Tag1) -> decltype(R::GPIO_INPUT) {
    return R::GPIO_INPUT;
}
template <typename R>
inline R pickInputRoleImpl(Tag0) {
    return static_cast<R>(0);
}

template <typename R>
inline auto pickOutputRoleImpl(Tag4) -> decltype(R::OUTPUT) {
    return R::OUTPUT;
}
template <typename R>
inline auto pickOutputRoleImpl(Tag3) -> decltype(R::GPIO_OUTPUT) {
    return R::GPIO_OUTPUT;
}
template <typename R>
inline auto pickOutputRoleImpl(Tag2) -> decltype(R::SPI_CS) {
    return R::SPI_CS;
}
template <typename R>
inline auto pickOutputRoleImpl(Tag1) -> decltype(R::Output) {
    return R::Output;
}
template <typename R>
inline R pickOutputRoleImpl(Tag0) {
    return static_cast<R>(1);
}

template <typename R>
inline auto pickSpiBusRoleImpl(Tag3) -> decltype(R::SPI_MOSI) {
    return R::SPI_MOSI;
}
template <typename R>
inline auto pickSpiBusRoleImpl(Tag2) -> decltype(R::SPI) {
    return R::SPI;
}
template <typename R>
inline auto pickSpiBusRoleImpl(Tag1) -> decltype(R::SPI_CS) {
    return R::SPI_CS;
}
template <typename R>
inline R pickSpiBusRoleImpl(Tag0) {
    return pickOutputRoleImpl<R>(BestMatch{});
}

template <typename R>
inline auto pickI2cRoleImpl(Tag3) -> decltype(R::I2C_SDA) {
    return R::I2C_SDA;
}
template <typename R>
inline auto pickI2cRoleImpl(Tag2) -> decltype(R::I2C) {
    return R::I2C;
}
template <typename R>
inline R pickI2cRoleImpl(Tag0) {
    return pickOutputRoleImpl<R>(BestMatch{});
}

template <typename R>
inline auto pickUartRoleImpl(Tag3) -> decltype(R::UART_TX) {
    return R::UART_TX;
}
template <typename R>
inline auto pickUartRoleImpl(Tag2) -> decltype(R::UART) {
    return R::UART;
}
template <typename R>
inline R pickUartRoleImpl(Tag0) {
    return pickOutputRoleImpl<R>(BestMatch{});
}

template <typename R>
inline auto pickRmtRoleImpl(Tag3) -> decltype(R::RMT_TX) {
    return R::RMT_TX;
}
template <typename R>
inline auto pickRmtRoleImpl(Tag2) -> decltype(R::RMT) {
    return R::RMT;
}
template <typename R>
inline R pickRmtRoleImpl(Tag0) {
    return pickOutputRoleImpl<R>(BestMatch{});
}

template <typename R>
inline auto pickAdcRoleImpl(Tag3) -> decltype(R::ADC1) {
    return R::ADC1;
}
template <typename R>
inline auto pickAdcRoleImpl(Tag2) -> decltype(R::ADC) {
    return R::ADC;
}
template <typename R>
inline R pickAdcRoleImpl(Tag0) {
    return pickInputRoleImpl<R>(BestMatch{});
}

inline PinRole roleInputButton() { return pickInputRoleImpl<PinRole>(BestMatch{}); }
inline PinRole roleOutput() { return pickOutputRoleImpl<PinRole>(BestMatch{}); }
inline PinRole roleSpiBus() { return pickSpiBusRoleImpl<PinRole>(BestMatch{}); }
inline PinRole roleI2c() { return pickI2cRoleImpl<PinRole>(BestMatch{}); }
inline PinRole roleUart() { return pickUartRoleImpl<PinRole>(BestMatch{}); }
inline PinRole roleRmt() { return pickRmtRoleImpl<PinRole>(BestMatch{}); }
inline PinRole roleAdc() { return pickAdcRoleImpl<PinRole>(BestMatch{}); }

template <typename G>
inline auto callValidatePin(int8_t gpio, PinRole role, Tag2)
    -> decltype(G::validatePin(gpio, role)) {
    return G::validatePin(gpio, role);
}

template <typename G>
inline auto callValidatePin(int8_t gpio, PinRole role, Tag1)
    -> decltype(std::declval<G&>().validatePin(gpio, role)) {
    G g;
    return g.validatePin(gpio, role);
}

inline bool validatePinOk(int8_t gpio, PinRole role) {
    auto res = callValidatePin<PinGuardrails>(gpio, role, BestMatch{});
    return isResultOk(res);
}

template <typename G, typename Cfg>
inline auto callValidateConfig(const Cfg& cfg, Tag2)
    -> decltype(G::validateConfig(cfg)) {
    return G::validateConfig(cfg);
}

template <typename G, typename Cfg>
inline auto callValidateConfig(const Cfg& cfg, Tag1)
    -> decltype(std::declval<G&>().validateConfig(cfg)) {
    G g;
    return g.validateConfig(cfg);
}

template <typename Cfg>
inline bool validateConfigOk(const Cfg& cfg) {
    auto res = callValidateConfig<PinGuardrails>(cfg, BestMatch{});
    return isResultOk(res);
}

// PinConfig field accessors (handles flat fields across common M1 naming)
template <typename C>
inline auto setSpi2Mosi(C& c, int8_t p, Tag2) -> decltype((void)(c.spi2Mosi = p)) { c.spi2Mosi = p; }
template <typename C>
inline auto setSpi2Mosi(C& c, int8_t p, Tag1) -> decltype((void)(c.spi2_mosi = p)) { c.spi2_mosi = p; }
template <typename C>
inline void setSpi2Mosi(C&, int8_t, Tag0) {}

template <typename C>
inline auto setSpi2Sck(C& c, int8_t p, Tag2) -> decltype((void)(c.spi2Sck = p)) { c.spi2Sck = p; }
template <typename C>
inline auto setSpi2Sck(C& c, int8_t p, Tag1) -> decltype((void)(c.spi2_sck = p)) { c.spi2_sck = p; }
template <typename C>
inline void setSpi2Sck(C&, int8_t, Tag0) {}

template <typename C>
inline auto setSpi2Miso(C& c, int8_t p, Tag2) -> decltype((void)(c.spi2Miso = p)) { c.spi2Miso = p; }
template <typename C>
inline auto setSpi2Miso(C& c, int8_t p, Tag1) -> decltype((void)(c.spi2_miso = p)) { c.spi2_miso = p; }
template <typename C>
inline void setSpi2Miso(C&, int8_t, Tag0) {}

template <typename C>
inline auto setTftCs(C& c, int8_t p, Tag2) -> decltype((void)(c.tftCs = p)) { c.tftCs = p; }
template <typename C>
inline auto setTftCs(C& c, int8_t p, Tag1) -> decltype((void)(c.tft_cs = p)) { c.tft_cs = p; }
template <typename C>
inline void setTftCs(C&, int8_t, Tag0) {}

template <typename C>
inline auto setSdCs(C& c, int8_t p, Tag2) -> decltype((void)(c.sdCs = p)) { c.sdCs = p; }
template <typename C>
inline auto setSdCs(C& c, int8_t p, Tag1) -> decltype((void)(c.sd_cs = p)) { c.sd_cs = p; }
template <typename C>
inline void setSdCs(C&, int8_t, Tag0) {}

template <typename C>
inline auto getSdCs(const C& c, Tag2) -> decltype(int8_t(c.sdCs)) { return c.sdCs; }
template <typename C>
inline auto getSdCs(const C& c, Tag1) -> decltype(int8_t(c.sd_cs)) { return c.sd_cs; }
template <typename C>
inline int8_t getSdCs(const C&, Tag0) { return -1; }

template <typename C>
inline auto setSpi3Miso(C& c, int8_t p, Tag2) -> decltype((void)(c.spi3Miso = p)) { c.spi3Miso = p; }
template <typename C>
inline auto setSpi3Miso(C& c, int8_t p, Tag1) -> decltype((void)(c.spi3_miso = p)) { c.spi3_miso = p; }
template <typename C>
inline void setSpi3Miso(C&, int8_t, Tag0) {}

template <typename C>
inline auto setSpi3Sck(C& c, int8_t p, Tag2) -> decltype((void)(c.spi3Sck = p)) { c.spi3Sck = p; }
template <typename C>
inline auto setSpi3Sck(C& c, int8_t p, Tag1) -> decltype((void)(c.spi3_sck = p)) { c.spi3_sck = p; }
template <typename C>
inline void setSpi3Sck(C&, int8_t, Tag0) {}

template <typename C>
inline auto setSpi3Mosi(C& c, int8_t p, Tag2) -> decltype((void)(c.spi3Mosi = p)) { c.spi3Mosi = p; }
template <typename C>
inline auto setSpi3Mosi(C& c, int8_t p, Tag1) -> decltype((void)(c.spi3_mosi = p)) { c.spi3_mosi = p; }
template <typename C>
inline void setSpi3Mosi(C&, int8_t, Tag0) {}

template <typename C>
inline auto setCc1101Cs(C& c, int8_t p, Tag2) -> decltype((void)(c.cc1101Cs = p)) { c.cc1101Cs = p; }
template <typename C>
inline auto setCc1101Cs(C& c, int8_t p, Tag1) -> decltype((void)(c.cc1101_cs = p)) { c.cc1101_cs = p; }
template <typename C>
inline void setCc1101Cs(C&, int8_t, Tag0) {}

template <typename C>
inline auto setNrf24Csn(C& c, int8_t p, Tag2) -> decltype((void)(c.nrf24Csn = p)) { c.nrf24Csn = p; }
template <typename C>
inline auto setNrf24Csn(C& c, int8_t p, Tag1) -> decltype((void)(c.nrf24_csn = p)) { c.nrf24_csn = p; }
template <typename C>
inline void setNrf24Csn(C&, int8_t, Tag0) {}

template <typename C>
inline auto setI2cSda(C& c, int8_t p, Tag2) -> decltype((void)(c.i2cSda = p)) { c.i2cSda = p; }
template <typename C>
inline auto setI2cSda(C& c, int8_t p, Tag1) -> decltype((void)(c.i2c_sda = p)) { c.i2c_sda = p; }
template <typename C>
inline void setI2cSda(C&, int8_t, Tag0) {}

template <typename C>
inline auto setI2cScl(C& c, int8_t p, Tag2) -> decltype((void)(c.i2cScl = p)) { c.i2cScl = p; }
template <typename C>
inline auto setI2cScl(C& c, int8_t p, Tag1) -> decltype((void)(c.i2c_scl = p)) { c.i2c_scl = p; }
template <typename C>
inline void setI2cScl(C&, int8_t, Tag0) {}

template <typename C>
inline auto setGpsTx(C& c, int8_t p, Tag2) -> decltype((void)(c.gpsTx = p)) { c.gpsTx = p; }
template <typename C>
inline auto setGpsTx(C& c, int8_t p, Tag1) -> decltype((void)(c.gps_tx = p)) { c.gps_tx = p; }
template <typename C>
inline void setGpsTx(C&, int8_t, Tag0) {}

template <typename C>
inline auto setGpsRx(C& c, int8_t p, Tag2) -> decltype((void)(c.gpsRx = p)) { c.gpsRx = p; }
template <typename C>
inline auto setGpsRx(C& c, int8_t p, Tag1) -> decltype((void)(c.gps_rx = p)) { c.gps_rx = p; }
template <typename C>
inline void setGpsRx(C&, int8_t, Tag0) {}

template <typename C>
inline auto setIrTx(C& c, int8_t p, Tag2) -> decltype((void)(c.irTx = p)) { c.irTx = p; }
template <typename C>
inline auto setIrTx(C& c, int8_t p, Tag1) -> decltype((void)(c.ir_tx = p)) { c.ir_tx = p; }
template <typename C>
inline void setIrTx(C&, int8_t, Tag0) {}

template <typename C>
inline auto setIrRx(C& c, int8_t p, Tag2) -> decltype((void)(c.irRx = p)) { c.irRx = p; }
template <typename C>
inline auto setIrRx(C& c, int8_t p, Tag1) -> decltype((void)(c.ir_rx = p)) { c.ir_rx = p; }
template <typename C>
inline void setIrRx(C&, int8_t, Tag0) {}

template <typename C>
inline auto setRgbLed(C& c, int8_t p, Tag2) -> decltype((void)(c.rgbLed = p)) { c.rgbLed = p; }
template <typename C>
inline auto setRgbLed(C& c, int8_t p, Tag1) -> decltype((void)(c.rgb_led = p)) { c.rgb_led = p; }
template <typename C>
inline void setRgbLed(C&, int8_t, Tag0) {}

template <typename C>
inline auto setBatAdc(C& c, int8_t p, Tag2) -> decltype((void)(c.batAdc = p)) { c.batAdc = p; }
template <typename C>
inline auto setBatAdc(C& c, int8_t p, Tag1) -> decltype((void)(c.bat_adc = p)) { c.bat_adc = p; }
template <typename C>
inline void setBatAdc(C&, int8_t, Tag0) {}

template <typename C>
inline auto setBtnSel(C& c, int8_t p, Tag2) -> decltype((void)(c.btnSel = p)) { c.btnSel = p; }
template <typename C>
inline auto setBtnSel(C& c, int8_t p, Tag1) -> decltype((void)(c.btn_sel = p)) { c.btn_sel = p; }
template <typename C>
inline void setBtnSel(C&, int8_t, Tag0) {}

inline PinConfig makeSafeDefaultPinConfig() {
    PinConfig cfg{};
    cfg.tftDc = -1;
    cfg.tftRst = -1;
    cfg.tftBl = -1;
    cfg.touchCs = -1;
    cfg.cc1101Gdo0 = -1;
    cfg.cc1101Gdo2 = -1;
    cfg.nrf24Ce = -1;
    cfg.btnUp = -1;
    cfg.btnDown = -1;
    cfg.encA = -1;
    cfg.encB = -1;
    cfg.nfcSpiCs = -1;
    cfg.nfcIrq = -1;
    cfg.nfcRst = -1;
    setSpi2Mosi(cfg, 11, BestMatch{});
    setSpi2Sck(cfg, 12, BestMatch{});
    setSpi2Miso(cfg, 13, BestMatch{});
    setTftCs(cfg, 10, BestMatch{});
    setSdCs(cfg, 4, BestMatch{});
    setSpi3Miso(cfg, 39, BestMatch{});
    setSpi3Sck(cfg, 40, BestMatch{});
    setSpi3Mosi(cfg, 41, BestMatch{});
    setCc1101Cs(cfg, 42, BestMatch{});
    setNrf24Csn(cfg, 47, BestMatch{});
    setI2cSda(cfg, 8, BestMatch{});
    setI2cScl(cfg, 9, BestMatch{});
    setGpsTx(cfg, 17, BestMatch{});
    setGpsRx(cfg, 18, BestMatch{});
    setIrRx(cfg, 1, BestMatch{});
    setIrTx(cfg, 2, BestMatch{});
    setRgbLed(cfg, 48, BestMatch{});
    setBatAdc(cfg, 5, BestMatch{});
    setBtnSel(cfg, 0, BestMatch{});
    return cfg;
}

#endif  // E2E_HAS_PIN_GUARDRAILS_H

// ----------------------------------------------------------------------------
// FakeModule (IModule test double, active when include/module_interface.h exists)
// ----------------------------------------------------------------------------
#if E2E_HAS_MODULE_INTERFACE_H

template <typename S>
inline auto setStatusFields(S& st, bool connected, bool enabled, bool active,
                            const char* err, const char* sum, Tag2)
    -> decltype((void)(st.connected = connected, st.enabled = enabled, st.active = active,
                       st.lastError = err, st.summary = sum)) {
    st.connected = connected;
    st.enabled = enabled;
    st.active = active;
    st.lastError = err ? err : "";
    st.summary = sum ? sum : "";
}

template <typename S>
inline void setStatusFields(S& st, bool connected, bool enabled, bool active,
                            const char*, const char*, Tag0) {
    st.connected = connected;
    st.enabled = enabled;
    st.active = active;
}

class FakeModule final : public IModule {
  public:
    FakeModule(const char* modId, const char* modName, bool shouldInitPass = true,
               bool initiallyEnabled = true)
        : id_(modId),
          name_(modName),
          shouldInitPass_(shouldInitPass),
          enabled_(initiallyEnabled),
          connected_(false),
          initialized_(false),
          updateCount_(0),
          lastError_(shouldInitPass ? "" : "hardware not detected"),
          summary_(shouldInitPass ? "ready" : "offline") {}

    const char* name() const override { return name_; }
    const char* id() const override { return id_; }

    bool init() override {
        initialized_ = true;
        connected_ = shouldInitPass_;
        if (!connected_) {
            lastError_ = "probe failed";
            summary_ = "disconnected";
            return false;
        }
        lastError_ = "";
        summary_ = "ok";
        return true;
    }

    void update() override { ++updateCount_; }

    ModuleStatus status() const override {
        ModuleStatus st{};
        setStatusFields(st, connected_, enabled_, connected_ && enabled_,
                        lastError_.c_str(), summary_.c_str(), BestMatch{});
        return st;
    }

    bool isEnabled() const override { return enabled_; }
    void setEnabled(bool en) override { enabled_ = en; }
    bool isConnected() const override { return connected_; }

    void setSimulatedConnected(bool conn) {
        connected_ = conn;
        if (!conn) {
            lastError_ = "disconnected";
            summary_ = "offline";
        } else {
            lastError_ = "";
            summary_ = "ok";
        }
    }

    uint32_t updateCount() const { return updateCount_; }
    bool wasInitCalled() const { return initialized_; }

  private:
    const char* id_;
    const char* name_;
    bool shouldInitPass_;
    bool enabled_;
    bool connected_;
    bool initialized_;
    uint32_t updateCount_;
    std::string lastError_;
    std::string summary_;
};

#endif  // E2E_HAS_MODULE_INTERFACE_H

// ----------------------------------------------------------------------------
// WebUiLifecycle Adapters (active when include/ui/web_ui_lifecycle.h exists)
// ----------------------------------------------------------------------------
#if E2E_HAS_WEB_UI_LIFECYCLE_H

template <typename E>
inline auto triggerFromDisplayImpl(Tag2) -> decltype(E::FROM_DISPLAY_MENU) {
    return E::FROM_DISPLAY_MENU;
}
inline WebUiTriggerSource triggerFromDisplay() {
    return triggerFromDisplayImpl<WebUiTriggerSource>(BestMatch{});
}

template <typename E>
inline auto triggerFromSerialImpl(Tag2) -> decltype(E::FROM_SERIAL_CLI) {
    return E::FROM_SERIAL_CLI;
}
inline WebUiTriggerSource triggerFromSerial() {
    return triggerFromSerialImpl<WebUiTriggerSource>(BestMatch{});
}

template <typename E>
inline auto triggerFromSystemImpl(Tag2) -> decltype(E::FROM_SYSTEM) {
    return E::FROM_SYSTEM;
}
inline WebUiTriggerSource triggerFromSystem() {
    return triggerFromSystemImpl<WebUiTriggerSource>(BestMatch{});
}

inline bool enableWebUiOk(WebUiLifecycle& lc, WebUiTriggerSource src) {
    auto res = lc.requestEnable(src);
    return isResultOk(res);
}

#endif  // E2E_HAS_WEB_UI_LIFECYCLE_H

// ----------------------------------------------------------------------------
// ConfigManager SFINAE Adapters (active when include/config_manager.h exists)
// ----------------------------------------------------------------------------
#if E2E_HAS_CONFIG_MANAGER_H

template <typename CM>
inline auto callCmLoad(CM& cm, Tag2) -> decltype(static_cast<bool>(cm.load())) {
    return static_cast<bool>(cm.load());
}
template <typename CM>
inline bool callCmLoad(CM& cm, Tag0) {
    cm.load();
    return true;
}

template <typename CM>
inline auto callCmSave(CM& cm, Tag2) -> decltype(static_cast<bool>(cm.save())) {
    return static_cast<bool>(cm.save());
}
template <typename CM>
inline bool callCmSave(CM& cm, Tag0) {
    cm.save();
    return true;
}

template <typename CM>
inline auto callCmReset(CM& cm, Tag3) -> decltype((void)cm.resetToDefaults()) {
    cm.resetToDefaults();
}
template <typename CM>
inline auto callCmReset(CM& cm, Tag2) -> decltype((void)cm.resetDefaults()) {
    cm.resetDefaults();
}
template <typename CM>
inline auto callCmReset(CM& cm, Tag1) -> decltype((void)cm.factoryReset()) {
    cm.factoryReset();
}
template <typename CM>
inline void callCmReset(CM&, Tag0) {}

template <typename CM>
inline auto callCmToJson(const CM& cm, Tag2) -> decltype(std::string(cm.toJson())) {
    return std::string(cm.toJson());
}
template <typename CM>
inline auto callCmToJson(const CM& cm, Tag1) -> decltype(std::string(cm.exportJson())) {
    return std::string(cm.exportJson());
}
template <typename CM>
inline std::string callCmToJson(const CM&, Tag0) {
    return "";
}

template <typename CM>
inline auto callCmFromJson(CM& cm, const std::string& json, Tag2)
    -> decltype(static_cast<bool>(cm.fromJson(json))) {
    return static_cast<bool>(cm.fromJson(json));
}
template <typename CM>
inline auto callCmFromJson(CM& cm, const std::string& json, Tag1)
    -> decltype(static_cast<bool>(cm.importJson(json))) {
    return static_cast<bool>(cm.importJson(json));
}
template <typename CM>
inline bool callCmFromJson(CM&, const std::string&, Tag0) {
    return false;
}

template <typename CM>
inline auto callCmSetModuleEnabled(CM& cm, const char* id, bool en, Tag2)
    -> decltype(static_cast<bool>(cm.setModuleEnabled(id, en))) {
    return static_cast<bool>(cm.setModuleEnabled(id, en));
}
template <typename CM>
inline auto callCmSetModuleEnabled(CM& cm, const char* id, bool en, Tag1)
    -> decltype((cm.setModuleEnabled(std::string(id), en), true)) {
    cm.setModuleEnabled(std::string(id), en);
    return true;
}
template <typename CM>
inline bool callCmSetModuleEnabled(CM&, const char*, bool, Tag0) {
    return false;
}

template <typename CM>
inline auto callCmIsModuleEnabled(const CM& cm, const char* id, Tag2)
    -> decltype(static_cast<bool>(cm.isModuleEnabled(id))) {
    return static_cast<bool>(cm.isModuleEnabled(id));
}
template <typename CM>
inline bool callCmIsModuleEnabled(const CM&, const char*, Tag0) {
    return false;
}

template <typename CM, typename Cfg>
inline auto callCmSetPinConfig(CM& cm, const Cfg& cfg, Tag2)
    -> decltype(isResultOk(cm.setPinConfig(cfg))) {
    return isResultOk(cm.setPinConfig(cfg));
}
template <typename CM, typename Cfg>
inline auto callCmSetPinConfig(CM& cm, const Cfg& cfg, Tag1)
    -> decltype(isResultOk(cm.setPins(cfg))) {
    return isResultOk(cm.setPins(cfg));
}
template <typename CM, typename Cfg>
inline bool callCmSetPinConfig(CM&, const Cfg&, Tag0) {
    return false;
}

template <typename CM>
inline auto callCmGetPinConfig(const CM& cm, Tag2) -> decltype(cm.pinConfig()) {
    return cm.pinConfig();
}
template <typename CM>
inline auto callCmGetPinConfig(const CM& cm, Tag1) -> decltype(cm.getPinConfig()) {
    return cm.getPinConfig();
}

#endif  // E2E_HAS_CONFIG_MANAGER_H

// ----------------------------------------------------------------------------
// ModuleRegistry SFINAE Adapters (active when include/module_registry.h exists)
// ----------------------------------------------------------------------------
#if E2E_HAS_MODULE_REGISTRY_H && E2E_HAS_MODULE_INTERFACE_H

template <typename MR>
inline auto callMrRegister(MR& mr, IModule* mod, Tag2)
    -> decltype(static_cast<bool>(mr.registerModule(mod))) {
    return static_cast<bool>(mr.registerModule(mod));
}
template <typename MR>
inline auto callMrRegister(MR& mr, IModule* mod, Tag1)
    -> decltype((mr.registerModule(mod), true)) {
    mr.registerModule(mod);
    return true;
}

template <typename MR>
inline auto callMrInitAll(MR& mr, Tag2) -> decltype((void)mr.initAll()) {
    mr.initAll();
}

template <typename MR>
inline auto callMrUpdateAll(MR& mr, Tag2) -> decltype((void)mr.updateAll()) {
    mr.updateAll();
}

template <typename MR>
inline auto callMrGetVisible(const MR& mr, Tag2) -> decltype(mr.getVisibleModules()) {
    return mr.getVisibleModules();
}
template <typename MR>
inline auto callMrGetVisible(const MR& mr, Tag1) -> decltype(mr.visibleModules()) {
    return mr.visibleModules();
}

template <typename MR>
inline auto callMrFindById(MR& mr, const char* id, Tag2)
    -> decltype(mr.findModule(id)) {
    return mr.findModule(id);
}
template <typename MR>
inline auto callMrFindById(MR& mr, const char* id, Tag1)
    -> decltype(mr.getModule(id)) {
    return mr.getModule(id);
}

#endif  // E2E_HAS_MODULE_REGISTRY_H && E2E_HAS_MODULE_INTERFACE_H

}  // namespace e2e_bridge
