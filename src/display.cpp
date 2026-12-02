#include "display.h"

#include <Arduino.h>
#include <NeoPixelBus.h>
#include <string.h>

#include "config.h"
#include "led_spi_driver.h"

namespace display {

namespace {

// SK6812-EC20 は G, R, B の順で色を受け取る RGB 3色タイプ。
// 送信方式は config::LED_USE_SPI_DMA で選ぶ (RMT 方式は比較・予備用に残している)。
using Strip = NeoPixelBus<NeoGrbFeature, NeoEsp32Rmt0Sk6812Method>;
Strip strip(config::LED_COUNT, config::PIN_LED_DATA);

constexpr uint8_t BYTES_PER_LED = 3;
// 実際に LED へ送る値 (輝度・リミッタ適用後、G, R, B の順)
uint8_t outBytes[config::LED_COUNT * BYTES_PER_LED];
// 前回送った値。同じ内容なら送信を省く
uint8_t sentBytes[config::LED_COUNT * BYTES_PER_LED];
bool     hasSent      = false;
uint32_t lastSendMs   = 0;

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
    if (config::LED_USE_SPI_DMA) {
        led_spi_driver::begin(config::PIN_LED_DATA, sizeof(outBytes));
    } else {
        strip.Begin();
    }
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
        uint8_t* o = &outBytes[i * BYTES_PER_LED];
        o[0] = c.g * totalScale / SCALE_ONE;
        o[1] = c.r * totalScale / SCALE_ONE;
        o[2] = c.b * totalScale / SCALE_ONE;
    }
    estimatedCurrentMa = requestedMa * limitScale / SCALE_ONE;

    // --- 3. 送信 ---
    // 内容が前回と同じなら送らない (時計なら送信は 1 秒に 1〜2 回になる)。
    // ただし万一 LED が受信に失敗していても直るよう、一定間隔で送り直す。
    const uint32_t now = millis();
    if (hasSent && memcmp(outBytes, sentBytes, sizeof(outBytes)) == 0 &&
        now - lastSendMs < config::LED_REFRESH_INTERVAL_MS) {
        return;
    }

    bool sent;
    if (config::LED_USE_SPI_DMA) {
        sent = led_spi_driver::send(outBytes);
    } else {
        for (uint16_t i = 0; i < config::LED_COUNT; i++) {
            const uint8_t* o = &outBytes[i * BYTES_PER_LED];
            strip.SetPixelColor(i, RgbColor(o[1], o[0], o[2]));
        }
        strip.Show();
        sent = true;
    }
    if (sent) {
        memcpy(sentBytes, outBytes, sizeof(outBytes));
        hasSent    = true;
        lastSendMs = now;
    }
}

uint32_t lastEstimatedCurrentMa() {
    return estimatedCurrentMa;
}

bool isLimiting() {
    return limiting;
}

}  // namespace display
