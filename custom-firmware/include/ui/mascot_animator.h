#pragma once

#include <cstddef>
#include <cstdint>

#include "ui/mascot_assets.h"

/**
 * Non-blocking millis()-driven state machine for Senti (64x48 1-bit Cyber-Owl).
 *
 * Complies with animation-esp32 standards:
 *  - Zero delay() calls
 *  - Zero per-frame dynamic allocations (no malloc/new/std::string in hot paths)
 *  - Integer-only frame interval math with uint32_t millis() rollover safety
 *  - Pure C++17 host testable under -DUNIT_TEST and ESP32 Arduino
 */
class MascotAnimator {
  public:
    MascotAnimator() = default;

    void init(uint32_t nowMs = 0, bool playBootSplash = true);
    bool update(uint32_t nowMs);

    void setScenario(MascotScenario sc);
    void setScenario(MascotScenario sc, bool oneShot);
    void playTransitionThenLoop(MascotScenario transientSc, MascotScenario loopSc);
    void setMenuPreview(bool active, MascotScenario loopSc = MascotScenario::IDLE_CHILL);
    bool isMenuPreview() const;

    bool triggerFromModule(const char* modId, bool active);
    void setSystemState(bool sleeping, bool webUiActive);
    void setSleeping(bool sleeping);
    void setWebUiActive(bool webUiActive);

    MascotScenario currentScenario() const;
    MascotScenario nextScenario() const;
    const uint8_t* currentFrameBitmap() const;
    uint8_t currentFrameIndex() const;
    uint16_t width() const;
    uint16_t height() const;
    const char* statusLine() const;

    bool isOneShot() const;
    bool isSleeping() const;
    bool isLowBattery() const;
    bool isWebUiActive() const;
    bool hasActiveModule() const;

    bool isDirty() const;
    void clearDirty();

    static constexpr size_t scenarioCount() { return MASCOT_SCENARIO_COUNT; }
    const MascotScenarioMeta& scenarioMeta() const;
    static const MascotScenarioMeta& scenarioMeta(MascotScenario sc);
    static const MascotScenarioMeta& scenarioMeta(size_t index);
    static const MascotScenarioMeta* findScenario(const char* name);
    static bool findScenario(const char* name, MascotScenario& outScenario);

  private:
    MascotScenario resolveFallbackScenario() const;
    void transitionTo(MascotScenario sc, bool oneShot, bool forceReset);

    MascotScenario _current = MascotScenario::BOOT_SPLASH;
    MascotScenario _activeModule = MascotScenario::IDLE_CHILL;
    MascotScenario _manualScenario = MascotScenario::IDLE_CHILL;
    MascotScenario _menuPreviewScenario = MascotScenario::IDLE_CHILL;

    uint32_t _lastFrameMs = 0;
    uint32_t _lastNowMs = 0;
    uint8_t _frameIndex = 0;

    bool _initialized = false;
    bool _oneShot = true;
    bool _sleeping = false;
    bool _webUiActive = false;
    bool _hasActiveModule = false;
    bool _hasManualScenario = false;
    bool _menuPreviewActive = false;
    bool _dirty = true;
};
