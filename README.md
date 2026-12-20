# ShepardPCMonitor

Настольный монитор производительности ПК: **ESP32 + 2.8" TFT (ILI9341)** показывает загрузку
компьютера, а собирает и отправляет показатели **WPF-клиент для Windows** по WebSocket.

```
Windows (client/)                        ESP32 + TFT 320x240 (src/, include/)
├─ MetricsCollector ── ws://<IP>:81 ───► ├─ NetworkManager  (Wi-Fi, HTTP :80, WS :81)
│    PerformanceCounter + системные API  │    разбор JSON, UTF-8, captive portal
├─ MainViewModel (MVVM)                  ├─ MonitorMode → TFT (до 10 строк со шкалой)
│    config → values, команды экрана     │  └─ UI + Font8x16 (кириллица)
└─ SettingsStore · StartupManager · TrayIconService
```

- `client/` — приложение Windows: выбор показателей, их подписей, цветов, масштаба и
  оборудования (диск / сетевой адаптер), трей, автозапуск, тёмная тема.
- `src/`, `include/` — прошивка ESP32: экран состояний (Setup → Connecting → Display/Monitor),
  веб-портал настройки Wi-Fi, HTTP-страницы, WebSocket-сервер, собственный шрифт 8x16 с кириллицей.
- `tools/` — скрипты: тестовая отправка сообщений на плату, перегенерация шрифта.

Оба компонента связаны одним JSON-протоколом (раздел «Протокол WebSocket»).

### Быстрый старт

1. Прошить плату: `platformio run -t upload --upload-port COM5` (раздел 3).
2. Подключиться к AP `Shepard-Setup` (пароль на экране) и настроить Wi-Fi на `http://192.168.4.1/` (раздел 4).
3. Собрать и запустить клиент: `dotnet run --project client/ShepardPCMonitor.Client/ShepardPCMonitor.Client.csproj` (раздел 7).
4. Ввести IP платы, нажать «Подключиться» — экран перейдёт в режим PC Monitor.

Проверить плату без клиента: `py -3 tools/ws_send.py <IP> "Привет" --color "#00ff00"`.

---

## 1. Компоненты и возможности

### Прошивка (ESP32)

| Что | Как |
|---|---|
| Экран | 2.8" TFT SPI 240x320 V1.2 (ILI9341), горизонтально 320x240 (`setRotation(1)`), поворот настраивается |
| Wi-Fi | настройка только через браузер: AP `Shepard-Setup` со случайным паролем + captive portal |
| HTTP | `:80` — страница отправки текста и портал Wi-Fi (`/`, `/wifi`, `/scan`, `/status`, `/connect`, `/forget`) |
| WebSocket | `:81` — приём текста и команд монитора |
| Вывод | свой шрифт 8x16 (ASCII + U+0400…U+045F), UTF-8; сенсор и экранная клавиатура не используются |
| Режимы | `Display` (текстовые сообщения) и `Monitor` (до 10 строк показателей со шкалой) |
| Хранение | NVS, namespace `shepard`; креды пишутся только после успешного подключения |
| Хостнейм | `Shepard-Monitor` (сообщается роутеру в DHCP) |

Отрисовка монитора инкрементальная: целиком экран перерисовывается только после смены
конфигурации, в потоке значений обновляются лишь изменившиеся ячейки — экран не мерцает.

### Клиент (Windows, .NET 9 / WPF, MVVM)

- Подключение к плате по IP/имени и порту WebSocket (по умолчанию 81), интервал опроса 200–10000 мс.
- Таблица показателей: включение, подпись на экране, единицы, цвет, знаки после запятой, максимум шкалы,
  порядок строк стрелками, колонка «Оборудование» (конкретный том или адаптер; пусто — суммарно все).
- «Применить» отправляет конфигурацию и включает на плате режим PC Monitor; далее клиент шлёт значения.
- Сбор метрик через `PerformanceCounter` и системные API: CPU, ОЗУ, GPU (максимум по движкам),
  выделенная видеопамять, диск, сеть, число процессов, аптайм.
