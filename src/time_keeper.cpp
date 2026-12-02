#include "time_keeper.h"

#include <Arduino.h>
#include <esp_sntp.h>

#include "config.h"
#include "rtc_rx8900.h"

namespace time_keeper {

namespace {

enum class Source : uint8_t { None, Rtc, Ntp };

constexpr uint32_t USEC_PER_MS  = 1000;
// 割り込みから この時間以内なら「秒の頭」として使える
// (I2C の読み出しに数 ms かかるので余裕を持たせる)
constexpr uint32_t TICK_FRESH_MS = 50;
// システム時計の秒が切り替わってから この時間以内なら RTC に書き込む
constexpr uint32_t SECOND_EDGE_WINDOW_USEC = 20000;

Source   source           = Source::None;
bool     rtcPresent       = false;
bool     ntpStarted       = false;
bool     rtcResyncPending = false;  // 次の RTC 割り込みでシステム時計を合わせる
bool     rtcWritePending  = false;  // 次の秒の頭で RTC に書き込む
uint32_t lastNtpSyncMs    = 0;
uint32_t lastRtcResyncMs  = 0;
time_t   lastSecondSeen   = 0;

// 割り込みと loop() で共有する値
volatile bool     ntpSynced     = false;
volatile bool     tickPending   = false;
volatile uint32_t tickMs        = 0;
volatile uint32_t tickCount     = 0;

// RTC の /INT (1 秒ごとに L パルス)。割り込み中は最小限の記録だけ行う
void IRAM_ATTR onRtcTick() {
    tickMs      = millis();
    tickPending = true;
    tickCount   = tickCount + 1;
}

// NTP で時刻が合ったときに呼ばれる (Wi-Fi 処理のタスクから呼ばれるのでフラグを立てるだけ)
void onNtpSync(struct timeval*) {
    ntpSynced = true;
}

const char* sourceName() {
    switch (source) {
        case Source::Ntp: return "NTP";
        case Source::Rtc: return "RTC";
        default:          return "none";
    }
}

// RTC の時刻でシステム時計を合わせる。usecOffset = 秒の頭から経過した時間
bool setSystemFromRtc(uint32_t usecOffset) {
    struct tm t;
    if (!rtc_rx8900::readTime(t)) {
        return false;
    }
    // mktime は TZ (JST) を考慮して現地時刻 → UTC 秒に変換する
    const struct timeval tv = {mktime(&t), static_cast<suseconds_t>(usecOffset)};
    settimeofday(&tv, nullptr);
    return true;
}

}  // namespace

void begin() {
    setenv("TZ", config::TIMEZONE, 1);
    tzset();

    rtcPresent = rtc_rx8900::begin();
    if (!rtcPresent) {
        return;
    }
    // 起動直後はまず秒単位で合わせ (最大 1 秒ずれる)、次の割り込みで精密に合わせ直す
    if (setSystemFromRtc(0)) {
        source           = Source::Rtc;
        rtcResyncPending = true;
        Serial.println("[time] set from RTC");
    } else {
        Serial.println("[time] RTC has no valid time (wait for NTP)");
    }
    if (rtc_rx8900::enableSecondInterrupt()) {
        // /INT はオープンドレイン出力。基板にプルアップが無いので内部プルアップを使う
        pinMode(config::PIN_RTC_INT, INPUT_PULLUP);
        attachInterrupt(digitalPinToInterrupt(config::PIN_RTC_INT), onRtcTick, FALLING);
    } else {
        Serial.println("[rtc] failed to enable 1s interrupt");
    }
}

void onWifiConnected() {
    if (ntpStarted) {
        return;  // NTP は一度開始すれば自動で定期取得してくれる (再接続時も継続)
    }
    ntpStarted = true;
    sntp_set_time_sync_notification_cb(onNtpSync);
    configTzTime(config::TIMEZONE, config::NTP_SERVER_1, config::NTP_SERVER_2,
                 config::NTP_SERVER_3);
    Serial.println("[time] NTP started");
}

void update(uint32_t nowMs) {
    // --- NTP で合った ---
    if (ntpSynced) {
        ntpSynced       = false;
        source          = Source::Ntp;
        lastNtpSyncMs   = nowMs;
        rtcWritePending = rtcPresent;  // RTC にも書き込んで、電源断に備える
        char buf[48];
        describe(buf, sizeof(buf));
        Serial.printf("[time] NTP synced: %s\n", buf);
    }

    // --- 秒の頭で RTC に書き込む (RTC の割り込みとシステム時計の秒を揃えるため) ---
    if (rtcWritePending) {
        struct timeval tv;
        gettimeofday(&tv, nullptr);
        if (tv.tv_sec != lastSecondSeen && tv.tv_usec < SECOND_EDGE_WINDOW_USEC) {
            struct tm t;
            localtime_r(&tv.tv_sec, &t);
            rtcWritePending = false;
            Serial.println(rtc_rx8900::writeTime(t) ? "[rtc] time written"
                                                    : "[rtc] write failed");
        }
        lastSecondSeen = tv.tv_sec;
    }

    // --- NTP が長く取れていなければ、RTC から定期的に合わせ直す ---
    const bool ntpFresh = source == Source::Ntp && nowMs - lastNtpSyncMs < config::NTP_STALE_MS;
    if (rtcPresent && !ntpFresh && !rtcResyncPending &&
        nowMs - lastRtcResyncMs >= config::RTC_RESYNC_INTERVAL_MS) {
        rtcResyncPending = true;
    }

    // --- RTC の 1 秒割り込み ---
    if (tickPending) {
        tickPending = false;
        // tickMs は割り込みで更新されるので、先に読んでから現在時刻を取る
        // (逆順だと間に割り込まれたとき引き算が負になる)
        const uint32_t tickAt      = tickMs;
        const uint32_t sinceTickMs = millis() - tickAt;
        if (rtcResyncPending && sinceTickMs < TICK_FRESH_MS) {
            rtcResyncPending = false;
            lastRtcResyncMs  = nowMs;
            if (setSystemFromRtc(sinceTickMs * USEC_PER_MS)) {
                if (source != Source::Ntp) {
                    source = Source::Rtc;
                }
                Serial.println("[time] resynced from RTC tick");
            }
        }
    }
}

bool isValid() {
    return time(nullptr) >= config::VALID_TIME_MIN;
}

void now(struct tm& out, uint32_t& usec) {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    localtime_r(&tv.tv_sec, &out);
    usec = static_cast<uint32_t>(tv.tv_usec);
}

void describe(char* out, size_t outSize) {
    if (!isValid()) {
        snprintf(out, outSize, "unknown");
        return;
    }
    struct tm t;
    uint32_t  usec;
    now(t, usec);
    char ts[24];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &t);
    snprintf(out, outSize, "%s (%s)", ts, sourceName());
}

uint32_t rtcTickCount() {
    return tickCount;
}

}  // namespace time_keeper
