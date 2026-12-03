#include "e2e_contract_bridge.hpp"

using namespace e2e_bridge;

// ============================================================================
// E2: N16R8 GPIO Guardrails — Tier 1 (6 tests) & Tier 2 (7 tests)
// ============================================================================

static void test_e2_t1_default_pin_config_valid(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    PinConfig cfg = makeSafeDefaultPinConfig();
    TEST_ASSERT_TRUE_MESSAGE(validateConfigOk(cfg),
                             "Default N16R8 PinConfig failed PinGuardrails::validateConfig");
#endif
}

static void test_e2_t1_valid_spi2_and_spi3_pins(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    const int8_t spi2Pins[] = {11, 12, 13, 10, 4, 15};
    for (int8_t gpio : spi2Pins) {
        TEST_ASSERT_TRUE(validatePinOk(gpio, roleSpiBus()));
    }
    const int8_t spi3Pins[] = {39, 40, 41, 42, 47};
    for (int8_t gpio : spi3Pins) {
        TEST_ASSERT_TRUE(validatePinOk(gpio, roleSpiBus()));
    }
    PinConfig cfg = makeSafeDefaultPinConfig();
    TEST_ASSERT_TRUE(validateConfigOk(cfg));
#endif
}

static void test_e2_t1_valid_i2c_uart_rmt_adc_pins(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    TEST_ASSERT_TRUE(validatePinOk(8, roleI2c()));
    TEST_ASSERT_TRUE(validatePinOk(9, roleI2c()));
    TEST_ASSERT_TRUE(validatePinOk(17, roleUart()));
    TEST_ASSERT_TRUE(validatePinOk(18, roleUart()));
    TEST_ASSERT_TRUE(validatePinOk(1, roleRmt()));
    TEST_ASSERT_TRUE(validatePinOk(2, roleRmt()));
    TEST_ASSERT_TRUE(validatePinOk(48, roleRmt()));
    TEST_ASSERT_TRUE(validatePinOk(5, roleAdc()));
#endif
}

static void test_e2_t1_valid_custom_remapping_swaps(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    PinConfig cfg = makeSafeDefaultPinConfig();
    setSdCs(cfg, 14, BestMatch{});
    setCc1101Cs(cfg, 21, BestMatch{});
    setIrTx(cfg, 38, BestMatch{});
    setIrRx(cfg, 16, BestMatch{});
    setGpsTx(cfg, 43, BestMatch{});
    setGpsRx(cfg, 44, BestMatch{});
    TEST_ASSERT_TRUE_MESSAGE(validateConfigOk(cfg),
                             "Valid custom remapping across safe GPIOs was rejected");
#endif
}

static void test_e2_t1_gpio0_allowed_as_input_button(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    TEST_ASSERT_TRUE_MESSAGE(validatePinOk(0, roleInputButton()),
                             "GPIO 0 must be permitted as post-boot input button (BTN_SEL)");
#endif
}

static void test_e2_t1_unassigned_optional_pins_allowed(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    PinConfig cfg = makeSafeDefaultPinConfig();
    setSdCs(cfg, -1, BestMatch{});
    setCc1101Cs(cfg, -1, BestMatch{});
    setNrf24Csn(cfg, -1, BestMatch{});
    setIrTx(cfg, -1, BestMatch{});
    setIrRx(cfg, -1, BestMatch{});
    TEST_ASSERT_TRUE_MESSAGE(validateConfigOk(cfg),
                             "Multiple unassigned (-1) optional pins must not collide");
#endif
}

static void test_e2_t2_rejects_flash_range_26_to_32(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    const PinRole roles[] = {roleOutput(), roleInputButton(), roleSpiBus(), roleI2c()};
    for (int8_t gpio = 26; gpio <= 32; ++gpio) {
        for (PinRole role : roles) {
            TEST_ASSERT_FALSE_MESSAGE(validatePinOk(gpio, role),
                                      "Internal SPI Flash GPIO (26-32) must be rejected");
        }
    }
#endif
}

static void test_e2_t2_rejects_opi_psram_35_to_37(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    const PinRole roles[] = {roleOutput(), roleInputButton(), roleSpiBus(), roleI2c()};
    for (int8_t gpio = 35; gpio <= 37; ++gpio) {
        for (PinRole role : roles) {
            TEST_ASSERT_FALSE_MESSAGE(validatePinOk(gpio, role),
                                      "Octal OPI PSRAM GPIO (35-37) must be rejected");
        }
    }
#endif
}

static void test_e2_t2_rejects_psram_adjacent_33_34(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    TEST_ASSERT_FALSE(validatePinOk(33, roleOutput()));
    TEST_ASSERT_FALSE(validatePinOk(34, roleOutput()));
    TEST_ASSERT_FALSE(validatePinOk(33, roleInputButton()));
    TEST_ASSERT_FALSE(validatePinOk(34, roleInputButton()));

    PinConfig cfg = makeSafeDefaultPinConfig();
    setSdCs(cfg, 33, BestMatch{});
    TEST_ASSERT_FALSE(validateConfigOk(cfg));
    setSdCs(cfg, 34, BestMatch{});
    TEST_ASSERT_FALSE(validateConfigOk(cfg));
#endif
}