- Работа в трее: сворачивание и закрытие окна прячут его в трей, выход — из контекстного меню значка.
- Автозапуск: значение `"<путь к exe>" --minimized` в `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`,
  с этим флагом окно при старте сразу уходит в трей.
- Настройки сохраняются в `%LOCALAPPDATA%\ShepardPCMonitor\settings.json`.
- Тёмная тема окна, включая шапки/ячейки `DataGrid` и выпадающие списки.

---

## 2. Железо и подключение

ESP32 DevKit V1 (30 pin, CH340) + 2.8" TFT SPI 240x320 V1.2 (ILI9341).

| Экран 2.8" TFT | ESP32 DevKit V1 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| CS | GPIO5 |
| RESET | GPIO16 |
| DC / RS | GPIO17 |
| MOSI / SDI | GPIO23 |
| MISO / SDO | GPIO19 (не обязательно) |
| SCK / SCL | GPIO18 |
| LED / BL | 3V3 через резистор (или GPIO — см. `include/tft_setup.h`) |
| T_CS, T_IRQ | не подключаются (сенсор не используется) |

Другие платы (`esp32dev` в `platformio.ini`) поддерживаются как есть.

**Важно про SPI:** в `include/tft_setup.h` частота намеренно снижена до 10 МГц —
на 40 МГц с длинными проводами-дуплексами экран часто остаётся белым.

Если распайка отличается — измените пины только в `include/tft_setup.h`
(файл подхватывается `TFT_eSPI` через `build_flags = -Iinclude`).
`TOUCH_CS` удалён намеренно.

---

## 3. Сборка и прошивка (PlatformIO)

```powershell
# из корня проекта
platformio run                                   # сборка
platformio run -t upload --upload-port COM5      # прошивка
platformio device monitor                        # serial-лог, 115200
```

Зависимости подтянутся сами: `bodmer/TFT_eSPI@^2.5.43`, `links2004/WebSockets@^2.7.3`.

Если `platformio` не в PATH:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run
```

Параметры устройства (цвета RGB565, имена AP, порты, таймауты) — в `include/config.h`:

| Константа | Значение | Смысл |
|---|---|---|
| `SCREEN_W` / `SCREEN_H` | 320 / 240 | переменные, зависят от поворота (`display.rotation` в ui-настройках, `ui_apply_rotation`) |
| `WS_PORT` / `HTTP_PORT` | 81 / 80 | порты WebSocket и HTTP |
| `WIFI_TIMEOUT_MS` | 20000 | таймаут подключения к сети |
| `WIFI_AP_SSID` | `Shepard-Setup` | имя точки доступа настройки |
| `WIFI_AP_PASS_LEN` | 8 | длина случайного пароля AP |
| `AP_SHUTDOWN_DELAY_MS` | 15000 | AP держится после подключения, чтобы страница показала новый IP |
| `PREFS_NS` | `shepard` | namespace NVS |

---

## 4. Первый запуск

1. Включите устройство — на экране появится приглашение: имя точки доступа, её пароль и адрес `http://192.168.4.1/`.
2. Подключитесь к Wi-Fi сети `Shepard-Setup` с телефона или ноутбука (пароль — с экрана, он случайный при каждом входе в режим настройки).
3. Откройте `http://192.168.4.1/` — большинство браузеров само ведёт на портал (DNS перенаправляет запросы, captive portal).
4. «Обновить список сетей» → выберите сеть → пароль → «Подключиться».
   - открытая сеть — оставьте пароль пустым;
   - скрытая сеть — введите SSID вручную;
   - «Забыть сеть» — очищает сохранённые данные и снова поднимает AP.
5. После успешного подключения экран покажет IP-адрес; точка доступа отключится примерно через 15 секунд.
6. При следующих включениях используются сохранённые SSID/пароль. При таймауте или потере сети портал настройки включается снова.

