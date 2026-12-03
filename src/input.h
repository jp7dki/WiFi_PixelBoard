#pragma once
// 押しボタンとレバースイッチの読み取り (チャタリング除去・リピート付き)。
// update() を loop() から呼ぶと、操作が「イベント」として取り出せる。

#include <stdint.h>

namespace input {

enum class Event : uint8_t {
    None,
    ButtonShort,   // 押しボタン短押し (離したときに発生)
    ButtonLong,    // 押しボタン長押し (押し続けて規定時間に達したときに 1 回発生)
    LeverCwSmall,  // レバー CW 小 (倒している間はリピート)
    LeverCwLarge,
    LeverCcwSmall,
    LeverCcwLarge,
};

void begin();

// 定期的に呼ぶ (ブロックしない)。新しいイベントがあれば返し、無ければ Event::None。
Event update();

// 直前に update() が返したイベントが、レバーを倒し続けたことによるリピートなら true
// (ゲームなど、倒した瞬間だけ反応させたい場面で使う)
bool lastWasRepeat();

const char* eventName(Event e);

}  // namespace input
