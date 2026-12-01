# WiFi PixelBoard

ESP32-C3-MINI-1 と SK6812-EC20(7×27 = 189 個)で作る LED 表示板のファームウェアです。

## 配線表

| 信号 | GPIO | 備考 |
|------|------|------|
| LED DATA | GPIO1 | レベル変換 IC 経由で SK6812 へ |
| I2C SDA | GPIO2 | ⚠ ストラッピングピン。内部プルアップのみ → 20kHz で通信 |
| I2C SCL | GPIO3 | 内部プルアップのみ |
| RTC /INT | GPIO0 | RX8900 の 1 秒割り込み(アクティブ L) |
| 押しボタン | GPIO6 | 短押し: 次のモード |
| レバー CCW 小 | GPIO8 | ⚠ ストラッピングピン。輝度ダウン |
| レバー CCW 大 | GPIO7 | (割り当て未定) |
| レバー CW 小 | GPIO4 | 輝度アップ |
| レバー CW 大 | GPIO5 | (割り当て未定) |

LED の並び: 正面から見て**左上が 1 個目**。1 列目は上→下、2 列目は下→上 … の縦ジグザグ。

### 注意
- **GPIO8**: レバーを CCW 小に倒したまま BOOT ボタンを押してリセットすると、書き込みモードに入れないことがあります。書き込み時はレバーを中立に。
- **電流**: USB 給電 1.0A(マイコン込み)に収めるため、ファームウェアが LED 電流を 500mA 以下に自動制限します(`include/config.h`)。

## ビルド・書き込み手順(macOS + VS Code + PlatformIO)

1. VS Code に拡張機能「PlatformIO IDE」をインストール
2. このフォルダを VS Code で開く(初回はツールのダウンロードに数分かかります)
3. 基板を USB-C で Mac に接続
4. 画面下のステータスバーで
   - ✓(Build)… ビルド
   - →(Upload)… 書き込み
   - 🔌(Serial Monitor)… ログ表示(115200bps)

コマンドで行う場合:

```bash
pio run -t upload
```

```bash
pio device monitor
```

### 書き込めないとき
BOOT ボタンを押したままリセット(または USB を挿し直し)→ BOOT を離す → もう一度 Upload。

## 動作確認チェックリスト

### Step 1: LED 1 個点灯 + シリアルログ
- [ ] 書き込み後、**左上の LED 1 個だけ**が 1 秒ごとに 赤 → 緑 → 青 と変わる
- [ ] 他の 188 個は消灯している
- [ ] シリアルモニタに次のようなログが 1 秒ごとに出る
  ```
  [led] LED#0 -> GREEN
  [sys] alive: uptime=5s, free heap=xxxxx bytes, LED est. 3 mA
  ```
- [ ] 色の順番が「赤→緑→青」と違う(例: 緑→赤→青)場合は色順の設定違いなので教えてください
