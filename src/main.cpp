// WiFi PixelBoard ファームウェア
// Step 4c: OTA 更新 + 時計 (NTP + RTC) + 設定の保存 + Wi-Fi (AP / STA) + Web 設定ページ
//
// 操作:
//   押しボタン短押し … 次のモード
//       時計 → メッセージ → ライフゲーム → 花火 → スネーク → 接続情報 → テストパターン 1〜7 → 時計 …
//   押しボタン長押し (3 秒) … Wi-Fi 設定を消して再起動 (AP モードで起動し直す)
//   レバー CW  小/大  … 輝度を 少し/大きく 上げる
//   レバー CCW 小/大  … 輝度を 少し/大きく 下げる

#include <Arduino.h>

#include "config.h"
#include "clock_face.h"
#include "display.h"
#include "drawing.h"
#include "fireworks.h"
#include "input.h"
#include "life_game.h"
#include "ota.h"
#include "scroller.h"
#include "settings.h"
#include "snake.h"
#include "snow.h"
#include "test_pattern.h"
#include "time_keeper.h"
#include "web_server.h"
#include "wifi_manager.h"

namespace {

// すべて delay() を使わず millis() で判定する (Wi-Fi 処理中も表示を止めないため)
constexpr uint32_t LOG_INTERVAL_MS     = 5000;
constexpr uint32_t PUBLISH_INTERVAL_MS = 2000;  // Web 側の状態表示を更新する間隔
constexpr uint32_t RESTART_DELAY_MS    = 2000;  // Web の応答を返し切ってから再起動するための猶予
constexpr size_t   INFO_TEXT_MAX       = 128;
constexpr size_t   STATUS_TEXT_MAX     = 192;
constexpr uint32_t OTA_FAILED_SHOW_MS  = 3000;  // 更新失敗の赤いバーを見せる時間

enum class Mode : uint8_t {
    Clock,        // 時計
    Message,      // 設定されたメッセージ
    Life,         // ライフゲーム
    Fireworks,    // 花火
    Snow,         // 雪
    Drawing,      // お絵かき (スマホで描いた絵)
    Snake,        // スネークゲーム (レバーで操作)
    Info,         // Wi-Fi の接続情報 (IP アドレス / AP の名前など)
    TestPattern,  // Step 2 のテストパターン
    Updating,     // OTA 書き込み中の進み具合バー
};

settings::Values cfg;
Mode     mode            = Mode::Message;
uint32_t infoReturnAtMs  = 0;      // 0 = 自動で戻らない
bool     saveDisplayDue  = false;  // レバー・ボタン操作後の遅延保存待ち
uint32_t saveDisplayAtMs = 0;
bool     restartDue      = false;
uint32_t restartAtMs     = 0;
uint32_t lastFrameMs     = 0;
uint32_t lastLogMs       = 0;
uint32_t lastPublishMs   = 0;
ota::State lastOtaState  = ota::State::Idle;
uint32_t otaFailedAtMs   = 0;
char     infoText[INFO_TEXT_MAX] = "";

const char* modeName() {
    switch (mode) {
        case Mode::Clock:   return "CLOCK";
        case Mode::Message: return "MESSAGE";
        case Mode::Life:    return "LIFE";
        case Mode::Fireworks: return "FIREWORKS";
        case Mode::Snow:    return "SNOW";
        case Mode::Drawing: return "DRAWING";
        case Mode::Snake:   return "SNAKE";
        case Mode::Info:    return "INFO";
        case Mode::Updating: return "UPDATING";
        default:            return test_pattern::currentName();
    }
}

// 表示に関する設定値をモジュールへ反映する
void applyDisplaySettings() {
    display::setBrightness(config::BRIGHTNESS_TABLE[cfg.brightnessLevel]);
    scroller::setColor(cfg.color);
    scroller::setStepMs(cfg.scrollStepMs);
}

void enterMode(Mode m, uint32_t now) {
    mode           = m;
    infoReturnAtMs = 0;
    switch (mode) {
        case Mode::Clock:
            break;  // 毎フレーム現在時刻から描くので準備は不要
        case Mode::Message:
            scroller::setText(cfg.message, now);
            break;
        case Mode::Life:
            life_game::reset(now);  // 入るたびに新しいランダム配置から始める
            break;
        case Mode::Fireworks:
            fireworks::reset(now);
            break;
        case Mode::Snow:
            snow::reset(now);
            break;
        case Mode::Drawing:
            break;  // 毎フレーム保存済みの絵を描くので準備は不要
        case Mode::Snake:
            snake::enter(now);
            break;
        case Mode::Info:
            wifi_manager::describe(infoText, sizeof(infoText));
            scroller::setText(infoText, now);
            break;
        case Mode::TestPattern:
            test_pattern::reset();
            break;
        case Mode::Updating:
            break;
    }
    Serial.printf("[ui] mode -> %s\n", modeName());
}

// 普段の表示 (時計 or メッセージ) に戻る
void enterHome(uint32_t now) {
    switch (cfg.homeMode) {
        case settings::HomeMode::Message: enterMode(Mode::Message, now); break;
        case settings::HomeMode::Life:    enterMode(Mode::Life, now);    break;
        case settings::HomeMode::Fireworks: enterMode(Mode::Fireworks, now); break;
        case settings::HomeMode::Snow:      enterMode(Mode::Snow, now);      break;
        case settings::HomeMode::Drawing:   enterMode(Mode::Drawing, now);   break;
        default:                          enterMode(Mode::Clock, now);   break;
    }
}


// 設定を少し後でまとめて保存する (連続操作でフラッシュに何度も書かないため)
void scheduleSave(uint32_t now) {
    saveDisplayDue  = true;
    saveDisplayAtMs = now + config::SETTINGS_SAVE_DELAY_MS;
}

// 案内 (接続情報) を表示する。autoReturn なら一定時間後にメッセージへ戻る
void showInfo(uint32_t now, bool autoReturn) {
    enterMode(Mode::Info, now);
    if (autoReturn) {
        // 0 は「戻らない」の意味に使っているので避ける
        infoReturnAtMs = (now + config::INFO_AUTO_RETURN_MS) | 1;
    }
}

// 一時的な通知 (再起動前のメッセージ等)。接続情報モードの表示枠を借りる
void showNotice(const char* text, uint32_t now) {
    mode           = Mode::Info;
    infoReturnAtMs = 0;
    strncpy(infoText, text, sizeof(infoText) - 1);
    scroller::setText(infoText, now);
}

void nextMode(uint32_t now) {
    switch (mode) {
        case Mode::Clock:
            // 時計・メッセージ・ライフゲーム・花火・雪・お絵かきは、最後に選んだものを「普段の表示」として覚えておく
            cfg.homeMode = settings::HomeMode::Message;
            scheduleSave(now);
            enterMode(Mode::Message, now);
            break;
        case Mode::Message:
            cfg.homeMode = settings::HomeMode::Life;
            scheduleSave(now);
            enterMode(Mode::Life, now);
            break;
        case Mode::Life:
            cfg.homeMode = settings::HomeMode::Fireworks;
            scheduleSave(now);
            enterMode(Mode::Fireworks, now);
            break;
        case Mode::Fireworks:
            cfg.homeMode = settings::HomeMode::Snow;
            scheduleSave(now);
            enterMode(Mode::Snow, now);
            break;
        case Mode::Snow:
            cfg.homeMode = settings::HomeMode::Drawing;
            scheduleSave(now);
            enterMode(Mode::Drawing, now);
            break;
        case Mode::Drawing:
            // ゲーム・接続情報・テストパターンは「普段の表示」にはしない
            enterMode(Mode::Snake, now);
            break;
        case Mode::Snake:
            enterMode(Mode::Info, now);
            break;
        case Mode::Info:
            enterMode(Mode::TestPattern, now);
            break;
        case Mode::Updating:
            break;  // 更新中はボタンでモードを変えない
        case Mode::TestPattern:
            // テストパターンを全部見終わったら時計に戻る
            if (test_pattern::next()) {
                cfg.homeMode = settings::HomeMode::Clock;
                scheduleSave(now);
                enterMode(Mode::Clock, now);
            } else {
                Serial.printf("[ui] mode -> %s\n", modeName());
            }
            break;
    }
}

void scheduleRestart(uint32_t now) {
    restartDue  = true;
    restartAtMs = now + RESTART_DELAY_MS;
}

// 段階を delta だけ動かす。範囲外にならないよう端で止める。
void changeBrightness(int8_t delta, uint32_t now) {
    int16_t level = static_cast<int16_t>(cfg.brightnessLevel) + delta;
    if (level < 0) {
        level = 0;
    }
    if (level >= config::BRIGHTNESS_LEVEL_COUNT) {
        level = config::BRIGHTNESS_LEVEL_COUNT - 1;
    }
    cfg.brightnessLevel = static_cast<uint8_t>(level);
    applyDisplaySettings();
    // レバーは連続で操作されるので、操作が落ち着いてからまとめて保存する
    scheduleSave(now);
    Serial.printf("[ui] brightness level %u/%u (value %u)\n", cfg.brightnessLevel + 1,
                  config::BRIGHTNESS_LEVEL_COUNT, display::brightness());
}

void handleInput(input::Event ev, uint32_t now) {
    // スネーク中はレバーをゲームの操作に使う (明るさは変えない)。
    // 倒し続けたときのリピートで勝手に曲がり続けないよう、倒した瞬間だけ反応させる
    if (mode == Mode::Snake && ev != input::Event::ButtonShort &&
        ev != input::Event::ButtonLong) {
        if (!input::lastWasRepeat()) {
            const bool cw = ev == input::Event::LeverCwSmall || ev == input::Event::LeverCwLarge;
            snake::onLever(cw, now);
        }
        return;
    }
    switch (ev) {
        case input::Event::ButtonShort:
            nextMode(now);
            break;
        case input::Event::ButtonLong:
            Serial.println("[ui] long press: clear Wi-Fi settings and restart");
            settings::clearWifi();
            showNotice("Wi-Fi RESET", now);
            scheduleRestart(now);
            break;
        case input::Event::LeverCwSmall:
            changeBrightness(+config::BRIGHTNESS_STEP_SMALL, now);
            break;
        case input::Event::LeverCwLarge:
            changeBrightness(+config::BRIGHTNESS_STEP_LARGE, now);
            break;
        case input::Event::LeverCcwSmall:
            changeBrightness(-config::BRIGHTNESS_STEP_SMALL, now);
            break;
        case input::Event::LeverCcwLarge:
            changeBrightness(-config::BRIGHTNESS_STEP_LARGE, now);
            break;
        default:
            break;
    }
}

// Web 設定ページからの変更を取り込む
void handleWebRequests(uint32_t now) {
    settings::Values fromWeb;
    if (mode != Mode::Updating && web_server::takeDisplayUpdate(fromWeb)) {
        strncpy(cfg.message, fromWeb.message, sizeof(cfg.message) - 1);
        cfg.color            = fromWeb.color;
        cfg.brightnessLevel  = fromWeb.brightnessLevel;
        cfg.scrollStepMs     = fromWeb.scrollStepMs;
        cfg.homeMode         = fromWeb.homeMode;
        cfg.clockShowSeconds = fromWeb.clockShowSeconds;
        applyDisplaySettings();
        settings::saveDisplay(cfg);
        saveDisplayDue = false;  // いま保存したので遅延保存は不要
        Serial.printf("[web] display updated: \"%s\"\n", cfg.message);
        // 変更結果をすぐ見せる
        enterHome(now);
        lastPublishMs = 0;  // Web 側の表示もすぐ更新する
    }

    // スマホで描いた絵が届いたら、すぐ見えるようにお絵かき表示に切り替える
    static uint8_t rgb[drawing::BYTES];  // 567 バイトあるのでスタックに置かない
    if (mode != Mode::Updating && web_server::takeDrawingUpdate(rgb)) {
        drawing::set(rgb, now);
        if (mode != Mode::Drawing) {
            enterMode(Mode::Drawing, now);
        }
    }

    char ssid[settings::SSID_MAX_LEN + 1];
    char password[settings::PASSWORD_MAX_LEN + 1];
    if (web_server::takeWifiUpdate(ssid, sizeof(ssid), password, sizeof(password))) {
        Serial.printf("[web] Wi-Fi settings saved: SSID=%s, restarting\n", ssid);
        settings::saveWifi(ssid, password);
        showNotice("Saved. Restarting...", now);
        scheduleRestart(now);
    }
}

// OTA の状態が変わったときの表示切替
void handleOta(uint32_t now) {
    ota::handle();
    const ota::State st = ota::state();
    if (st != lastOtaState) {
        lastOtaState = st;
        switch (st) {
            case ota::State::Running:
                enterMode(Mode::Updating, now);
                break;
            case ota::State::Success:
                showNotice("UPDATE OK", now);
                scheduleRestart(now);
                break;
            case ota::State::Failed:
                mode          = Mode::Updating;  // 赤いバーを少し見せる
                otaFailedAtMs = now;
                break;
            case ota::State::Idle:
                break;
        }
    }
    if (st == ota::State::Failed && now - otaFailedAtMs >= OTA_FAILED_SHOW_MS) {
        ota::acknowledgeFailure();
        enterHome(now);
    }
}

void publishState(uint32_t now) {
    char status[STATUS_TEXT_MAX];
    char info[INFO_TEXT_MAX];
    char timeText[48];
    wifi_manager::describe(info, sizeof(info));
    time_keeper::describe(timeText, sizeof(timeText));
    snprintf(status, sizeof(status), "時刻: %s / Wi-Fi: %s / %s / LED %lu mA / 起動から %lu 秒",
             timeText, wifi_manager::stateName(), info,
             static_cast<unsigned long>(display::lastEstimatedCurrentMa()),
             static_cast<unsigned long>(now / 1000));
    web_server::publish(cfg, status);
}

}  // namespace

