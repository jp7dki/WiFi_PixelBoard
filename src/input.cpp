#include "input.h"

#include <Arduino.h>

#include "config.h"

namespace input {

namespace {

// 1 本のスイッチの状態。全スイッチ同じ仕組みで扱う。
struct Switch {
    uint8_t  pin;
    Event    event;          // 押されたときに出すイベント
    bool     repeat;         // 押し続けたらイベントを繰り返すか
    bool     rawPressed;     // 直近に読んだ生の状態
    bool     stablePressed;  // チャタリング除去後の確定状態
    uint32_t rawChangedMs;   // 生の状態が最後に変わった時刻
    uint32_t nextRepeatMs;   // 次にリピートイベントを出す時刻
};

// 配列の順番 = 同時に押されたときの優先順位
Switch switches[] = {
    {config::PIN_BUTTON,          Event::ButtonShort,   false},
    {config::PIN_LEVER_CW_SMALL,  Event::LeverCwSmall,  true},
    {config::PIN_LEVER_CW_LARGE,  Event::LeverCwLarge,  true},
    {config::PIN_LEVER_CCW_SMALL, Event::LeverCcwSmall, true},
    {config::PIN_LEVER_CCW_LARGE, Event::LeverCcwLarge, true},
};

uint32_t lastSampleMs = 0;

// スイッチは GND に落ちる配線 (内部プルアップ) なので LOW = 押されている
bool readPressed(uint8_t pin) {
    return digitalRead(pin) == LOW;
}

}  // namespace

void begin() {
    const uint32_t now = millis();
    for (Switch& s : switches) {
        pinMode(s.pin, INPUT_PULLUP);
        s.rawPressed    = readPressed(s.pin);
        // 起動時に既に押されているものは「押された」扱いにしない
        // (電源投入時に意図しない操作が入るのを防ぐため)
        s.stablePressed = s.rawPressed;
        s.rawChangedMs  = now;
        s.nextRepeatMs  = UINT32_MAX;
    }
}

Event update() {
    const uint32_t now = millis();
    if (now - lastSampleMs < config::INPUT_SAMPLE_INTERVAL_MS) {
        return Event::None;
    }
    lastSampleMs = now;

    Event result = Event::None;
    for (Switch& s : switches) {
        const bool pressed = readPressed(s.pin);
        if (pressed != s.rawPressed) {
            s.rawPressed   = pressed;
            s.rawChangedMs = now;
        }

        // 一定時間変化が無ければ状態を確定する (接点のバタつきを無視)
        if (s.rawPressed != s.stablePressed &&
            now - s.rawChangedMs >= config::INPUT_DEBOUNCE_MS) {
            s.stablePressed = s.rawPressed;
            if (s.stablePressed) {
                // 押された瞬間
                s.nextRepeatMs = now + config::LEVER_REPEAT_DELAY_MS;
                if (result == Event::None) {
                    result = s.event;
                }
            }
        }

        // 倒し続けている間のリピート
        if (s.repeat && s.stablePressed &&
            static_cast<int32_t>(now - s.nextRepeatMs) >= 0) {
            s.nextRepeatMs = now + config::LEVER_REPEAT_INTERVAL_MS;
            if (result == Event::None) {
                result = s.event;
            }
        }
    }
    return result;
}

const char* eventName(Event e) {
    switch (e) {
        case Event::ButtonShort:   return "BUTTON";
        case Event::LeverCwSmall:  return "CW_SMALL";
        case Event::LeverCwLarge:  return "CW_LARGE";
        case Event::LeverCcwSmall: return "CCW_SMALL";
        case Event::LeverCcwLarge: return "CCW_LARGE";
        default:                   return "NONE";
    }
}

}  // namespace input