static void test_e2_t2_rejects_native_usb_19_20(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    // Native USB OTG CDC is enabled (-DARDUINO_USB_MODE=1)
    TEST_ASSERT_FALSE(validatePinOk(19, roleOutput()));
    TEST_ASSERT_FALSE(validatePinOk(20, roleOutput()));
    TEST_ASSERT_FALSE(validatePinOk(19, roleUart()));
    TEST_ASSERT_FALSE(validatePinOk(20, roleUart()));
    TEST_ASSERT_FALSE(validatePinOk(19, roleInputButton()));
    TEST_ASSERT_FALSE(validatePinOk(20, roleInputButton()));
#endif
}

static void test_e2_t2_exact_gpio_boundaries_and_nonexistent(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    // Safe boundary GPIOs
    TEST_ASSERT_TRUE(validatePinOk(18, roleOutput()));
    TEST_ASSERT_TRUE(validatePinOk(21, roleOutput()));
    TEST_ASSERT_TRUE(validatePinOk(38, roleOutput()));
    TEST_ASSERT_TRUE(validatePinOk(48, roleOutput()));

    // Out-of-range and non-bonded ESP32-S3 GPIOs (22-25)
    const int8_t invalidPins[] = {-2, -1, 19, 20, 22, 23, 24, 25, 26, 32, 33, 34, 35, 37, 49};
    for (int8_t gpio : invalidPins) {
        TEST_ASSERT_FALSE(validatePinOk(gpio, roleOutput()));
    }
#endif
}

static void test_e2_t2_strapping_pins_0_3_45_46_output_rejected(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    // GPIO 0 allowed for input button, rejected for active output/CS/bus
    TEST_ASSERT_FALSE(validatePinOk(0, roleOutput()));
    TEST_ASSERT_FALSE(validatePinOk(0, roleSpiBus()));

    // Strapping pins 3, 45, 46 rejected for active output/bus roles
    const int8_t strapping[] = {3, 45, 46};
    for (int8_t gpio : strapping) {
        TEST_ASSERT_FALSE(validatePinOk(gpio, roleOutput()));
        TEST_ASSERT_FALSE(validatePinOk(gpio, roleSpiBus()));
        TEST_ASSERT_FALSE(validatePinOk(gpio, roleI2c()));
    }
#endif
}

static void test_e2_t2_rejects_duplicate_pin_collisions_across_buses(void) {
    E2E_REQUIRE_HEADER(E2E_HAS_PIN_GUARDRAILS_H, "pin_guardrails.h");
#if E2E_HAS_PIN_GUARDRAILS_H
    // Collision: TFT_CS == SD_CS
    PinConfig c1 = makeSafeDefaultPinConfig();
    setSdCs(c1, 10, BestMatch{});
    TEST_ASSERT_FALSE(validateConfigOk(c1));

    // Collision: CC1101_CS == NRF24_CSN
    PinConfig c2 = makeSafeDefaultPinConfig();
    setNrf24Csn(c2, 42, BestMatch{});
    TEST_ASSERT_FALSE(validateConfigOk(c2));

    // Collision: IR_TX == RGB_LED
    PinConfig c3 = makeSafeDefaultPinConfig();
    setIrTx(c3, 48, BestMatch{});
    TEST_ASSERT_FALSE(validateConfigOk(c3));

    // Collision: I2C_SDA == GPS_TX
    PinConfig c4 = makeSafeDefaultPinConfig();
    setGpsTx(c4, 8, BestMatch{});
    TEST_ASSERT_FALSE(validateConfigOk(c4));
#endif
}

void run_e2_tests(void) {
    RUN_TEST(test_e2_t1_default_pin_config_valid);
    RUN_TEST(test_e2_t1_valid_spi2_and_spi3_pins);
    RUN_TEST(test_e2_t1_valid_i2c_uart_rmt_adc_pins);
    RUN_TEST(test_e2_t1_valid_custom_remapping_swaps);
    RUN_TEST(test_e2_t1_gpio0_allowed_as_input_button);
    RUN_TEST(test_e2_t1_unassigned_optional_pins_allowed);
    RUN_TEST(test_e2_t2_rejects_flash_range_26_to_32);
    RUN_TEST(test_e2_t2_rejects_opi_psram_35_to_37);
    RUN_TEST(test_e2_t2_rejects_psram_adjacent_33_34);
    RUN_TEST(test_e2_t2_rejects_native_usb_19_20);
    RUN_TEST(test_e2_t2_exact_gpio_boundaries_and_nonexistent);
    RUN_TEST(test_e2_t2_strapping_pins_0_3_45_46_output_rejected);
    RUN_TEST(test_e2_t2_rejects_duplicate_pin_collisions_across_buses);
}
