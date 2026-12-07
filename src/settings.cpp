#include "settings.h"

#include <Preferences.h>
#include <string.h>

namespace settings {

namespace {

// NVS の名前空間とキー (NVS のキーは 15 文字まで)
constexpr const char* NVS_NAMESPACE = "pixelboard";
constexpr const char* KEY_MESSAGE   = "message";
constexpr const char* KEY_COLOR     = "color";     // 0xRRGGBB
constexpr const char* KEY_BRIGHT    = "bright";
constexpr const char* KEY_SCROLL    = "scrollMs";
constexpr const char* KEY_HOME      = "homeMode";
constexpr const char* KEY_CLOCK_SEC = "clockSec";
constexpr const char* KEY_SSID      = "ssid";
constexpr const char* KEY_SNAKE_HI  = "snakeHi";
constexpr const char* KEY_PASSWORD  = "pass";

constexpr bool READ_WRITE = false;  // Preferences::begin の第2引数 (readOnly)

uint32_t packColor(display::Rgb c) {
    return (static_cast<uint32_t>(c.r) << 16) | (static_cast<uint32_t>(c.g) << 8) | c.b;
}

display::Rgb unpackColor(uint32_t v) {
    return {static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8),
            static_cast<uint8_t>(v)};
}

void copyString(char* dst, size_t dstSize, const char* src) {
    strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

}  // namespace

namespace {
// HomeMode の並び順と一致させること
const char* const HOME_MODE_KEYS[] = {"clock", "message", "life", "fireworks", "drawing", "snow"};
static_assert(sizeof(HOME_MODE_KEYS) / sizeof(HOME_MODE_KEYS[0]) ==
                  static_cast<size_t>(HomeMode::Count),
              "HOME_MODE_KEYS と HomeMode の数が合わない");
}  // namespace

const char* homeModeKey(HomeMode m) {
    const uint8_t i = static_cast<uint8_t>(m);
    return i < static_cast<uint8_t>(HomeMode::Count) ? HOME_MODE_KEYS[i] : HOME_MODE_KEYS[0];
}

bool parseHomeMode(const char* key, HomeMode& out) {
    for (uint8_t i = 0; i < static_cast<uint8_t>(HomeMode::Count); i++) {
        if (strcmp(key, HOME_MODE_KEYS[i]) == 0) {
            out = static_cast<HomeMode>(i);
            return true;
        }
    }
    return false;
}

void load(Values& v) {
    Preferences prefs;
    // 初回起動時は名前空間が無く読み取り専用で開けないので、書き込み可で開く
    prefs.begin(NVS_NAMESPACE, READ_WRITE);

    const display::Rgb defaultColor = {config::TEXT_COLOR_DEFAULT_R,
                                       config::TEXT_COLOR_DEFAULT_G,
                                       config::TEXT_COLOR_DEFAULT_B};

    copyString(v.message, sizeof(v.message),
               prefs.getString(KEY_MESSAGE, config::DEFAULT_MESSAGE).c_str());
    v.color           = unpackColor(prefs.getUInt(KEY_COLOR, packColor(defaultColor)));
    v.brightnessLevel = prefs.getUChar(KEY_BRIGHT, config::BRIGHTNESS_DEFAULT_LEVEL);
    v.scrollStepMs    = prefs.getUShort(KEY_SCROLL, config::SCROLL_STEP_MS_DEFAULT);
    v.homeMode        = static_cast<HomeMode>(
        prefs.getUChar(KEY_HOME, static_cast<uint8_t>(HomeMode::Clock)));
    v.clockShowSeconds = prefs.getBool(KEY_CLOCK_SEC, true);
    copyString(v.ssid, sizeof(v.ssid), prefs.getString(KEY_SSID, "").c_str());
    copyString(v.password, sizeof(v.password), prefs.getString(KEY_PASSWORD, "").c_str());

    prefs.end();
    sanitize(v);
}

void saveDisplay(const Values& v) {
    Preferences prefs;
    prefs.begin(NVS_NAMESPACE, READ_WRITE);
    // NVS は同じ値なら書き込まないので、毎回全項目を渡してもフラッシュは傷まない
    prefs.putString(KEY_MESSAGE, v.message);
    prefs.putUInt(KEY_COLOR, packColor(v.color));
    prefs.putUChar(KEY_BRIGHT, v.brightnessLevel);
    prefs.putUShort(KEY_SCROLL, v.scrollStepMs);
    prefs.putUChar(KEY_HOME, static_cast<uint8_t>(v.homeMode));
    prefs.putBool(KEY_CLOCK_SEC, v.clockShowSeconds);
    prefs.end();
}

void saveWifi(const char* ssid, const char* password) {
    Preferences prefs;
    prefs.begin(NVS_NAMESPACE, READ_WRITE);
    prefs.putString(KEY_SSID, ssid);
    prefs.putString(KEY_PASSWORD, password);
    prefs.end();
}

void clearWifi() {
    Preferences prefs;
    prefs.begin(NVS_NAMESPACE, READ_WRITE);
    prefs.remove(KEY_SSID);
    prefs.remove(KEY_PASSWORD);
    prefs.end();
}

uint16_t loadSnakeHighScore() {
    Preferences prefs;
    prefs.begin(NVS_NAMESPACE, READ_WRITE);
    const uint16_t v = prefs.getUShort(KEY_SNAKE_HI, 0);
    prefs.end();
    return v;
}

void saveSnakeHighScore(uint16_t score) {
    Preferences prefs;
    prefs.begin(NVS_NAMESPACE, READ_WRITE);
    prefs.putUShort(KEY_SNAKE_HI, score);
    prefs.end();
}

void sanitize(Values& v) {
    if (v.brightnessLevel >= config::BRIGHTNESS_LEVEL_COUNT) {
        v.brightnessLevel = config::BRIGHTNESS_LEVEL_COUNT - 1;
    }
    if (v.scrollStepMs < config::SCROLL_STEP_MS_MIN) {
        v.scrollStepMs = config::SCROLL_STEP_MS_MIN;
    }
    if (v.scrollStepMs > config::SCROLL_STEP_MS_MAX) {
        v.scrollStepMs = config::SCROLL_STEP_MS_MAX;
    }
    if (static_cast<uint8_t>(v.homeMode) >= static_cast<uint8_t>(HomeMode::Count)) {
        v.homeMode = HomeMode::Clock;
    }
}

}  // namespace settings
