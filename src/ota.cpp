#include "ota.h"

#include <Arduino.h>
#include <ArduinoOTA.h>
#include <Update.h>

#include <atomic>

#include "config.h"
#include "display.h"

namespace ota {

namespace {

// Web 経由の書き込みは Web サーバのタスクで進むので、状態は atomic で共有する
std::atomic<State>   currentState{State::Idle};
std::atomic<uint8_t> percent{0};
std::atomic<uint32_t> lastActivityMs{0};
bool                 started   = false;
char                 errorText[64] = "";

constexpr uint8_t PERCENT_MAX = 100;
// Web アップロードでこの時間データが届かなければ、通信が切れたとみなして中止する
constexpr uint32_t WEB_UPLOAD_TIMEOUT_MS = 30000;

// 進み具合バーの見た目
constexpr uint8_t BAR_TOP    = 1;  // 枠の上の行
constexpr uint8_t BAR_BOTTOM = 5;  // 枠の下の行
constexpr display::Rgb FRAME_COLOR = {40, 40, 40};
constexpr display::Rgb FILL_COLOR  = {0, 200, 60};
constexpr display::Rgb ERROR_COLOR = {255, 0, 0};

void setError(const char* text) {
    strncpy(errorText, text, sizeof(errorText) - 1);
    currentState = State::Failed;
    Serial.printf("[ota] failed: %s\n", errorText);
}

// ArduinoOTA の書き込み中は loop() が止まるので、表示はここから直接更新する
void showProgressNow() {
    renderProgress();
    display::show();
}

}  // namespace

void begin() {
    if (started) {
        return;
    }
    started = true;
    ArduinoOTA.setHostname(config::HOSTNAME);
    ArduinoOTA.setPort(config::OTA_PORT);
    ArduinoOTA.setPassword(config::OTA_PASSWORD);
    // mDNS は wifi_manager で開始済みなので、二重に開始しない
    ArduinoOTA.setMdnsEnabled(false);
    // 書き込み完了後の再起動は main 側で行う (完了表示を見せてから再起動するため)
    ArduinoOTA.setRebootOnSuccess(false);

    ArduinoOTA.onStart([]() {
        Serial.println("[ota] start (PlatformIO)");
        percent      = 0;
        currentState = State::Running;
        showProgressNow();
    });
    ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
        const uint8_t p = total ? static_cast<uint8_t>(done * 100ULL / total) : 0;
        // 表示の送信は約 6ms かかるので、% が変わったときだけ描き直す
        if (p != percent) {
            percent = p;
            showProgressNow();
        }
    });
    ArduinoOTA.onEnd([]() {
        Serial.println("[ota] done");
        percent      = PERCENT_MAX;
        currentState = State::Success;
        showProgressNow();
    });
    ArduinoOTA.onError([](ota_error_t err) {
        char buf[32];
        snprintf(buf, sizeof(buf), "ArduinoOTA error %u", static_cast<unsigned>(err));
        setError(buf);
        showProgressNow();
    });
    ArduinoOTA.begin();
    Serial.printf("[ota] ready: %s.local port %u\n", config::HOSTNAME, config::OTA_PORT);
}

void handle() {
    if (started) {
        ArduinoOTA.handle();
    }
    // Web アップロードが途中で途切れたまま「書き込み中」で固まらないようにする。
    // 注意: lastActivityMs は Web サーバのタスクが随時更新する。
    // 先に現在時刻を読むと、その直後に割り込まれて lastActivityMs の方が新しくなり、
    // 引き算が負 (符号なしでは約 43 億) になって誤って「タイムアウト」と判定してしまう。
    // そのため lastActivityMs を先に読み、差は符号付きで扱う。
    if (currentState == State::Running && Update.isRunning()) {
        const uint32_t last    = lastActivityMs.load();
        const int32_t  elapsed = static_cast<int32_t>(millis() - last);
        if (elapsed > static_cast<int32_t>(WEB_UPLOAD_TIMEOUT_MS)) {
            Update.abort();
            setError("upload timeout");
        }
    }
}

State state() {
    return currentState;
}

void acknowledgeFailure() {
    State expected = State::Failed;
    currentState.compare_exchange_strong(expected, State::Idle);
}

uint8_t progressPercent() {
    return percent;
}

void renderProgress() {
    display::clear();
    const bool failed = currentState == State::Failed;
    const display::Rgb fill = failed ? ERROR_COLOR : FILL_COLOR;

    // 枠 (上下の線と左右の縦線)
    for (int16_t x = 0; x < config::MATRIX_WIDTH; x++) {
        display::setPixel(x, BAR_TOP, FRAME_COLOR);
        display::setPixel(x, BAR_BOTTOM, FRAME_COLOR);
    }
    for (int16_t y = BAR_TOP; y <= BAR_BOTTOM; y++) {
        display::setPixel(0, y, FRAME_COLOR);
        display::setPixel(config::MATRIX_WIDTH - 1, y, FRAME_COLOR);
    }
    // 中身: 進んだ割合だけ左から塗る (失敗時は全体を赤)
    constexpr int16_t INNER_LEFT  = 1;
    constexpr int16_t INNER_WIDTH = config::MATRIX_WIDTH - 2;
    const int16_t filled = failed ? INNER_WIDTH : INNER_WIDTH * percent / PERCENT_MAX;
    for (int16_t x = 0; x < filled; x++) {
        for (int16_t y = BAR_TOP + 1; y < BAR_BOTTOM; y++) {
            display::setPixel(INNER_LEFT + x, y, fill);
        }
    }
}

bool webBegin() {
    if (currentState == State::Running) {
        return false;  // 別の更新が進行中 (そちらは止めない)
    }
    Serial.println("[ota] start (web upload)");
    errorText[0] = '\0';
    percent      = 0;
    // サイズ不明でも開始できる (アップロードは multipart 形式で正確なサイズが事前に分からないため)
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
        setError(Update.errorString());
        return false;
    }
    lastActivityMs = millis();
    currentState   = State::Running;
    return true;
}

bool webWrite(const uint8_t* data, size_t len, size_t totalSoFar, size_t contentLength) {
    if (currentState != State::Running) {
        return false;
    }
    if (Update.write(const_cast<uint8_t*>(data), len) != len) {
        setError(Update.errorString());
        Update.abort();
        return false;
    }
    lastActivityMs = millis();
    if (contentLength > 0) {
        const uint64_t p = static_cast<uint64_t>(totalSoFar + len) * 100 / contentLength;
        const uint8_t  newPercent = static_cast<uint8_t>(p > PERCENT_MAX ? PERCENT_MAX : p);
        // 10% ごとにログを出す (途中で止まった場合に、どこまで進んだか分かるように)
        constexpr uint8_t LOG_STEP = 10;
        if (newPercent / LOG_STEP != percent / LOG_STEP) {
            Serial.printf("[ota] web upload %u%%\n", newPercent);
        }
        percent = newPercent;
    }
    return true;
}

bool webEnd() {
    if (currentState != State::Running) {
        return false;
    }
    // true = 受信したサイズで確定する。中身の検査 (チェックサム) もここで行われる
    if (!Update.end(true)) {
        setError(Update.errorString());
        return false;
    }
    percent      = PERCENT_MAX;
    currentState = State::Success;
    Serial.println("[ota] done (web upload)");
    return true;
}

const char* lastError() {
    return errorText;
}

}  // namespace ota
