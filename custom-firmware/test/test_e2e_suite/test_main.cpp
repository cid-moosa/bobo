#include <unity.h>

void run_e2_tests(void);
void run_e3_tests(void);
void run_e4_tests(void);
void run_e5_tests(void);
void run_tier3_tier4_tests(void);
void run_rf_tools_tests(void);

extern "C" {
void setUp(void) {}
void tearDown(void) {}
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    run_e2_tests();
    run_e3_tests();
    run_e4_tests();
    run_e5_tests();
    run_tier3_tier4_tests();
    run_rf_tools_tests();
    return UNITY_END();
}
