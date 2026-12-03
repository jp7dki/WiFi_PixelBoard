#include "fireworks.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>

#include "config.h"
#include "display.h"

namespace fireworks {

namespace {

constexpr uint8_t W = config::MATRIX_WIDTH;
constexpr uint8_t H = config::MATRIX_HEIGHT;

// ---- 物理パラメータ (単位: ピクセル, 秒) ----
// 本物の打ち上げ花火は、玉の中に詰めた「星」が球の形に飛び散ったものを正面から見ている。
// 球の表面に並んだ星を平面に写すと、
//  - 横向きに飛んだ星 → 円の縁に見える (速く大きく動く)
//  - こちら向き/向こう向きに飛んだ星 → 円の内側に見える (ほとんど動かないように見える)
// となり、「縁が濃く、中まで光の筋が詰まった丸」に見える。ここではこれをそのまま計算する。
// 動きは「①全方向へ同じ速さで飛び出す → ②空気抵抗で止まる → ③重力で垂れ下がり消える」。
constexpr float GRAVITY          = 7.0f;   // 打ち上げ玉の減速 [px/s^2]
// 弾ける高さ (0 = 最上段, 6 = 最下段)。毎回この範囲でばらつかせる。
// 高い所で弾けた花火は上が、低い所のものは下が少し画面からはみ出すが、
// それも本物らしさになる
constexpr float BURST_Y_HIGH     = 0.5f;   // 一番高く上がるとき
constexpr float BURST_Y_LOW      = 4.0f;   // 一番低いとき
// 本物の玉は上がる勢いがほぼなくなった所 (一番高い所) で弾ける。
// 狙った高さにちょうど届く初速より少しだけ速く打ち出し、減速しきる直前で弾けさせる
constexpr float ROCKET_OVERSHOOT = 1.08f;
// 小さい玉ほど低い所で開く (大きな玉ほど高く上がる)。一番低いときの大きさの割合
constexpr float LOW_BURST_SCALE  = 0.75f;
constexpr float RADIUS_MIN       = 2.0f;   // 広がりきったときの球の半径 [px]
constexpr float RADIUS_MAX       = 3.8f;
constexpr float RADIUS_WIDE_MAX  = 1.25f;  // 横長の画面を活かして横にこの倍率まで広げることがある
constexpr float CORE_RADIUS      = 0.5f;   // 「芯」(内側の小さな球) の大きさ (外側の球に対する割合)
constexpr float SPEED_JITTER     = 0.09f;  // 星ごとの速さのばらつき (完全にそろうと機械的に見える)
constexpr float EXPAND_DRAG      = 6.0f;   // 広がる間の空気抵抗 [1/s] (大きいほど早く止まる)
constexpr float EXPAND_TIME      = 0.45f;  // 広がる時間 [s] (この間は重力を徐々に効かせる)
constexpr float FALL_GRAVITY     = 4.0f;   // 垂れ下がるときの重力 [px/s^2]
constexpr float FALL_DRAG        = 1.2f;   // 垂れ下がるときの空気抵抗 [1/s]
constexpr float PARTICLE_LIFE_MIN = 1.3f;  // 星が光っている時間 [s]
constexpr float PARTICLE_LIFE_MAX = 1.9f;
constexpr float FADE_START       = 0.30f;  // 寿命のこの割合までは明るさを保ち、そこから消えていく
constexpr float FLASH_TIME       = 0.12f;  // 弾けた直後に白く光る時間 (寿命に対する割合)
constexpr float CHANGE_AT_MIN    = 0.35f;  // 「変色」する花火が色を変える時期 (寿命に対する割合)
constexpr float CHANGE_AT_MAX    = 0.5f;
constexpr float CHANGE_SPAN      = 0.08f;  // 色が移り変わるのにかける時間 (寿命に対する割合)
constexpr float MAX_DT           = 0.05f;  // 処理が遅れても 1 回に進める時間の上限 [s]

// 星の数。球の内側まで埋めるには円の縁だけより多く要る
constexpr uint8_t SHELL_STARS_MIN = 30;    // 外側の球
constexpr uint8_t SHELL_STARS_MAX = 38;
constexpr uint8_t CORE_STARS_MIN  = 10;    // 芯
constexpr uint8_t CORE_STARS_MAX  = 14;
constexpr uint8_t MAX_PARTICLES   = 160;   // 3 発同時でもほぼ足りる数 (足りなければその分だけ減る)
// 星がたくさん重なるので 1 個あたりの明るさは控えめにする (重なった所が自然に明るくなる)
constexpr float   STAR_LEVEL      = 0.32f;

// 残像: 毎コマ、前のコマの明るさにこの値 /256 を掛ける (小さいほど残像が短い)。
// 長すぎると内側が塗りつぶされて球の立体感がなくなるので短めにする
constexpr uint16_t TRAIL_FADE = 140;

constexpr float    TWO_PI_F     = 6.2831853f;
constexpr float    GOLDEN_ANGLE = 2.3999632f;  // 球面に点をむらなく並べるための角度 [rad]
constexpr uint32_t MS_PER_SEC   = 1000;

// ---- 色 ----
// 実際の花火の星の色 (炎色反応の色) に近いものを用意する
struct Color {
    uint8_t r, g, b;
};
const Color PALETTE[] = {
    {255,  20,  10},  // 赤 (ストロンチウム)
    {255,  90,   0},  // 橙
    {255, 170,  30},  // 金 (鉄・木炭)
    {255, 230,  40},  // 黄 (ナトリウム)
    { 60, 255,  30},  // 緑 (バリウム)
    {  0, 220, 200},  // 水色
    { 20,  60, 255},  // 青 (銅)
    {170,  40, 255},  // 紫
    {255,  60, 170},  // 桃
    {255, 255, 255},  // 銀 (白)  ← 最後に置く (下の SILVER で使う)
};
constexpr uint8_t PALETTE_SIZE = sizeof(PALETTE) / sizeof(PALETTE[0]);
constexpr uint8_t SILVER       = PALETTE_SIZE - 1;
// 銀は他の色と混ざると全体が白っぽく濁って見えるので、選ばれる割合を下げる
constexpr uint8_t SILVER_PERCENT = 8;
constexpr uint8_t PERCENT        = 100;

// 1 発の色の組み合わせ方。本物の花火でよく見るものを用意する
enum class Style : uint8_t {
    Mixed,        // いろいろな色の星が混ざって一緒に開く
    Core,         // 外側の球と内側の芯で色が違う (「芯入り」)
    Change,       // 開いた後、途中で全部の星が別の色に変わる (「変色」)
    CoreChange,   // 芯入り + 外側が途中で変色
    Count,
};

struct Rocket {
    bool  active;
    float x, y;       // 位置
    float vy;         // 縦の速さ (負 = 上向き)
    float burstY;     // この高さまで上がったら弾ける
};

struct Particle {
    bool  active;
    float x, y, vx, vy;
    float age, life;  // 経過時間と寿命 [s]
    float changeAt;   // 色が変わる時期 (寿命に対する割合)。1 以上なら変わらない
    Color from, to;   // 最初の色と、変色した後の色
};

Rocket   rockets[config::FIREWORKS_MAX_ROCKETS];
Particle particles[MAX_PARTICLES];
// 残像を残すための自前の画面 (R, G, B)
uint8_t  canvas[H][W][3];
uint32_t lastMs       = 0;
uint32_t nextLaunchMs = 0;

float randf(float lo, float hi) {
    // esp_random() は 32bit の乱数。0〜1 に直してから範囲に合わせる
    return lo + (hi - lo) * (esp_random() / 4294967295.0f);
}

uint32_t randRange(uint32_t lo, uint32_t hi) {
    return lo + esp_random() % (hi - lo + 1);
}

// パレットから、avoid とは違う色を 1 つ選ぶ (同じ色どうしの組み合わせを避けるため)
uint8_t pickColor(int avoid1 = -1, int avoid2 = -1) {
    for (;;) {
        const uint8_t i = (esp_random() % PERCENT < SILVER_PERCENT)
                              ? SILVER
                              : esp_random() % (PALETTE_SIZE - 1);
        if (i != avoid1 && i != avoid2) {
            return i;
        }
    }
}

// 1 マスに光を足す (星が重なると明るくなる。255 で頭打ち)
void addToCell(int x, int y, const uint8_t rgb[3], float level) {
    if (x < 0 || y < 0 || x >= W || y >= H || level <= 0) {
        return;
    }
    for (uint8_t c = 0; c < 3; c++) {
        const uint16_t v = canvas[y][x][c] + static_cast<uint16_t>(rgb[c] * level);
        canvas[y][x][c] = v > 255 ? 255 : v;
    }
}

// 光を隣のマスへ分ける割合を「近い方へ寄せる」。均等に分けると、色の違う星どうしが
// 同じマスで混ざって色が濁るので、ほぼ近い方のマスだけが光るようにする
float sharpen(float a) {
    const float a2 = a * a;
    const float b2 = (1 - a) * (1 - a);
    return a2 / (a2 + b2);
}

// 星の光を、位置に応じて周りの 4 マスに分けて置く (level は 0〜1)。
// 27x7 の粗い画面でも星がマスの間をなめらかに動き、広がる形が分かりやすくなる
void addLight(float fx, float fy, const uint8_t rgb[3], float level) {
    const float x0f = floorf(fx);
    const float y0f = floorf(fy);
    const float ax  = sharpen(fx - x0f);  // 右のマスへ分ける割合
    const float ay  = sharpen(fy - y0f);  // 下のマスへ分ける割合
    const int   x0  = static_cast<int>(x0f);
    const int   y0  = static_cast<int>(y0f);
    addToCell(x0,     y0,     rgb, level * (1 - ax) * (1 - ay));
    addToCell(x0 + 1, y0,     rgb, level * ax * (1 - ay));
    addToCell(x0,     y0 + 1, rgb, level * (1 - ax) * ay);
    addToCell(x0 + 1, y0 + 1, rgb, level * ax * ay);
}

void launch() {
    for (Rocket& r : rockets) {
        if (!r.active) {
            r.active = true;
            r.x      = randf(3, W - 4);
            r.y      = H - 1;
            r.burstY = randf(BURST_Y_HIGH, BURST_Y_LOW);
            // 一定の減速 g で高さ h まで上がるのに必要な初速は √(2gh)
            const float rise = r.y - r.burstY;
            r.vy     = -sqrtf(2.0f * GRAVITY * rise) * ROCKET_OVERSHOOT;
            return;
        }
    }
}

// 空いている星の枠を 1 つ探す。無ければ nullptr
Particle* freeParticle() {
    for (Particle& p : particles) {
        if (!p.active) {
            return &p;
        }
    }
    return nullptr;
}

// 星を count 個、半径 radius の球の表面にむらなく並べて飛ばす。
// colors[] (n 色) を星ごとに順番に割り当てる。changeTo >= 0 なら途中でその色に変わる
void scatterSphere(const Rocket& r, uint8_t count, float radius, float wide,
                   const uint8_t* colors, uint8_t nColors, int changeTo, float changeAt) {
    // 空気抵抗 k で減速する星は、初速 v0 のとき最終的に v0 / k だけ進む。
    // そこから逆算して、狙った半径でぴたりと止まる初速にする
    const float speed0 = radius * EXPAND_DRAG;
    const float spin   = randf(0, TWO_PI_F);  // 毎回同じ向きに星が並ばないよう全体を回す
    for (uint8_t i = 0; i < count; i++) {
        Particle* p = freeParticle();
        if (p == nullptr) {
            return;
        }
        // 球面上の点を「らせん状」に並べる方法 (フィボナッチ球)。
        // z は見ている人に向かう方向。z が ±1 に近い星は画面上ではほとんど動かない
        const float z   = 1.0f - 2.0f * (i + 0.5f) / count;
        const float rxy = sqrtf(1.0f - z * z);  // 画面に写ったときの長さ (0〜1)
        const float phi = spin + GOLDEN_ANGLE * i;
        const float speed = speed0 * randf(1.0f - SPEED_JITTER, 1.0f + SPEED_JITTER);
        p->active   = true;
        p->x        = r.x;
        p->y        = r.y;
        p->vx       = cosf(phi) * rxy * speed * wide;
        p->vy       = sinf(phi) * rxy * speed;
        p->age      = 0;
        p->life     = randf(PARTICLE_LIFE_MIN, PARTICLE_LIFE_MAX);
        p->from     = PALETTE[colors[i % nColors]];
        p->to       = changeTo >= 0 ? PALETTE[changeTo] : p->from;
        p->changeAt = changeTo >= 0 ? changeAt : 2.0f;
    }
}

void burst(const Rocket& r) {
    // 低い所で弾けたものほど小さくする (0 = 一番高い, 1 = 一番低い)
    const float lowness = (r.y - BURST_Y_HIGH) / (BURST_Y_LOW - BURST_Y_HIGH);
    const float scale   = 1.0f + (LOW_BURST_SCALE - 1.0f) * lowness;
    const float radius  = randf(RADIUS_MIN, RADIUS_MAX) * scale;
    const float wide   = randf(1.0f, RADIUS_WIDE_MAX);
    const float change = randf(CHANGE_AT_MIN, CHANGE_AT_MAX);
    const uint8_t shellCount = randRange(SHELL_STARS_MIN, SHELL_STARS_MAX);
    const uint8_t coreCount  = randRange(CORE_STARS_MIN, CORE_STARS_MAX);
    const Style style = static_cast<Style>(esp_random() % static_cast<uint8_t>(Style::Count));

    uint8_t shell[3];
    uint8_t core;
    switch (style) {
        case Style::Mixed: {
            // 2〜3 色の星を混ぜて詰める
            const uint8_t n = randRange(2, 3);
            shell[0] = pickColor();
            shell[1] = pickColor(shell[0]);
            shell[2] = pickColor(shell[0], shell[1]);
            scatterSphere(r, shellCount, radius, wide, shell, n, -1, 0);
            break;
        }
        case Style::Core:
            shell[0] = pickColor();
            core     = pickColor(shell[0]);
            scatterSphere(r, shellCount, radius, wide, shell, 1, -1, 0);
            scatterSphere(r, coreCount, radius * CORE_RADIUS, wide, &core, 1, -1, 0);
            break;
        case Style::Change:
            shell[0] = pickColor();
            shell[1] = pickColor(shell[0]);
            scatterSphere(r, shellCount, radius, wide, shell, 1, shell[1], change);
            break;
        case Style::CoreChange:
        default:
            shell[0] = pickColor();
            shell[1] = pickColor(shell[0]);
            core     = pickColor(shell[0], shell[1]);
            scatterSphere(r, shellCount, radius, wide, shell, 1, shell[1], change);
            scatterSphere(r, coreCount, radius * CORE_RADIUS, wide, &core, 1, -1, 0);
            break;
    }
}

void update(float dt) {
    // 打ち上げ玉
    for (Rocket& r : rockets) {
        if (!r.active) {
            continue;
        }
        r.vy += GRAVITY * dt;
        r.y += r.vy * dt;
        // 狙った高さに届いたか、勢いがなくなったら弾ける
        if (r.y <= r.burstY || r.vy >= 0) {
            burst(r);
            r.active = false;
        }
    }
    // 星
    for (Particle& p : particles) {
        if (!p.active) {
            continue;
        }
        p.age += dt;
        if (p.age >= p.life || p.y > H + 1) {
            p.active = false;
            continue;
        }
        // 広がる段階 (0) → 垂れる段階 (1) へなめらかに移す。急に切り替えるとカクッと見える
        float phase = p.age / EXPAND_TIME;
        if (phase > 1.0f) {
            phase = 1.0f;
        }
        phase *= phase;
        const float dragK = EXPAND_DRAG + (FALL_DRAG - EXPAND_DRAG) * phase;
        // expf で減速させると、dt が多少ばらついても進む距離が変わらない
        const float keep = expf(-dragK * dt);
        p.vx *= keep;
        p.vy = p.vy * keep + FALL_GRAVITY * phase * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }
}

// a と b を w (0〜1) の割合で混ぜる
uint8_t mix(uint8_t a, uint8_t b, float w) {
    return static_cast<uint8_t>(a + (b - a) * w);
}

void draw() {
    // 前のコマを暗くする (これが残像になる)
    for (uint8_t y = 0; y < H; y++) {
        for (uint8_t x = 0; x < W; x++) {
            for (uint8_t c = 0; c < 3; c++) {
                canvas[y][x][c] = canvas[y][x][c] * TRAIL_FADE / 256;
            }
        }
    }
    // 打ち上げ玉: 暖かい白の点
    static const uint8_t ROCKET_COLOR[3] = {255, 200, 120};
    constexpr float ROCKET_LEVEL = 0.8f;
    for (const Rocket& r : rockets) {
        if (r.active) {
            addLight(r.x, r.y, ROCKET_COLOR, ROCKET_LEVEL);
        }
    }
    // 星: 弾けた直後は白っぽく → 本来の色 → (変色するものは) 別の色 → 暗くなって消える
    for (const Particle& p : particles) {
        if (!p.active) {
            continue;
        }
        const float t = p.age / p.life;  // 0 → 1
        float w = (t - p.changeAt) / CHANGE_SPAN;  // 変色の進み具合
        w = w < 0 ? 0 : (w > 1 ? 1 : w);
        uint8_t rgb[3] = {mix(p.from.r, p.to.r, w), mix(p.from.g, p.to.g, w),
                          mix(p.from.b, p.to.b, w)};
        if (t < FLASH_TIME) {
            const float f = 1.0f - t / FLASH_TIME;
            for (uint8_t c = 0; c < 3; c++) {
                rgb[c] = mix(rgb[c], 255, f);
            }
        }
        // しばらくは明るいまま広がり、垂れ始めてから消えていく
        float level = STAR_LEVEL;
        if (t > FADE_START) {
            level *= 1.0f - (t - FADE_START) / (1.0f - FADE_START);
        }
        addLight(p.x, p.y, rgb, level);
    }
}

}  // namespace

void reset(uint32_t nowMs) {
    memset(rockets, 0, sizeof(rockets));
    memset(particles, 0, sizeof(particles));
    memset(canvas, 0, sizeof(canvas));
    lastMs       = nowMs;
    nextLaunchMs = nowMs;  // すぐに 1 発目を上げる
}

void render(uint32_t nowMs) {
    float dt = (nowMs - lastMs) / static_cast<float>(MS_PER_SEC);
    lastMs   = nowMs;
    if (dt > MAX_DT) {
        dt = MAX_DT;  // Wi-Fi 処理などで間が空いても、星が一気に飛ばないようにする
    }

    if (static_cast<int32_t>(nowMs - nextLaunchMs) >= 0) {
        launch();
        nextLaunchMs = nowMs + randRange(config::FIREWORKS_LAUNCH_MIN_MS,
                                         config::FIREWORKS_LAUNCH_MAX_MS);
    }
    update(dt);
    draw();

    for (uint8_t y = 0; y < H; y++) {
        for (uint8_t x = 0; x < W; x++) {
            display::setPixel(x, y, {canvas[y][x][0], canvas[y][x][1], canvas[y][x][2]});
        }
    }
}

}  // namespace fireworks
