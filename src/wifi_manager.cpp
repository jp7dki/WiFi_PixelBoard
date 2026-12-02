#include "wifi_manager.h"

#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>

#include "config.h"

namespace wifi_manager {

namespace {

constexpr size_t SSID_BUF_SIZE = 33;

State     current       = State::ApOnly;
char      staSsid[SSID_BUF_SIZE] = "";
char      staPassword[65] = "";
char      apName[SSID_BUF_SIZE]  = "";
uint32_t  stateSinceMs  = 0;  // 現在の状態に入った時刻
uint32_t  lastRetryMs   = 0;
bool      apActive      = false;
bool      mdnsStarted   = false;
DNSServer dnsServer;

void setState(State s, uint32_t now) {
    current      = s;
    stateSinceMs = now;
    lastRetryMs  = now;
    Serial.printf("[wifi] state -> %s\n", stateName());
}

void startAp() {
    if (apActive) {
        return;
    }
    // STA と同時に動かすときは AP+STA モードにする
    WiFi.mode(staSsid[0] != '\0' ? WIFI_AP_STA : WIFI_AP);
    WiFi.softAP(apName, config::AP_PASSWORD);
    // スマホが「インターネットに繋がっているか」を確認する通信も含め、
    // すべての名前を自分の IP に向ける → 接続すると設定画面が自動で開く
    dnsServer.start(config::DNS_PORT, "*", WiFi.softAPIP());
    apActive = true;
    Serial.printf("[wifi] AP started: SSID=%s IP=%s\n", apName,
                  WiFi.softAPIP().toString().c_str());
}

void stopAp() {
    if (!apActive) {
        return;
    }
    dnsServer.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apActive = false;
    Serial.println("[wifi] AP stopped");
}

void startMdns() {
    // 再接続のたびに作り直すと失敗することがあるので、一度だけ開始する
    if (mdnsStarted) {
        return;
    }
    if (MDNS.begin(config::HOSTNAME)) {
        MDNS.addService("http", "tcp", config::WEB_PORT);
        mdnsStarted = true;
    }
}

void beginSta() {
    // WiFi.begin() は接続を待たずにすぐ戻る (結果は WiFi.status() で後から見る)
    WiFi.begin(staSsid, staPassword);
}

}  // namespace

void begin(const char* ssid, const char* password) {
    strncpy(staSsid, ssid, sizeof(staSsid) - 1);
    strncpy(staPassword, password, sizeof(staPassword) - 1);

    // AP の名前は基板ごとに変える (複数台あっても区別できるように)
    uint8_t mac[6];
    WiFi.macAddress(mac);
    snprintf(apName, sizeof(apName), "%s%02X%02X", config::AP_SSID_PREFIX, mac[4], mac[5]);

    // 接続情報は settings モジュールで自前管理するので、ESP32 側の保存は切る
    WiFi.persistent(false);
    WiFi.setHostname(config::HOSTNAME);
    // 再接続は自前で制御する (自動再接続と二重に動くと接続処理がぶつかるため)
    WiFi.setAutoReconnect(false);

    const uint32_t now = millis();
    if (staSsid[0] == '\0') {
        WiFi.mode(WIFI_AP);
        startAp();
        setState(State::ApOnly, now);
        return;
    }
    WiFi.mode(WIFI_STA);
    beginSta();
    setState(State::Connecting, now);
}

bool update(uint32_t now) {
    if (apActive) {
        dnsServer.processNextRequest();  // 受信済みの DNS 要求を 1 つ処理するだけ (待たない)
    }

    const State before    = current;
    const bool  connected = WiFi.status() == WL_CONNECTED;

    switch (current) {
        case State::ApOnly:
            break;  // 設定されるまで AP のまま

        case State::Connecting:
            if (connected) {
                setState(State::Connected, now);
            } else if (now - stateSinceMs >= config::WIFI_CONNECT_TIMEOUT_MS) {
                // 繋がらない: パスワード違いやルータ停止。AP を出して設定を直せるようにする。
                // AP と STA の接続試行を同時に行うと、試行中のチャンネル切替で
                // スマホが AP から切れてしまうので、STA の試行はいったん止める。
                WiFi.disconnect();
                startAp();
                setState(State::ApFallback, now);
            }
            break;

        case State::ApFallback:
            if (connected) {
                stopAp();
                setState(State::Connected, now);
            } else if (now - lastRetryMs >= config::WIFI_FALLBACK_RETRY_MS &&
                       WiFi.softAPgetStationNum() == 0) {
                // 誰も設定中でなければ、ルータが復活していないか試す
                lastRetryMs = now;
                Serial.println("[wifi] fallback: retry STA");
                beginSta();
            }
            break;

        case State::Connected:
            if (!connected) {
                // 切れても表示は続ける。再接続はここから
                beginSta();
                setState(State::Reconnecting, now);
            }
            break;

        case State::Reconnecting:
            if (connected) {
                setState(State::Connected, now);
            } else if (now - lastRetryMs >= config::WIFI_RETRY_INTERVAL_MS) {
                lastRetryMs = now;
                Serial.println("[wifi] retry STA");
                WiFi.disconnect();
                beginSta();
            }
            break;
    }

    if (current == State::Connected && before != State::Connected) {
        Serial.printf("[wifi] connected: IP=%s RSSI=%d dBm\n",
                      WiFi.localIP().toString().c_str(), WiFi.RSSI());
        startMdns();
    }
    return current != before;
}

State state() {
    return current;
}

const char* stateName() {
    switch (current) {
        case State::ApOnly:       return "AP_ONLY";
        case State::Connecting:   return "CONNECTING";
        case State::Connected:    return "CONNECTED";
        case State::ApFallback:   return "AP_FALLBACK";
        case State::Reconnecting: return "RECONNECTING";
    }
    return "?";
}

bool isApActive() {
    return apActive;
}

const char* apSsid() {
    return apName;
}

void describe(char* out, size_t outSize) {
    switch (current) {
        case State::Connected:
            snprintf(out, outSize, "IP %s  %s.local",
                     WiFi.localIP().toString().c_str(), config::HOSTNAME);
            break;
        case State::Connecting:
        case State::Reconnecting:
            snprintf(out, outSize, "Wi-Fi connecting: %s", staSsid);
            break;
        case State::ApOnly:
        case State::ApFallback:
            snprintf(out, outSize, "SETUP  Wi-Fi: %s  PASS: %s  http://%s",
                     apName, config::AP_PASSWORD, WiFi.softAPIP().toString().c_str());
            break;
    }
}

}  // namespace wifi_manager
