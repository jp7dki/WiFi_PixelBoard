#pragma once
// ネットワーク経由のファームウェア更新 (OTA)。2 つの経路に対応する:
//   1. PlatformIO (espota) から直接書き込む … ArduinoOTA
//   2. Web の更新ページから .bin をアップロード … web_server から webBegin/webWrite/webEnd を呼ぶ
//
// 書き込み先は「今動いていない方」のプログラム領域なので、途中で失敗しても
// 今のプログラムは壊れず、そのまま動き続ける。

#include <stddef.h>
#include <stdint.h>

namespace ota {

enum class State : uint8_t {
    Idle,
    Running,  // 書き込み中
    Success,  // 書き込み完了 (再起動待ち)
    Failed,
};

// Wi-Fi (ルータ) に繋がった後に呼ぶ (PlatformIO からの受付を開始)
void begin();

// loop() から毎回呼ぶ。PlatformIO から書き込みが始まると、完了まで戻ってこない
// (その間の進み具合の表示は内部で行う)
void handle();

State   state();
// 失敗表示を終えたら呼ぶ (状態を Idle に戻し、次の更新を受け付ける)
void    acknowledgeFailure();
uint8_t progressPercent();

// 進み具合バーを描画バッファに書き込む (送信はしない)
void renderProgress();

// ---- Web アップロード用 (Web サーバのタスクから呼ばれる) ----
bool webBegin();
bool webWrite(const uint8_t* data, size_t len, size_t totalSoFar, size_t contentLength);
bool webEnd();
const char* lastError();

}  // namespace ota
