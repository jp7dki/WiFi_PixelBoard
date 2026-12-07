#pragma once
// 設定値の不揮発保存 (ESP32 の NVS / Preferences)。電源を切っても残る。

#include <stdint.h>

#include "config.h"
#include "display.h"

namespace settings {

constexpr uint8_t SSID_MAX_LEN     = 32;  // Wi-Fi 規格上の上限
constexpr uint8_t PASSWORD_MAX_LEN = 64;

// 普段表示するもの (押しボタンで最後に選んだ方を覚えておく)
enum class HomeMode : uint8_t {
    Clock   = 0,
    Message = 1,
    Life      = 2,  // ライフゲーム
    Fireworks = 3,  // 花火
    Drawing   = 4,  // お絵かき
    Snow      = 5,  // 雪
    Count,          // 種類の数 (範囲チェック用)
};

// 普段の表示 ⇔ Web 上での名前 ("clock" など)
const char* homeModeKey(HomeMode m);
bool        parseHomeMode(const char* key, HomeMode& out);

struct Values {
    // 表示
    char         message[config::TEXT_MAX_BYTES + 1];
    display::Rgb color;
    uint8_t      brightnessLevel;  // BRIGHTNESS_TABLE の添字
    uint16_t     scrollStepMs;
    HomeMode     homeMode;
    bool         clockShowSeconds;  // true: 12:34:56 / false: 12:34
    // Wi-Fi (SSID が空なら未設定 = AP モードで起動)
    char ssid[SSID_MAX_LEN + 1];
    char password[PASSWORD_MAX_LEN + 1];
};

// NVS から読み込む。保存されていない項目は既定値になる。
void load(Values& v);

// 表示関係の値だけ保存する
void saveDisplay(const Values& v);

// Wi-Fi 接続情報だけ保存する
void saveWifi(const char* ssid, const char* password);

// Wi-Fi 接続情報を消す (次回起動時は AP モード)
void clearWifi();

// スネークゲームの最高得点
uint16_t loadSnakeHighScore();
void     saveSnakeHighScore(uint16_t score);

// 範囲外の値を直す (Web から変な値が来ても安全にするため)
void sanitize(Values& v);

}  // namespace settings
