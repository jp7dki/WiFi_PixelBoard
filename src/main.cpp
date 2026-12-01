// WiFi PixelBoard ファームウェア
// Step 2: 全 LED のテストパターン表示 + レバーで輝度調整 + 電流リミッタ確認
//
// 操作:
//   押しボタン短押し … 次のテストパターン
//   レバー CW  小/大  … 輝度を 少し/大きく 上げる
//   レバー CCW 小/大  … 輝度を 少し/大きく 下げる

#include <Arduino.h>

#include "config.h"
#include "display.h"
#include "input.h"
#include "test_pattern.h"

namespace {

// すべて delay() を使わず millis() で判定する
// (今後 Wi-Fi や Web サーバを追加しても表示処理を止めないため)
constexpr uint32_t LOG_INTERVAL_MS = 2000;

uint8_t  brightnessLevel = config::BRIGHTNESS_DEFAULT_LEVEL;
uint32_t lastFrameMs     = 0;
uint32_t lastLogMs       = 0;

void applyBrightness() {
    display::setBrightness(config::BRIGHTNESS_TABLE[brightnessLevel]);
}

// 段階を delta だけ動かす。範囲外にならないよう端で止める。
void changeBrightness(int8_t delta) {
    int16_t level = static_cast<int16_t>(brightnessLevel) + delta;
    if (level < 0) {
        level = 0;
    }
    if (level >= config::BRIGHTNESS_LEVEL_COUNT) {
        level = config::BRIGHTNESS_LEVEL_COUNT - 1;
    }
    brightnessLevel = static_cast<uint8_t>(level);
    applyBrightness();
    Serial.printf("[ui] brightness level %u/%u (value %u)\n", brightnessLevel + 1,
                  config::BRIGHTNESS_LEVEL_COUNT, display::brightness());
}

void handleInput(input::Event ev) {
    switch (ev) {
        case input::Event::ButtonShort:
            test_pattern::next();
            Serial.printf("[ui] pattern -> %s\n", test_pattern::currentName());
            break;
        case input::Event::LeverCwSmall:
            changeBrightness(+config::BRIGHTNESS_STEP_SMALL);
            break;
        case input::Event::LeverCwLarge:
            changeBrightness(+config::BRIGHTNESS_STEP_LARGE);
            break;
        case input::Event::LeverCcwSmall:
            changeBrightness(-config::BRIGHTNESS_STEP_SMALL);
            break;
        case input::Event::LeverCcwLarge:
            changeBrightness(-config::BRIGHTNESS_STEP_LARGE);
            break;
        default:
            break;
    }
}

}  // namespace

void setup() {
    // USB シリアルは PC 側が開いていなくても先へ進む (待つと単体起動できなくなる)
    Serial.begin(config::SERIAL_BAUD);

    Serial.println();
    Serial.println("=== WiFi PixelBoard: Step 2 (test patterns) ===");
    Serial.printf("LED: %u x %u = %u pcs, LED current budget %lu mA\n",
                  config::MATRIX_WIDTH, config::MATRIX_HEIGHT, config::LED_COUNT,
                  static_cast<unsigned long>(config::LED_CURRENT_BUDGET_MA));

    display::begin();  // 起動時は全消灯 (前回の表示が残っていても消す)
    applyBrightness();
    input::begin();

    Serial.printf("[ui] pattern -> %s\n", test_pattern::currentName());
}

void loop() {
    const uint32_t now = millis();

    const input::Event ev = input::update();
    if (ev != input::Event::None) {
        handleInput(ev);
    }

    // 引き算で比較すると millis() が約49日で一周しても正しく動く
    if (now - lastFrameMs >= config::FRAME_INTERVAL_MS) {
        lastFrameMs = now;
        test_pattern::render(now);
        display::show();
    }

    if (now - lastLogMs >= LOG_INTERVAL_MS) {
        lastLogMs = now;
        Serial.printf("[sys] pattern=%s brightness=%u LED est. %lu mA%s, free heap=%u\n",
                      test_pattern::currentName(), display::brightness(),
                      static_cast<unsigned long>(display::lastEstimatedCurrentMa()),
                      display::isLimiting() ? " (LIMITED)" : "", ESP.getFreeHeap());
    }
}