Сенсорная калибровка и ввод текста с экрана не требуются.

Проверьте serial-лог: строка `[WiFi] Режим настройки: SSID=... PASS=...` означает, что портал поднялся штатно.

---

## 5. Веб-интерфейс

| Адрес | Метод | Назначение |
|---|---|---|
| `http://<IP>/` | GET | страница отправки текста: поле ввода, «Отправить», «Очистить», смена цвета, ссылка на `/wifi` |
| `http://<IP>/wifi` | GET | настройка/смена Wi-Fi (доступна и в режиме точки доступа) |
| `/scan` | GET | JSON-список сетей: `ssid`, `rssi`, `secured` |
| `/status` | GET | состояние: `setup` / `connecting` / `connected`, сообщение, IP |
| `/connect` | POST | форма `ssid`, `pass` — запуск подключения |
| `/forget` | POST | удаление сохранённых учётных данных |
| `/ui` | GET | страница оформления: темы, раскладка, поворот, загрузка фонов/иконок |
| `/ui/config` | GET | текущий JSON ui-настроек и наличие слотов спрайтов |

В режиме настройки HTTP доступен по `http://192.168.4.1/`, `/scan` использует асинхронный
`WiFi.scanNetworks(true, true)` с опросом `WiFi.scanComplete()` — блокирующий вариант замораживал портал.

---

## 6. Протокол WebSocket

Адрес: **`ws://<IP-адрес-платы>:81/`**. Сообщения — plain text или JSON (UTF-8, кириллица поддерживается,
символы вне шрифта заменяются на `?`).

| Сообщение | Действие |
|---|---|
| `Привет мир` | добавить строку текста |
| `{"text":"Привет"}` | добавить строку текста |
| `{"clear":true}` | очистить экран |
| `{"color":"#00ff00"}` | цвет текста (RGB) |
| `{"font":2}` | масштаб шрифта 1 или 2 |
| `{"mode":"display"}` | вернуться в текстовый режим |
| `{"mode":"monitor"}` | включить режим монитора (без конфигурации) |
| `{"mode":"monitor","config":{…}}` | задать список показателей |
| `{"mode":"monitor","values":{…}}` | обновить значения показателей |
| `{"mode":"ui","ui":{…}}` | кастомизация оформления (цвета, раскладка, шапка, фон, поворот) |
| `{"mode":"ui","reset":true}` | сброс оформления к заводскому |

### Поворот изображения

В секции `ui.display` поле `rotation` — 0, 90, 180 или 270 градусов:

```json
{"mode":"ui","ui":{"display":{"rotation":180}}}
```

Прошивка применяет `TFT_eSPI::setRotation` и пересчитывает `SCREEN_W/SCREEN_H`
(90°/270° — портрет 240×320). Настройка живёт в `ui_settings` (NVS), применяется сразу
и сохраняется между перезагрузками; доступна на странице `/ui` и в клиенте
(«Настройки» → «Оформление экрана» → «Поворот»). Фон под 90°/270° нужно загрузить заново
под размер 240×320 — старые файлы несовместимой ориентации просто игнорируются.

Команды можно объединять:

```json
{"clear":true,"color":"#ffcc00","font":2,"text":"CPU 42%"}
```

Любая текстовая команда (`text`, `clear`, `color`, `font` или plain text) возвращает экран в текстовый режим.

### Конфигурация монитора

```json
{"mode":"monitor","config":{"interval":1000,"metrics":[
  {"key":"cpu","label":"CPU","unit":"%","color":"#00ffff","decimals":0,"max":100,"enabled":true},
  {"key":"ram","label":"ОЗУ","unit":"%","color":"#00ff00","decimals":0,"max":100,"enabled":true}
]}}
```

