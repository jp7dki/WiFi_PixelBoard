#pragma once
// 設定用 Web サーバ。
//
// Web の要求は Wi-Fi 処理用の別タスクで処理されるため、loop() と同じ変数を
// 直接読み書きすると壊れる (同時アクセス)。そこで
//   loop() → Web : publish() で「現在の状態の写し」を渡す
//   Web → loop() : take〜() で「変更依頼」を受け取る
// という受け渡し方式にし、受け渡し部分だけ mutex で保護する。

#include <stddef.h>

#include "drawing.h"
#include "settings.h"

namespace web_server {

void begin();

// 現在の設定値と状態表示用文字列を Web 側に渡す (変更があったときに呼ぶ)
void publish(const settings::Values& values, const char* statusText);

// Web から表示設定の変更が来ていれば out に書き込み true を返す
bool takeDisplayUpdate(settings::Values& out);

// Web から Wi-Fi 設定が来ていれば書き込み true を返す (呼び出し側で保存・再起動する)
bool takeWifiUpdate(char* ssid, size_t ssidSize, char* password, size_t passwordSize);

// 現在の絵を Web 側に渡す (起動時に 1 回呼ぶ。以後は Web 側が最新を保持する)
void publishDrawing(const uint8_t* rgb);

// スマホから新しい絵が届いていれば out (drawing::BYTES バイト) に書き込み true を返す
bool takeDrawingUpdate(uint8_t* out);

}  // namespace web_server
