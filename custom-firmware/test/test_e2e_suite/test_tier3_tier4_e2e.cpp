#include "e2e_contract_bridge.hpp"

using namespace e2e_bridge;

// ============================================================================
// Tier 3 (7 Pairwise Cross-Feature) & Tier 4 (5 Real-World E2E Workflows)
// ============================================================================

// --- Tier 3: Pairwise Cross-Feature Tests (7 tests) -------------------------

static void test_t3_guardrails_plus_config_rejection_preserves_store(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
#if E2E_HAS_PIN_GUARDRAILS_H && E2E_HAS_CONFIG_MANAGER_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    PinConfig safe = makeSafeDefaultPinConfig();
    setSdCs(safe, 4, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm, safe, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSave(cm, BestMatch{}));

    // Attempt forbidden PSRAM pin 35 and duplicate SPI2_CS (10 == TFT_CS)
    PinConfig badPsram = safe;
    setSdCs(badPsram, 35, BestMatch{});
    TEST_ASSERT_FALSE(callCmSetPinConfig(cm, badPsram, BestMatch{}));

    PinConfig badDup = safe;
    setSdCs(badDup, 10, BestMatch{});
    TEST_ASSERT_FALSE(callCmSetPinConfig(cm, badDup, BestMatch{}));

    ConfigManager reloaded;
    TEST_ASSERT_TRUE(callCmLoad(reloaded, BestMatch{}));
    TEST_ASSERT_EQUAL_INT8(4, getSdCs(callCmGetPinConfig(reloaded, BestMatch{}), BestMatch{}));
#endif
}

static void test_t3_config_module_flags_drive_registry_visibility(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm, "subghz", false, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm, "wifi", true, BestMatch{}));

    FakeModule wifi("wifi", "Wi-Fi", true, callCmIsModuleEnabled(cm, "wifi", BestMatch{}));
    FakeModule subghz("subghz", "Sub-GHz", true, callCmIsModuleEnabled(cm, "subghz", BestMatch{}));

    ModuleRegistry reg;
    callMrRegister(reg, &wifi, BestMatch{});
    callMrRegister(reg, &subghz, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    subghz.setSimulatedConnected(true);

    auto visible = callMrGetVisible(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(1, static_cast<uint32_t>(visible.size()));
    TEST_ASSERT_EQUAL_STRING("wifi", visible[0]->id());
#endif
}

static void test_t3_display_presence_drives_webui_and_menu_availability(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H && E2E_HAS_WEB_UI_LIFECYCLE_H
    // Display connected: CLI rejected, DisplayMenu allowed
    WebUiLifecycle lcDisp;
    lcDisp.init(true);
    TEST_ASSERT_FALSE(lcDisp.isActive());
    TEST_ASSERT_FALSE(enableWebUiOk(lcDisp, triggerFromSerial()));
    TEST_ASSERT_TRUE(enableWebUiOk(lcDisp, triggerFromDisplay()));
    TEST_ASSERT_TRUE(lcDisp.isActive());

    // Headless: DisplayMenu rejected, Serial CLI allowed
    WebUiLifecycle lcHeadless;
    lcHeadless.init(false);
    TEST_ASSERT_FALSE(enableWebUiOk(lcHeadless, triggerFromDisplay()));
    TEST_ASSERT_TRUE(enableWebUiOk(lcHeadless, triggerFromSerial()));
    TEST_ASSERT_TRUE(lcHeadless.isActive());
#endif
}

static void test_t3_config_reload_after_corrupt_write_keeps_registry_safe(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_PIN_GUARDRAILS_H && E2E_HAS_CONFIG_MANAGER_H && \
    E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    TEST_ASSERT_FALSE(callCmFromJson(cm, "{corrupt_payload", BestMatch{}));
    TEST_ASSERT_TRUE(validateConfigOk(callCmGetPinConfig(cm, BestMatch{})));

    FakeModule wifi("wifi", "Wi-Fi", true, true);
    ModuleRegistry reg;
    callMrRegister(reg, &wifi, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(1, static_cast<uint32_t>(callMrGetVisible(reg, BestMatch{}).size()));
#endif
}

static void test_t3_webui_auto_off_on_client_drop_after_config_save(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_PIN_GUARDRAILS_H && E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(false);
    lc.tick(1000);
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromSerial()));
    lc.onClientCountChanged(1);

    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    PinConfig cfg = makeSafeDefaultPinConfig();
    setSdCs(cfg, 14, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm, cfg, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSave(cm, BestMatch{}));

    lc.onClientCountChanged(0);
    lc.tick(65000);
    lc.tick(180000);
    TEST_ASSERT_FALSE(lc.isActive());

    ConfigManager cmReloaded;
    TEST_ASSERT_TRUE(callCmLoad(cmReloaded, BestMatch{}));
    TEST_ASSERT_EQUAL_INT8(14, getSdCs(callCmGetPinConfig(cmReloaded, BestMatch{}), BestMatch{}));
#endif
}

