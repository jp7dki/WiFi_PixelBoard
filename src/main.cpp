// WiFi PixelBoard ファームウェア
// Step 3: 文字列表示 (固定 / スクロール) + テストパターン + レバーで輝度調整
//
// 操作:
//   押しボタン短押し … 次のモード
//       固定文字列 → スクロール文字列 → テストパターン 1〜7 → 固定文字列 …
//   レバー CW  小/大  … 輝度を 少し/大きく 上げる
//   レバー CCW 小/大  … 輝度を 少し/大きく 下げる

#include <Arduino.h>

#include "config.h"
#include "display.h"
#include "input.h"
#include "scroller.h"
#include "test_pattern.h"

namespace {

// すべて delay() を使わず millis() で判定する
// (今後 Wi-Fi や Web サーバを追加しても表示処理を止めないため)
constexpr uint32_t LOG_INTERVAL_MS = 2000;

// 画面 (27 列) に収まる短い文字列 → 中央に固定表示される
constexpr const char* STATIC_TEXT = "Hello";
// 収まらない長い文字列 → スクロールする。全 ASCII 文字の字形確認も兼ねる。
constexpr const char* SCROLL_TEXT =
    "Hello, World!  0123456789  ABCDEFGHIJKLMNOPQRSTUVWXYZ  "
    "abcdefghijklmnopqrstuvwxyz  !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";

enum class Mode : uint8_t {
    StaticText,
    ScrollText,
    TestPattern,
};

Mode     mode            = Mode::StaticText;
uint8_t  brightnessLevel = config::BRIGHTNESS_DEFAULT_LEVEL;
uint32_t lastFrameMs     = 0;
uint32_t lastLogMs       = 0;

const char* modeName() {
    switch (mode) {
        case Mode::StaticText: return "STATIC_TEXT";
        case Mode::ScrollText: return "SCROLL_TEXT";
        default:               return test_pattern::currentName();
    }
}

// モードに入るときの準備 (文字列の設定・スクロール位置の初期化)
void enterMode(Mode m, uint32_t now) {
    mode = m;
    switch (mode) {
        case Mode::StaticText:
            scroller::setText(STATIC_TEXT, now);
            break;
        case Mode::ScrollText:
            scroller::setText(SCROLL_TEXT, now);
            break;
        case Mode::TestPattern:
            test_pattern::reset();
            break;
    }
    Serial.printf("[ui] mode -> %s\n", modeName());
}

void nextMode(uint32_t now) {
    switch (mode) {
        case Mode::StaticText:
            enterMode(Mode::ScrollText, now);
            break;
        case Mode::ScrollText:
            enterMode(Mode::TestPattern, now);
            break;
        case Mode::TestPattern:
            // テストパターンを全部見終わったら文字表示に戻る
            if (test_pattern::next()) {
                enterMode(Mode::StaticText, now);
            } else {
                Serial.printf("[ui] mode -> %s\n", modeName());
            }
            break;
    }
}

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

void handleInput(input::Event ev, uint32_t now) {
    switch (ev) {
        case input::Event::ButtonShort:
            nextMode(now);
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

void renderFrame(uint32_t now) {
    if (mode == Mode::TestPattern) {
        test_pattern::render(now);
    } else {
        scroller::render(now);
    }
    display::show();
}

}  // namespace

void setup() {
    // USB シリアルは PC 側が開いていなくても先へ進む (待つと単体起動できなくなる)
    Serial.begin(config::SERIAL_BAUD);

    Serial.println();
    Serial.println("=== WiFi PixelBoard: Step 3 (text / scroll) ===");
    Serial.printf("LED: %u x %u = %u pcs, LED current budget %lu mA\n",
                  config::MATRIX_WIDTH, config::MATRIX_HEIGHT, config::LED_COUNT,
                  static_cast<unsigned long>(config::LED_CURRENT_BUDGET_MA));

    display::begin();  // 起動時は全消灯 (前回の表示が残っていても消す)
    applyBrightness();
    input::begin();
    enterMode(Mode::StaticText, millis());
}

void loop() {
    const uint32_t now = millis();

    const input::Event ev = input::update();
    if (ev != input::Event::None) {
        handleInput(ev, now);
    }

    // 引き算で比較すると millis() が約49日で一周しても正しく動く
    if (now - lastFrameMs >= config::FRAME_INTERVAL_MS) {
        lastFrameMs = now;
        renderFrame(now);
    }

    if (now - lastLogMs >= LOG_INTERVAL_MS) {
        lastLogMs = now;
        Serial.printf("[sys] mode=%s brightness=%u LED est. %lu mA%s, free heap=%u\n",
                      modeName(), display::brightness(),
                      static_cast<unsigned long>(display::lastEstimatedCurrentMa()),
                      display::isLimiting() ? " (LIMITED)" : "", ESP.getFreeHeap());
    }
}
