#pragma once
// 時刻の管理。3 つの時計を連携させる:
//
//   NTP (インターネット) … 最も正確。Wi-Fi 接続中に定期的に取得
//   RTC (RX8900)         … 電源断中も時を刻む。NTP で合わせた時刻を書き込んでおく
//   システム時計 (ESP32)  … 表示はこれを読む。起動時と NTP 不通時は RTC から合わせる
//
// RTC の 1 秒割り込み (/INT) の瞬間 = RTC の秒の頭なので、
// その瞬間にシステム時計を合わせると秒未満までぴったり揃う。

#include <stdint.h>
#include <stddef.h>
#include <sys/time.h>
#include <time.h>

namespace time_keeper {

void begin();

// Wi-Fi が繋がったら呼ぶ (NTP の取得を開始する)
void onWifiConnected();

// loop() から毎回呼ぶ (ブロックしない)
void update(uint32_t nowMs);

// 時刻が分かっているか (NTP か RTC で一度でも合わせたか)
bool isValid();

// 現在時刻 (現地時刻)。usec は秒未満 (コロン点滅用)
void now(struct tm& out, uint32_t& usec);

// 状態説明 (Web の状態表示用) 例: "2026-12-02 12:34:56 (NTP)"
void describe(char* out, size_t outSize);

// RTC の 1 秒割り込みを受け取った回数 (動作確認用)
uint32_t rtcTickCount();

}  // namespace time_keeper