static void test_t3_partial_hardware_disconnect_plus_pin_remap(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_PIN_GUARDRAILS_H && E2E_HAS_CONFIG_MANAGER_H && \
    E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    PinConfig cfg = makeSafeDefaultPinConfig();
    setIrTx(cfg, 38, BestMatch{});
    setIrRx(cfg, 16, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm, cfg, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm, "nfc", false, BestMatch{}));

    FakeModule wifi("wifi", "Wi-Fi", true, true);
    FakeModule ir("ir", "Infrared", true, true);
    FakeModule nfc("nfc", "NFC", true, callCmIsModuleEnabled(cm, "nfc", BestMatch{}));
    FakeModule cc1101("subghz", "Sub-GHz", false, true);

    ModuleRegistry reg;
    callMrRegister(reg, &wifi, BestMatch{});
    callMrRegister(reg, &ir, BestMatch{});
    callMrRegister(reg, &nfc, BestMatch{});
    callMrRegister(reg, &cc1101, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    nfc.setSimulatedConnected(true);

    auto visible = callMrGetVisible(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(2, static_cast<uint32_t>(visible.size()));
#endif
}

static void test_t3_usb_mode_active_blocks_19_20_while_badusb_enabled(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_PIN_GUARDRAILS_H && E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    FakeModule usbhid("usbhid", "USB BadUSB", true, true);
    ModuleRegistry reg;
    callMrRegister(reg, &usbhid, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    TEST_ASSERT_TRUE(usbhid.isConnected());

    PinConfig cfg = makeSafeDefaultPinConfig();
    setGpsTx(cfg, 19, BestMatch{});
    TEST_ASSERT_FALSE(validateConfigOk(cfg));
    setGpsRx(cfg, 20, BestMatch{});
    TEST_ASSERT_FALSE(validateConfigOk(cfg));
#endif
}

// --- Tier 4: Real-World Application Scenarios (5 tests) ---------------------

static void test_t4_scenario1_headless_deployment_lifecycle(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_PIN_GUARDRAILS_H && E2E_HAS_CONFIG_MANAGER_H && \
    E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H && E2E_HAS_WEB_UI_LIFECYCLE_H
    // 1. Headless boot
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    WebUiLifecycle lc;
    lc.init(false);
    lc.tick(100);
    TEST_ASSERT_FALSE(lc.isActive());

    // 2. Module init with graceful CC1101 disconnect
    FakeModule wifi("wifi", "Wi-Fi", true, true);
    FakeModule ble("ble", "BLE", true, true);
    FakeModule ir("ir", "Infrared", true, true);
    FakeModule subghz("subghz", "Sub-GHz", false, true);
    ModuleRegistry reg;
    callMrRegister(reg, &wifi, BestMatch{});
    callMrRegister(reg, &ble, BestMatch{});
    callMrRegister(reg, &ir, BestMatch{});
    callMrRegister(reg, &subghz, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(3, static_cast<uint32_t>(callMrGetVisible(reg, BestMatch{}).size()));

    // 3. Serial CLI enables Web UI -> client connects -> edits config -> rejects GPIO 36
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromSerial()));
    lc.onClientCountChanged(1);
    lc.tick(500);
    TEST_ASSERT_TRUE(lc.isActive());

    PinConfig custom = makeSafeDefaultPinConfig();
    setSdCs(custom, 14, BestMatch{});
    setIrTx(custom, 2, BestMatch{});
    setIrRx(custom, 1, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm, custom, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm, "ble", false, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSave(cm, BestMatch{}));

    PinConfig bad = custom;
    setSdCs(bad, 36, BestMatch{});
    TEST_ASSERT_FALSE(callCmSetPinConfig(cm, bad, BestMatch{}));

    // 4. Client disconnects -> auto-OFF
    lc.onClientCountChanged(0);
    lc.tick(65000);
    lc.tick(180000);
    TEST_ASSERT_FALSE(lc.isActive());

    // 5. Simulated reboot reloads persisted settings
    ConfigManager rebooted;
    TEST_ASSERT_TRUE(callCmLoad(rebooted, BestMatch{}));
    TEST_ASSERT_EQUAL_INT8(14, getSdCs(callCmGetPinConfig(rebooted, BestMatch{}), BestMatch{}));
    TEST_ASSERT_FALSE(callCmIsModuleEnabled(rebooted, "ble", BestMatch{}));
#endif
}

static void test_t4_scenario2_portable_display_deployment_lifecycle(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H && E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(true);
    lc.tick(100);
    TEST_ASSERT_FALSE(lc.isActive());

    // CLI cannot enable Web UI while display is connected
    TEST_ASSERT_FALSE(enableWebUiOk(lc, triggerFromSerial()));
    TEST_ASSERT_FALSE(lc.isActive());

    // DisplayMenu lists only connected + enabled modules
    FakeModule wifi("wifi", "Wi-Fi", true, true);
    FakeModule nfc("nfc", "NFC", false, true);
    ModuleRegistry reg;
    callMrRegister(reg, &wifi, BestMatch{});
    callMrRegister(reg, &nfc, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(1, static_cast<uint32_t>(callMrGetVisible(reg, BestMatch{}).size()));

    // User enables Web UI from DisplayMenu -> client connects -> drops -> auto-OFF
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromDisplay()));
    lc.onClientCountChanged(1);
    lc.tick(2000);
    TEST_ASSERT_TRUE(lc.isActive());

    lc.onClientCountChanged(0);
    lc.tick(70000);
    lc.tick(190000);
    TEST_ASSERT_FALSE(lc.isActive());
    TEST_ASSERT_FALSE(enableWebUiOk(lc, triggerFromSerial()));
#endif
}

