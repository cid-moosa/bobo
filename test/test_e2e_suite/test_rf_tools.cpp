#include <math.h>
#include <string.h>
#include <unity.h>

#include "config_manager.h"
#include "drivers/display_driver.h"
#include "drivers/input_driver.h"
#include "drivers/storage_driver.h"
#include "module_registry.h"
#include "modules/wifi_module.h"
#include "ui/display_menu.h"
#include "ui/mascot_animator.h"
#include "ui/web_ui_lifecycle.h"

static void test_rf_wifi_fspl_distance_and_zones(void) {
    const float d1 = WifiModule::estimateDistanceMeters(-40, -40);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 1.0f, d1);
    TEST_ASSERT_EQUAL_STRING("1-3m", WifiModule::distanceZone(d1));

    const float dClose = WifiModule::estimateDistanceMeters(-20, -40);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.1f, dClose);
    TEST_ASSERT_EQUAL_STRING("<1m", WifiModule::distanceZone(dClose));

    const float dMid = WifiModule::estimateDistanceMeters(-60, -40);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 10.0f, dMid);
    TEST_ASSERT_EQUAL_STRING("10-30m", WifiModule::distanceZone(dMid));

    const float dFar = WifiModule::estimateDistanceMeters(-80, -40);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 100.0f, dFar);
    TEST_ASSERT_EQUAL_STRING(">30m", WifiModule::distanceZone(dFar));

    TEST_ASSERT_FLOAT_WITHIN(0.1f, 999.0f, WifiModule::estimateDistanceMeters(-127, -40));
}

static void test_rf_wifi_auth_and_deauth_helpers(void) {
    TEST_ASSERT_EQUAL_STRING("OPEN", WifiModule::authLabel(0));
    TEST_ASSERT_EQUAL_STRING("HIGH_RISK", WifiModule::securityRating(0));
    TEST_ASSERT_EQUAL_STRING("WEP", WifiModule::authLabel(1));
    TEST_ASSERT_EQUAL_STRING("HIGH_RISK", WifiModule::securityRating(1));
    TEST_ASSERT_EQUAL_STRING("WPA", WifiModule::authLabel(2));
    TEST_ASSERT_EQUAL_STRING("LEGACY", WifiModule::securityRating(2));
    TEST_ASSERT_EQUAL_STRING("WPA2", WifiModule::authLabel(3));
    TEST_ASSERT_EQUAL_STRING("STRONG", WifiModule::securityRating(3));
    TEST_ASSERT_EQUAL_STRING("WPA3", WifiModule::authLabel(6));
    TEST_ASSERT_EQUAL_STRING("STRONG", WifiModule::securityRating(6));

    TEST_ASSERT_FALSE(WifiModule::isDeauthWindowAlert(8));
    TEST_ASSERT_TRUE(WifiModule::isDeauthWindowAlert(9));
}

static void test_rf_snorty_and_wps_animations(void) {
    TEST_ASSERT_EQUAL_UINT32(28U, static_cast<uint32_t>(MascotAnimator::scenarioCount()));

    MascotScenario sc = MascotScenario::IDLE_CHILL;
    TEST_ASSERT_TRUE(MascotAnimator::findScenario("snorty", sc));
    TEST_ASSERT_EQUAL(MascotScenario::SNORTY_SCAN, sc);
    TEST_ASSERT_TRUE(MascotAnimator::findScenario("wps_pbc", sc));
    TEST_ASSERT_EQUAL(MascotScenario::WPS_PAIRING, sc);
    TEST_ASSERT_TRUE(MascotAnimator::findScenario("deauth", sc));
    TEST_ASSERT_EQUAL(MascotScenario::DEAUTH_ALERT, sc);
    TEST_ASSERT_TRUE(MascotAnimator::findScenario("lan", sc));
    TEST_ASSERT_EQUAL(MascotScenario::LAN_SCAN, sc);

    TEST_ASSERT_NOT_NULL(WifiModule::snortyDialogue(0));
    TEST_ASSERT_EQUAL_STRING(WifiModule::snortyDialogue(0), WifiModule::snortyDialogue(6));

    MascotAnimator anim;
    anim.init(0, false);
    TEST_ASSERT_TRUE(anim.triggerFromModule("snorty", true));
    TEST_ASSERT_EQUAL(MascotScenario::SNORTY_SCAN, anim.currentScenario());
    TEST_ASSERT_TRUE(anim.triggerFromModule("wps", true));
    TEST_ASSERT_EQUAL(MascotScenario::WPS_PAIRING, anim.currentScenario());
    TEST_ASSERT_TRUE(anim.triggerFromModule("deauth", true));
    TEST_ASSERT_EQUAL(MascotScenario::DEAUTH_ALERT, anim.currentScenario());
    TEST_ASSERT_TRUE(anim.triggerFromModule("lan", true));
    TEST_ASSERT_EQUAL(MascotScenario::LAN_SCAN, anim.currentScenario());
}

