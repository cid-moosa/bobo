#include "e2e_contract_bridge.hpp"

using namespace e2e_bridge;

// ============================================================================
// E3: Persistent Settings (ConfigManager) — Tier 1 (6 tests) & Tier 2 (6 tests)
// ============================================================================

static void test_e3_t1_defaults_populated_and_guardrail_valid(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    PinConfig cfg = callCmGetPinConfig(cm, BestMatch{});
    TEST_ASSERT_TRUE_MESSAGE(validateConfigOk(cfg),
                             "ConfigManager default PinConfig failed PinGuardrails");
#endif
}

static void test_e3_t1_save_and_load_roundtrip(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm1;
    callCmReset(cm1, BestMatch{});
    PinConfig cfg = makeSafeDefaultPinConfig();
    setSdCs(cfg, 14, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm1, cfg, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm1, "wifi", false, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSave(cm1, BestMatch{}));

    ConfigManager cm2;
    TEST_ASSERT_TRUE(callCmLoad(cm2, BestMatch{}));
    PinConfig loaded = callCmGetPinConfig(cm2, BestMatch{});
    TEST_ASSERT_EQUAL_INT8(14, getSdCs(loaded, BestMatch{}));
    TEST_ASSERT_FALSE(callCmIsModuleEnabled(cm2, "wifi", BestMatch{}));
#endif
}

static void test_e3_t1_pin_customization_persists(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm1;
    callCmReset(cm1, BestMatch{});
    PinConfig cfg = makeSafeDefaultPinConfig();
    setSdCs(cfg, 21, BestMatch{});
    setIrTx(cfg, 38, BestMatch{});
    setIrRx(cfg, 16, BestMatch{});
    setGpsTx(cfg, 43, BestMatch{});
    setGpsRx(cfg, 44, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm1, cfg, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSave(cm1, BestMatch{}));

    ConfigManager cm2;
    TEST_ASSERT_TRUE(callCmLoad(cm2, BestMatch{}));
    PinConfig reloaded = callCmGetPinConfig(cm2, BestMatch{});
    TEST_ASSERT_TRUE(validateConfigOk(reloaded));
    TEST_ASSERT_EQUAL_INT8(21, getSdCs(reloaded, BestMatch{}));
#endif
}

static void test_e3_t1_module_enable_disable_flags_persist(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
#if E2E_HAS_CONFIG_MANAGER_H
    ConfigManager cm1;
    callCmReset(cm1, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm1, "wifi", false, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm1, "ble", false, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm1, "subghz", true, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm1, "nfc", true, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSave(cm1, BestMatch{}));

    ConfigManager cm2;
    TEST_ASSERT_TRUE(callCmLoad(cm2, BestMatch{}));
    TEST_ASSERT_FALSE(callCmIsModuleEnabled(cm2, "wifi", BestMatch{}));
    TEST_ASSERT_FALSE(callCmIsModuleEnabled(cm2, "ble", BestMatch{}));
    TEST_ASSERT_TRUE(callCmIsModuleEnabled(cm2, "subghz", BestMatch{}));
    TEST_ASSERT_TRUE(callCmIsModuleEnabled(cm2, "nfc", BestMatch{}));
#endif
}

static void test_e3_t1_json_serialize_parse_roundtrip(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm1;
    callCmReset(cm1, BestMatch{});
    PinConfig cfg = makeSafeDefaultPinConfig();
    setSdCs(cfg, 15, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm1, cfg, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm1, "ir", false, BestMatch{}));

    std::string json = callCmToJson(cm1, BestMatch{});
    TEST_ASSERT_GREATER_THAN_UINT32(10, static_cast<uint32_t>(json.size()));

    ConfigManager cm2;
    callCmReset(cm2, BestMatch{});
    TEST_ASSERT_TRUE(callCmFromJson(cm2, json, BestMatch{}));
    TEST_ASSERT_EQUAL_INT8(15, getSdCs(callCmGetPinConfig(cm2, BestMatch{}), BestMatch{}));
    TEST_ASSERT_FALSE(callCmIsModuleEnabled(cm2, "ir", BestMatch{}));
#endif
}

static void test_e3_t1_factory_reset_restores_safe_defaults(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    PinConfig baseline = callCmGetPinConfig(cm, BestMatch{});
    int8_t defaultSdCs = getSdCs(baseline, BestMatch{});

    PinConfig custom = makeSafeDefaultPinConfig();
    setSdCs(custom, 21, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm, custom, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSetModuleEnabled(cm, "wifi", false, BestMatch{}));
    TEST_ASSERT_TRUE(callCmSave(cm, BestMatch{}));

    callCmReset(cm, BestMatch{});
    TEST_ASSERT_TRUE(callCmSave(cm, BestMatch{}));

    ConfigManager cmReloaded;
    TEST_ASSERT_TRUE(callCmLoad(cmReloaded, BestMatch{}));
    TEST_ASSERT_EQUAL_INT8(defaultSdCs, getSdCs(callCmGetPinConfig(cmReloaded, BestMatch{}), BestMatch{}));
    TEST_ASSERT_TRUE(validateConfigOk(callCmGetPinConfig(cmReloaded, BestMatch{})));
#endif
}

