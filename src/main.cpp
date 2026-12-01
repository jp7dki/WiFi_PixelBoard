// WiFi PixelBoard ファームウェア
// Step 1: 1個目の LED を 1 秒ごとに 赤→緑→青 と切り替え、シリアルに生存ログを出す。

#include <Arduino.h>

#include "config.h"
#include "display.h"

namespace {

// 色を切り替える間隔とログの間隔。どちらも delay() は使わず millis() で判定する
// (今後 Wi-Fi や Web サーバを追加しても表示処理を止めないため)。
constexpr uint32_t COLOR_INTERVAL_MS = 1000;
constexpr uint32_t LOG_INTERVAL_MS   = 1000;

// テスト用の明るさ。目に優しく、電流も十分小さい値にしておく。
constexpr uint8_t TEST_LEVEL = 64;

constexpr display::Rgb TEST_COLORS[] = {
    {TEST_LEVEL, 0, 0},  // 赤
    {0, TEST_LEVEL, 0},  // 緑
    {0, 0, TEST_LEVEL},  // 青
};
constexpr const char* TEST_COLOR_NAMES[] = {"RED", "GREEN", "BLUE"};
constexpr size_t TEST_COLOR_COUNT = sizeof(TEST_COLORS) / sizeof(TEST_COLORS[0]);

constexpr uint16_t FIRST_LED = 0;  // 左上の 1 個目

size_t   colorIndex     = 0;
uint32_t lastColorMs    = 0;
uint32_t lastLogMs      = 0;

void applyTestColor() {
    display::clear();
    display::setPixelByIndex(FIRST_LED, TEST_COLORS[colorIndex]);
    display::show();
    Serial.printf("[led] LED#%u -> %s\n", FIRST_LED, TEST_COLOR_NAMES[colorIndex]);
}

}  // namespace

void setup() {
    // USB シリアルは PC 側が開いていなくても先へ進む (待つと単体起動できなくなる)
    Serial.begin(config::SERIAL_BAUD);

    Serial.println();
    Serial.println("=== WiFi PixelBoard: Step 1 (single LED test) ===");
    Serial.printf("LED: %u x %u = %u pcs, LED current budget %lu mA\n",
                  config::MATRIX_WIDTH, config::MATRIX_HEIGHT, config::LED_COUNT,
                  static_cast<unsigned long>(config::LED_CURRENT_BUDGET_MA));

    display::begin();  // 起動時は全消灯 (前回の表示が残っていても消す)
    applyTestColor();

    const uint32_t now = millis();
    lastColorMs = now;
    lastLogMs   = now;
}

void loop() {
    const uint32_t now = millis();

    // 引き算で比較すると millis() が約49日で一周しても正しく動く
    if (now - lastColorMs >= COLOR_INTERVAL_MS) {
        lastColorMs += COLOR_INTERVAL_MS;
        colorIndex = (colorIndex + 1) % TEST_COLOR_COUNT;
        applyTestColor();
    }

    if (now - lastLogMs >= LOG_INTERVAL_MS) {
        lastLogMs += LOG_INTERVAL_MS;
        Serial.printf("[sys] alive: uptime=%lus, free heap=%u bytes, LED est. %lu mA\n",
                      static_cast<unsigned long>(now / 1000), ESP.getFreeHeap(),
                      static_cast<unsigned long>(display::lastEstimatedCurrentMa()));
    }
}
