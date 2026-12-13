#include <wups.h>
#include <wups/config.h>
#include <wups/config_api.h>
#include <wups/config/WUPSConfigItemBoolean.h>
#include <wups/config/WUPSConfigItemIntegerRange.h>
#include <wups/storage.h>
#include <vpad/input.h>
#include <coreinit/time.h>
#include <cstdint>

WUPS_PLUGIN_NAME("WWHD Auto Zombie Hover");
WUPS_PLUGIN_DESCRIPTION("Automates the A+B start and B-only hover inputs.");
WUPS_PLUGIN_VERSION("0.2.0");
WUPS_PLUGIN_AUTHOR("Crow-Genius");
WUPS_USE_STORAGE("wwhd_auto_zombie_hover");

namespace {
constexpr char kEnabledKey[] = "auto_hover_enabled";
constexpr char kDelayKey[] = "mash_delay_ms";
constexpr int32_t kDefaultDelayMs = 100;
constexpr int32_t kMinDelayMs = 10;
constexpr int32_t kMaxDelayMs = 1000;

bool gEnabled __attribute__((section(".data"))) = false;
int32_t gDelayMs __attribute__((section(".data"))) = kDefaultDelayMs;

enum class HoverPhase : uint8_t {
    Idle,
    StartAB,
    HoverB
};

HoverPhase gPhase = HoverPhase::Idle;
bool gPulseDown = false;
uint32_t gLastInjectedMask = 0;
OSTime gLastPulseTime = 0;

void resetAutomation() {
    gPhase = HoverPhase::Idle;
    gPulseDown = false;
    gLastInjectedMask = 0;
    gLastPulseTime = 0;
}

void enabledChanged(ConfigItemBoolean*, bool value) {
    gEnabled = value;
    if (!gEnabled) {
        resetAutomation();
    }
    WUPSStorageAPI::Store(kEnabledKey, gEnabled);
}

void delayChanged(ConfigItemIntegerRange*, int32_t value) {
    if (value < kMinDelayMs) value = kMinDelayMs;
    if (value > kMaxDelayMs) value = kMaxDelayMs;
    gDelayMs = value;
    WUPSStorageAPI::Store(kDelayKey, gDelayMs);
}

WUPSConfigAPICallbackStatus configOpened(WUPSConfigCategoryHandle handle) {
    try {
        WUPSConfigCategory root(handle);
        root.add(WUPSConfigItemBoolean::Create(
            kEnabledKey, "Enable Auto Zombie Hover", false, gEnabled, &enabledChanged));
        root.add(WUPSConfigItemIntegerRange::Create(
            kDelayKey, "A+B / B mash delay (ms)", kDefaultDelayMs, gDelayMs,
            kMinDelayMs, kMaxDelayMs, &delayChanged));
    } catch (...) {
        return WUPSCONFIG_API_CALLBACK_RESULT_ERROR;
    }
    return WUPSCONFIG_API_CALLBACK_RESULT_SUCCESS;
}

void configClosed() {
    WUPSStorageAPI::SaveStorage();
}
}

DECL_FUNCTION(int32_t, VPADRead, int32_t chan, VPADStatus *buffer,
              uint32_t buffer_size, int32_t *error) {
    const int32_t result = real_VPADRead(chan, buffer, buffer_size, error);

    if (result <= 0 || buffer == nullptr || buffer_size == 0 || chan != 0) {
        return result;
    }

    if (!gEnabled) {
        resetAutomation();
        return result;
    }

    // The player starts the helper by holding L. Releasing L switches
    // automatically from the A+B startup phase to repeated B-only presses.
    const uint32_t physicalHold = buffer[0].hold;
    const bool lHeld = (physicalHold & VPAD_BUTTON_L) != 0;

    if (gPhase == HoverPhase::Idle && lHeld) {
        gPhase = HoverPhase::StartAB;
        gLastPulseTime = 0;
        gPulseDown = false;
        gLastInjectedMask = 0;
    } else if (gPhase == HoverPhase::StartAB && !lHeld) {
        gPhase = HoverPhase::HoverB;
        gLastPulseTime = 0;
        gPulseDown = false;
        gLastInjectedMask = 0;
    }

    if (gPhase == HoverPhase::Idle) {
        return result;
    }

    const uint32_t injectedMask =
        (gPhase == HoverPhase::StartAB)
            ? (VPAD_BUTTON_A | VPAD_BUTTON_B)
            : VPAD_BUTTON_B;

    const OSTime now = OSGetTime();
    const OSTime interval = OSMillisecondsToTicks(
        static_cast<uint32_t>(gDelayMs));

    // Keep each synthetic press to one VPAD sample, then release it.
    // This creates distinct press edges rather than a permanently held button.
    const bool wasPulseDown = gPulseDown;
    if (gPulseDown) {
        gPulseDown = false;
    } else if (gLastPulseTime == 0 || (now - gLastPulseTime) >= interval) {
        gPulseDown = true;
        gLastPulseTime = now;
    }

    if (gPulseDown) {
        const uint32_t newlyPressed = injectedMask & ~physicalHold;
        buffer[0].hold |= injectedMask;
        buffer[0].trigger |= newlyPressed;
        gLastInjectedMask = injectedMask;
    } else if (wasPulseDown) {
        const uint32_t released = gLastInjectedMask & ~physicalHold;
        buffer[0].release |= released;
        gLastInjectedMask = 0;
    }

    return result;
}

WUPS_MUST_REPLACE(VPADRead, WUPS_LOADER_LIBRARY_VPAD, VPADRead);

INITIALIZE_PLUGIN() {
    WUPSStorageAPI::GetOrStoreDefault(kEnabledKey, gEnabled, false);
    WUPSStorageAPI::GetOrStoreDefault(kDelayKey, gDelayMs, kDefaultDelayMs);

    if (gDelayMs < kMinDelayMs || gDelayMs > kMaxDelayMs) {
        gDelayMs = kDefaultDelayMs;
    }

    WUPSConfigAPIOptionsV1 options = {};
    options.name = "WWHD Auto Zombie Hover";
    WUPSConfigAPI_Init(options, configOpened, configClosed);
}
