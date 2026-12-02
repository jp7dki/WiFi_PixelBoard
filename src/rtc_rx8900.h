#pragma once
// RTC (EPSON RX8900CE) ドライバ。I2C で時刻を読み書きし、1 秒ごとの割り込み (/INT) を出させる。
// 電源が切れている間はバックアップ電源で時刻を保持してくれる。

#include <stdint.h>
#include <time.h>

namespace rtc_rx8900 {

// I2C を初期化し、RTC が応答するか確認する。応答しなければ false。
bool begin();

// 時刻を読む (現地時刻)。RTC が時刻を失っている (電池切れ等) ときは false。
bool readTime(struct tm& out);

// 時刻を書き込む (現地時刻)。秒未満のカウンタもリセットするので、
// 秒が切り替わった直後に呼ぶと、RTC の 1 秒割り込みがシステム時計と揃う。
bool writeTime(const struct tm& t);

// 1 秒ごとに /INT を出すよう設定する
bool enableSecondInterrupt();

}  // namespace rtc_rx8900