void setup() {
    // USB シリアルは PC 側が開いていなくても先へ進む (待つと単体起動できなくなる)
    Serial.begin(config::SERIAL_BAUD);
    Serial.println();
    Serial.println("=== WiFi PixelBoard: Step 4c (OTA) ===");

    // 表示を最初に立ち上げる (Wi-Fi の準備中も画面が真っ暗にならないように)
    display::begin();
    settings::load(cfg);
    drawing::begin();
    applyDisplaySettings();
    input::begin();
    time_keeper::begin();  // RTC から時刻を復元 (Wi-Fi が無くてもすぐ時計を出せる)

    const uint32_t now = millis();
    enterHome(now);

    Serial.printf("[cfg] home=%s seconds=%d message=\"%s\" brightness=%u/%u scroll=%ums ssid=\"%s\"\n",
                  settings::homeModeKey(cfg.homeMode),
                  cfg.clockShowSeconds, cfg.message, cfg.brightnessLevel + 1,
                  config::BRIGHTNESS_LEVEL_COUNT, cfg.scrollStepMs, cfg.ssid);

    wifi_manager::begin(cfg.ssid, cfg.password);
    web_server::begin();
    web_server::publishDrawing(drawing::pixels());
    publishState(now);

    // 未設定なら最初から設定方法 (AP の名前など) を出し続ける
    if (wifi_manager::isApActive()) {
        showInfo(now, false);
    }
}