| Поле | Диапазон на прошивке | Примечание |
|---|---|---|
| `key` | обязательное | идентификатор показателя, по нему приходят значения |
| `label` | обрезается до 12 символов | подпись строки на экране; если не задан — используется `key` |
| `unit` | строка | приклеивается к значению без разделителя (`42%`, `12.5МБ/с`) |
| `color` | `#RRGGBB` | неверное значение → белый |
| `decimals` | 0–2 | знаки после запятой |
| `max` | > 0 | значение полной шкалы (по умолчанию 100) |
| `enabled` | bool | строки с `false` отбрасываются |

- Максимум **10** включённых строк — ограничение по высоте экрана (10 строк по ~19 px в 240 px).
- Пока значение не получено, в строке выводится `--`.
- `interval` — прошивка не читает: поле нужно клиенту, он с этим шагом и отправляет значения.
- При смене конфигурации значения уже оставшихся показателей сохраняются.
- Строка рисуется так: слева подпись, справа значение, внизу — полоса-шкала `value / max` цветом показателя.

### Значения

```json
{"mode":"monitor","values":{"cpu":42.3,"ram":67,"vram":2048}}
```

Приходят только ключи включённых показателей, округлённые до 3 знаков.

---

## 7. WPF-клиент

### Сборка и запуск

```powershell
dotnet build client/ShepardPCMonitor.Client.sln -c Release
dotnet run --project client/ShepardPCMonitor.Client/ShepardPCMonitor.Client.csproj
```

Требования: Windows и .NET 9 Desktop Runtime. Проект использует и WPF, и WinForms
(`NotifyIcon` для трея) — глобальные using-пространства Forms удалены в `.csproj`, в коде они подключаются явно.

