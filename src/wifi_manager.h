#pragma once
// Wi-Fi の接続管理。すべて非ブロッキングで、update() を loop() から呼び続ける。
//
//   SSID 未設定             → AP モード (スマホから直接つないで設定する)
//   SSID 設定済み           → ルータへ接続 (STA モード)
//     起動後 30 秒繋がらない → AP も同時に立ち上げ、設定を直せるようにする
//     一度繋がった後に切れた → 表示は続けたまま自動で再接続を試みる

#include <stddef.h>
#include <stdint.h>

namespace wifi_manager {

enum class State : uint8_t {
    ApOnly,       // SSID 未設定。AP のみ
    Connecting,   // ルータへ接続中
    Connected,    // ルータに接続済み
    ApFallback,   // ルータに繋がらないので AP も立ち上げている
    Reconnecting, // 一度繋がった後に切れて、再接続中
};

// ssid が空文字なら AP モードで起動する
void begin(const char* ssid, const char* password);

// loop() から毎回呼ぶ。状態が変わったら true を返す (案内表示の更新に使う)。
bool update(uint32_t nowMs);

State state();
const char* stateName();

// AP が動いているか (DNS による設定画面の自動表示を行うか判断する)
bool isApActive();

// 案内表示用の文字列 (ASCII)。例: "IP 192.168.1.23  pixelboard.local"
void describe(char* out, size_t outSize);

// AP の SSID (例: "PixelBoard-A1B2")
const char* apSsid();

}  // namespace wifi_manager