void loop() {
    const uint32_t now = millis();

    // --- 入力 ---
    const input::Event ev = input::update();
    if (ev != input::Event::None) {
        handleInput(ev, now);
    }
    handleWebRequests(now);

    // --- Wi-Fi ---
    // (OTA 書き込み中は進み具合バーを出し続けたいので、案内表示への切替はしない)
    if (wifi_manager::update(now) && mode != Mode::Updating) {
        // 状態が変わったら案内を出す。繋がったときは IP を見せてから自動で普段の表示へ戻る
        switch (wifi_manager::state()) {
            case wifi_manager::State::Connected:
                time_keeper::onWifiConnected();
                ota::begin();  // PlatformIO からの書き込み受付 (2 回目以降は何もしない)
                showInfo(now, true);
                break;
            case wifi_manager::State::ApFallback:
                showInfo(now, false);
                break;
            default:
                // それ以外は、接続情報を表示中なら内容だけ更新する
                if (mode == Mode::Info && !restartDue) {
                    showInfo(now, infoReturnAtMs != 0);
                }
                break;
        }
        lastPublishMs = 0;
    }
    time_keeper::update(now);
    handleOta(now);

    // --- 時間経過による処理 (引き算で比較すると millis() が一周しても正しく動く) ---
    if (mode == Mode::Info && infoReturnAtMs != 0 &&
        static_cast<int32_t>(now - infoReturnAtMs) >= 0) {
        enterHome(now);
    }
    if (saveDisplayDue && static_cast<int32_t>(now - saveDisplayAtMs) >= 0) {
        saveDisplayDue = false;
        settings::saveDisplay(cfg);
        Serial.println("[cfg] saved");
        lastPublishMs = 0;
    }
    drawing::update(now);
    if (restartDue && static_cast<int32_t>(now - restartAtMs) >= 0) {
        if (saveDisplayDue) {
            settings::saveDisplay(cfg);
        }
        drawing::flush();
        ESP.restart();
    }

    // --- 表示 ---
    if (now - lastFrameMs >= config::FRAME_INTERVAL_MS) {
        lastFrameMs = now;
        if (mode == Mode::Clock) {
            clock_face::render(cfg.clockShowSeconds, cfg.color);
        } else if (mode == Mode::Life) {
            life_game::render(now, cfg.color);
        } else if (mode == Mode::Fireworks) {
            fireworks::render(now);
        } else if (mode == Mode::Snow) {
            snow::render(now);
        } else if (mode == Mode::Drawing) {
            drawing::render();
        } else if (mode == Mode::Snake) {
            snake::render(now, cfg.color);
        } else if (mode == Mode::TestPattern) {
            test_pattern::render(now);
        } else if (mode == Mode::Updating) {
            ota::renderProgress();
        } else {
            scroller::render(now);
        }
        display::show();
    }

    // --- 状態の共有・ログ ---
    if (lastPublishMs == 0 || now - lastPublishMs >= PUBLISH_INTERVAL_MS) {
        lastPublishMs = now | 1;  // 0 は「すぐ更新」の意味に使っているので避ける
        publishState(now);
    }
    if (now - lastLogMs >= LOG_INTERVAL_MS) {
        lastLogMs = now;
        char timeText[48];
        time_keeper::describe(timeText, sizeof(timeText));
        Serial.printf("[sys] %s rtcTicks=%lu mode=%s wifi=%s brightness=%u LED est. %lu mA%s, free heap=%u\n",
                      timeText, static_cast<unsigned long>(time_keeper::rtcTickCount()),
                      modeName(), wifi_manager::stateName(), display::brightness(),
                      static_cast<unsigned long>(display::lastEstimatedCurrentMa()),
                      display::isLimiting() ? " (LIMITED)" : "", ESP.getFreeHeap());
    }
}
