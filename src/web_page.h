#pragma once
// 設定ページの HTML。外部ファイル (CSS/JS の CDN 等) に頼らない 1 ファイル構成にする。
// AP モードではスマホがインターネットに出られないため。

namespace web_page {

// const char[] はフラッシュ上に置かれ、RAM を消費しない
const char INDEX_HTML[] = R"HTML(<!doctype html>
<html lang="ja">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>PixelBoard 設定</title>
<style>
:root{--bg:#f4f4f6;--card:#fff;--fg:#222;--sub:#666;--accent:#e07b00;--line:#ddd}
@media (prefers-color-scheme:dark){:root{--bg:#15161a;--card:#22242a;--fg:#eee;--sub:#aaa;--line:#3a3c44}}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:var(--bg);color:var(--fg)}
main{max-width:520px;margin:0 auto;padding:16px}
h1{font-size:1.3rem;margin:4px 0 12px}
section{background:var(--card);border-radius:12px;padding:16px;margin-bottom:16px;box-shadow:0 1px 3px #0002}
h2{font-size:1.05rem;margin:0 0 12px}
label{display:block;font-size:.9rem;color:var(--sub);margin:12px 0 4px}
input[type=text],input[type=password]{width:100%;padding:10px;font-size:1rem;border:1px solid var(--line);border-radius:8px;background:var(--bg);color:var(--fg)}
input[type=range]{width:100%}
input[type=color]{width:64px;height:40px;border:none;background:none;padding:0}
.row{display:flex;gap:8px;align-items:center}
.row input[type=text]{flex:1}
button:disabled{opacity:.5}
button{margin-top:16px;width:100%;padding:12px;font-size:1rem;border:none;border-radius:8px;background:var(--accent);color:#fff;font-weight:bold}
button.sub{width:auto;margin-top:0;padding:10px 14px;background:var(--sub)}
.msg{min-height:1.3em;margin-top:8px;font-size:.9rem}
.status{font-size:.9rem;color:var(--sub);word-break:break-all}
.choice{display:flex;flex-wrap:wrap;column-gap:20px}
.choice label{color:var(--fg);font-size:1rem;margin:4px 0}
a.link{display:inline-block;margin-top:10px;color:var(--accent);font-weight:bold}
.note{font-size:.8rem;color:var(--sub);margin-top:6px}
</style>
</head>
<body>
<main>
<h1>PixelBoard 設定</h1>

<section>
<h2>表示</h2>
<label>普段の表示</label>
<div class="choice">
<label><input type="radio" name="homeMode" value="clock"> 時計</label>
<label><input type="radio" name="homeMode" value="message"> メッセージ</label>
<label><input type="radio" name="homeMode" value="life"> ライフゲーム</label>
<label><input type="radio" name="homeMode" value="fireworks"> 花火</label>
</div>

<label>時計の形式 (24 時間表示)</label>
<div class="choice">
<label><input type="radio" name="clockSeconds" value="1"> 12:34:56</label>
<label><input type="radio" name="clockSeconds" value="0"> 12:34</label>
</div>

<label for="message">表示する文字列</label>
<input type="text" id="message" autocomplete="off">
<div class="note">27 ドットに収まれば固定表示、収まらなければスクロールします。<br>
英数字・ひらがな・カタカナ・漢字 (JIS 第一/第二水準)・記号に対応。絵文字は「?」になります。<br>
<span id="bytes"></span></div>

<label>文字の色 (時計・メッセージ・ライフゲーム共通)</label>
<div class="row"><input type="color" id="color"><span id="colorText"></span></div>

<label for="brightness">明るさ: <span id="brightnessText"></span></label>
<input type="range" id="brightness" min="1" max="16" step="1">

<label for="speed">スクロールの速さ: <span id="speedText"></span></label>
<input type="range" id="speed" min="4" max="66" step="1">

<button id="saveDisplay">表示を保存</button>
<div class="msg" id="displayMsg"></div>
</section>

<section>
<h2>Wi-Fi 接続先</h2>
<label for="ssid">ネットワーク名 (SSID)</label>
<div class="row">
<input type="text" id="ssid" list="ssidList" autocomplete="off">
<button class="sub" id="scan" type="button">検索</button>
</div>
<datalist id="ssidList"></datalist>
<label for="password">パスワード</label>
<input type="password" id="password" autocomplete="off">
<button id="saveWifi">保存して再起動</button>
<div class="msg" id="wifiMsg"></div>
<div class="note">再起動後、表示板に IP アドレスが流れます。<br>
同じ Wi-Fi のスマホ・PC から http://pixelboard.local/ でも開けます。</div>
</section>

<section>
<h2>ファームウェア更新</h2>
<div class="note">ビルドした firmware.bin を Wi-Fi 経由で書き込みます (パスワードが必要です)。</div>
<a class="link" href="/update">更新ページを開く</a>
</section>

<section>
<h2>状態</h2>
<div class="status" id="status">-</div>
<div class="note">時刻は Wi-Fi 接続中にインターネット (NTP) から自動で合わせ、<br>
電源が切れている間は RTC が保持します。</div>
</section>
</main>

<script>
const $ = id => document.getElementById(id);

// スクロール速度は「1 ドット進む間隔 [ms]」で保存し、画面では「ドット/秒」で見せる
const msToSpeed = ms => Math.round(1000 / ms);
const speedToMs = s => Math.round(1000 / s);

function radio(name, value) {
  const el = document.querySelector(`input[name=${name}][value="${value}"]`);
  if (el) el.checked = true;
}
const radioValue = name => document.querySelector(`input[name=${name}]:checked`).value;

// 上限はバイト数 (UTF-8)。日本語は 1 文字 3 バイトなので文字数では数えられない
let maxBytes = 512;
const byteLength = t => new TextEncoder().encode(t).length;
function showBytes() {
  const n = byteLength($('message').value);
  $('bytes').textContent = n + ' / ' + maxBytes + ' バイト (日本語は 1 文字 3 バイト)';
  $('bytes').style.color = n > maxBytes ? '#d00' : '';
  $('saveDisplay').disabled = n > maxBytes;
}

function showSpeed() { $('speedText').textContent = $('speed').value + ' ドット/秒'; }
function showBrightness() { $('brightnessText').textContent = $('brightness').value + ' / ' + $('brightness').max; }
function showColor() { $('colorText').textContent = $('color').value.toUpperCase(); }

async function load() {
  const r = await fetch('/api/settings');
  const s = await r.json();
  $('message').value = s.message;
  maxBytes = s.messageMaxBytes;
  $('color').value = s.color.toLowerCase();
  $('brightness').max = s.brightnessMax;
  $('brightness').value = s.brightness;
  $('speed').min = msToSpeed(s.scrollStepMsMax);
  $('speed').max = msToSpeed(s.scrollStepMsMin);
  $('speed').value = msToSpeed(s.scrollStepMs);
  if (!$('ssid').value) $('ssid').value = s.ssid;
  $('status').textContent = s.status;
  radio('homeMode', s.homeMode);
  radio('clockSeconds', s.clockSeconds ? '1' : '0');
  showSpeed(); showBrightness(); showColor(); showBytes();
}

async function post(url, data, msgEl, okText) {
  msgEl.textContent = '送信中…';
  try {
    const r = await fetch(url, { method: 'POST', body: new URLSearchParams(data) });
    const j = await r.json();
    msgEl.textContent = j.ok ? okText : 'エラー: ' + j.error;
    return j.ok;
  } catch (e) {
    msgEl.textContent = '通信エラー: ' + e;
    return false;
  }
}

$('saveDisplay').onclick = () => post('/api/display', {
  message: $('message').value,
  color: $('color').value,
  brightness: $('brightness').value,
  scrollStepMs: speedToMs($('speed').value),
  homeMode: radioValue('homeMode'),
  clockSeconds: radioValue('clockSeconds'),
}, $('displayMsg'), '保存しました');

$('saveWifi').onclick = async () => {
  if (!$('ssid').value) { $('wifiMsg').textContent = 'SSID を入力してください'; return; }
  const ok = await post('/api/wifi', { ssid: $('ssid').value, password: $('password').value },
                        $('wifiMsg'), '保存しました。再起動します…');
  if (ok) $('saveWifi').disabled = true;
};

// 検索は数秒かかるので、完了するまで 1 秒おきに問い合わせる
$('scan').onclick = async () => {
  $('scan').disabled = true;
  $('wifiMsg').textContent = '検索中…';
  for (let i = 0; i < 15; i++) {
    const j = await (await fetch('/api/scan')).json();
    if (!j.scanning) {
      const names = [...new Set(j.networks.map(n => n.ssid).filter(s => s))];
      $('ssidList').innerHTML = '';
      names.forEach(n => { const o = document.createElement('option'); o.value = n; $('ssidList').appendChild(o); });
      $('wifiMsg').textContent = names.length + ' 件見つかりました (SSID 欄をタップして選択)';
      break;
    }
    await new Promise(r => setTimeout(r, 1000));
  }
  $('scan').disabled = false;
};

$('message').oninput = showBytes;
$('speed').oninput = showSpeed;
$('brightness').oninput = showBrightness;
$('color').oninput = showColor;
load();
setInterval(async () => {
  try { const s = await (await fetch('/api/settings')).json(); $('status').textContent = s.status; } catch (e) {}
}, 5000);
</script>
</body>
</html>
)HTML";

// ファームウェア更新ページ (/update)。ログイン後に表示される
const char UPDATE_HTML[] = R"HTML(<!doctype html>
<html lang="ja">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>PixelBoard 更新</title>
<style>
:root{--bg:#f4f4f6;--card:#fff;--fg:#222;--sub:#666;--accent:#e07b00;--line:#ddd}
@media (prefers-color-scheme:dark){:root{--bg:#15161a;--card:#22242a;--fg:#eee;--sub:#aaa;--line:#3a3c44}}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:var(--bg);color:var(--fg)}
main{max-width:520px;margin:0 auto;padding:16px}
h1{font-size:1.3rem;margin:4px 0 12px}
section{background:var(--card);border-radius:12px;padding:16px;margin-bottom:16px;box-shadow:0 1px 3px #0002}
input[type=file]{width:100%;margin:8px 0}
button{margin-top:12px;width:100%;padding:12px;font-size:1rem;border:none;border-radius:8px;background:var(--accent);color:#fff;font-weight:bold}
button:disabled{opacity:.5}
progress{width:100%;height:20px;margin-top:12px}
.msg{min-height:1.3em;margin-top:8px}
.note{font-size:.85rem;color:var(--sub);line-height:1.6}
a{color:var(--accent)}
</style>
</head>
<body>
<main>
<h1>ファームウェア更新</h1>
<section>
<div class="note">
PlatformIO でビルドした <b>.pio/build/pixelboard/firmware.bin</b> を選んで「書き込む」を押してください。<br>
書き込み中は表示板に緑のバーが出ます。完了すると自動で再起動します。<br>
失敗しても今のプログラムは壊れず、そのまま動き続けます。
</div>
<input type="file" id="file" accept=".bin">
<button id="go">書き込む</button>
<progress id="bar" max="100" value="0"></progress>
<div class="msg" id="msg"></div>
</section>
<a href="/">← 設定ページへ戻る</a>
</main>
<script>
const $ = id => document.getElementById(id);
$('go').onclick = () => {
  const f = $('file').files[0];
  if (!f) { $('msg').textContent = 'ファイルを選んでください'; return; }
  if (!f.name.endsWith('.bin')) { $('msg').textContent = '.bin ファイルを選んでください'; return; }
  const fd = new FormData();
  fd.append('firmware', f, f.name);
  const xhr = new XMLHttpRequest();
  xhr.open('POST', '/update');
  xhr.upload.onprogress = e => {
    if (e.lengthComputable) {
      const p = Math.round(e.loaded * 100 / e.total);
      $('bar').value = p;
      $('msg').textContent = '送信中… ' + p + '%';
    }
  };
  xhr.onload = () => {
    let j = {};
    try { j = JSON.parse(xhr.responseText); } catch (e) {}
    if (xhr.status === 200 && j.ok) {
      $('msg').textContent = '書き込み完了。再起動します (約 10 秒後に設定ページへ戻ります)';
      setTimeout(() => location.href = '/', 10000);
    } else {
      $('msg').textContent = '失敗: ' + (j.error || ('HTTP ' + xhr.status));
      $('go').disabled = false;
    }
  };
  xhr.onerror = () => { $('msg').textContent = '通信エラー'; $('go').disabled = false; };
  $('go').disabled = true;
  xhr.send(fd);
};
</script>
</body>
</html>
)HTML";

}  // namespace web_page