static void test_rf_wifi_spectrum_and_nested_oled_menu(void) {
    StorageDriver storage;
    DisplayDriver display;
    InputDriver input;
    ConfigManager cfg;
    cfg.resetToDefaults();
    ModuleRegistry reg;
    WifiModule wifi(storage);
    reg.registerModule(&wifi);
    reg.initAll();

    WifiApRecord sampleAps[2] = {};
    snprintf(sampleAps[0].ssid, sizeof(sampleAps[0].ssid), "LabAP_1");
    sampleAps[0].rssi = -45;
    sampleAps[0].channel = 1;
    sampleAps[0].authMode = 3;
    snprintf(sampleAps[1].ssid, sizeof(sampleAps[1].ssid), "OpenGuest");
    sampleAps[1].rssi = -65;
    sampleAps[1].channel = 6;
    sampleAps[1].authMode = 0;
    sampleAps[1].wpsFlag = true;
    wifi.seedMockTestData(true, 2, sampleAps);

    WifiChannelStat stats[WifiModule::NUM_CHANNELS] = {};
    wifi.computeChannelStats(stats);
    for (size_t i = 0; i < WifiModule::NUM_CHANNELS; ++i) {
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(i + 1U), stats[i].channel);
    }
    const uint8_t bestCh = wifi.cleanestChannel();
    TEST_ASSERT_TRUE(bestCh == 1U || bestCh == 6U || bestCh == 11U);

    WebUiLifecycle webUi;
    webUi.init(true);
    MascotAnimator mascot;
    mascot.init(0, false);

    UiModuleControl ctrl = makeUiModuleControl(wifi);
    DisplayMenu menu;
    menu.init(display, input, reg, cfg, webUi, mascot, &ctrl, 1);
    menu.setWifiModule(&wifi);

    // Home -> Main Menu
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));
    DisplayScreenSnapshot snap{};
    menu.exportSnapshot(snap);
    TEST_ASSERT_EQUAL_STRING("MAIN_MENU", snap.screen);

    // Move cursor to Wi-Fi Diagnostics (after < Back and WebUI) and select
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::DOWN));
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));
    menu.exportSnapshot(snap);
    TEST_ASSERT_EQUAL_STRING("WIFI_SUITE", snap.screen);
    TEST_ASSERT_EQUAL_STRING("< Back", snap.lines[0]);
    TEST_ASSERT_EQUAL_STRING("Scanners", snap.lines[1]);

    // Open Scanners submenu -> Back always row 0
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));
    menu.exportSnapshot(snap);
    TEST_ASSERT_EQUAL_STRING("WIFI_SUBMENU", snap.screen);
    TEST_ASSERT_EQUAL_STRING("SCANNERS", snap.title);
    TEST_ASSERT_EQUAL_STRING("< Back", snap.lines[0]);

    // Navigate down twice (AP Scan -> AP Audit -> Spectrum) and open Spectrum
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::DOWN));
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::DOWN));
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));
    menu.exportSnapshot(snap);
    TEST_ASSERT_EQUAL_STRING("WIFI_SPECTRUM", snap.screen);
    TEST_ASSERT_EQUAL_STRING("< Back", snap.lines[0]);

    // Click < Back -> back to WIFI_SUBMENU, then navigate down to Snorty Pig
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));
    menu.exportSnapshot(snap);
    TEST_ASSERT_EQUAL_STRING("WIFI_SUBMENU", snap.screen);

    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::DOWN));
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));
    menu.exportSnapshot(snap);
    TEST_ASSERT_EQUAL_STRING("WIFI_SNORTY", snap.screen);
    TEST_ASSERT_EQUAL_STRING("< Back", snap.lines[0]);

    // Click UP to select < Back and exit cleanly
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::UP));
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));
    menu.exportSnapshot(snap);
    TEST_ASSERT_EQUAL_STRING("WIFI_SUITE", snap.screen);
}

