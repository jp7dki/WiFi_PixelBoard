#include "drawing.h"

#include <Arduino.h>
#include <Preferences.h>
#include <string.h>

#include "display.h"

namespace drawing {

namespace {

constexpr const char* NVS_NAMESPACE = "pixelboard";
constexpr const char* KEY_CANVAS    = "canvas";
constexpr bool        READ_WRITE    = false;  // Preferences::begin の第2引数 (readOnly)

uint8_t  canvas[BYTES];
bool     saveDue   = false;
uint32_t saveAtMs  = 0;

}  // namespace

void begin() {
    memset(canvas, 0, sizeof(canvas));
    Preferences prefs;
    prefs.begin(NVS_NAMESPACE, READ_WRITE);
    // サイズが違う (画面サイズを変えた等) ときは読まずに空の絵から始める
    if (prefs.getBytesLength(KEY_CANVAS) == sizeof(canvas)) {
        prefs.getBytes(KEY_CANVAS, canvas, sizeof(canvas));
    }
    prefs.end();
}

void set(const uint8_t* rgb, uint32_t nowMs) {
    memcpy(canvas, rgb, sizeof(canvas));
    // 描いている最中は次々に届くので、最後の変更から少し待ってまとめて保存する
    // (フラッシュの書き込み回数を減らして寿命を守るため)
    saveDue  = true;
    saveAtMs = nowMs + config::SETTINGS_SAVE_DELAY_MS;
}

const uint8_t* pixels() {
    return canvas;
}

void flush() {
    if (saveDue) {
        saveDue = false;
        Preferences prefs;
        prefs.begin(NVS_NAMESPACE, READ_WRITE);
        prefs.putBytes(KEY_CANVAS, canvas, sizeof(canvas));
        prefs.end();
        Serial.println("[draw] saved");
    }
}

void update(uint32_t nowMs) {
    if (saveDue && static_cast<int32_t>(nowMs - saveAtMs) >= 0) {
        flush();
    }
}

void render() {
    for (uint8_t y = 0; y < config::MATRIX_HEIGHT; y++) {
        for (uint8_t x = 0; x < config::MATRIX_WIDTH; x++) {
            const uint8_t* p = &canvas[(y * config::MATRIX_WIDTH + x) * 3];
            display::setPixel(x, y, {p[0], p[1], p[2]});
        }
    }
}

}  // namespace drawing