static void test_t4_scenario3_safe_reconfig_under_bus_sharing(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
#if E2E_HAS_PIN_GUARDRAILS_H && E2E_HAS_CONFIG_MANAGER_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});

    PinConfig v1 = makeSafeDefaultPinConfig();
    setSdCs(v1, 14, BestMatch{});
    setCc1101Cs(v1, 42, BestMatch{});
    setNrf24Csn(v1, 47, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm, v1, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSave(cm, BestMatch{}));

    // Attempt unsafe edits across SPI2, SPI3, I2C0, UART1
    const int8_t unsafe[] = {26, 30, 35, 37, 33, 19, 20, 45, 46};
    for (int8_t p : unsafe) {
        PinConfig bad = v1;
        setSdCs(bad, p, BestMatch{});
        TEST_ASSERT_FALSE(callCmSetPinConfig(cm, bad, BestMatch{}));
    }

    // Cross-bus collision (I2C0 SDA=8 reused for SD_CS)
    PinConfig collide = v1;
    setSdCs(collide, 8, BestMatch{});
    TEST_ASSERT_FALSE(callCmSetPinConfig(cm, collide, BestMatch{}));

    // Valid config must remain intact across reload
    ConfigManager reloaded;
    TEST_ASSERT_TRUE(callCmLoad(reloaded, BestMatch{}));
    TEST_ASSERT_EQUAL_INT8(14, getSdCs(callCmGetPinConfig(reloaded, BestMatch{}), BestMatch{}));
#endif
}