Если сборка падает из-за `CustomAfterMicrosoftCommonTargets` (расширение C# Dev Kit), удалите эту
переменную окружения перед `dotnet build`.

### Установщик (MSI)

Сборка self-contained MSI через WiX v6 (на целевой машине .NET не нужен). Требования: Windows, .NET SDK 9+, интернет при первой сборке (скачивается локальный `dotnet tool` `wix`).

```powershell
powershell -ExecutionPolicy Bypass -File client/installer/build-installer.ps1
# или с версией:
powershell -ExecutionPolicy Bypass -File client/installer/build-installer.ps1 -Version 1.2.3
```

Результат: `artifacts/installer/ShepardPCMonitor.Client-<версия>-win-x64.msi`. Установка per-user (без прав администратора) в `%LOCALAPPDATA%\Programs\ShepardPCMonitor`, создаются ярлыки в меню «Пуск» и на рабочем столе. Подробности: `client/installer/README.md`.

### Интерфейс

- **Подключение** — `IP / имя`, `Порт WS`, `Интервал, мс`; кнопки «Подключиться», «Отключиться»,
  «Применить» (отправить конфигурацию и начать опрос), «Сбросить» (вернуть значения по умолчанию).
- **Настройки** — «Запускать при старте Windows», «Сворачивать и закрывать в трей».
- **Таблица показателей** — колонки: `Показ`, `Ключ`, `Название на экране`, `Оборудование`, `Ед.`,
  `Цвет`, `Знак.`, `Макс`, `Значение`, `Шкала`, `Порядок` (↑/↓).
- Отправляется не более 10 включённых строк — ровно столько, сколько вмещает экран.

### Доступные показатели

| Ключ | Название | Ед. | Max по умолчанию | Источник в Windows | Оборудование |
|---|---|---|---|---|---|
| `cpu` | CPU | % | 100 | `Processor\% Processor Time\_Total` | — |
| `ram` | ОЗУ | % | 100 | `GlobalMemoryStatusEx` (`dwMemoryLoad`) | — |
| `gpu` | GPU | % | 100 | `GPU Engine\Utilization Percentage`, максимум по движкам | — |
| `vram` | Видеопамять | МБ | 8192 | `GPU Adapter Memory\Dedicated Usage` (сумма по адаптерам) | — |
| `disk_read` | Диск чтение | МБ/с | 100 | `LogicalDisk\Disk Read Bytes/sec` | том (`C:`) или все (`_Total`) |
| `disk_write` | Диск запись | МБ/с | 100 | `LogicalDisk\Disk Write Bytes/sec` | том или все |
| `net_down` | Сеть входящая | МБ/с | 50 | `Network Interface\Bytes Received/sec` | адаптер или все |
| `net_up` | Сеть исходящая | МБ/с | 50 | `Network Interface\Bytes Sent/sec` | адаптер или все |
| `processes` | Процессы | — | 500 | `Process.GetProcesses().Length` | — |
| `uptime` | Время работы | ч | 168 | `Environment.TickCount64` | — |

По умолчанию включены: CPU, ОЗУ, GPU, Видеопамять, Диск чтение, Сеть входящая.

Нюансы:

- **GPU** считается как у диспетчера задач: экземпляры `pid_*_luid_*_engtype_*` группируются по
  адаптеру и типу движка, значения суммируются по процессам, берётся самый загруженный движок.
- **Видеопамять** — занятая выделенная память; максимум шкалы для новой строки подбирается из
  `HKLM\SOFTWARE\Microsoft\DirectX\MaxDedicatedVideoMemory` (WMI `AdapterRAM` врёт на картах >4 ГБ).
- Выбор устройства в колонке «Оборудование» обновляет автоподпись строки («Диск C»); если подпись
  меняли вручную — она остаётся как есть.
- Показатели, которые Windows не отдаёт (счётчики недоступны, язык системы меняет имена экземпляров),
  остаются `--`.

### Файл настроек

`%LOCALAPPDATA%\ShepardPCMonitor\settings.json` — перезаписывается при подключении, «Применить»,
изменении галок и выходе из приложения; повреждённый или пустой файл заменяется значениями по умолчанию.

```json
{
  "Host": "192.168.1.50",
  "Port": 81,
  "IntervalMs": 1000,
  "MinimizeToTray": true,
  "StartWithWindows": false,
  "Metrics": [
    { "Key": "cpu", "Label": "CPU", "Unit": "%", "Color": "#00FFFF",
      "Decimals": 0, "Max": 100, "Enabled": true, "Instance": "" }
  ]
}
```

`Instance` — выбранный диск или сетевой адаптер; `""` значит «все устройства».

### Поведение в трее

При `MinimizeToTray` (по умолчанию включён) сворачивание и закрытие окна лишь прячут его в трей;
первый раз появляется подсказка. Двойной клик по значку или «Показать Shepard Monitor» возвращает окно,
«Выход» завершает приложение. Ключ реестра автозапуска обновляется при каждом старте, поэтому перенос
`.exe` не ломает автозапуск; флаг `--minimized` нужен, чтобы окно не мигало при загрузке Windows.

---

## 8. Инструменты

### `tools/ws_send.py` — проверка платы без клиента

```powershell
py -3 -m pip install websocket-client

py -3 tools/ws_send.py 192.168.1.50 "Привет с ПК" --color "#00ff00" --font 2
py -3 tools/ws_send.py 192.168.1.50 --clear
py -3 tools/ws_send.py 192.168.1.50 --monitor-config
py -3 tools/ws_send.py 192.168.1.50 --monitor-values "cpu=42,ram=63"
py -3 tools/ws_send.py 192.168.1.50 --display
```

`--monitor-config` отправляет демо-конфигурацию (CPU, ОЗУ, Uptime), `--port` меняет порт WebSocket.

### `tools/gen_font.py` — перегенерация шрифта

```powershell
py -3 -m pip install pillow
py -3 tools/gen_font.py     # создаёт include/Font8x16.h из C:/Windows/Fonts/arial.ttf
```

`include/Font8x16.h` — **сгенерированный файл, не редактировать вручную**.

### Из браузера

```js
const ws = new WebSocket('ws://192.168.1.50:81/');
ws.onopen = () => ws.send(JSON.stringify({ text: 'CPU 42%', color: '#00ff00' }));
```

---

## 9. Структура проекта

```
platformio.ini              — env esp32dev, TFT_eSPI + WebSockets, -Iinclude

include/tft_setup.h         — пины и драйвер дисплея (сенсор отключён)
include/config.h            — размеры экрана, цвета RGB565, порты, AP, таймауты
include/Font8x16.h          — сгенерированный шрифт (не редактировать)
include/font_render.h       — рендер UTF-8 текста 8x16 (перенос, обрезка, ширина)
include/ui.h                — примитивы отрисовки на TFT
include/json_lite.h         — минимальный разбор JSON из WebSocket
include/monitor.h           — конфигурация, значения и отрисовка режима монитора
include/net.h               — Wi-Fi, веб-портал, HTTP, WebSocket

src/main.cpp                — App: экраны Setup/Connecting/Display/Monitor, разбор команд
src/net.cpp                 — единственный владелец Wi-Fi, HTTP (:80), WS (:81), DNS, NVS
src/monitor.cpp             — режим монитора, инкрементальная отрисовка строк
src/json_lite.cpp           — парсер JSON
src/font_render.cpp         — шрифт и работа с текстом
src/ui.cpp                  — отрисовка

client/ShepardPCMonitor.Client/
  MainWindow.xaml(.cs)      — окно, тёмная тема, трей, --minimized
  Models/                   — MetricCatalog (10 показателей), AppSettings, DeviceOption
  Services/                 — MetricsCollector, HardwareInventory, WebSocketClientService,
                              SettingsStore, StartupManager, TrayIconService
  ViewModels/               — MainViewModel, MetricItemViewModel, RelayCommand, ViewModelBase

tools/ws_send.py            — тестовый WS-клиент, включая команды монитора
tools/gen_font.py           — перегенерация шрифта
```

---

## 10. Отладка

- **Экран белый после прошивки** — снизьте `SPI_FREQUENCY` в `include/tft_setup.h` (10 МГц уже стоит)
  и укоротите провода-дуплексы; проверьте подсветку `LED/BL`.
- **`[TFT] readback=0x0000 (expect 0xF800)`** — только диагностика SPI-линии MISO, не причина перезагрузки.
- **Ребут до первых `[WiFi]`-логов / `assert failed: tcpip_send_msg_wait_sem ... Invalid mbox`** —
  следствие вызова `WiFi.disconnect(true)` или `http_.begin()`/AP/DNS до `WiFi.mode(WIFI_STA)`.
  В текущем коде порядок соблюдён, соблюдайте его при правках `src/net.cpp`.
- **`/scan` подвешивает портал** — сканирование должно оставаться асинхронным
  (`WiFi.scanNetworks(true, true)` + опрос `WiFi.scanComplete()`).
- **Мерцает монитор** — правки отрисовки должны сохранять инкрементальный путь
  (кэш `drawnLabel`/`drawnValue`/`drawnBarW`, `invalidate()` только при смене конфигурации).
- **Клиент: строки с белым текстом на белом фоне** — стиль нужен и `Window`, и шапкам/ячейкам `DataGrid`,
  и `ComboBox`; колонки со списками (`Цвет`, `Оборудование`) — только `DataGridTemplateColumn`.
- **Показатель всегда `--`** — проверьте доступность счётчика (`typeperf "\Processor(_Total)\% Processor Time"`)
  и что выбранный экземпляр существует: имена категорий и экземпляров зависят от языка Windows.

Автотестов в проекте нет (`test/` — штатный README PlatformIO). Проверка изменений: сборка
`platformio run`, serial-лог 115200, отправка текста через `tools/ws_send.py` или WS,
сборка клиента `dotnet build client/ShepardPCMonitor.Client.sln -c Release`.
