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
constexpr float GRAVITY          = 7.0f;   // 下向きの加速度 [px/s^2]
constexpr float ROCKET_SPEED_MIN = 7.0f;   // 打ち上げの初速 [px/s] (上向き)
constexpr float ROCKET_SPEED_MAX = 10.0f;
constexpr float BURST_SPEED_MIN  = 3.5f;   // 弾けた粒の速さ [px/s]
constexpr float BURST_SPEED_MAX  = 8.0f;
constexpr float PARTICLE_LIFE_MIN = 0.7f;  // 粒が光っている時間 [s]
constexpr float PARTICLE_LIFE_MAX = 1.5f;
constexpr float AIR_DRAG         = 1.5f;   // 空気抵抗 (速さが毎秒この割合で減る)
constexpr float MAX_DT           = 0.05f;  // 処理が遅れても 1 回に進める時間の上限 [s]

constexpr uint8_t PARTICLES_PER_BURST_MIN = 14;
constexpr uint8_t PARTICLES_PER_BURST_MAX = 24;
constexpr uint8_t MAX_PARTICLES           = 80;

// 残像: 毎コマ、前のコマの明るさにこの値 /256 を掛ける (小さいほど残像が短い)
constexpr uint16_t TRAIL_FADE = 190;

constexpr float TWO_PI_F   = 6.2831853f;
constexpr uint32_t MS_PER_SEC = 1000;

struct Rocket {
    bool  active;
    float x, y;       // 位置
    float vy;         // 縦の速さ (負 = 上向き)
    float burstY;     // この高さまで上がったら弾ける
    uint8_t hue;      // 弾けたときの色
};

struct Particle {
    bool  active;
    float x, y, vx, vy;
    float age, life;  // 経過時間と寿命 [s]
    uint8_t hue;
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

// 色相 (0〜255) → 鮮やかな色
void hueToRgb(uint8_t hue, uint8_t rgb[3]) {
    constexpr uint8_t SECTOR = 85;
    constexpr uint8_t FULL   = 255;
    if (hue < SECTOR) {
        rgb[0] = FULL - hue * 3; rgb[1] = hue * 3; rgb[2] = 0;
    } else if (hue < SECTOR * 2) {
        hue -= SECTOR;
        rgb[0] = 0; rgb[1] = FULL - hue * 3; rgb[2] = hue * 3;
    } else {
        hue -= SECTOR * 2;
        rgb[0] = hue * 3; rgb[1] = 0; rgb[2] = FULL - hue * 3;
    }
}

// 光を足し合わせる (粒が重なると明るくなる。255 で頭打ち)
void addLight(float fx, float fy, const uint8_t rgb[3], uint8_t level) {
    const int x = static_cast<int>(lroundf(fx));
    const int y = static_cast<int>(lroundf(fy));
    if (x < 0 || y < 0 || x >= W || y >= H) {
        return;
    }
    for (uint8_t c = 0; c < 3; c++) {
        const uint16_t v = canvas[y][x][c] + rgb[c] * level / 255;
        canvas[y][x][c] = v > 255 ? 255 : v;
    }
}

void launch() {
    for (Rocket& r : rockets) {
        if (!r.active) {
            r.active = true;
            r.x      = randf(2, W - 3);
            r.y      = H - 1;
            r.vy     = -randf(ROCKET_SPEED_MIN, ROCKET_SPEED_MAX);
            r.burstY = randf(1.0f, 3.0f);  // 画面の中ほどより上で弾ける (上下に広がる余地を残す)
            r.hue    = static_cast<uint8_t>(esp_random());
            return;
        }
    }
}

void burst(const Rocket& r) {
    const uint8_t count = randRange(PARTICLES_PER_BURST_MIN, PARTICLES_PER_BURST_MAX);
    // 横長の画面なので、横方向に少し広げると見栄えが良い
    constexpr float WIDE = 1.8f;
    uint8_t made = 0;
    for (Particle& p : particles) {
        if (made >= count) {
            break;
        }
        if (p.active) {
            continue;
        }
        const float angle = randf(0, TWO_PI_F);
        const float speed = randf(BURST_SPEED_MIN, BURST_SPEED_MAX);
        p.active = true;
        p.x      = r.x;
        p.y      = r.y;
        p.vx     = cosf(angle) * speed * WIDE;
        p.vy     = sinf(angle) * speed;
        p.age    = 0;
        p.life   = randf(PARTICLE_LIFE_MIN, PARTICLE_LIFE_MAX);
        // 少しだけ色をばらつかせて、単色より華やかにする
        constexpr int HUE_JITTER = 12;
        p.hue = static_cast<uint8_t>(r.hue + static_cast<int>(randf(-HUE_JITTER, HUE_JITTER)));
        made++;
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
    // 光の粒
    const float drag = 1.0f - AIR_DRAG * dt;
    for (Particle& p : particles) {
        if (!p.active) {
            continue;
        }
        p.age += dt;
        if (p.age >= p.life || p.y > H + 1) {
            p.active = false;
            continue;
        }
        p.vx *= drag;
        p.vy = p.vy * drag + GRAVITY * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }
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
    constexpr uint8_t ROCKET_LEVEL = 200;
    for (const Rocket& r : rockets) {
        if (r.active) {
            addLight(r.x, r.y, ROCKET_COLOR, ROCKET_LEVEL);
        }
    }
    // 粒: 弾けた直後は白っぽく、だんだん本来の色になりながら暗くなる
    for (const Particle& p : particles) {
        if (!p.active) {
            continue;
        }
        const float t = p.age / p.life;  // 0 → 1
        uint8_t rgb[3];
        hueToRgb(p.hue, rgb);
        constexpr float FLASH_TIME = 0.15f;  // 白く光る時間の割合
        if (t < FLASH_TIME) {
            const float w = 1.0f - t / FLASH_TIME;
            for (uint8_t c = 0; c < 3; c++) {
                rgb[c] = static_cast<uint8_t>(rgb[c] + (255 - rgb[c]) * w);
            }
        }
        const uint8_t level = static_cast<uint8_t>(255 * (1.0f - t));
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
        dt = MAX_DT;  // Wi-Fi 処理などで間が空いても、粒が一気に飛ばないようにする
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
