#include <wups.h>
#include <wups/config.h>
#include <wups/config_api.h>
#include <wups/config/WUPSConfigItemBoolean.h>
#include <wups/config/WUPSConfigItemIntegerRange.h>
#include <wups/storage.h>
#include <cstdint>

WUPS_PLUGIN_NAME("WWHD Auto Zombie Hover");
WUPS_PLUGIN_DESCRIPTION("Configurable A+B input helper for The Wind Waker HD.");
WUPS_PLUGIN_VERSION("0.1.0");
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

void enabledChanged(ConfigItemBoolean*, bool value) {
    gEnabled = value;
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

INITIALIZE_PLUGIN() {
    WUPSStorageAPI::GetOrStoreDefault(kEnabledKey, gEnabled, false);
    WUPSStorageAPI::GetOrStoreDefault(kDelayKey, gDelayMs, kDefaultDelayMs);
    if (gDelayMs < kMinDelayMs || gDelayMs > kMaxDelayMs) gDelayMs = kDefaultDelayMs;
    WUPSConfigAPIOptionsV1 options = {};
    options.name = "WWHD Auto Zombie Hover";
    WUPSConfigAPI_Init(options, configOpened, configClosed);
}

/*
 * This initial commit implements the persistent live configuration UI.
 * The WWHD-specific controller hook and A/B press-release cycle are not
 * connected yet; those must be verified against the game's input path
 * before automation is enabled. The future loop will consume gEnabled
 * and gDelayMs.
 */
