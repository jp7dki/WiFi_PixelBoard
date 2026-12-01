#pragma once
// =====================================================================
// ハードウェア定数をここに集約する。
// ピン変更や LED 数の変更はこのファイルだけ直せば済むようにするため。
// =====================================================================

#include <stdint.h>

namespace config {

// ---------------------------------------------------------------------
// ピンアサイン
// ---------------------------------------------------------------------
constexpr uint8_t PIN_LED_DATA = 1;   // SK6812 データ (レベル変換 IC 経由)
constexpr uint8_t PIN_I2C_SDA  = 2;   // 注意: ストラッピングピン。起動時 High 必須
constexpr uint8_t PIN_I2C_SCL  = 3;
constexpr uint8_t PIN_RTC_INT  = 0;   // RX8900 /INT (アクティブ L, 1秒割り込みに使用)
constexpr uint8_t PIN_BUTTON   = 6;   // 押しボタン: 短押しでモード切替
constexpr uint8_t PIN_LEVER_CCW_SMALL = 8; // 注意: ストラッピングピン(書き込み時に倒さないこと)
constexpr uint8_t PIN_LEVER_CCW_LARGE = 7;
constexpr uint8_t PIN_LEVER_CW_SMALL  = 4;
constexpr uint8_t PIN_LEVER_CW_LARGE  = 5;

// I2C 速度: 外付けプルアップが無く内部プルアップ(約45kΩ)のみのため、
// 信号の立ち上がりが遅い。RTC は速度不要なので標準(100kHz)より大きく落とす。
constexpr uint32_t I2C_FREQ_HZ = 20000;

// ---------------------------------------------------------------------
// LED マトリクス
// ---------------------------------------------------------------------
constexpr uint8_t  MATRIX_WIDTH  = 27;  // 横ピクセル数
constexpr uint8_t  MATRIX_HEIGHT = 7;   // 縦ピクセル数
constexpr uint16_t LED_COUNT     = MATRIX_WIDTH * MATRIX_HEIGHT; // 189 個
// 配線: 正面から見て左上が 1 個目。1 列目は上→下、2 列目は下→上 … の縦ジグザグ

// ---------------------------------------------------------------------
// 電流制限 (輝度リミッタの根拠)
// ---------------------------------------------------------------------
// USB 給電の上限 1.0A はマイコン込みの合計値。
constexpr uint32_t TOTAL_CURRENT_LIMIT_MA = 1000;
// ESP32-C3 の Wi-Fi 送信時ピーク (~350mA) に余裕を持たせた見積もり
constexpr uint32_t MCU_RESERVED_MA        = 350;
// 部品ばらつき・LED の静止電流 (消灯時でも1個あたり約0.5mA流れる) 分の安全マージン
constexpr uint32_t SAFETY_MARGIN_MA       = 150;
// LED の点灯に使ってよい電流 (500mA)
constexpr uint32_t LED_CURRENT_BUDGET_MA =
    TOTAL_CURRENT_LIMIT_MA - MCU_RESERVED_MA - SAFETY_MARGIN_MA;
// SK6812-EC20: 1 色あたり最大 12mA (値 255 のとき)
constexpr uint32_t LED_MA_PER_CHANNEL = 12;

// ---------------------------------------------------------------------
// シリアル
// ---------------------------------------------------------------------
constexpr uint32_t SERIAL_BAUD = 115200;

}  // namespace config
