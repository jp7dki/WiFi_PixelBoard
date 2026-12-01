#include "display.h"

#include <NeoPixelBus.h>

#include "config.h"

namespace display {

namespace {

// SK6812-EC20 は GRB の順で色を受け取る RGB 3色タイプ。
// RMT チャンネル 0 を使い、ビット波形はハードウェアに生成させる。
using Strip = NeoPixelBus<NeoGrbFeature, NeoEsp32Rmt0Sk6812Method>;
Strip strip(config::LED_COUNT, config::PIN_LED_DATA);

// 描画用バッファ (配線順)。輝度・リミッタ適用前の「本来の色」を保持する。
Rgb frame[config::LED_COUNT];

uint8_t  globalBrightness   = 255;
uint32_t estimatedCurrentMa = 0;
bool     limiting           = false;

constexpr uint32_t CHANNEL_MAX = 255;
// 倍率を 0〜256 の固定小数点で扱う (浮動小数点演算を避けるため)
constexpr uint32_t SCALE_ONE = 256;

}  // namespace

uint16_t xyToIndex(uint8_t x, uint8_t y) {
    // 縦ジグザグ: 偶数列 (0,2,4..) は上→下、奇数列は下→上に配線されている
    const uint16_t columnStart = static_cast<uint16_t>(x) * config::MATRIX_HEIGHT;
    if (x % 2 == 0) {
        return columnStart + y;
    }
    return columnStart + (config::MATRIX_HEIGHT - 1 - y);
}

void begin() {
    strip.Begin();
    clear();
    show();
}

void setPixel(int16_t x, int16_t y, Rgb color) {
    // スクロール時に画面外へはみ出す描画が来るので、ここで黙って切り捨てる
    if (x < 0 || y < 0 || x >= config::MATRIX_WIDTH || y >= config::MATRIX_HEIGHT) {
        return;
    }
    frame[xyToIndex(x, y)] = color;
}

void setPixelByIndex(uint16_t index, Rgb color) {
    if (index >= config::LED_COUNT) {
        return;  // 範囲外は無視 (バッファ破壊を防ぐ)
    }
    frame[index] = color;
}

void fill(Rgb color) {
    for (uint16_t i = 0; i < config::LED_COUNT; i++) {
        frame[i] = color;
    }
}

void clear() {
    fill({0, 0, 0});
}

void setBrightness(uint8_t value) {
    globalBrightness = value;
}

uint8_t brightness() {
    return globalBrightness;
}

void show() {
    // --- 1. 輝度を掛けた後の電流を見積もる ---
    // LED 電流は各色の値にほぼ比例するので、全ピクセル・全色の値の合計から求める。
    uint32_t channelSum = 0;
    for (uint16_t i = 0; i < config::LED_COUNT; i++) {
        channelSum += frame[i].r + frame[i].g + frame[i].b;
    }
    const uint32_t brightSum   = channelSum * globalBrightness / CHANNEL_MAX;
    const uint32_t requestedMa = brightSum * config::LED_MA_PER_CHANNEL / CHANNEL_MAX;

    // --- 2. リミッタ ---
    // 予算を超える場合は全体を同じ比率で暗くする (色味を変えないため)。
    uint32_t limitScale = SCALE_ONE;
    limiting = requestedMa > config::LED_CURRENT_BUDGET_MA;
    if (limiting) {
        limitScale = config::LED_CURRENT_BUDGET_MA * SCALE_ONE / requestedMa;
    }

    // 輝度とリミッタを 1 つの倍率にまとめる (0〜256)
    const uint32_t totalScale = globalBrightness * limitScale / CHANNEL_MAX;

    for (uint16_t i = 0; i < config::LED_COUNT; i++) {
        const Rgb& c = frame[i];
        strip.SetPixelColor(i, RgbColor(c.r * totalScale / SCALE_ONE,
                                        c.g * totalScale / SCALE_ONE,
                                        c.b * totalScale / SCALE_ONE));
    }
    estimatedCurrentMa = requestedMa * limitScale / SCALE_ONE;

    strip.Show();
}

uint32_t lastEstimatedCurrentMa() {
    return estimatedCurrentMa;
}

bool isLimiting() {
    return limiting;
}

}  // namespace display