static void test_rf_brightness_rgb_config_and_settings_menu(void) {
    InMemoryConfigBackend::resetSharedStore();
    ConfigManager cfg;
    TEST_ASSERT_TRUE(cfg.init());
    TEST_ASSERT_EQUAL_UINT8(SentinelConfig::DEFAULT_DISPLAY_BRIGHTNESS, cfg.displayBrightness());
    TEST_ASSERT_EQUAL_UINT8(SentinelConfig::DEFAULT_RGB_LED_ENABLED ? 1U : 0U,
                            cfg.rgbLedEnabled() ? 1U : 0U);

    TEST_ASSERT_FALSE(cfg.setDisplayBrightness(SentinelConfig::MIN_DISPLAY_BRIGHTNESS - 1U));
    TEST_ASSERT_TRUE(cfg.setDisplayBrightness(128U));
    TEST_ASSERT_TRUE(cfg.setRgbLedEnabled(false));
    TEST_ASSERT_TRUE(cfg.save());

    ConfigManager cfgReloaded;
    TEST_ASSERT_TRUE(cfgReloaded.init());
    TEST_ASSERT_EQUAL_UINT8(128U, cfgReloaded.displayBrightness());
    TEST_ASSERT_FALSE(cfgReloaded.rgbLedEnabled());

    TEST_ASSERT_TRUE(cfg.resetToDefaults());
    DisplayDriver display;
    InputDriver input;
    ModuleRegistry reg;
    WebUiLifecycle webUi;
    webUi.init(true);
    MascotAnimator mascot;
    mascot.init(0, false);

    DisplayMenu menu;
    menu.init(display, input, reg, cfg, webUi, mascot);

    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));  // HOME -> MAIN_MENU (WebUI row)
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::DOWN));    // Settings row (no modules)
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));  // MAIN_MENU -> SETTINGS_MENU
    DisplayScreenSnapshot snap{};
    menu.exportSnapshot(snap);
    TEST_ASSERT_EQUAL_STRING("SETTINGS_MENU", snap.screen);
    TEST_ASSERT_EQUAL_STRING("< Back", snap.lines[0]);

    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::DOWN));    // Brightness row (index 2)
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));  // SETTINGS_BRIGHTNESS
    menu.exportSnapshot(snap);
    TEST_ASSERT_EQUAL_STRING("SETTINGS_BRIGHTNESS", snap.screen);

    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::DOWN));    // 75%
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::DOWN));    // 50% (128)
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));
    TEST_ASSERT_EQUAL_UINT8(128U, cfg.displayBrightness());

    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::BACK));    // Back to SETTINGS_MENU (Brightness)
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::DOWN));    // RGB LED row (index 3)
    TEST_ASSERT_TRUE(menu.injectEvent(NavEvent::SELECT));  // Toggle RGB OFF
    TEST_ASSERT_FALSE(cfg.rgbLedEnabled());
}

void run_rf_tools_tests(void) {
    RUN_TEST(test_rf_wifi_fspl_distance_and_zones);
    RUN_TEST(test_rf_wifi_auth_and_deauth_helpers);
    RUN_TEST(test_rf_snorty_and_wps_animations);
    RUN_TEST(test_rf_wifi_spectrum_and_nested_oled_menu);
    RUN_TEST(test_rf_brightness_rgb_config_and_settings_menu);
}
