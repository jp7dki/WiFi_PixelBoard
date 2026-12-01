#pragma once
// 押しボタンとレバースイッチの読み取り (チャタリング除去・リピート付き)。
// update() を loop() から呼ぶと、操作が「イベント」として取り出せる。

#include <stdint.h>

namespace input {

enum class Event : uint8_t {
    None,
    ButtonShort,   // 押しボタン短押し
    LeverCwSmall,  // レバー CW 小 (倒している間はリピート)
    LeverCwLarge,
    LeverCcwSmall,
    LeverCcwLarge,
};

void begin();

// 定期的に呼ぶ (ブロックしない)。新しいイベントがあれば返し、無ければ Event::None。
Event update();

const char* eventName(Event e);

}  // namespace input
