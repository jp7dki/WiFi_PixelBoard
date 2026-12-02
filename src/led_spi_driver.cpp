#include "led_spi_driver.h"

#include <Arduino.h>
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <soc/spi_struct.h>
#include <string.h>

#include "config.h"

namespace led_spi_driver {

namespace {

constexpr uint8_t  SPI_BITS_PER_LED_BIT  = 4;
constexpr uint8_t  BITS_PER_BYTE         = 8;
constexpr uint32_t USEC_PER_SEC          = 1000000;
// Low (リセット) のバイト数 = 時間 × 速度 ÷ 8 (切り上げ)
constexpr size_t   RESET_ZERO_BYTES =
    (static_cast<uint64_t>(config::LED_RESET_US) * config::LED_SPI_CLOCK_HZ / USEC_PER_SEC +
     BITS_PER_BYTE - 1) / BITS_PER_BYTE;
// 送信の先頭にもリセット分の Low を置く。直前に線が High になっていた場合
// (起動直後など) でも、LED がいったん区切ってから新しいコマを受け取れるようにするため
constexpr size_t   LEAD_ZERO_BYTES = RESET_ZERO_BYTES;

// LED の 2 ビット分 → SPI の 1 バイト。上位ビットから順に送られる。
//   LED "0" = 1000, LED "1" = 1100
constexpr uint8_t PAIR_TO_SPI[4] = {
    0x88,  // 00
    0x8C,  // 01
    0xC8,  // 10
    0xCC,  // 11
};

spi_device_handle_t device     = nullptr;
spi_transaction_t   transaction;
uint8_t*            buffer     = nullptr;  // DMA が読む送信バッファ
size_t              dataBytes  = 0;        // 色データのバイト数
size_t              bufferSize = 0;
bool                inFlight   = false;    // 送信中か

}  // namespace

bool begin(uint8_t pin, size_t byteCount) {
    dataBytes  = byteCount;
    bufferSize = LEAD_ZERO_BYTES + byteCount * SPI_BITS_PER_LED_BIT + RESET_ZERO_BYTES;

    // DMA はどのメモリからでも読めるわけではないので、DMA 対応領域に確保する
    buffer = static_cast<uint8_t*>(heap_caps_malloc(bufferSize, MALLOC_CAP_DMA));
    if (buffer == nullptr) {
        Serial.println("[led] SPI buffer alloc failed");
        return false;
    }
    memset(buffer, 0, bufferSize);  // 先頭と末尾の Low はここで作っておけば以後触らない

    spi_bus_config_t bus = {};
    bus.mosi_io_num     = pin;  // データ線だけ使う (クロック・受信線は不要)
    bus.miso_io_num     = -1;
    bus.sclk_io_num     = -1;
    bus.quadwp_io_num   = -1;
    bus.quadhd_io_num   = -1;
    bus.max_transfer_sz = static_cast<int>(bufferSize);
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) {
        Serial.println("[led] SPI bus init failed");
        return false;
    }

    spi_device_interface_config_t dev = {};
    dev.clock_speed_hz = static_cast<int>(config::LED_SPI_CLOCK_HZ);
    dev.mode           = 0;
    dev.spics_io_num   = -1;  // チップセレクト不要
    dev.queue_size     = 1;
    if (spi_bus_add_device(SPI2_HOST, &dev, &device) != ESP_OK) {
        Serial.println("[led] SPI device add failed");
        return false;
    }

    // 【重要】送信していない間のデータ線を Low にする。
    // ESP32-C3 の SPI は初期状態 (d_pol = 1) だと待機中にデータ線を High にする。
    // High のまま次の送信が始まると、LED は最初の High→Low を「1 ビット目」と誤解し、
    // 全データが 1 ビットずれて表示全体が崩れる。ESP-IDF の初期化はこのビットを変えないので自分で設定する。
    GPSPI2.ctrl.d_pol = 0;
    // 設定は「更新」操作で反映される。初回送信を待たずに今すぐ Low にする
    GPSPI2.cmd.update = 1;
    while (GPSPI2.cmd.update) {
    }

    memset(&transaction, 0, sizeof(transaction));
    transaction.length    = bufferSize * BITS_PER_BYTE;  // 単位はビット
    transaction.tx_buffer = buffer;
    Serial.printf("[led] SPI+DMA driver ready (%u bytes/frame, %.1f ms)\n",
                  static_cast<unsigned>(bufferSize),
                  bufferSize * BITS_PER_BYTE * 1000.0f / config::LED_SPI_CLOCK_HZ);
    return true;
}

bool send(const uint8_t* data) {
    if (device == nullptr) {
        return false;
    }
    // 前回の送信が終わっているか確認 (待たない)。
    // 1 コマの送信は約 6ms、表示更新は 20ms ごとなので、通常は必ず終わっている。
    if (inFlight) {
        spi_transaction_t* done = nullptr;
        if (spi_device_get_trans_result(device, &done, 0) != ESP_OK) {
            return false;  // まだ送信中のバッファを書き換えると信号が壊れるので見送る
        }
        inFlight = false;
    }

    uint8_t* out = buffer + LEAD_ZERO_BYTES;
    for (size_t i = 0; i < dataBytes; i++) {
        const uint8_t b = data[i];
        *out++ = PAIR_TO_SPI[(b >> 6) & 0x03];
        *out++ = PAIR_TO_SPI[(b >> 4) & 0x03];
        *out++ = PAIR_TO_SPI[(b >> 2) & 0x03];
        *out++ = PAIR_TO_SPI[b & 0x03];
    }

    if (spi_device_queue_trans(device, &transaction, 0) != ESP_OK) {
        return false;
    }
    inFlight = true;
    return true;
}

}  // namespace led_spi_driver
