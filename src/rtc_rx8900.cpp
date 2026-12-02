#include "rtc_rx8900.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"

namespace rtc_rx8900 {

namespace {

constexpr uint8_t I2C_ADDRESS = 0x32;

// レジスタ番地 (RX8900 アプリケーションマニュアルより)
constexpr uint8_t REG_SEC       = 0x00;  // 秒〜年は BCD (10進数を 4bit ずつ) で格納
constexpr uint8_t REG_WEEK      = 0x03;
constexpr uint8_t REG_EXTENSION = 0x0D;
constexpr uint8_t REG_FLAG      = 0x0E;
constexpr uint8_t REG_CONTROL   = 0x0F;

constexpr uint8_t TIME_REG_COUNT = 7;  // 秒, 分, 時, 曜日, 日, 月, 年

// ビット定義
constexpr uint8_t EXT_USEL    = 1 << 5;  // 0 = 更新割り込みを「毎秒」にする
constexpr uint8_t FLAG_UF     = 1 << 5;  // 更新割り込み発生フラグ
constexpr uint8_t FLAG_VLF    = 1 << 1;  // 電圧低下で時刻が失われた
constexpr uint8_t CTRL_UIE    = 1 << 5;  // 更新割り込みを /INT に出す
constexpr uint8_t CTRL_RESET  = 1 << 0;  // 秒未満のカウンタをリセット

constexpr int TM_BASE_YEAR  = 1900;  // struct tm の年は 1900 年起点
constexpr int RTC_BASE_YEAR = 2000;  // RTC の年は 2000 年起点の 2 桁

// 通信が詰まっても表示処理を長く止めないよう、待ち時間に上限を設ける
constexpr uint16_t I2C_TIMEOUT_MS = 50;

uint8_t toBcd(int v) {
    return static_cast<uint8_t>(((v / 10) << 4) | (v % 10));
}

int fromBcd(uint8_t v) {
    return (v >> 4) * 10 + (v & 0x0F);
}

bool writeRegs(uint8_t reg, const uint8_t* data, uint8_t len) {
    Wire.beginTransmission(I2C_ADDRESS);
    Wire.write(reg);
    Wire.write(data, len);
    return Wire.endTransmission() == 0;
}

bool writeReg(uint8_t reg, uint8_t value) {
    return writeRegs(reg, &value, 1);
}

bool readRegs(uint8_t reg, uint8_t* data, uint8_t len) {
    Wire.beginTransmission(I2C_ADDRESS);
    Wire.write(reg);
    // false = STOP を出さずに続けて読む (リピーテッドスタート)
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    if (Wire.requestFrom(I2C_ADDRESS, len) != len) {
        return false;
    }
    for (uint8_t i = 0; i < len; i++) {
        data[i] = Wire.read();
    }
    return true;
}

bool readReg(uint8_t reg, uint8_t& value) {
    return readRegs(reg, &value, 1);
}

}  // namespace

bool begin() {
    // 外付けプルアップが無いので、ESP32 の内部プルアップ (Wire が自動で有効化) に頼る。
    // 信号の立ち上がりが遅いぶん、通信速度を落として確実性を取る。
    Wire.begin(config::PIN_I2C_SDA, config::PIN_I2C_SCL, config::I2C_FREQ_HZ);
    Wire.setTimeOut(I2C_TIMEOUT_MS);

    uint8_t flag;
    if (!readReg(REG_FLAG, flag)) {
        Serial.println("[rtc] not responding");
        return false;
    }
    Serial.printf("[rtc] found. flag=0x%02X%s\n", flag,
                  (flag & FLAG_VLF) ? " (time lost: VLF)" : "");
    return true;
}

bool readTime(struct tm& out) {
    uint8_t flag;
    if (!readReg(REG_FLAG, flag) || (flag & FLAG_VLF)) {
        return false;  // 通信失敗、または時刻が失われている
    }
    uint8_t r[TIME_REG_COUNT];
    if (!readRegs(REG_SEC, r, TIME_REG_COUNT)) {
        return false;
    }
    out          = {};
    out.tm_sec   = fromBcd(r[0] & 0x7F);
    out.tm_min   = fromBcd(r[1] & 0x7F);
    out.tm_hour  = fromBcd(r[2] & 0x3F);
    out.tm_mday  = fromBcd(r[4] & 0x3F);
    out.tm_mon   = fromBcd(r[5] & 0x1F) - 1;  // struct tm の月は 0 始まり
    out.tm_year  = fromBcd(r[6]) + RTC_BASE_YEAR - TM_BASE_YEAR;
    out.tm_isdst = 0;
    // 曜日は 1 ビットだけ立つ形式 (bit0 = 日曜)
    out.tm_wday = 0;
    for (int i = 0; i < 7; i++) {
        if (r[3] & (1 << i)) {
            out.tm_wday = i;
        }
    }
    return true;
}

bool writeTime(const struct tm& t) {
    // 秒未満のカウンタをリセットしてから時刻を書く (書いた瞬間を秒の頭にする)
    uint8_t ctrl;
    if (!readReg(REG_CONTROL, ctrl) || !writeReg(REG_CONTROL, ctrl | CTRL_RESET)) {
        return false;
    }
    const uint8_t r[TIME_REG_COUNT] = {
        toBcd(t.tm_sec),
        toBcd(t.tm_min),
        toBcd(t.tm_hour),
        static_cast<uint8_t>(1 << t.tm_wday),
        toBcd(t.tm_mday),
        toBcd(t.tm_mon + 1),
        toBcd(t.tm_year + TM_BASE_YEAR - RTC_BASE_YEAR),
    };
    if (!writeRegs(REG_SEC, r, TIME_REG_COUNT)) {
        return false;
    }
    // 正しい時刻を書いたので「時刻消失」フラグを消す
    uint8_t flag;
    if (!readReg(REG_FLAG, flag)) {
        return false;
    }
    return writeReg(REG_FLAG, flag & ~FLAG_VLF);
}

bool enableSecondInterrupt() {
    uint8_t ext, ctrl, flag;
    if (!readReg(REG_EXTENSION, ext) || !readReg(REG_CONTROL, ctrl) ||
        !readReg(REG_FLAG, flag)) {
        return false;
    }
    // 他のビット (FOUT 周波数や温度補償間隔) は変えずに、必要なビットだけ操作する
    return writeReg(REG_EXTENSION, ext & ~EXT_USEL) &&
           writeReg(REG_FLAG, flag & ~FLAG_UF) &&
           writeReg(REG_CONTROL, ctrl | CTRL_UIE);
}

}  // namespace rtc_rx8900