static void test_e3_t2_corrupt_json_falls_back_to_safe_defaults(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});

    TEST_ASSERT_FALSE(callCmFromJson(cm, "{bad_json", BestMatch{}));
    TEST_ASSERT_FALSE(callCmFromJson(cm, "", BestMatch{}));
    TEST_ASSERT_FALSE(callCmFromJson(cm, "{\"pins\": \"not_an_object\"}", BestMatch{}));

    PinConfig after = callCmGetPinConfig(cm, BestMatch{});
    TEST_ASSERT_TRUE_MESSAGE(validateConfigOk(after),
                             "After corrupt JSON, ConfigManager must remain on valid defaults");
#endif
}

static void test_e3_t2_empty_or_missing_nvs_falls_back_to_safe_defaults(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    // Loading from fresh/unwritten backing store must keep valid N16R8 defaults
    callCmLoad(cm, BestMatch{});
    TEST_ASSERT_TRUE(validateConfigOk(callCmGetPinConfig(cm, BestMatch{})));
#endif
}

static void test_e3_t2_rejects_restricted_pin_write_preserves_prior_valid(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    PinConfig valid = makeSafeDefaultPinConfig();
    setSdCs(valid, 4, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm, valid, BestMatch{}));

    const int8_t forbidden[] = {26, 28, 32, 35, 36, 37, 33, 34, 19, 20, 45, 46};
    for (int8_t badPin : forbidden) {
        PinConfig bad = valid;
        setSdCs(bad, badPin, BestMatch{});
        TEST_ASSERT_FALSE(callCmSetPinConfig(cm, bad, BestMatch{}));
        TEST_ASSERT_EQUAL_INT8(4, getSdCs(callCmGetPinConfig(cm, BestMatch{}), BestMatch{}));
    }
#endif
}

static void test_e3_t2_rejects_duplicate_pin_write_preserves_prior_valid(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    PinConfig valid = makeSafeDefaultPinConfig();
    setSdCs(valid, 4, BestMatch{});
    TEST_ASSERT_TRUE(callCmSetPinConfig(cm, valid, BestMatch{}));

    // Collide SD_CS with SPI2_MOSI (11)
    PinConfig dup = valid;
    setSdCs(dup, 11, BestMatch{});
    TEST_ASSERT_FALSE(callCmSetPinConfig(cm, dup, BestMatch{}));
    TEST_ASSERT_EQUAL_INT8(4, getSdCs(callCmGetPinConfig(cm, BestMatch{}), BestMatch{}));
#endif
}

static void test_e3_t2_loaded_corrupt_nvs_with_forbidden_pin_sanitized(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_CONFIG_MANAGER_H && E2E_HAS_PIN_GUARDRAILS_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});

    // Inject payload containing dangerous OPI PSRAM / Flash GPIO assignments
    const std::string dangerousJson =
        "{\"pins\":{\"sd_cs\":35,\"sdCs\":35,\"tft_cs\":28,\"tftCs\":28}}";
    callCmFromJson(cm, dangerousJson, BestMatch{});

    PinConfig effective = callCmGetPinConfig(cm, BestMatch{});
    TEST_ASSERT_TRUE_MESSAGE(validateConfigOk(effective),
                             "Forbidden pins from corrupted storage must be rejected or sanitized");
    TEST_ASSERT_NOT_EQUAL(35, getSdCs(effective, BestMatch{}));
#endif
}

static void test_e3_t2_unknown_module_id_or_oversized_payload_handled(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_CONFIG_MANAGER_H, "config_manager.h");
#if E2E_HAS_CONFIG_MANAGER_H
    ConfigManager cm;
    callCmReset(cm, BestMatch{});
    TEST_ASSERT_FALSE(callCmSetModuleEnabled(cm, "nonexistent_module_xyz", true, BestMatch{}));
    TEST_ASSERT_FALSE(callCmIsModuleEnabled(cm, "nonexistent_module_xyz", BestMatch{}));

    std::string oversized(16384, 'A');
    TEST_ASSERT_FALSE(callCmFromJson(cm, oversized, BestMatch{}));
#endif
}

void run_e3_tests(void) {
    RUN_TEST(test_e3_t1_defaults_populated_and_guardrail_valid);
    RUN_TEST(test_e3_t1_save_and_load_roundtrip);
    RUN_TEST(test_e3_t1_pin_customization_persists);
    RUN_TEST(test_e3_t1_module_enable_disable_flags_persist);
    RUN_TEST(test_e3_t1_json_serialize_parse_roundtrip);
    RUN_TEST(test_e3_t1_factory_reset_restores_safe_defaults);
    RUN_TEST(test_e3_t2_corrupt_json_falls_back_to_safe_defaults);
    RUN_TEST(test_e3_t2_empty_or_missing_nvs_falls_back_to_safe_defaults);
    RUN_TEST(test_e3_t2_rejects_restricted_pin_write_preserves_prior_valid);
    RUN_TEST(test_e3_t2_rejects_duplicate_pin_write_preserves_prior_valid);
    RUN_TEST(test_e3_t2_loaded_corrupt_nvs_with_forbidden_pin_sanitized);
    RUN_TEST(test_e3_t2_unknown_module_id_or_oversized_payload_handled);
}
