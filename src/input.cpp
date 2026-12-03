#include "input.h"

#include <Arduino.h>

#include "config.h"

namespace input {

namespace {

// 1 本のスイッチの状態。全スイッチ同じ仕組みで扱う。
// 押したときの振る舞い
enum class Kind : uint8_t {
    Repeat,     // 押した瞬間にイベント、押し続けるとリピート (レバー)
    ShortLong,  // 離したときに短押し、規定時間押し続けたら長押し (押しボタン)
};

struct Switch {
    uint8_t  pin;
    Event    event;          // 押されたときに出すイベント (ShortLong では短押し)
    Kind     kind;
    bool     rawPressed;     // 直近に読んだ生の状態
    bool     stablePressed;  // チャタリング除去後の確定状態
    uint32_t rawChangedMs;   // 生の状態が最後に変わった時刻
    uint32_t nextRepeatMs;   // 次にリピートイベントを出す時刻
    uint32_t pressedAtMs;    // 押された時刻 (長押し判定用)
    bool     longFired;      // 今回の押下で長押しイベントを出したか
};

// 配列の順番 = 同時に押されたときの優先順位
Switch switches[] = {
    {config::PIN_BUTTON,          Event::ButtonShort,   Kind::ShortLong},
    {config::PIN_LEVER_CW_SMALL,  Event::LeverCwSmall,  Kind::Repeat},
    {config::PIN_LEVER_CW_LARGE,  Event::LeverCwLarge,  Kind::Repeat},
    {config::PIN_LEVER_CCW_SMALL, Event::LeverCcwSmall, Kind::Repeat},
    {config::PIN_LEVER_CCW_LARGE, Event::LeverCcwLarge, Kind::Repeat},
};

uint32_t lastSampleMs = 0;
bool     lastRepeat   = false;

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
        s.pressedAtMs   = now;
        // 起動時から押されっぱなしなら、離すまで短押し・長押しとも出さない
        s.longFired     = s.stablePressed;
    }
}

Event update() {
    const uint32_t now = millis();
    if (now - lastSampleMs < config::INPUT_SAMPLE_INTERVAL_MS) {
        return Event::None;
    }
    lastSampleMs = now;

    Event result = Event::None;
    bool  resultIsRepeat = false;
    for (Switch& s : switches) {
        const bool pressed = readPressed(s.pin);
        if (pressed != s.rawPressed) {
            s.rawPressed   = pressed;
            s.rawChangedMs = now;
        }

        // 一定時間変化が無ければ状態を確定する (接点のバタつきを無視)
        Event ev = Event::None;
        bool  evIsRepeat = false;
        if (s.rawPressed != s.stablePressed &&
            now - s.rawChangedMs >= config::INPUT_DEBOUNCE_MS) {
            s.stablePressed = s.rawPressed;
            if (s.stablePressed) {
                // 押された瞬間
                s.pressedAtMs  = now;
                s.longFired    = false;
                s.nextRepeatMs = now + config::LEVER_REPEAT_DELAY_MS;
                if (s.kind == Kind::Repeat) {
                    ev = s.event;
                }
            } else if (s.kind == Kind::ShortLong && !s.longFired) {
                // 離された瞬間 (長押しになる前に離した = 短押し)
                ev = s.event;
            }
        }

        if (s.stablePressed) {
            if (s.kind == Kind::Repeat &&
                static_cast<int32_t>(now - s.nextRepeatMs) >= 0) {
                // 倒し続けている間のリピート
                s.nextRepeatMs = now + config::LEVER_REPEAT_INTERVAL_MS;
                ev         = s.event;
                evIsRepeat = true;
            } else if (s.kind == Kind::ShortLong && !s.longFired &&
                       now - s.pressedAtMs >= config::BUTTON_LONG_PRESS_MS) {
                s.longFired = true;
                ev = Event::ButtonLong;
            }
        }

        if (result == Event::None) {
            result         = ev;
            resultIsRepeat = evIsRepeat;
        }
    }
    lastRepeat = resultIsRepeat;
    return result;
}

bool lastWasRepeat() {
    return lastRepeat;
}

const char* eventName(Event e) {
    switch (e) {
        case Event::ButtonShort:   return "BUTTON";
        case Event::ButtonLong:    return "BUTTON_LONG";
        case Event::LeverCwSmall:  return "CW_SMALL";
        case Event::LeverCwLarge:  return "CW_LARGE";
        case Event::LeverCcwSmall: return "CCW_SMALL";
        case Event::LeverCcwLarge: return "CCW_LARGE";
        default:                   return "NONE";
    }
}

}  // namespace input
