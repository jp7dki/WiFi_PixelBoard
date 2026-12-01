#include "display.h"

#include <NeoPixelBus.h>

#include "config.h"

namespace display {

namespace {

// SK6812-EC20 は GRB の順で色を受け取る RGB 3色タイプ。
// RMT チャンネル 0 を使い、ビット波形はハードウェアに生成させる。
using Strip = NeoPixelBus<NeoGrbFeature, NeoEsp32Rmt0Sk6812Method>;
Strip strip(config::LED_COUNT, config::PIN_LED_DATA);

// 描画用バッファ。リミッタ適用前の「本来の色」を保持する。
Rgb frame[config::LED_COUNT];

uint32_t estimatedCurrentMa = 0;

constexpr uint32_t CHANNEL_MAX = 255;

}  // namespace

void begin() {
    strip.Begin();
    clear();
    show();
}

void setPixelByIndex(uint16_t index, Rgb color) {
    if (index >= config::LED_COUNT) {
        return;  // 範囲外は無視 (バッファ破壊を防ぐ)
    }
    frame[index] = color;
}

void clear() {
    for (uint16_t i = 0; i < config::LED_COUNT; i++) {
        frame[i] = {0, 0, 0};
    }
}

void show() {
    // --- 電流見積もり ---
    // LED 電流は各色の値にほぼ比例するので、全ピクセル・全色の値の合計から求める。
    uint32_t channelSum = 0;
    for (uint16_t i = 0; i < config::LED_COUNT; i++) {
        channelSum += frame[i].r + frame[i].g + frame[i].b;
    }
    const uint32_t requestedMa = channelSum * config::LED_MA_PER_CHANNEL / CHANNEL_MAX;

    // --- リミッタ ---
    // 予算を超える場合は全体を同じ比率で暗くする (色味を変えないため)。
    // 比率は 0〜256 の固定小数点で持ち、浮動小数点演算を避ける。
    uint32_t scale = 256;
    if (requestedMa > config::LED_CURRENT_BUDGET_MA) {
        scale = config::LED_CURRENT_BUDGET_MA * 256 / requestedMa;
    }

    for (uint16_t i = 0; i < config::LED_COUNT; i++) {
        const Rgb& c = frame[i];
        strip.SetPixelColor(i, RgbColor(c.r * scale / 256,
                                        c.g * scale / 256,
                                        c.b * scale / 256));
    }
    estimatedCurrentMa = requestedMa * scale / 256;

    strip.Show();
}

uint32_t lastEstimatedCurrentMa() {
    return estimatedCurrentMa;
}

}  // namespace display
