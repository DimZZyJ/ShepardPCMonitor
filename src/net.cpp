#include "net.h"
#include "config.h"
#include "json_lite.h"
#include "sprites.h"
#include "ui_settings.h"
#include <algorithm>
#include <esp_system.h>
#include <esp_wifi.h>
#include <time.h>

namespace {

const char CONTROL_PAGE[] PROGMEM = R"HTML(
<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Shepard Display</title>
<style>
body{font-family:sans-serif;background:#12151c;color:#e8eef7;margin:0;padding:16px}
h1{font-size:18px;color:#4fd6ff;margin:0 0 4px}
#state{font-size:13px;color:#91a0b5;margin-bottom:14px}
textarea{width:100%;height:110px;box-sizing:border-box;background:#1d2430;color:#e8eef7;
 border:1px solid #33405a;border-radius:6px;padding:10px;font-size:15px}
.row{display:flex;gap:8px;margin-top:10px;flex-wrap:wrap}
button,a.btn{background:#2563a6;color:#fff;border:0;border-radius:6px;padding:10px 14px;
 cursor:pointer;text-decoration:none;font-size:14px}
button.secondary,a.btn.secondary{background:#394356}
label.color{display:flex;align-items:center;gap:8px;font-size:14px;color:#91a0b5;
 background:#394356;border-radius:6px;padding:0 14px;cursor:pointer}
input[type=color]{width:40px;height:34px;padding:0;border:1px solid #33405a;border-radius:4px;
 background:none;cursor:pointer}
</style>
</head>
<body>
<h1>Shepard Display</h1>
<div id="state">Соединение...</div>
<textarea id="msg" placeholder="Введите текст и нажмите «Отправить»"></textarea>
<div class="row">
  <button onclick="send()">Отправить</button>
  <button class="secondary" onclick="sendCmd(JSON.stringify({clear:true}))">Очистить</button>
  <label class="color">Цвет текста <input type="color" id="color" value="#ffffff"></label>
  <a class="btn secondary" href="/ui">Оформление</a>
  <a class="btn secondary" href="/wifi">Wi-Fi</a>
</div>
<script>
const state = document.getElementById('state');
const msg = document.getElementById('msg');
const ws = new WebSocket('ws://' + location.hostname + ':81/');
ws.onopen = () => state.textContent = 'Подключено к ' + location.hostname;
ws.onclose = () => state.textContent = 'Нет соединения';
ws.onerror = () => state.textContent = 'Ошибка WebSocket';
function sendCmd(s){ if (ws.readyState === 1) ws.send(s); }
document.getElementById('color').addEventListener('change', e => {
  sendCmd(JSON.stringify({color: e.target.value}));
  msg.style.color = e.target.value;
});
function send(){
  const text = msg.value;
  if (!text) return;
  sendCmd(JSON.stringify({text: text}));
  msg.select();
}
msg.addEventListener('keydown', e => {
  if (e.ctrlKey && e.key === 'Enter') send();
});
</script>
</body>
</html>
)HTML";

const char SETUP_PAGE[] PROGMEM = R"HTML(
<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Wi-Fi — Shepard Display</title>
<style>
body{font-family:sans-serif;background:#12151c;color:#e8eef7;margin:0;padding:16px;max-width:520px}
h1{font-size:18px;color:#4fd6ff;margin:0 0 2px}
h2{font-size:15px;color:#91a0b5;font-weight:normal;margin:0 0 14px}
.card{background:#1a202b;border:1px solid #2c374a;border-radius:8px;padding:12px;margin-bottom:12px}
.status{font-size:13px;color:#b8c6da;margin-bottom:12px;min-height:18px}
.status.ok{color:#5ce08a}.status.err{color:#ff7b72}
button{background:#2563a6;color:#fff;border:0;border-radius:6px;padding:10px 14px;
 cursor:pointer;font-size:14px}
button.secondary{background:#394356}
label{display:block;font-size:13px;color:#91a0b5;margin:10px 0 4px}
input{width:100%;box-sizing:border-box;background:#121722;color:#e8eef7;border:1px solid #33405a;
 border-radius:6px;padding:10px;font-size:15px}
.checkbox{display:flex;align-items:center;gap:8px;margin:8px 0}
.checkbox input{width:auto}
#nets{display:flex;flex-direction:column;gap:6px;margin-top:10px}
button.net{background:#232c3a;text-align:left;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
button.net.sel{background:#2563a6}
.hint{font-size:12px;color:#71829a;line-height:1.5}
a{color:#4fd6ff}
</style>
</head>
<body>
<h1>Shepard Display</h1>
<h2>Настройка Wi-Fi</h2>
<div id="status" class="status">Загрузка...</div>

<div class="card">
  <button id="rescan" class="secondary" type="button">Обновить список сетей</button>
  <div id="nets"></div>
</div>

<div class="card">
  <label for="ssid">Сеть (SSID)</label>
  <input id="ssid" maxlength="32" autocomplete="off" placeholder="Выберите сеть или введите вручную">
  <label for="pass">Пароль</label>
  <input id="pass" type="password" maxlength="63" autocomplete="new-password">
  <div class="checkbox"><input id="show" type="checkbox"><span>Показать пароль</span></div>
  <div class="row">
    <button id="connectBtn" type="button">Подключиться</button>
    <button id="forgetBtn" class="secondary" type="button">Забыть сеть</button>
  </div>
</div>

<p class="hint">
  Для первой настройки подключитесь к точке доступа <b id="apSsid">Shepard-Setup</b>,
  затем откройте <b id="apIp">http://192.168.4.1/</b>.<br>
  После подключения устройство покажет новый IP на экране и останется доступно по
  <b>http://&lt;ip&gt;/</b>. Сменить сеть можно на этой же странице.
</p>

<script>
const $ = id => document.getElementById(id);
function setStatus(text, kind){ $('status').textContent = text; $('status').className = 'status ' + (kind || ''); }

async function scan(){
  setStatus('Сканирование сетей...');
  try {
    const r = await fetch('/scan');
    const data = await r.json();
    if (!Array.isArray(data)) {
      if (data.status === 'busy') { setStatus('Сейчас идёт подключение, попробуйте позже', 'err'); return; }
      setStatus('Сканирование сетей...');
      setTimeout(scan, 1200);
      return;
    }
    const nets = data;
    const list = $('nets');
    list.innerHTML = '';
    if (!nets.length) { setStatus('Сети не найдены. Введите SSID вручную.', 'err'); return; }
    nets.forEach(n => {
      const b = document.createElement('button');
      b.type = 'button'; b.className = 'net';
      b.textContent = (n.secured ? '[пасс] ' : '') + n.ssid + '  ' + n.rssi + ' dBm';
      b.onclick = () => {
        $('ssid').value = n.ssid;
        $('pass').value = '';
        list.querySelectorAll('button').forEach(x => x.classList.remove('sel'));
        b.classList.add('sel');
      };
      list.appendChild(b);
    });
    setStatus('Найдено сетей: ' + nets.length, 'ok');
  } catch (e) { setStatus('Не удалось просканировать сети', 'err'); }
}

async function connect(){
  const ssid = $('ssid').value.trim();
  if (!ssid) { setStatus('Выберите сеть или введите SSID', 'err'); return; }
  setStatus('Подключение к ' + ssid + '...');
  const body = new URLSearchParams();
  body.set('ssid', ssid);
  body.set('pass', $('pass').value);
  try {
    await fetch('/connect', {method: 'POST', body: body});
    setTimeout(poll, 800);
  } catch (e) { setStatus('Нет связи с устройством', 'err'); }
}

async function poll(){
  try {
    const s = await (await fetch('/status')).json();
    $('apSsid').textContent = s.ap;
    $('apIp').textContent = 'http://' + s.apIp + '/';
    if (s.state === 'connecting') { setTimeout(poll, 1200); return; }
    if (s.state === 'connected') {
      setStatus('Подключено! IP: ' + s.ip + ' — откройте http://' + s.ip + '/', 'ok');
      return;
    }
    if (s.message) setStatus(s.message, 'err');
  } catch (e) { setStatus('Нет связи с устройством', 'err'); }
}

async function forget(){
  if (!confirm('Забыть сохранённую сеть и включить точку доступа?')) return;
  try {
    await fetch('/forget', {method: 'POST'});
    setStatus('Сеть забыта, включена точка доступа Shepard-Setup', 'ok');
    setTimeout(scan, 1000);
  } catch (e) { setStatus('Нет связи с устройством', 'err'); }
}

$('show').onchange = e => { $('pass').type = e.target.checked ? 'text' : 'password'; };
$('rescan').onclick = scan;
$('connectBtn').onclick = connect;
$('forgetBtn').onclick = forget;
scan();
poll();
</script>
</body>
</html>
)HTML";

const char UI_PAGE[] PROGMEM = R"HTML(
<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Оформление — Shepard Display</title>
<style>
body{font-family:sans-serif;background:#12151c;color:#e8eef7;margin:0;padding:16px}
h1{font-size:18px;color:#4fd6ff;margin:0 0 4px}
#state{font-size:13px;color:#91a0b5;margin-bottom:14px}
.wrap{display:flex;gap:16px;flex-wrap:wrap;align-items:flex-start}
.col{display:flex;flex-direction:column;gap:12px;min-width:340px;flex:1}
.card{background:#1a202b;border:1px solid #2c374a;border-radius:8px;padding:12px}
.card b{display:block;font-size:14px;color:#b8c6da;margin-bottom:8px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:8px 14px}
label.f{display:flex;align-items:center;gap:8px;font-size:13px;color:#91a0b5}
label.f input[type=color]{width:44px;height:28px;padding:0;border:1px solid #33405a;
 border-radius:4px;background:none;cursor:pointer}
label.f input[type=text]{flex:1;background:#121722;color:#e8eef7;border:1px solid #33405a;
 border-radius:6px;padding:6px 8px;font-size:14px;min-width:0}
select,input[type=range]{background:#121722;color:#e8eef7;border:1px solid #33405a;
 border-radius:6px;padding:6px;font-size:14px}
input[type=file]{font-size:13px;color:#91a0b5;max-width:100%}
.row{display:flex;gap:10px;align-items:center;flex-wrap:wrap;margin:8px 0}
.checkbox{display:flex;align-items:center;gap:6px;font-size:13px;color:#91a0b5}
button{background:#2563a6;color:#fff;border:0;border-radius:6px;padding:9px 14px;
 cursor:pointer;font-size:14px}
button.secondary{background:#394356}
canvas#prev{border:1px solid #2c374a;border-radius:6px;image-rendering:pixelated;background:#000;max-width:100%;height:auto}
.hint{font-size:12px;color:#71829a;line-height:1.5}
#prog{font-size:12px;color:#5ce08a}
</style>
</head>
<body>
<h1>Оформление экрана</h1>
<div id="state">Соединение...</div>
<a class="btn" href="/" style="color:#4fd6ff;font-size:13px">← Текст</a>

<div class="wrap">
<div class="col">
  <div class="card">
    <b>Предпросмотр (1:1)</b>
    <canvas id="prev" width="320" height="240"></canvas>
    <div class="hint">Настройки применяются к плате сразу при изменении.</div>
  </div>
  <div class="card">
    <b>Фон экрана</b>
    <div class="row">
      <label class="checkbox"><input type="checkbox" id="bgEn">Включить фон</label>
      <label class="checkbox">Слот <select id="bgSlot"></select></label>
    </div>
    <input type="file" id="bgFile" accept="image/*">
    <div class="row">
      <label class="f">Яркость <input type="range" id="bright" min="20" max="100" value="50">
        <span id="brightVal">70%</span></label>
    </div>
    <div class="row"><button id="bgUp">Загрузить фон</button><span id="prog"></span></div>
  </div>
  <div class="card">
    <b>Иконки (логотип шапки)</b>
    <div class="row">
      <label class="checkbox">Слот <select id="icSlot"></select></label>
      <label class="checkbox">Размер
        <select id="icSize"><option>16</option><option>24</option><option>32</option></select>
      </label>
    </div>
    <input type="file" id="icFile" accept="image/*">
    <div class="row"><button id="icUp">Загрузить иконку</button></div>
    <div class="row">
      <label class="f">Логотип в шапке
        <select id="logo"><option value="-1">— нет —</option></select>
      </label>
    </div>
  </div>
  <div class="row">
    <button class="secondary" id="reset">Сбросить оформление</button>
    <a class="btn secondary" href="/wifi" style="text-decoration:none">Wi-Fi</a>
  </div>
</div>

<div class="col">
  <div class="card">
    <b>Тема</b>
    <div class="grid">
      <label class="f">Фон <input type="color" id="cBg"></label>
      <label class="f">Панель <input type="color" id="cPanel"></label>
      <label class="f">Панель 2 <input type="color" id="cPanel2"></label>
      <label class="f">Текст <input type="color" id="cText"></label>
      <label class="f">Тусклый <input type="color" id="cDim"></label>
      <label class="f">Акцент <input type="color" id="cAccent"></label>
      <label class="f">Дорожка шкалы <input type="color" id="cTrack"></label>
    </div>
  </div>
  <div class="card">
    <b>Раскладка монитора</b>
    <div class="row">
      <label class="checkbox"><input type="checkbox" id="gridEnabled">Сетка</label>
      <label class="f">Колонки сетки <input id="gridColumns" type="number" min="1" max="4" value="2"></label>
      <label class="f">Строки (0 — авто) <input id="gridRows" type="number" min="0" max="10" value="0"></label>
      <label class="f">Зазор <input id="gridGap" type="number" min="0" max="16" value="4"></label>
      <label class="f">Отступ <input id="gridMargin" type="number" min="0" max="16" value="4"></label>
    </div>
    <div class="hint">Настройте сетку и нажмите «Разместить автоматически». При перетаскивании карточки примагничиваются к ячейкам. «Ручное размещение» отключает привязку.</div>
    <div class="row">
      <label class="checkbox"><input type="checkbox" id="custom">Ручное размещение</label>
      <button id="arrange" type="button">Разместить автоматически</button>
      <button id="refreshMetrics" type="button">Обновить показатели</button>
    </div>
    <div class="hint">Подключите ПК-клиент и отправьте показатели. Выберите карточку на превью и перетаскивайте её. Координаты и размеры — в пикселях экрана. Последняя карточка рисуется поверх предыдущих.</div>
    <div class="row">
      <label class="f">Показатель <select id="metricPick"></select></label>
      <label class="f">X <input id="mx" type="number" min="0" max="319"></label>
      <label class="f">Y <input id="my" type="number" min="0" max="319"></label>
      <label class="f">Ширина <input id="mw" type="number" min="64" max="320"></label>
      <label class="f">Высота <input id="mh" type="number" min="20" max="320"></label>
    </div>
    <div class="row">
      <label class="f">Колонки
        <select id="columns"><option value="1">1</option><option value="2">2</option></select>
      </label>
      <label class="f">Стиль строки
        <select id="rowStyle">
          <option value="bar">Текст + полоса</option>
          <option value="big">Крупное число</option>
        </select>
      </label>
    </div>
  </div>
  <div class="card">
    <b>Поворот экрана</b>
    <div class="row">
      <label class="f">Углы
        <select id="dRot">
          <option value="0">0° (320×240)</option>
          <option value="90">90° (240×320)</option>
          <option value="180">180° (320×240)</option>
          <option value="270">270° (240×320)</option>
        </select>
      </label>
    </div>
    <div class="hint">Поворот применяется ко всему изображению на дисплее.
      Фон под 90°/270° нужно загрузить заново — под размер 240×320.</div>
  </div>
    <div class="card">
    <b>Шапка</b>
    <div class="row">
      <label class="checkbox"><input type="checkbox" id="hEn">Показывать</label>
      <label class="checkbox"><input type="checkbox" id="hShowTitle">Показывать заголовок</label>
      <label class="checkbox"><input type="checkbox" id="hIp">IP</label>
      <label class="checkbox"><input type="checkbox" id="hCl">Клиенты WS</label>
      <label class="checkbox"><input type="checkbox" id="hTime">Время</label>
    </div>
    <label class="f">Заголовок <input type="text" id="hTitle" maxlength="24"></label>
    <div class="row" style="margin-top:8px">
      <label class="f">Часовой пояс
        <select id="tz">
          <option value="UTC0">UTC (UTC0)</option>
          <option value="MSK-3">Москва (MSK-3, UTC+3)</option>
          <option value="EET-2EEST,M3.5.0/3,M10.5.0/4">Киев/Вост. Европа (EET-2)</option>
          <option value="SAMT-4">Самара (SAMT-4, UTC+4)</option>
          <option value="YEKT-5">Екатеринбург (YEKT-5, UTC+5)</option>
          <option value="OMST-6">Омск (OMST-6, UTC+6)</option>
          <option value="KRAT-7">Красноярск (KRAT-7, UTC+7)</option>
          <option value="IRKT-8">Иркутск (IRKT-8, UTC+8)</option>
          <option value="VLAT-10">Владивосток (VLAT-10, UTC+10)</option>
          <option value="CET-1CEST,M3.5.0,M10.5.0/3">Центр. Европа (CET-1)</option>
          <option value="GMT0BST,M3.5.0/1,M10.5.0">Лондон (GMT/BST)</option>
          <option value="EST5EDT,M3.2.0,M11.1.0">US Eastern (EST5EDT)</option>
          <option value="PST8PDT,M3.2.0,M11.1.0">US Pacific (PST8PDT)</option>
        </select>
      </label>
    </div>
    <div class="hint">Время берётся по NTP после подключения к Wi-Fi. POSIX TZ: для UTC+3 указывайте <code>MSK-3</code> (знак обратный).</div>
  </div>
  <div class="card">
    <b>Текстовый режим</b>
    <div class="row">
      <label class="f">Цвет сообщений <input type="color" id="dFg"></label>
      <label class="f">Масштаб
        <select id="dScale"><option value="1">1</option><option value="2">2</option></select>
      </label>
    </div>
    <div class="hint">Фон текстового экрана — «Фон» из темы, поверх него работает изображение.</div>
  </div>
</div>
</div>

<script>
const $ = id => document.getElementById(id);
const state = $('state');
const S = {
  theme:{bg:'#000000',panel:'#102020',panel2:'#1a4040',text:'#ffffff',dim:'#828282',
         accent:'#00ffff',track:'#1a4040'},
  layout:{columns:1,rowStyle:'bar',custom:false,items:[],grid:{enabled:false,columns:2,rows:0,gap:4,margin:4}},
  header:{enabled:true,title:'PC Monitor',showTitle:true,showIp:true,showClients:true,showTime:false,timeZone:'UTC0',logo:-1},
  display:{fg:'#ffffff',scale:1,rotation:0},
  background:{enabled:false,slot:0}
};
let have = {bg:[false,false,false,false], icon:[false,false,false,false,false,false,false,false]};
const bgImgs = {}, icImgs = {};
let spriteWait = null;
let metrics = [], selected = '', drag = null;
function headerHeight(){
  const h=S.header;
  if(!h.enabled)return 0;
  const rows=(h.showTitle!==false && h.title ? 1 : 0)+(h.showIp || h.showClients || h.showTime ? 1 : 0);
  return h.logo>=0?35:(rows?3+16*rows:0);
}
function gridGeometry(){
  const [W,H]=screenSize(), g=S.layout.grid, top=headerHeight();
  const maxRows=Math.max(1,Math.floor((H-top-2*g.margin+g.gap)/(20+g.gap)));
  const maxCols=Math.max(1,Math.floor((W-2*g.margin+g.gap)/(64+g.gap)));
  const columns=Math.max(1,Math.min(maxCols,Math.max(g.columns,Math.ceil(metrics.length/maxRows))));
  const rows=Math.max(1,Math.min(maxRows,Math.max(g.rows,Math.ceil(metrics.length/columns))));
  return {columns,rows,w:Math.floor((W-2*g.margin-(columns-1)*g.gap)/columns),
    h:Math.floor((H-top-2*g.margin-(rows-1)*g.gap)/rows),top};
}
function snapRect(p){
  if(!S.layout.grid.enabled || S.layout.custom)return;
  const g=gridGeometry(),s=S.layout.grid;
  const col=Math.max(0,Math.min(g.columns-1,Math.round((p.x-s.margin)/(g.w+s.gap))));
  const row=Math.max(0,Math.min(g.rows-1,Math.round((p.y-g.top-s.margin)/(g.h+s.gap))));
  p.x=s.margin+col*(g.w+s.gap);p.y=g.top+s.margin+row*(g.h+s.gap);p.w=g.w;p.h=g.h;
}
function rectFor(m, i){
  const [W,H] = screenSize(), hh = headerHeight(), top = hh ? hh + 3 : 2;
  const cols = S.layout.columns === 2 && metrics.length > 1 ? 2 : 1;
  const rh = Math.max(20, Math.min(S.layout.rowStyle === 'big' ? H : 30,
    Math.floor((H-top-2)/Math.max(1,Math.ceil(metrics.length/cols)))));
  const cw = cols === 2 ? Math.floor((W-12)/2) : W-8;
  const saved = (S.layout.custom || S.layout.grid.enabled) && S.layout.items.find(p => p.key === m.key);
  const p = saved ? {...saved} : {key:m.key,x:4+(i%cols)*(cw+4),y:top+Math.floor(i/cols)*rh,w:cw,h:rh};
  if (!saved && S.layout.grid.enabled) {
    const g=gridGeometry(), s=S.layout.grid;
    p.x=s.margin+(i%g.columns)*(g.w+s.gap);p.y=g.top+s.margin+Math.floor(i/g.columns)*(g.h+s.gap);p.w=g.w;p.h=g.h;
  }
  if(!S.layout.custom && S.layout.grid.enabled)snapRect(p);
  p.w = Math.max(64, Math.min(W,p.w)); p.h = Math.max(20,Math.min(H-headerHeight(),p.h));
  p.x = Math.max(0,Math.min(W-p.w,p.x)); p.y = Math.max(headerHeight(),Math.min(H-p.h,p.y));
  return p;
}
function storeRect(p){
  S.layout.items = S.layout.items.filter(q => q.key !== p.key);
  S.layout.items.push(p);
}
function finishGridDrag(before,key){
  const i=metrics.findIndex(m=>m.key===key);
  if(!before || i<0)return;
  const target=rectFor(metrics[i],i), origin=before.find(p=>p.key===key);
  const occupied=before.find(p=>p.key!==key && p.x===target.x && p.y===target.y);
  if(origin && occupied)storeRect({...origin,key:occupied.key});
}
function selectMetric(){
  selected = $('metricPick').value;
  const i = metrics.findIndex(m => m.key === selected);
  if (i < 0) return;
  const p = rectFor(metrics[i],i);
  for (const k of ['x','y','w','h']) $('m'+k).value = p[k];
}
async function loadMetrics(){
  try {
    const response = await fetch('/monitor/config');
    if (!response.ok) throw new Error('HTTP ' + response.status);
    const c = await response.json(); metrics = (c.metrics || []).slice(0,10);
    $('metricPick').replaceChildren(...metrics.map(m => {const o=document.createElement('option');o.value=m.key;o.textContent=m.label;return o;}));
    if (metrics.some(m => m.key === selected)) $('metricPick').value = selected;
    selectMetric(); updatePreview();
    if (!metrics.length) state.textContent = 'Нет показателей: отправьте конфигурацию из ПК-клиента';
  } catch(e) { state.textContent = 'Не удалось загрузить показатели: ' + e.message; }
}
function sendLayout(){
  if (ws.readyState === 1) ws.send(JSON.stringify({mode:'ui',ui:{layout:S.layout}}));
}
$('refreshMetrics').onclick = loadMetrics;
$('metricPick').onchange = () => {selectMetric(); updatePreview();};
$('arrange').onclick = () => {readForm();S.layout.items=[];S.layout.custom=false;$('custom').checked=false;sendLayout();selectMetric();updatePreview();};
for (const k of ['x','y','w','h']) $('m'+k).onchange = () => {
  const i=metrics.findIndex(m=>m.key===selected); if(i<0)return;
  const p=rectFor(metrics[i],i), v=Number($('m'+k).value); if(!Number.isFinite(v))return;
  p[k]=Math.round(v);storeRect(p);S.layout.custom=true;$('custom').checked=true;
  storeRect(rectFor(metrics[i],i));sendLayout();selectMetric();updatePreview();
};
const preview = $('prev'); preview.style.touchAction='none';preview.style.cursor='move';
function pointer(e){const r=preview.getBoundingClientRect();return {x:(e.clientX-r.left)*preview.width/r.width,y:(e.clientY-r.top)*preview.height/r.height};}
preview.onpointerdown = e => {
  const q=pointer(e);
  for(let i=metrics.length-1;i>=0;i--){const p=rectFor(metrics[i],i);
    if(q.x>=p.x&&q.x<p.x+p.w&&q.y>=p.y&&q.y<p.y+p.h){
      selected=p.key;$('metricPick').value=selected;selectMetric();
      if(drag)return;
      const before=S.layout.grid.enabled&&!S.layout.custom?metrics.map(rectFor):null;
      if(before)before.forEach(p=>storeRect({...p}));
      drag={dx:q.x-p.x,dy:q.y-p.y,key:p.key,before};preview.setPointerCapture(e.pointerId);updatePreview();break;
    }
  }
};
preview.onpointermove = e => {
  if(!drag)return;const i=metrics.findIndex(m=>m.key===selected);if(i<0)return;
  const q=pointer(e),p=rectFor(metrics[i],i);p.x=Math.round(q.x-drag.dx);p.y=Math.round(q.y-drag.dy);
  if(!S.layout.grid.enabled){S.layout.custom=true;$('custom').checked=true;}
  snapRect(p);storeRect(p);storeRect(rectFor(metrics[i],i));selectMetric();updatePreview();
};
preview.onpointerup = e => {
  if(!drag)return;
  finishGridDrag(drag.before,drag.key);drag=null;
  preview.releasePointerCapture(e.pointerId);selectMetric();updatePreview();sendLayout();
};
preview.onpointercancel = () => {
  if(!drag)return;
  if(drag.before)drag.before.forEach(p=>storeRect({...p}));
  drag=null;selectMetric();updatePreview();
};

const ws = new WebSocket('ws://' + location.hostname + ':81/');
ws.onopen = () => { state.textContent = 'Подключено к ' + location.hostname; loadCfg(); };
ws.onclose = () => state.textContent = 'Нет соединения. Открывайте страницу по IP платы в режиме монитора';
ws.onerror = () => state.textContent = 'Ошибка WebSocket';
ws.onmessage = e => {
  let m; try { m = JSON.parse(e.data); } catch (err) { return; }
  if (m.sprite && spriteWait) { const w = spriteWait; spriteWait = null; w(m); }
};

function fillSlots(){
  let o = '';
  for (let i = 0; i < 4; i++) o += `<option value="${i}">bg${i}${have.bg[i] ? ' ●' : ' ○'}</option>`;
  $('bgSlot').innerHTML = o;
  o = '';
  for (let i = 0; i < 8; i++) o += `<option value="${i}">ic${i}${have.icon[i] ? ' ●' : ' ○'}</option>`;
  $('icSlot').innerHTML = o;
  o = '<option value="-1">— нет —</option>';
  for (let i = 0; i < 8; i++) if (have.icon[i]) o += `<option value="${i}">ic${i}</option>`;
  $('logo').innerHTML = o;
}

async function loadCfg(){
  try {
    const c = await (await fetch('/ui/config')).json();
    for (const g in c.ui) Object.assign(S[g], c.ui[g]);
    if (c.sprites) have = c.sprites;
    fillSlots(); fillForm(); updatePreview(); loadImages(); await loadMetrics();
  } catch (e) { fillSlots(); fillForm(); }
}

function loadImages(){
  for (let i = 0; i < 4; i++) if (have.bg[i] && !bgImgs[i]) {
    const im = new Image();
    im.onload = updatePreview;
    im.src = '/sprite.bin?kind=bg&slot=' + i + '&' + Date.now();
    bgImgs[i] = im;
  }
  for (let i = 0; i < 8; i++) if (have.icon[i] && !icImgs[i]) {
    const im = new Image();
    im.onload = updatePreview;
    im.src = '/sprite.bin?kind=icon&slot=' + i + '&' + Date.now();
    icImgs[i] = im;
  }
}

function fillForm(){
  $('cBg').value = S.theme.bg; $('cPanel').value = S.theme.panel;
  $('cPanel2').value = S.theme.panel2; $('cText').value = S.theme.text;
  $('cDim').value = S.theme.dim; $('cAccent').value = S.theme.accent;
  $('cTrack').value = S.theme.track;
  $('gridEnabled').checked = S.layout.grid.enabled;
  for(const k of ['columns','rows','gap','margin']) $('grid'+k[0].toUpperCase()+k.slice(1)).value=S.layout.grid[k];
  $('custom').checked = !!S.layout.custom;
  $('columns').value = String(S.layout.columns); $('rowStyle').value = S.layout.rowStyle;
  $('hEn').checked = S.header.enabled; $('hIp').checked = S.header.showIp;
  $('hCl').checked = S.header.showClients; $('hTime').checked = !!S.header.showTime;
  $('hShowTitle').checked = S.header.showTitle !== false;
  $('hTitle').value = S.header.title;
  const tzSel = $('tz');
  if (![...tzSel.options].some(o => o.value === S.header.timeZone)) {
    const o = document.createElement('option'); o.value = S.header.timeZone || 'UTC0'; o.textContent = (S.header.timeZone || 'UTC0') + ' (свой)'; tzSel.appendChild(o);
  }
  tzSel.value = S.header.timeZone || 'UTC0';
  $('logo').value = String(S.header.logo);
  $('dFg').value = S.display.fg; $('dScale').value = String(S.display.scale);
  $('dRot').value = String(S.display.rotation);
  $('bgEn').checked = S.background.enabled; $('bgSlot').value = String(S.background.slot);
}

function readForm(){
  S.theme.bg = $('cBg').value; S.theme.panel = $('cPanel').value;
  S.theme.panel2 = $('cPanel2').value; S.theme.text = $('cText').value;
  S.theme.dim = $('cDim').value; S.theme.accent = $('cAccent').value;
  S.theme.track = $('cTrack').value;
  S.layout.grid.enabled=$('gridEnabled').checked;
  for(const [k,lo,hi] of [['columns',1,4],['rows',0,10],['gap',0,16],['margin',0,16]]){
    const el=$('grid'+k[0].toUpperCase()+k.slice(1));
    const v=Number(el.value);S.layout.grid[k]=Number.isFinite(v)?Math.max(lo,Math.min(hi,Math.round(v))):S.layout.grid[k];el.value=S.layout.grid[k];
  }
  S.layout.custom = $('custom').checked;
  S.layout.columns = +$('columns').value; S.layout.rowStyle = $('rowStyle').value;
  S.header.enabled = $('hEn').checked; S.header.showIp = $('hIp').checked;
  S.header.showClients = $('hCl').checked; S.header.showTime = $('hTime').checked;
  S.header.showTitle = $('hShowTitle').checked;
  S.header.title = $('hTitle').value.slice(0,24);
  S.header.timeZone = $('tz').value;
  S.header.logo = +$('logo').value;
  S.display.fg = $('dFg').value; S.display.scale = +$('dScale').value;
  S.display.rotation = +$('dRot').value;
  S.background.enabled = $('bgEn').checked; S.background.slot = +$('bgSlot').value;
}

function apply(){
  readForm();
  if (ws.readyState === 1) ws.send(JSON.stringify({mode:'ui', ui:S}));
  updatePreview();
}
document.querySelectorAll('input,select').forEach(el => {
  if (['metricPick','mx','my','mw','mh'].includes(el.id)) return;
  el.addEventListener('change', apply);
});
$('bright').addEventListener('input', () => $('brightVal').textContent = $('bright').value + '%');

function screenSize(){
  return (S.display.rotation === 90 || S.display.rotation === 270) ? [240, 320] : [320, 240];
}

function graphUseful(key){
  return ['cpu','gpu','ram','vram','disk_read','disk_write','net_down','net_up'].includes(key);
}
function cardLayout(w,h,big,glyphs,useful){
  const stacked=h>=38, scale=big&&h>=54&&glyphs*16<=w-4?2:1;
  const valueH=16*scale, textBottom=stacked?20+valueH:17, spare=h-textBottom-7;
  const graphH=useful&&stacked&&w>=64&&spare>=18?Math.max(18,Math.floor(spare/2)):0;
  const graphY=graphH?h-3-graphH:0, barH=!big&&!graphH&&h>=22?2:0;
  const valueBottom=graphH?graphY-4:h-2-(barH?5:0);
  return {stacked,scale,graphH,graphY,barH,valueY:stacked?19+Math.trunc((valueBottom-19-valueH)/2):1};
}

function updatePreview(){
  const c = $('prev'), x = c.getContext('2d');
  const [W, H] = screenSize();
  if (c.width !== W || c.height !== H) { c.width = W; c.height = H; }
  x.fillStyle = S.theme.bg; x.fillRect(0, 0, W, H);
  const bg = bgImgs[S.background.slot];
  // Фон применим, только если загружен под текущую ориентацию (см. bgUsable на плате).
  if (S.background.enabled && bg && bg.width === W && bg.height === H)
    x.drawImage(bg, 0, 0, W, H);
  let top = 2;
  const hh = headerHeight();
  if (hh) {
    x.fillStyle = S.theme.panel; x.fillRect(0, 0, W, hh);
    let tx = 6;
    if (S.header.logo >= 0 && icImgs[S.header.logo]) {
      x.drawImage(icImgs[S.header.logo], 5, 2, 16, 16); tx = 25;
    }
    x.fillStyle = S.theme.accent; x.font = '12px monospace';
    const hasTitle = S.header.showTitle !== false && !!S.header.title;
    if (hasTitle) x.fillText(S.header.title, tx, 13);
    const parts = [];
    if (S.header.showIp) parts.push('IP: ' + location.hostname);
    if (S.header.showClients) parts.push('WS: 1');
    if (S.header.showTime) parts.push('12:34');
    x.fillStyle = S.theme.dim; x.font = '10px monospace';
    x.fillText(parts.join('   '), tx, hasTitle ? 28 : 13);
    top = hh + 3;
  }
  if(S.layout.grid.enabled){
    const g=gridGeometry(),s=S.layout.grid;x.strokeStyle='#607080';
    for(let i=0;i<g.columns*g.rows;i++)x.strokeRect(s.margin+(i%g.columns)*(g.w+s.gap)+.5,
      g.top+s.margin+Math.floor(i/g.columns)*(g.h+s.gap)+.5,g.w-1,g.h-1);
  }
  for (let i = 0; i < metrics.length; i++) {
    const m = metrics[i], p = rectFor(m,i), value = '--' + (m.unit || '');
    x.save(); x.beginPath(); x.rect(p.x,p.y,p.w,p.h); x.clip();
    x.fillStyle = S.theme.bg; x.fillRect(p.x,p.y,p.w,p.h);
    if (S.background.enabled && bg && bg.width === W && bg.height === H)
      x.drawImage(bg,p.x,p.y,p.w,p.h,p.x,p.y,p.w,p.h);
    const a=cardLayout(p.w,p.h,S.layout.rowStyle==='big',value.length,graphUseful(m.key));
    const shown=value.length*8*a.scale<=p.w-4?value:value.slice(0,Math.max(0,Math.floor((p.w-4)/(8*a.scale))-1))+'…';
    x.fillStyle = m.color || S.theme.text; x.font = '16px monospace';
    const vw = shown.length*8*a.scale, room=a.stacked?p.w-4:p.w-vw-8;
    if(room>=8)x.fillText(m.label.slice(0,Math.floor(room/8)),p.x+2,p.y+14);
    x.font=(16*a.scale)+'px monospace';x.textAlign='right';
    x.fillText(shown,p.x+p.w-2,p.y+a.valueY+13*a.scale);x.textAlign='left';
    if(a.graphH){
      x.strokeStyle=S.theme.track;x.strokeRect(p.x+2.5,p.y+a.graphY+.5,p.w-5,a.graphH-1);
      x.font='10px monospace';x.fillStyle=S.theme.dim;x.fillText('История · 48 замеров',p.x+4,p.y+a.graphY+12);
    }
    if(a.barH){x.fillStyle=S.theme.track;x.fillRect(p.x+2,p.y+p.h-3,p.w-4,a.barH);}
    x.restore();
    x.strokeStyle = m.key === selected ? '#ffcc00' : '#606060';
    x.strokeRect(p.x+.5,p.y+.5,p.w-1,p.h-1);
  }
}

function sendCmd(obj){ ws.send(JSON.stringify(obj)); }
function waitSprite(){
  return new Promise(res => { spriteWait = res; setTimeout(() => { if (spriteWait) { spriteWait = null; res({sprite:'error',reason:'timeout'}); } }, 25000); });
}
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function uploadImage(kind, slot, w, h, srcEl, progEl){
  const f = srcEl.files[0];
  if (!f) { progEl.textContent = 'Выберите файл'; return; }
  if (ws.readyState !== 1) { progEl.textContent = 'Нет соединения с платой'; return; }
  const img = new Image();
  const url = URL.createObjectURL(f);
  await new Promise((res, rej) => { img.onload = res; img.onerror = () => rej(); img.src = url; });
  const cv = document.createElement('canvas'); cv.width = w; cv.height = h;
  const cx = cv.getContext('2d');
  const k = Math.max(w / img.width, h / img.height);
  cx.drawImage(img, (w - img.width * k) / 2, (h - img.height * k) / 2, img.width * k, img.height * k);
  URL.revokeObjectURL(url);
  const data = cx.getImageData(0, 0, w, h).data;
  const bright = kind === 'bg' ? +$('bright').value / 100 : 1;
  const buf = new ArrayBuffer(4 + w * h * 2);
  const dv = new DataView(buf);
  dv.setUint16(0, w, true); dv.setUint16(2, h, true);
  let o = 4;
  for (let i = 0; i < w * h; i++) {
    const r = Math.round(Math.min(255, data[i * 4] * bright)) >> 3;
    const g = Math.round(Math.min(255, data[i * 4 + 1] * bright)) >> 2;
    const b = Math.round(Math.min(255, data[i * 4 + 2] * bright)) >> 3;
    dv.setUint16(o, (r << 11) | (g << 5) | b, true); o += 2;
  }
  progEl.textContent = 'Отправка…';
  let m = (sendCmd({mode:'sprite', kind, slot, w, h, size:buf.byteLength}), await waitSprite());
  if (m.sprite !== 'ready') { progEl.textContent = 'Отказ: ' + (m.reason || '?'); return; }
  const u8 = new Uint8Array(buf);
  for (let off = 0; off < u8.length; off += 8192) {
    ws.send(u8.slice(off, off + 8192));
    await sleep(10);
    progEl.textContent = Math.round(off * 100 / u8.length) + '%';
  }
  m = (sendCmd({mode:'sprite_end'}), await waitSprite());
  if (m.sprite !== 'ok') { progEl.textContent = 'Ошибка: ' + (m.reason || '?'); return; }
  progEl.textContent = 'Готово';
  if (kind === 'bg') bgImgs[slot] = cvImg(cv); else icImgs[slot] = cvImg(cv);
  await loadCfg();
}
function cvImg(cv){ const im = new Image(); im.src = cv.toDataURL(); return im; }

$('bgUp').onclick = () => { const [W, H] = screenSize(); uploadImage('bg', +$('bgSlot').value, W, H, $('bgFile'), $('prog')); };
$('icUp').onclick = () => uploadImage('icon', +$('icSlot').value, +$('icSize').value, +$('icSize').value, $('icFile'), $('prog'));
$('reset').onclick = () => {
  if (!confirm('Вернуть цвета и раскладку к заводским?')) return;
  sendCmd({mode:'ui', reset:true});
  setTimeout(loadCfg, 300);
};
fillSlots(); fillForm(); updatePreview();
</script>
</body>
</html>
)HTML";

}  // namespace

NetworkManager::NetworkManager() : webSocket_(WS_PORT), http_(HTTP_PORT) {}

void NetworkManager::generateApPassword() {
  static const char kAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  const size_t n = sizeof(kAlphabet) - 1;
  apPass_ = "";
  apPass_.reserve(WIFI_AP_PASS_LEN);
  // esp_random() даёт случайное число от аппаратного RNG ESP32.
  for (int i = 0; i < WIFI_AP_PASS_LEN; i++) {
    apPass_ += kAlphabet[esp_random() % n];
  }
}

void NetworkManager::begin(StateCallback onStateChange, MessageCallback onMessage,
                           BinaryCallback onBinary, WsEventCallback onWsEvent) {
  onStateChange_ = std::move(onStateChange);
  onMessage_ = std::move(onMessage);
  onBinary_ = std::move(onBinary);
  onWsEvent_ = std::move(onWsEvent);

  http_.on("/", [this]() { handleRoot(); });
  http_.on("/wifi", [this]() { handleWifiPage(); });
  http_.on("/ui", [this]() { handleUiPage(); });
  http_.on("/monitor/config", [this]() {
    http_.sendHeader("Cache-Control", "no-store");
    http_.send(200, "application/json; charset=utf-8", monitorSnapshot);
  });
  http_.on("/ui/config", [this]() { handleUiConfig(); });
  http_.on("/sprite.bin", [this]() { handleSpriteRaw(); });
  http_.on("/scan", [this]() { handleScan(); });
  http_.on("/connect", HTTP_POST, [this]() { handleConnect(); });
  http_.on("/status", [this]() { handleStatus(); });
  http_.on("/forget", HTTP_POST, [this]() { handleForget(); });
  http_.onNotFound([this]() {
    // Captive portal: любой неизвестный запрос ведёт на страницу настройки.
    if (state_ != State::Connected) handleWifiPage();
    else http_.send(404, "text/plain; charset=utf-8", "Not found");
  });

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);

  generateApPassword();

  prefs_.begin(PREFS_NS, true);
  const String ssid = prefs_.getString("ssid", "");
  const String pass = prefs_.getString("pass", "");
  prefs_.end();

  // Явно поднимаем Wi-Fi стек до любых сетевых операций.
  WiFi.mode(WIFI_STA);
  delay(100);
  WiFi.setSleep(false);

  // Имя устройства в списке клиентов роутера (DHCP Hostname).
  WiFi.setHostname(DEVICE_NAME);

  http_.begin();
  httpRunning_ = true;

  if (ssid.length()) {
    startStation(ssid, pass);
  } else {
    enterSetup();
  }
}

void NetworkManager::startStation(const String& ssid, const String& pass) {
  WiFi.mode(WIFI_STA);
  delay(50);
  WiFi.setSleep(false);
  startConnect(ssid, pass);
}

void NetworkManager::startConnect(const String& ssid, const String& pass) {
  pendingSsid_ = ssid;
  pendingPass_ = pass;
  connectStart_ = millis();
  connecting_ = true;
  lostSince_ = 0;
  message_ = "Подключение к " + ssid;

  // При попытке подключения из портала оставляем AP поднятым (AP_STA),
  // чтобы страница не пропадала. При старте со сохранёнными данными AP ещё нет.
  if (apRunning_) {
    WiFi.mode(WIFI_AP_STA);
  } else {
    WiFi.mode(WIFI_STA);
  }
  WiFi.setAutoReconnect(false);
  WiFi.setSleep(false);
  WiFi.begin(ssid.c_str(), pass.c_str());
  setState(State::Connecting);
}

void NetworkManager::enterSetup(const String& error) {
  connecting_ = false;
  stopServers();
  stopAp();

  if (!apPass_.length()) generateApPassword();

  // Не используем disconnect(true) — на части ядер это выключает WiFi/стек и
  // приводит к assert в tcpip. Просто переключаем режим.
  WiFi.mode(WIFI_AP);
  delay(100);
  WiFi.setSleep(false);

  const bool ok = WiFi.softAP(apSsid_.c_str(), apPass_.c_str(), 1, 0, 4);
  delay(150);  // дать softAP стабилизироваться до старта DNS/HTTP-обработки
  if (!ok) {
    Serial.println(F("[WiFi] Ошибка запуска точки доступа"));
  }

  const IPAddress apIp = WiFi.softAPIP();
  dns_.start(53, "*", apIp);
  dnsRunning_ = true;
  apRunning_ = true;
  apShutdownAt_ = 0;
  message_ = error;
  setState(State::Setup);
  Serial.printf("[WiFi] Режим настройки: SSID=%s PASS=%s URL=http://%s/\n",
                apSsid_.c_str(), apPass_.c_str(), apIp.toString().c_str());
}

void NetworkManager::finishConnect() {
  connecting_ = false;
  prefs_.begin(PREFS_NS, false);
  prefs_.putString("ssid", pendingSsid_);
  prefs_.putString("pass", pendingPass_);
  prefs_.end();

  // Небольшая задержка перед выключением AP: веб-страница успевает показать новый IP.
  apShutdownAt_ = apRunning_ ? (millis() + AP_SHUTDOWN_DELAY_MS) : 0;
  if (dnsRunning_) {
    dns_.stop();
    dnsRunning_ = false;
  }

  startServers();
  applyTimeZone(ui_settings().timeZone);
  message_ = "";
  setState(State::Connected);
  Serial.print(F("[WiFi] Подключено: "));
  Serial.println(WiFi.SSID());
  Serial.print(F("[WiFi] IP: "));
  Serial.println(WiFi.localIP());
}

void NetworkManager::applyTimeZone(const String& tz) {
  if (WiFi.status() != WL_CONNECTED) return;
  String zone = tz;
  zone.trim();
  if (!zone.length()) zone = "UTC0";
  // POSIX TZ: смещение задаётся с обратным знаком (MSK = UTC+3 => "MSK-3").
  setenv("TZ", zone.c_str(), 1);
  tzset();
  // NTP: pool.ntp.org + time.google.com. Синхронизация фоновая.
  configTzTime(zone.c_str(), "pool.ntp.org", "time.google.com");
  Serial.printf("[TIME] TZ=%s, NTP started\n", zone.c_str());
}

void NetworkManager::stopAp() {
  if (dnsRunning_) {
    dns_.stop();
    dnsRunning_ = false;
  }
  if (apRunning_) {
    WiFi.softAPdisconnect(true);
    apRunning_ = false;
  }
  apShutdownAt_ = 0;
}

void NetworkManager::startServers() {
  if (serversRunning_) return;
  webSocket_.begin();
  webSocket_.onEvent([this](uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
    handleWebSocket(num, type, payload, length);
  });
  serversRunning_ = true;
  Serial.printf("[WS] ws://%s:%u/\n", WiFi.localIP().toString().c_str(), WS_PORT);
}

void NetworkManager::stopServers() {
  if (!serversRunning_) return;
  webSocket_.close();
  serversRunning_ = false;
}

void NetworkManager::setState(State state) {
  state_ = state;
  if (onStateChange_) onStateChange_(state);
}

void NetworkManager::loop() {
  // В режиме настройки показываем стабильный экран и обслуживаем только HTTP/DNS,
  // чтобы не было мерцания/перерисовок и лишней нагрузки.
  if (state_ == State::Setup && !connecting_) {
    if (dnsRunning_) dns_.processNextRequest();
    if (httpRunning_) http_.handleClient();
    delay(2);
    return;
  }

  if (dnsRunning_) dns_.processNextRequest();
  if (httpRunning_) http_.handleClient();
  if (serversRunning_) webSocket_.loop();

  if (apShutdownAt_ && millis() >= apShutdownAt_) {
    stopAp();
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    Serial.println(F("[WiFi] Точка доступа выключена"));
  }

  if (connecting_) {
    if (WiFi.status() == WL_CONNECTED) {
      finishConnect();
    } else if (millis() - connectStart_ > WIFI_TIMEOUT_MS) {
      WiFi.disconnect(false, false);
      delay(100);
      enterSetup("Не удалось подключиться к " + pendingSsid_ + ". Проверьте пароль.");
    }
    return;
  }

  if (state_ == State::Connected && WiFi.status() != WL_CONNECTED) {
    if (lostSince_ == 0) lostSince_ = millis();
    else if (millis() - lostSince_ > 4000) enterSetup("Wi-Fi соединение потеряно");
  } else {
    lostSince_ = 0;
  }
}

String NetworkManager::ipAddress() const {
  if (WiFi.status() == WL_CONNECTED) return WiFi.localIP().toString();
  return apRunning_ ? WiFi.softAPIP().toString() : String("нет сети");
}

int NetworkManager::clientCount() {
  return serversRunning_ ? webSocket_.connectedClients() : 0;
}

void NetworkManager::sendWsText(const String& text) {
  if (serversRunning_) webSocket_.broadcastTXT(
          reinterpret_cast<const uint8_t*>(text.c_str()), text.length());
}

void NetworkManager::handleRoot() {
  if (state_ == State::Connected) {
    http_.send_P(200, "text/html; charset=utf-8", CONTROL_PAGE);
  } else {
    http_.send_P(200, "text/html; charset=utf-8", SETUP_PAGE);
  }
}

void NetworkManager::handleWifiPage() {
  http_.send_P(200, "text/html; charset=utf-8", SETUP_PAGE);
}

void NetworkManager::handleUiPage() {
  // Страница оформления имеет смысл только при WS-сервере (режим Connected);
  // в режиме настройки отдаём портал Wi-Fi.
  if (state_ == State::Connected) {
    http_.send_P(200, "text/html; charset=utf-8", UI_PAGE);
  } else {
    handleWifiPage();
  }
}

void NetworkManager::handleUiConfig() {
  const String json = "{\"ui\":" + ui_settings().toJson() +
                      ",\"sprites\":" + sprites.statusJson() + "}";
  http_.send(200, "application/json; charset=utf-8", json);
}

void NetworkManager::handleSpriteRaw() {
  const String kind = http_.hasArg("kind") ? http_.arg("kind") : String("bg");
  const int slot = http_.hasArg("slot") ? http_.arg("slot").toInt() : -1;
  fs::File f;
  if (!sprites.openRaw(kind, slot, f)) {
    http_.send(404, "text/plain; charset=utf-8", "No sprite");
    return;
  }
  http_.setContentLength(f.size());
  http_.sendHeader("Content-Type", "application/octet-stream");
  http_.sendContent("");
  uint8_t buf[512];
  size_t sinceYield = 0;
  while (f.available() > 0) {
    const size_t n = f.read(buf, sizeof(buf));
    if (n == 0) break;
    http_.sendContent(reinterpret_cast<const char*>(buf), n);
    sinceYield += n;
    if (sinceYield >= 4096) {
      sinceYield = 0;
      yield();
    }
  }
  f.close();
}

void NetworkManager::handleScan() {
  // Неблокирующее сканирование: первый запрос запускает scan, последующие опрашивают результат.
  if (connecting_) {
    http_.send(200, "application/json; charset=utf-8", "{\"status\":\"busy\"}");
    return;
  }

  const int16_t state = WiFi.scanComplete();
  if (state == WIFI_SCAN_RUNNING) {
    http_.send(200, "application/json; charset=utf-8", "{\"status\":\"scanning\"}");
    return;
  }

  if (state >= 0) {
    nets_.clear();
    nets_.reserve(state);
    for (int i = 0; i < state; i++) {
      NetInfo info;
      info.ssid = WiFi.SSID(i);
      info.rssi = WiFi.RSSI(i);
      info.secured = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
      if (info.ssid.length()) nets_.push_back(info);
    }
    std::sort(nets_.begin(), nets_.end(),
              [](const NetInfo& a, const NetInfo& b) { return a.rssi > b.rssi; });
    WiFi.scanDelete();
    scanRunning_ = false;

    String json = "[";
    for (size_t i = 0; i < nets_.size(); i++) {
      if (i) json += ',';
      json += "{\"ssid\":\"" + jsonEscape(nets_[i].ssid) + "\",\"rssi\":" +
              String(nets_[i].rssi) + ",\"secured\":" +
              (nets_[i].secured ? "true" : "false") + "}";
    }
    json += ']';
    http_.send(200, "application/json; charset=utf-8", json);
    return;
  }

  // Нет активного сканирования и нет готового результата — запускаем.
  nets_.clear();
  if (apRunning_) WiFi.mode(WIFI_AP_STA);
  WiFi.scanNetworks(/*async=*/true, /*hidden=*/true);
  scanRunning_ = true;
  http_.send(200, "application/json; charset=utf-8", "{\"status\":\"scanning\"}");
}

void NetworkManager::handleConnect() {
  if (!http_.hasArg("ssid")) {
    http_.send(400, "application/json; charset=utf-8", "{\"error\":\"no ssid\"}");
    return;
  }
  String ssid = http_.arg("ssid");
  ssid.trim();
  if (!ssid.length() || ssid.length() > APP_MAX_SSID_LEN) {
    http_.send(400, "application/json; charset=utf-8", "{\"error\":\"bad ssid\"}");
    return;
  }
  String pass = http_.hasArg("pass") ? http_.arg("pass") : String("");
  if (pass.length() > APP_MAX_PASS_LEN) pass = pass.substring(0, APP_MAX_PASS_LEN);

  Serial.printf("[WiFi] Запрос на подключение: %s\n", ssid.c_str());
  startConnect(ssid, pass);
  http_.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void NetworkManager::handleStatus() {
  const char* stateStr = state_ == State::Connected   ? "connected"
                         : state_ == State::Connecting ? "connecting"
                                                       : "setup";
  const String apIp = apRunning_ ? WiFi.softAPIP().toString() : String("192.168.4.1");
  const String json = "{\"state\":\"" + String(stateStr) + "\",\"message\":\"" +
                      jsonEscape(message_) + "\",\"ssid\":\"" +
                      jsonEscape(state_ == State::Connecting ? pendingSsid_ : WiFi.SSID()) +
                      "\",\"ip\":\"" + ipAddress() + "\",\"ap\":\"" +
                      jsonEscape(apSsid_) + "\",\"apIp\":\"" + apIp + "\"}";
  http_.send(200, "application/json; charset=utf-8", json);
}

void NetworkManager::handleForget() {
  prefs_.begin(PREFS_NS, false);
  prefs_.putString("ssid", "");
  prefs_.putString("pass", "");
  prefs_.end();

  http_.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
  enterSetup("Сеть забыта. Подключитесь к точке доступа Shepard-Setup.");
}

void NetworkManager::handleWebSocket(uint8_t num, WStype_t type, uint8_t* payload,
                                     size_t length) {
  switch (type) {
    case WStype_CONNECTED: {
      const IPAddress ip = webSocket_.remoteIP(num);
      Serial.printf("[WS] Клиент %u подключился с %u.%u.%u.%u\n", num, ip[0], ip[1], ip[2], ip[3]);
      webSocket_.sendTXT(num, "connected");
      if (onWsEvent_) onWsEvent_(static_cast<int>(webSocket_.connectedClients()));
      break;
    }
    case WStype_TEXT: {
      String text;
      text.reserve(length);
      for (size_t i = 0; i < length; i++) text += static_cast<char>(payload[i]);
      if (onMessage_) onMessage_(text);
      break;
    }
    case WStype_BIN: {
      if (onBinary_) onBinary_(num, payload, length);
      break;
    }
    case WStype_DISCONNECTED:
      Serial.printf("[WS] Клиент %u отключился\n", num);
      // connectedClients() уже учитывает отключение.
      if (onWsEvent_) onWsEvent_(static_cast<int>(webSocket_.connectedClients()));
      break;
    default:
      break;
  }
}
