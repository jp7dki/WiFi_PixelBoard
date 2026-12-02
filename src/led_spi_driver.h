#pragma once
// SK6812 を SPI + DMA で駆動するドライバ。
// LED の信号を SPI のビット列に変換して DMA で一気に送るので、
// 送信中に CPU が介入する必要がなく、Wi-Fi の割り込みでも信号が途切れない。

#include <stddef.h>
#include <stdint.h>

namespace led_spi_driver {

// pin: データ出力ピン, byteCount: 1 コマの色データのバイト数 (LED 数 × 3)
bool begin(uint8_t pin, size_t byteCount);

// 色データ (LED の受信順 = G, R, B の並び) を送信する。
// 送信はバックグラウンドで行われ、すぐに戻る。
// 前回の送信がまだ終わっていなければ今回は送らず false を返す (データ破損を防ぐため)。
bool send(const uint8_t* data);

}  // namespace led_spi_driver
