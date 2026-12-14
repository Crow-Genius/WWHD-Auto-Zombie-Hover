#include <wups.h>
#include <wups/config.h>
#include <wups/config_api.h>
#include <wups/config/WUPSConfigItemBoolean.h>
#include <wups/config/WUPSConfigItemIntegerRange.h>
#include <wups/storage.h>
#include <vpad/input.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <coreinit/time.h>
#include <notifications/notifications.h>
#include <cstdint>

WUPS_PLUGIN_NAME("WWHD Auto Zombie Hover");
WUPS_PLUGIN_DESCRIPTION("Repeats A+B while L is held; GamePad and Pro Controller.");
WUPS_PLUGIN_VERSION("0.4.0");
WUPS_PLUGIN_AUTHOR("Crow-Genius");
WUPS_USE_STORAGE("wwhd_auto_zombie_hover");

namespace {
constexpr char kEnabledKey[] = "auto_hover_enabled";
constexpr char kDelayKey[] = "mash_delay_ms";
constexpr int32_t kDefaultDelayMs = 100;
constexpr int32_t kMinDelayMs = 10;
constexpr int32_t kMaxDelayMs = 1000;

bool gEnabled __attribute__((section(".data"))) = false;
bool gNotificationLibraryReady = false;
bool gWatermarkVisible = false;
OSTime gNextWatermarkCheck = 0;
NotificationModuleHandle gWatermarkHandle = 0;

constexpr char kWatermarkText[] = "AUTO ZOMBIE HOVER ACTIVE";
constexpr NMColor kWatermarkTextColor = {255, 0, 0, 255};
constexpr NMColor kWatermarkBackgroundColor = {0, 0, 0, 0};

void showWatermark() {
    if (!gEnabled || !gNotificationLibraryReady || gWatermarkVisible) {
        return;
    }

    bool overlayReady = false;
    if (NotificationModule_IsOverlayReady(&overlayReady) != NOTIFICATION_MODULE_RESULT_SUCCESS || !overlayReady) {
        return;
    }

    const NotificationModuleStatus status =
        NotificationModule_AddDynamicNotificationEx(
            kWatermarkText, &gWatermarkHandle,
            kWatermarkTextColor, kWatermarkBackgroundColor,
            nullptr, nullptr, false);

    if (status == NOTIFICATION_MODULE_RESULT_SUCCESS) {
        gWatermarkVisible = true;
    } else {
        gWatermarkHandle = 0;
    }
}

void maintainWatermark() {
    if (!gEnabled || !gNotificationLibraryReady || gWatermarkVisible) {
        return;
    }
    const OSTime now = OSGetTime();
    if (gNextWatermarkCheck != 0 && now < gNextWatermarkCheck) {
        return;
    }
    gNextWatermarkCheck = now + OSMillisecondsToTicks(500);
    showWatermark();
}

void hideWatermark() {
    if (!gNotificationLibraryReady) {
        return;
    }
    if (gWatermarkVisible) {
        NotificationModule_FinishDynamicNotification(gWatermarkHandle, 0.0f);
        gWatermarkVisible = false;
        gWatermarkHandle = 0;
    }
}
int32_t gDelayMs __attribute__((section(".data"))) = kDefaultDelayMs;
bool gLWasHeld = false;
bool gPulseDown = false;
uint32_t gLastInjectedMask = 0;
OSTime gLastPulseTime = 0;

struct ProAutomationState {
    bool lWasHeld = false;
    bool pulseDown = false;
    uint32_t lastInjectedMask = 0;
    OSTime lastPulseTime = 0;
};
ProAutomationState gProState[4];

void resetProAutomation(ProAutomationState &state) {
    state.lWasHeld = false;
    state.pulseDown = false;
    state.lastInjectedMask = 0;
    state.lastPulseTime = 0;
}

void resetAutomation() {
    gLWasHeld = false;
    gPulseDown = false;
    gLastInjectedMask = 0;
    gLastPulseTime = 0;
}

void enabledChanged(ConfigItemBoolean*, bool value) {
    gEnabled = value;
    if (gEnabled) {
        showWatermark();
    } else {
        hideWatermark();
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
            kDelayKey, "A+B mash delay (ms)", kDefaultDelayMs, gDelayMs,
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

    maintainWatermark();
    if (!gEnabled) {
        resetAutomation();
        return result;
    }

    const uint32_t physicalHold = buffer[0].hold;
    const bool lHeld = (physicalHold & VPAD_BUTTON_L) != 0;

    // L is the momentary activation key: A+B repeats only while held.
    // Releasing L stops immediately and clears any synthetic held state.
    if (!lHeld) {
        if (gPulseDown) {
            buffer[0].release |= gLastInjectedMask & ~physicalHold;
        }
        resetAutomation();
        return result;
    }

    if (!gLWasHeld) {
        gLWasHeld = true;
        gLastPulseTime = 0;
        gPulseDown = false;
        gLastInjectedMask = 0;
    }

    constexpr uint32_t injectedMask = VPAD_BUTTON_A | VPAD_BUTTON_B;
    const OSTime now = OSGetTime();
    const OSTime interval = OSMillisecondsToTicks(
        static_cast<uint32_t>(gDelayMs));

    // Generate a one-sample press followed by a release, with the configured
    // delay between press starts so the game receives separate button edges.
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
        buffer[0].release |= gLastInjectedMask & ~physicalHold;
        gLastInjectedMask = 0;
    }

    return result;
}

WUPS_MUST_REPLACE(VPADRead, WUPS_LOADER_LIBRARY_VPAD, VPADRead);

void processProControllerInput(KPADChan chan, KPADStatus *data, uint32_t count) {
    if (data == nullptr || count == 0 || static_cast<uint32_t>(chan) >= 4) {
        return;
    }

    maintainWatermark();
    ProAutomationState &state = gProState[static_cast<uint32_t>(chan)];

    for (uint32_t i = 0; i < count; ++i) {
        KPADStatus &status = data[i];
        if (status.extensionType != WPAD_EXT_PRO_CONTROLLER) {
            resetProAutomation(state);
            continue;
        }

        if (!gEnabled) {
            resetProAutomation(state);
            continue;
        }

        const uint32_t physicalHold = status.pro.hold;
        const bool lHeld = (physicalHold & WPAD_PRO_TRIGGER_L) != 0;
        if (!lHeld) {
            if (state.pulseDown) {
                status.pro.release |= state.lastInjectedMask & ~physicalHold;
            }
            resetProAutomation(state);
            continue;
        }

        if (!state.lWasHeld) {
            state.lWasHeld = true;
            state.lastPulseTime = 0;
            state.pulseDown = false;
            state.lastInjectedMask = 0;
        }

        constexpr uint32_t injectedMask = WPAD_PRO_BUTTON_A | WPAD_PRO_BUTTON_B;
        const OSTime now = OSGetTime();
        const OSTime interval = OSMillisecondsToTicks(static_cast<uint32_t>(gDelayMs));
        const bool wasPulseDown = state.pulseDown;

        if (state.pulseDown) {
            state.pulseDown = false;
        } else if (state.lastPulseTime == 0 || (now - state.lastPulseTime) >= interval) {
            state.pulseDown = true;
            state.lastPulseTime = now;
        }

        if (state.pulseDown) {
            const uint32_t newlyPressed = injectedMask & ~physicalHold;
            status.pro.hold |= injectedMask;
            status.pro.trigger |= newlyPressed;
            state.lastInjectedMask = injectedMask;
        } else if (wasPulseDown) {
            status.pro.release |= state.lastInjectedMask & ~physicalHold;
            state.lastInjectedMask = 0;
        }
    }
}

DECL_FUNCTION(uint32_t, KPADRead, KPADChan chan, KPADStatus *data,
              uint32_t count) {
    const uint32_t result = real_KPADRead(chan, data, count);
    if (result > 0) {
        processProControllerInput(chan, data, result);
    }
    return result;
}

DECL_FUNCTION(int32_t, KPADReadEx, KPADChan chan, KPADStatus *data,
              uint32_t count, KPADError *error) {
    const int32_t result = real_KPADReadEx(chan, data, count, error);
    if (result > 0) {
        processProControllerInput(chan, data, static_cast<uint32_t>(result));
    }
    return result;
}

WUPS_MUST_REPLACE(KPADRead, WUPS_LOADER_LIBRARY_PADSCORE, KPADRead);
WUPS_MUST_REPLACE(KPADReadEx, WUPS_LOADER_LIBRARY_PADSCORE, KPADReadEx);

INITIALIZE_PLUGIN() {
    WUPSStorageAPI::GetOrStoreDefault(kEnabledKey, gEnabled, false);
    WUPSStorageAPI::GetOrStoreDefault(kDelayKey, gDelayMs, kDefaultDelayMs);

    if (gDelayMs < kMinDelayMs || gDelayMs > kMaxDelayMs) {
        gDelayMs = kDefaultDelayMs;
    }

    WUPSConfigAPIOptionsV1 options = {};
    options.name = "WWHD Auto Zombie Hover";
    WUPSConfigAPI_Init(options, configOpened, configClosed);

    gNotificationLibraryReady =
        NotificationModule_InitLibrary() == NOTIFICATION_MODULE_RESULT_SUCCESS;
    if (gEnabled) {
        showWatermark();
    }
}
