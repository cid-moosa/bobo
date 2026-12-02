#include "e2e_contract_bridge.hpp"

using namespace e2e_bridge;

// ============================================================================
// E4: Dynamic Module Registry — Tier 1 (6 tests) & Tier 2 (6 tests)
// ============================================================================

static void test_e4_t1_register_and_init_all_connected_enabled(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule wifi("wifi", "Wi-Fi", true, true);
    FakeModule ble("ble", "BLE", true, true);
    FakeModule ir("ir", "Infrared", true, true);

    TEST_ASSERT_TRUE(callMrRegister(reg, &wifi, BestMatch{}));
    TEST_ASSERT_TRUE(callMrRegister(reg, &ble, BestMatch{}));
    TEST_ASSERT_TRUE(callMrRegister(reg, &ir, BestMatch{}));

    callMrInitAll(reg, BestMatch{});
    auto visible = callMrGetVisible(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(3, static_cast<uint32_t>(visible.size()));
#endif
}

static void test_e4_t1_filters_only_connected_and_enabled(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule mEnConn("m1", "EnabledConnected", true, true);
    FakeModule mEnDisc("m2", "EnabledDisconnected", false, true);
    FakeModule mDisConn("m3", "DisabledConnected", true, false);
    FakeModule mDisDisc("m4", "DisabledDisconnected", false, false);

    callMrRegister(reg, &mEnConn, BestMatch{});
    callMrRegister(reg, &mEnDisc, BestMatch{});
    callMrRegister(reg, &mDisConn, BestMatch{});
    callMrRegister(reg, &mDisDisc, BestMatch{});
    callMrInitAll(reg, BestMatch{});

    // Ensure disabled-but-present module reports connected=true if init ran,
    // or stays excluded regardless of init order
    mDisConn.setSimulatedConnected(true);

    auto visible = callMrGetVisible(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(1, static_cast<uint32_t>(visible.size()));
    TEST_ASSERT_EQUAL_STRING("m1", visible[0]->id());
#endif
}

static void test_e4_t1_update_all_skips_disabled_or_disconnected(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule active("wifi", "Wi-Fi", true, true);
    FakeModule disabled("ble", "BLE", true, false);
    FakeModule disconnected("subghz", "Sub-GHz", false, true);

    callMrRegister(reg, &active, BestMatch{});
    callMrRegister(reg, &disabled, BestMatch{});
    callMrRegister(reg, &disconnected, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    disabled.setSimulatedConnected(true);

    callMrUpdateAll(reg, BestMatch{});
    callMrUpdateAll(reg, BestMatch{});

    TEST_ASSERT_EQUAL_UINT32(2, active.updateCount());
    TEST_ASSERT_EQUAL_UINT32(0, disabled.updateCount());
    TEST_ASSERT_EQUAL_UINT32(0, disconnected.updateCount());
#endif
}

static void test_e4_t1_runtime_toggle_updates_visible_list(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule wifi("wifi", "Wi-Fi", true, true);
    FakeModule gps("gps", "GPS", true, true);

    callMrRegister(reg, &wifi, BestMatch{});
    callMrRegister(reg, &gps, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(2, static_cast<uint32_t>(callMrGetVisible(reg, BestMatch{}).size()));

    gps.setEnabled(false);
    auto afterDisable = callMrGetVisible(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(1, static_cast<uint32_t>(afterDisable.size()));
    TEST_ASSERT_EQUAL_STRING("wifi", afterDisable[0]->id());

    gps.setEnabled(true);
    TEST_ASSERT_EQUAL_UINT32(2, static_cast<uint32_t>(callMrGetVisible(reg, BestMatch{}).size()));
#endif
}

static void test_e4_t1_status_reports_metadata_and_summary(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    FakeModule nfc("nfc", "NFC/RFID", true, true);
    TEST_ASSERT_TRUE(nfc.init());
    TEST_ASSERT_EQUAL_STRING("nfc", nfc.id());
    TEST_ASSERT_EQUAL_STRING("NFC/RFID", nfc.name());
    ModuleStatus st = nfc.status();
    TEST_ASSERT_TRUE(st.connected);
    TEST_ASSERT_TRUE(st.enabled);
    TEST_ASSERT_TRUE(st.active);
#endif
}

static void test_e4_t1_lookup_module_by_id(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule subghz("subghz", "Sub-GHz", true, true);
    callMrRegister(reg, &subghz, BestMatch{});

    IModule* found = callMrFindById(reg, "subghz", BestMatch{});
    TEST_ASSERT_NOT_NULL(found);
    TEST_ASSERT_EQUAL_STRING("subghz", found->id());
    TEST_ASSERT_NULL(callMrFindById(reg, "unknown_mod", BestMatch{}));
#endif
}

static void test_e4_t2_graceful_init_failure_on_missing_hardware(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule broken("pn532", "NFC", false, true);
    FakeModule healthy("wifi", "Wi-Fi", true, true);

    callMrRegister(reg, &broken, BestMatch{});
    callMrRegister(reg, &healthy, BestMatch{});
    callMrInitAll(reg, BestMatch{});

    TEST_ASSERT_FALSE(broken.isConnected());
    TEST_ASSERT_TRUE(healthy.isConnected());
    auto visible = callMrGetVisible(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(1, static_cast<uint32_t>(visible.size()));
    TEST_ASSERT_EQUAL_STRING("wifi", visible[0]->id());
#endif
}

static void test_e4_t2_all_modules_disabled_returns_empty_menu(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule m1("wifi", "Wi-Fi", true, false);
    FakeModule m2("ble", "BLE", true, false);
    callMrRegister(reg, &m1, BestMatch{});
    callMrRegister(reg, &m2, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    callMrUpdateAll(reg, BestMatch{});

    TEST_ASSERT_EQUAL_UINT32(0, static_cast<uint32_t>(callMrGetVisible(reg, BestMatch{}).size()));
    TEST_ASSERT_EQUAL_UINT32(0, m1.updateCount());
    TEST_ASSERT_EQUAL_UINT32(0, m2.updateCount());
#endif
}

static void test_e4_t2_all_modules_disconnected_returns_empty_menu(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule m1("nrf24", "nRF24", false, true);
    FakeModule m2("gps", "GPS", false, true);
    callMrRegister(reg, &m1, BestMatch{});
    callMrRegister(reg, &m2, BestMatch{});
    callMrInitAll(reg, BestMatch{});
    callMrUpdateAll(reg, BestMatch{});

    TEST_ASSERT_EQUAL_UINT32(0, static_cast<uint32_t>(callMrGetVisible(reg, BestMatch{}).size()));
#endif
}

static void test_e4_t2_empty_registry_safe(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    callMrInitAll(reg, BestMatch{});
    callMrUpdateAll(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(0, static_cast<uint32_t>(callMrGetVisible(reg, BestMatch{}).size()));
    TEST_ASSERT_NULL(callMrFindById(reg, "wifi", BestMatch{}));
#endif
}

static void test_e4_t2_duplicate_module_id_rejected_or_deduplicated(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    ModuleRegistry reg;
    FakeModule first("wifi", "Wi-Fi 1", true, true);
    FakeModule dup("wifi", "Wi-Fi 2", true, true);

    TEST_ASSERT_TRUE(callMrRegister(reg, &first, BestMatch{}));
    callMrRegister(reg, &dup, BestMatch{});
    callMrInitAll(reg, BestMatch{});

    auto visible = callMrGetVisible(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(1, static_cast<uint32_t>(visible.size()));
#endif
}

static void test_e4_t2_compile_time_enable_flag_zero_exclusion(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_H, "config.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_INTERFACE_H, "module_interface.h");
    E2E_REQUIRE_HEADER(E2E_HAS_MODULE_REGISTRY_H, "module_registry.h");
#if E2E_HAS_CONFIG_H && E2E_HAS_MODULE_INTERFACE_H && E2E_HAS_MODULE_REGISTRY_H
    // Verify config.h exposes all 9 compile-time ENABLE_MODULE_* switches
#if !defined(ENABLE_MODULE_WIFI) || !defined(ENABLE_MODULE_PORTAL) ||      \
    !defined(ENABLE_MODULE_BLE) || !defined(ENABLE_MODULE_NRF24) ||       \
    !defined(ENABLE_MODULE_SUBGHZ) || !defined(ENABLE_MODULE_IR) ||       \
    !defined(ENABLE_MODULE_NFC) || !defined(ENABLE_MODULE_USBHID) ||      \
    !defined(ENABLE_MODULE_GPS)
    TEST_FAIL_MESSAGE("config.h missing one or more ENABLE_MODULE_* compile-time guards");
#endif

    ModuleRegistry reg;
    FakeModule included("wifi", "Wi-Fi", true, true);
    callMrRegister(reg, &included, BestMatch{});

#define E2E_SIMULATED_ENABLE_MODULE_ZERO 0
#if E2E_SIMULATED_ENABLE_MODULE_ZERO
    FakeModule excluded("excluded", "Excluded", true, true);
    callMrRegister(reg, &excluded, BestMatch{});
#endif
#undef E2E_SIMULATED_ENABLE_MODULE_ZERO

    callMrInitAll(reg, BestMatch{});
    TEST_ASSERT_EQUAL_UINT32(1, static_cast<uint32_t>(callMrGetVisible(reg, BestMatch{}).size()));
#endif
}

void run_e4_tests(void) {
    RUN_TEST(test_e4_t1_register_and_init_all_connected_enabled);
    RUN_TEST(test_e4_t1_filters_only_connected_and_enabled);
    RUN_TEST(test_e4_t1_update_all_skips_disabled_or_disconnected);
    RUN_TEST(test_e4_t1_runtime_toggle_updates_visible_list);
    RUN_TEST(test_e4_t1_status_reports_metadata_and_summary);
    RUN_TEST(test_e4_t1_lookup_module_by_id);
    RUN_TEST(test_e4_t2_graceful_init_failure_on_missing_hardware);
    RUN_TEST(test_e4_t2_all_modules_disabled_returns_empty_menu);
    RUN_TEST(test_e4_t2_all_modules_disconnected_returns_empty_menu);
    RUN_TEST(test_e4_t2_empty_registry_safe);
    RUN_TEST(test_e4_t2_duplicate_module_id_rejected_or_deduplicated);
    RUN_TEST(test_e4_t2_compile_time_enable_flag_zero_exclusion);
}
