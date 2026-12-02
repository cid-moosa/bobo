#include "e2e_contract_bridge.hpp"

using namespace e2e_bridge;

// ============================================================================
// E5: Web UI Lifecycle Control Rules — Tier 1 (6 tests) & Tier 2 (6 tests)
// ============================================================================

static void test_e5_t1_boot_with_display_connected_auto_off(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(true);
    TEST_ASSERT_FALSE_MESSAGE(lc.isActive(),
                              "Web UI must boot OFF when a display is connected");
#endif
}

static void test_e5_t1_display_connected_enable_from_display_menu_succeeds(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(true);
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromDisplay()));
    TEST_ASSERT_TRUE(lc.isActive());
#endif
}

static void test_e5_t1_headless_enable_from_serial_cli_succeeds(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(false);
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromSerial()));
    TEST_ASSERT_TRUE(lc.isActive());
#endif
}

static void test_e5_t1_active_client_keeps_webui_on(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(true);
    lc.tick(1000);
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromDisplay()));
    lc.onClientCountChanged(1);
    lc.tick(2000);
    lc.tick(60000);
    lc.tick(300000);
    TEST_ASSERT_TRUE_MESSAGE(lc.isActive(),
                             "Web UI must remain ON while at least 1 client is connected");
#endif
}

static void test_e5_t1_request_disable_turns_off(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(false);
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromSerial()));
    TEST_ASSERT_TRUE(lc.isActive());
    lc.requestDisable();
    TEST_ASSERT_FALSE(lc.isActive());
#endif
}

static void test_e5_t1_multi_client_partial_disconnect_stays_on(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(false);
    lc.tick(1000);
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromSerial()));
    lc.onClientCountChanged(2);
    lc.tick(5000);
    lc.onClientCountChanged(1);
    lc.tick(10000);
    lc.tick(120000);
    TEST_ASSERT_TRUE_MESSAGE(lc.isActive(),
                             "Dropping from 2 clients to 1 client must keep Web UI ON");
#endif
}

static void test_e5_t2_display_connected_rejects_serial_cli_enable(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(true);
    TEST_ASSERT_FALSE_MESSAGE(enableWebUiOk(lc, triggerFromSerial()),
                              "Serial CLI must NOT enable Web UI when display is connected");
    TEST_ASSERT_FALSE(lc.isActive());
#endif
}

static void test_e5_t2_display_connected_rejects_system_auto_enable(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(true);
    TEST_ASSERT_FALSE_MESSAGE(enableWebUiOk(lc, triggerFromSystem()),
                              "System auto-enable must NOT turn ON Web UI when display is connected");
    TEST_ASSERT_FALSE(lc.isActive());
#endif
}

static void test_e5_t2_headless_rejects_display_menu_enable(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(false);
    TEST_ASSERT_FALSE_MESSAGE(enableWebUiOk(lc, triggerFromDisplay()),
                              "DisplayMenu trigger must be rejected when no display is connected");
    TEST_ASSERT_FALSE(lc.isActive());
#endif
}

static void test_e5_t2_zero_clients_drop_auto_off(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(true);
    lc.tick(1000);
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromDisplay()));
    lc.onClientCountChanged(1);
    lc.tick(2000);
    TEST_ASSERT_TRUE(lc.isActive());

    // All clients disconnect -> Web UI must automatically turn OFF
    lc.onClientCountChanged(0);
    lc.tick(3000);
    lc.tick(65000);
    lc.tick(180000);
    TEST_ASSERT_FALSE_MESSAGE(lc.isActive(),
                              "Web UI must auto-OFF when connected client count drops to 0");
#endif
}

static void test_e5_t2_enable_with_zero_clients_never_connecting_auto_off(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(false);
    lc.tick(500);
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromSerial()));
    TEST_ASSERT_TRUE(lc.isActive());

    // No client ever connects (activeClients remains 0)
    lc.onClientCountChanged(0);
    lc.tick(10000);
    lc.tick(65000);
    lc.tick(180000);
    TEST_ASSERT_FALSE_MESSAGE(lc.isActive(),
                              "Web UI with 0 clients after grace window must auto-OFF");
#endif
}

static void test_e5_t2_rapid_1_0_1_0_client_transitions_and_wrap_safety(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_WEB_UI_LIFECYCLE_H, "ui/web_ui_lifecycle.h");
#if E2E_HAS_WEB_UI_LIFECYCLE_H
    WebUiLifecycle lc;
    lc.init(false);
    uint32_t now = 0xFFFFFF00U;
    lc.tick(now);
    TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromSerial()));

    lc.onClientCountChanged(1);
    now += 100U;
    lc.tick(now);
    TEST_ASSERT_TRUE(lc.isActive());

    // Brief 0 -> 1 reconnect across uint32_t millis() wraparound
    lc.onClientCountChanged(0);
    now += 100U;  // wraps past 0xFFFFFFFF to 0x00000040
    lc.tick(now);
    if (!lc.isActive()) {
        TEST_ASSERT_TRUE(enableWebUiOk(lc, triggerFromSerial()));
    }
    lc.onClientCountChanged(1);
    now += 500U;
    lc.tick(now);
    TEST_ASSERT_TRUE(lc.isActive());

    // Final drop to 0 clients -> auto-OFF
    lc.onClientCountChanged(0);
    now += 65000U;
    lc.tick(now);
    now += 120000U;
    lc.tick(now);
    TEST_ASSERT_FALSE(lc.isActive());
#endif
}

void run_e5_tests(void) {
    RUN_TEST(test_e5_t1_boot_with_display_connected_auto_off);
    RUN_TEST(test_e5_t1_display_connected_enable_from_display_menu_succeeds);
    RUN_TEST(test_e5_t1_headless_enable_from_serial_cli_succeeds);
    RUN_TEST(test_e5_t1_active_client_keeps_webui_on);
    RUN_TEST(test_e5_t1_request_disable_turns_off);
    RUN_TEST(test_e5_t1_multi_client_partial_disconnect_stays_on);
    RUN_TEST(test_e5_t2_display_connected_rejects_serial_cli_enable);
    RUN_TEST(test_e5_t2_display_connected_rejects_system_auto_enable);
    RUN_TEST(test_e5_t2_headless_rejects_display_menu_enable);
    RUN_TEST(test_e5_t2_zero_clients_drop_auto_off);
    RUN_TEST(test_e5_t2_enable_with_zero_clients_never_connecting_auto_off);
    RUN_TEST(test_e5_t2_rapid_1_0_1_0_client_transitions_and_wrap_safety);
}
