#pragma once
// =====================================================================
// ハードウェア定数をここに集約する。
// ピン変更や LED 数の変更はこのファイルだけ直せば済むようにするため。
// =====================================================================

#include <stdint.h>
#include <time.h>

namespace config {

// ---------------------------------------------------------------------
// ピンアサイン
// ---------------------------------------------------------------------
constexpr uint8_t PIN_LED_DATA = 1;   // SK6812 データ (レベル変換 IC 経由)
constexpr uint8_t PIN_I2C_SDA  = 2;   // 注意: ストラッピングピン。起動時 High 必須
constexpr uint8_t PIN_I2C_SCL  = 3;
constexpr uint8_t PIN_RTC_INT  = 0;   // RX8900 /INT (アクティブ L, 1秒割り込みに使用)
constexpr uint8_t PIN_BUTTON   = 6;   // 押しボタン: 短押しでモード切替
constexpr uint8_t PIN_LEVER_CCW_SMALL = 8; // 輝度 少し下げる。注意: ストラッピングピン(書き込み時に倒さないこと)
constexpr uint8_t PIN_LEVER_CCW_LARGE = 7; // 輝度 大きく下げる
constexpr uint8_t PIN_LEVER_CW_SMALL  = 4; // 輝度 少し上げる
constexpr uint8_t PIN_LEVER_CW_LARGE  = 5; // 輝度 大きく上げる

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
// LED の送信方式
// ---------------------------------------------------------------------
// true : SPI + DMA。1 コマ分の信号をハードウェアが途切れなく送るので、
//        Wi-Fi の割り込みで信号が乱れない (ちらつき対策。推奨)
// false: RMT (NeoPixelBus)。ESP32-C3 では送信中に CPU がデータを補充する必要があり、
//        Wi-Fi 処理と重なると信号が途切れて一瞬違うピクセルが光ることがある
constexpr bool LED_USE_SPI_DMA = true;
// SPI 4 ビットで LED の 1 ビットを表す: 1000 = "0" (High 0.31µs), 1100 = "1" (High 0.63µs)
// 1 ビット 1.25µs となり、SK6812 の規格 (0: 0.3µs, 1: 0.6µs, ±0.15µs) に収まる
constexpr uint32_t LED_SPI_CLOCK_HZ = 3200000;
// 送信の後ろに Low を続ける時間。SK6812 は 80µs 以上の Low で「1 コマ終わり」と判断する
constexpr uint32_t LED_RESET_US     = 150;
// 表示内容が変わらなくても、この間隔で送り直す (万一の受信ミスを 1 秒以内に直すため)
constexpr uint32_t LED_REFRESH_INTERVAL_MS = 1000;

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
// 輝度
// ---------------------------------------------------------------------
// 人の目は暗い側の変化に敏感なので、段階は等間隔ではなく指数的に増やす。
// (値 255 でも電流リミッタが別途効くので、ここは見た目の調整用)
constexpr uint8_t BRIGHTNESS_TABLE[] = {
    2, 4, 6, 9, 13, 18, 25, 34, 46, 61, 80, 104, 134, 170, 212, 255,
};
constexpr uint8_t BRIGHTNESS_LEVEL_COUNT =
    sizeof(BRIGHTNESS_TABLE) / sizeof(BRIGHTNESS_TABLE[0]);
constexpr uint8_t BRIGHTNESS_DEFAULT_LEVEL = 6;   // 起動時の段階
constexpr uint8_t BRIGHTNESS_STEP_SMALL    = 1;   // レバー小で変わる段数
constexpr uint8_t BRIGHTNESS_STEP_LARGE    = 4;   // レバー大で変わる段数

// ---------------------------------------------------------------------
// スイッチ入力
// ---------------------------------------------------------------------
constexpr uint32_t INPUT_SAMPLE_INTERVAL_MS = 5;    // 読み取り周期
constexpr uint32_t INPUT_DEBOUNCE_MS        = 30;   // この時間変化が無ければ確定(チャタリング除去)
constexpr uint32_t LEVER_REPEAT_DELAY_MS    = 500;  // 倒し続けたときにリピートが始まるまで
constexpr uint32_t LEVER_REPEAT_INTERVAL_MS = 200;  // リピート間隔
constexpr uint32_t BUTTON_LONG_PRESS_MS     = 3000; // 押しボタン長押し (Wi-Fi 設定リセット)

// ---------------------------------------------------------------------
// 表示更新
// ---------------------------------------------------------------------
constexpr uint32_t FRAME_INTERVAL_MS = 20;  // 50fps。189個の送信は約6msなので十分間に合う

// ---------------------------------------------------------------------
// 文字表示
// ---------------------------------------------------------------------
// 表示文字列の最大長 (UTF-8 のバイト数)。日本語は 1 文字 3 バイトなので約 170 文字
constexpr uint16_t TEXT_MAX_BYTES         = 512;
constexpr uint32_t SCROLL_STEP_MS_DEFAULT = 50;   // 1 ピクセル/50ms = 20 ピクセル/秒
constexpr uint32_t SCROLL_STEP_MS_MIN     = 15;   // 最速 (約 67 ピクセル/秒)
constexpr uint32_t SCROLL_STEP_MS_MAX     = 250;  // 最遅 (4 ピクセル/秒)
constexpr const char* DEFAULT_MESSAGE     = "WiFi PixelBoard へようこそ";
// 文字色 (R, G, B)。真っ白より少し暖色の方が目に優しく、電流も少ない
constexpr uint8_t TEXT_COLOR_DEFAULT_R = 255;
constexpr uint8_t TEXT_COLOR_DEFAULT_G = 180;
constexpr uint8_t TEXT_COLOR_DEFAULT_B = 80;

// ---------------------------------------------------------------------
// Wi-Fi / Web
// ---------------------------------------------------------------------
constexpr const char* HOSTNAME       = "pixelboard";   // http://pixelboard.local/ でアクセス可
constexpr const char* AP_SSID_PREFIX = "PixelBoard-";  // 後ろに MAC アドレス下位 4 桁を付ける
// AP モードのパスワード (8 文字以上必須)。近所の人に勝手に設定されないよう鍵をかける
constexpr const char* AP_PASSWORD    = "pixelboard";
constexpr uint16_t WEB_PORT = 80;
constexpr uint16_t DNS_PORT = 53;  // AP モードで全ドメインを自分に向ける (設定画面が自動で開く)

// OTA (ネットワーク経由のファームウェア更新) のパスワード。
// PlatformIO からの更新と、Web の更新ページ (ユーザー名 OTA_USER) の両方で使う。
// 同じ Wi-Fi の第三者に書き換えられないよう、自分だけのものに変更することを推奨
// (変更したら platformio.ini の --auth= も合わせて変えること)
constexpr const char* OTA_USER     = "admin";
constexpr const char* OTA_PASSWORD = "pixelboard";
constexpr uint16_t    OTA_PORT     = 3232;  // ArduinoOTA の標準ポート

// 起動後この時間内に Wi-Fi に繋がらなければ、設定を直せるよう AP も立ち上げる
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS   = 30000;
// 接続が切れている間、再接続を試みる間隔
constexpr uint32_t WIFI_RETRY_INTERVAL_MS    = 30000;
// AP を立ち上げた後も、誰も AP に繋いでいなければこの間隔でルータへの接続を再挑戦する
// (ルータの電源が後から入った場合に自動復帰するため)
constexpr uint32_t WIFI_FALLBACK_RETRY_MS    = 300000;

// ---------------------------------------------------------------------
// 時刻
// ---------------------------------------------------------------------
constexpr const char* TIMEZONE = "JST-9";  // 日本標準時 (UTC+9, 夏時間なし)
// NTP サーバ (上から優先)。NICT は日本の標準時を配信している公的機関
constexpr const char* NTP_SERVER_1 = "ntp.nict.jp";
constexpr const char* NTP_SERVER_2 = "time.google.com";
constexpr const char* NTP_SERVER_3 = "pool.ntp.org";
// NTP で最後に合わせてからこの時間を過ぎたら、RTC の方が正確とみなして RTC から合わせ直す
constexpr uint32_t NTP_STALE_MS        = 2UL * 60 * 60 * 1000;   // 2 時間
// RTC からシステム時計を合わせ直す間隔 (NTP が使えないとき)
constexpr uint32_t RTC_RESYNC_INTERVAL_MS = 10UL * 60 * 1000;    // 10 分
// この時刻より前なら「まだ時刻が分からない」とみなす (2024-01-01 00:00 UTC)
constexpr time_t   VALID_TIME_MIN = 1704067200;

// ---------------------------------------------------------------------
// 表示モード・設定保存
// ---------------------------------------------------------------------
// IP アドレスなどの案内を自動表示した後、通常表示へ戻るまでの時間
constexpr uint32_t INFO_AUTO_RETURN_MS    = 30000;
// レバー操作後、最後の操作からこの時間たってから保存する
// (フラッシュの書き込み回数を減らして寿命を守るため)
constexpr uint32_t SETTINGS_SAVE_DELAY_MS = 5000;

// ---------------------------------------------------------------------
// ライフゲーム
// ---------------------------------------------------------------------
constexpr uint32_t LIFE_STEP_MS          = 200;  // 1 世代進む間隔 [ms]
constexpr uint8_t  LIFE_INITIAL_DENSITY  = 35;   // 初期配置で生きているセルの割合 [%]
constexpr uint16_t LIFE_MAX_GENERATIONS  = 500;  // この世代数で新しい配置からやり直す
constexpr uint32_t LIFE_END_HOLD_MS      = 2000; // 終わったとき最後の形を見せる時間 [ms]

// ---------------------------------------------------------------------
// 花火
// ---------------------------------------------------------------------
constexpr uint32_t FIREWORKS_LAUNCH_MIN_MS = 400;   // 次の打ち上げまでの最短間隔 [ms]
constexpr uint32_t FIREWORKS_LAUNCH_MAX_MS = 2000;  // 次の打ち上げまでの最長間隔 [ms]
constexpr uint8_t  FIREWORKS_MAX_ROCKETS   = 1;     // 同時に上がる花火の数

// ---------------------------------------------------------------------
// 雪
// ---------------------------------------------------------------------
constexpr uint8_t SNOW_FLAKES_MIN = 8;     // 小降りのときの雪の数
constexpr uint8_t SNOW_FLAKES_MAX = 30;    // 大降りのときの雪の数
constexpr float   SNOW_PILE_MAX   = 2.0f;  // 積もる高さの上限 [段] (0 で積もらない)

// ---------------------------------------------------------------------
// スネークゲーム
// ---------------------------------------------------------------------
constexpr uint32_t SNAKE_STEP_MS_START  = 260;  // 最初の速さ (1 マス進む間隔 [ms])
constexpr uint32_t SNAKE_STEP_MS_MIN    = 110;  // 最速
constexpr uint32_t SNAKE_SPEEDUP_MS     = 8;    // 餌を 1 個食べるごとに速くなる量 [ms]
constexpr uint8_t  SNAKE_START_LENGTH   = 3;
constexpr bool     SNAKE_WRAP           = true; // true: 端がつながる / false: 端は壁 (当たると終わり)
constexpr uint32_t SNAKE_INPUT_GUARD_MS = 1000; // ゲームオーバー直後、うっかり再開しないよう入力を無視する時間

// ---------------------------------------------------------------------
// シリアル
// ---------------------------------------------------------------------
constexpr uint32_t SERIAL_BAUD = 115200;

}  // namespace config
