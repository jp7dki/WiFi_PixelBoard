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
<label><input type="radio" name="homeMode" value="snow"> 雪</label>
<label><input type="radio" name="homeMode" value="drawing"> お絵かき</label>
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
<h2>お絵かき</h2>
<div class="note">27×7 のマスに指でなぞって描くと、表示板にすぐ映ります。描いた絵は電源を切っても残ります。</div>
<a class="link" href="/draw">お絵かきページを開く</a>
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

// お絵かきページ。指でなぞると描け、描いた結果は少しまとめてから表示板へ送る
// (1 マスごとに送ると通信が詰まるため)
const char DRAW_HTML[] = R"HTML(<!doctype html>
<html lang="ja">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>PixelBoard お絵かき</title>
<style>
:root{--bg:#f4f4f6;--card:#fff;--fg:#222;--sub:#666;--accent:#e07b00;--line:#ddd}
@media (prefers-color-scheme:dark){:root{--bg:#15161a;--card:#22242a;--fg:#eee;--sub:#aaa;--line:#3a3c44}}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:var(--bg);color:var(--fg)}
main{max-width:760px;margin:0 auto;padding:16px}
h1{font-size:1.3rem;margin:4px 0 12px}
section{background:var(--card);border-radius:12px;padding:12px;margin-bottom:16px;box-shadow:0 1px 3px #0002}
#grid{display:grid;grid-template-columns:repeat(27,1fr);gap:2px;background:#000;padding:4px;border-radius:6px;touch-action:none;user-select:none;-webkit-user-select:none}
#grid div{aspect-ratio:1;border-radius:2px;background:#111}
.palette{display:flex;flex-wrap:wrap;gap:8px;margin-top:12px;align-items:center}
.sw{flex:none;width:36px;height:36px;border-radius:50%;border:1px solid var(--line);padding:0;margin:0}
.sw.on{outline:3px solid var(--fg);outline-offset:2px}
.eraser{background:repeating-linear-gradient(45deg,#888 0 4px,#ccc 4px 8px)}
input[type=color]{width:44px;height:40px;border:none;background:none;padding:0}
.tools{display:flex;gap:8px;margin-top:12px}
.tools button{flex:1;padding:12px;font-size:1rem;border:none;border-radius:8px;background:var(--sub);color:#fff;font-weight:bold}
.tools button.on{background:var(--accent)}
.msg{min-height:1.3em;margin-top:8px;font-size:.9rem;color:var(--sub)}
a{color:var(--accent);font-weight:bold}
</style>
</head>
<body>
<main>
<h1>お絵かき</h1>
<section>
<div id="grid"></div>
<div class="palette" id="palette"></div>
<div class="tools">
<button id="pen" class="on" type="button">ペン</button>
<button id="fill" type="button">塗りつぶし</button>
<button id="clear" type="button">全部消す</button>
</div>
<div class="msg" id="msg">読み込み中…</div>
</section>
<a href="/">← 設定ページに戻る</a>
</main>
<script>
const W = 27, H = 7;
const SEND_DELAY_MS = 120;   // なぞっている間はこの間隔でまとめて送る
const COLORS = ['#ff0000','#ff8000','#ffff00','#00ff00','#00ffff','#0040ff','#ff00ff','#ffffff'];
const BLACK = '#000000';
let pixels = new Array(W * H).fill(BLACK);
let color = COLORS[0];
let tool = 'pen';          // 'pen' か 'fill'
let drawing = false;
let sendTimer = null, sending = false, dirty = false;
const $ = id => document.getElementById(id);
const grid = $('grid');
const cells = [];

// 表示用の色 (真っ黒はマスが見えなくなるので少しだけ明るく)
function cellBg(c) { return c === BLACK ? '#111' : c; }

for (let i = 0; i < W * H; i++) {
  const d = document.createElement('div');
  d.dataset.i = i;
  grid.appendChild(d);
  cells.push(d);
}
function paintCell(i) { cells[i].style.background = cellBg(pixels[i]); }
function paintAll() { for (let i = 0; i < W * H; i++) paintCell(i); }

// パレット
const swatches = [];
function addSwatch(c, extraClass) {
  const b = document.createElement('button');
  b.type = 'button';
  b.className = 'sw ' + (extraClass || '');
  if (!extraClass) b.style.background = c;
  b.title = c === BLACK ? '消しゴム' : c;
  b.onclick = () => selectColor(c, b);
  $('palette').appendChild(b);
  swatches.push(b);
  return b;
}
function selectColor(c, btn) {
  color = c;
  swatches.forEach(s => s.classList.toggle('on', s === btn));
}
COLORS.forEach(c => addSwatch(c));
const eraser = addSwatch(BLACK, 'eraser');
const picker = document.createElement('input');
picker.type = 'color';
picker.value = '#ff8000';
picker.title = '好きな色';
picker.oninput = () => selectColor(picker.value, null);
$('palette').appendChild(picker);
selectColor(COLORS[0], swatches[0]);

function setTool(t) {
  tool = t;
  $('pen').classList.toggle('on', t === 'pen');
  $('fill').classList.toggle('on', t === 'fill');
}
$('pen').onclick = () => setTool('pen');
$('fill').onclick = () => setTool('fill');
$('clear').onclick = () => {
  if (!confirm('全部消しますか?')) return;
  pixels.fill(BLACK);
  paintAll();
  scheduleSend();
};

// 指の位置からマス番号を求める (なぞったときに要素の境目でも取りこぼさないよう座標で計算)
function cellAt(ev) {
  const r = grid.getBoundingClientRect();
  const x = Math.floor((ev.clientX - r.left) / r.width * W);
  const y = Math.floor((ev.clientY - r.top) / r.height * H);
  if (x < 0 || x >= W || y < 0 || y >= H) return -1;
  return y * W + x;
}
function plot(i) {
  if (i < 0 || pixels[i] === color) return;
  pixels[i] = color;
  paintCell(i);
  scheduleSend();
}
// 同じ色でつながった部分を塗る
function floodFill(start) {
  const from = pixels[start];
  if (from === color) return;
  const stack = [start];
  while (stack.length) {
    const i = stack.pop();
    if (pixels[i] !== from) continue;
    pixels[i] = color;
    const x = i % W, y = (i / W) | 0;
    if (x > 0) stack.push(i - 1);
    if (x < W - 1) stack.push(i + 1);
    if (y > 0) stack.push(i - W);
    if (y < H - 1) stack.push(i + W);
  }
  paintAll();
  scheduleSend();
}
grid.addEventListener('pointerdown', ev => {
  ev.preventDefault();
  const i = cellAt(ev);
  if (tool === 'fill') { if (i >= 0) floodFill(i); return; }
  drawing = true;
  grid.setPointerCapture(ev.pointerId);
  plot(i);
});
grid.addEventListener('pointermove', ev => { if (drawing) plot(cellAt(ev)); });
['pointerup', 'pointercancel'].forEach(t => grid.addEventListener(t, () => { drawing = false; }));

// 送信: 変更が続く間は SEND_DELAY_MS ごとにまとめ、送信中に変わった分は送信後にもう一度送る
function scheduleSend() {
  dirty = true;
  if (!sendTimer) sendTimer = setTimeout(send, SEND_DELAY_MS);
}
async function send() {
  sendTimer = null;
  if (sending) return;
  sending = true;
  dirty = false;
  const hex = pixels.map(c => c.slice(1)).join('');
  try {
    const r = await fetch('/api/draw', {method: 'POST', body: new URLSearchParams({pixels: hex})});
    $('msg').textContent = r.ok ? '表示板に反映しました' : '送信できませんでした (' + r.status + ')';
  } catch (e) {
    $('msg').textContent = '送信できませんでした。Wi-Fi を確認してください';
  }
  sending = false;
  if (dirty) scheduleSend();
}

// 表示板に保存されている絵を読み込む
fetch('/api/draw').then(r => r.json()).then(d => {
  for (let i = 0; i < W * H; i++) pixels[i] = '#' + d.pixels.substr(i * 6, 6).toLowerCase();
  paintAll();
  $('msg').textContent = 'マスをなぞって描いてください';
}).catch(() => { paintAll(); $('msg').textContent = '絵を読み込めませんでした'; });
</script>
</body>
</html>
)HTML";

}  // namespace web_page