static void test_t4_scenario4_graceful_degradation_and_compile_exclusion(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_H, "config.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_CONFIG_H && E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule c1("wifi", "Wi-Fi", true, true);
    FakeModule c2("ble", "BLE", true, true);
    FakeModule c3("ir", "IR", true, true);
    FakeModule d1("gps", "GPS", false, true);
    FakeModule d2("nfc", "NFC", false, true);
    FakeModule d3("subghz", "Sub-GHz", false, true);
    FakeModule dis1("portal", "Portal", true, false);
    FakeModule dis2("nrf24", "nRF24", true, false);

    callMrRegister(reg, &c1, BestMatch{});
    callMrRegister(reg, &c2, BestMatch{});
    callMrRegister(reg, &c3, BestMatch{});
    callMrRegister(reg, &d1, BestMatch{});
    callMrRegister(reg, &d2, BestMatch{});
    callMrRegister(reg, &d3, BestMatch{});
    callMrRegister(reg, &dis1, BestMatch{});
    callMrRegister(reg, &dis2, BestMatch{});
    callMrInitAll(reg, BestMatch{});

    for (int i = 0; i < 100; ++i) {
        callMrUpdateAll(reg, BestMatch{});
    }

    auto visible = callMrGetVisible(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(3, static_cast<uint32_t>(visible.size()));
    TEST_ASSERT_EQUAL_UINT32(100, c1.updateCount());
    TEST_ASSERT_EQUAL_UINT32(0, d1.updateCount());
    TEST_ASSERT_EQUAL_UINT32(0, dis1.updateCount());
#endif
}

static void test_t4_scenario5_rapid_reconnect_and_stability_stress(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_PIN_GUARDRAILS_H && E2E_HAS_CONFIG_MANAGER_H && \
    E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H && E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(true);
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    ModuleRegistry reg;
    FakeModule wifi("wifi", "Wi-Fi", true, true);
    callMrRegister(reg, &wifi, BestMatch{});
    callMrInitAll(reg, BestMatch{});

    uint32_t now = 0xFFFFFC00U;
    for (int cycle = 0; cycle < 50; ++cycle) {
        // CLI always blocked when display connected
        TEST_ASSERT_FALSE(enableWebUiOk(lc, triggerFromSerial()));
        TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromDisplay()));

        lc.onClientCountChanged(3);
        now += 250U;
        lc.tick(now);
        TEST_ASSERT_TRUE(lc.isActive());

        lc.onClientCountChanged(2);
        now += 250U;
        lc.tick(now);
        TEST_ASSERT_TRUE(lc.isActive());

        // Valid and invalid config attempts
        PinConfig bad = makeSafeDefaultPinConfig();
        setSdCs(bad, 35, BestMatch{});
        TEST_ASSERT_FALSE(callCmSetPinConfig(cm, bad, BestMatch{}));
        TEST_ASSERT_TRUE(validateConfigOk(callCmGetPinConfig(cm, BestMatch{})));

        callMrUpdateAll(reg, BestMatch{});

        // Client drop -> auto-OFF
        lc.onClientCountChanged(0);
        now += 70000U;
        lc.tick(now);
        now += 120000U;
        lc.tick(now);
        TEST_ASSERT_FALSE(lc.isActive());
    }
    TEST_ASSERT_EQUAL_UINT32(50, wifi.updateCount());
#endif
}

void run_tier3_tier4_tests(void) {
    // Tier 3 (7)
    RUN_TEST(test_t3_guardrails_plus_config_rejection_preserves_store);
    RUN_TEST(test_t3_config_module_flags_drive_registry_visibility);
    RUN_TEST(test_t3_display_presence_drives_webui_and_menu_availability);
    RUN_TEST(test_t3_config_reload_after_corrupt_write_keeps_registry_safe);
    RUN_TEST(test_t3_webui_auto_off_on_client_drop_after_config_save);
    RUN_TEST(test_t3_partial_hardware_disconnect_plus_pin_remap);
    RUN_TEST(test_t3_usb_mode_active_blocks_19_20_while_badusb_enabled);
    // Tier 4 (5)
    RUN_TEST(test_t4_scenario1_headless_deployment_lifecycle);
    RUN_TEST(test_t4_scenario2_portable_display_deployment_lifecycle);
    RUN_TEST(test_t4_scenario3_safe_reconfig_under_bus_sharing);
    RUN_TEST(test_t4_scenario4_graceful_degradation_and_compile_exclusion);
    RUN_TEST(test_t4_scenario5_rapid_reconnect_and_stability_stress);
}
