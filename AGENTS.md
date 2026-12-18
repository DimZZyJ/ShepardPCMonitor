# AGENTS

## Команды и проверка

- `platformio` не в PATH; использовать полный путь `C:\Users\Shepard-PC\.platformio\penv\Scripts\platformio.exe`.
- Сборка: `... run`. Прошивка: `... run -t upload --upload-port COMx`. Монитор: `... device monitor` (115200).
- Автотестов нет: в `test/` только штатный README PlatformIO. Проверять сборкой, serial-логом и отправкой текста через WS.
- WS-клиент: `py -3 -m pip install websocket-client`, затем `py -3 tools/ws_send.py <IP> "Привет" --color "#00ff00" --font 2` или `... --clear`.
- Клиент производительности ПК (WPF/MVVM): `dotnet build client/ShepardPCMonitor.Client.sln -c Release`, запуск — `dotnet run --project client/ShepardPCMonitor.Client/ShepardPCMonitor.Client.csproj`. Если C# Dev Kit задаёт `CustomAfterMicrosoftCommonTargets`, удалите переменную перед сборкой. Показатели GPU (`GPU Engine`, максимум по движкам) и видеопамять (`GPU Adapter Memory\Dedicated Usage`, байты; общий объём — из реестра `HKLM\SOFTWARE\Microsoft\DirectX\MaxDedicatedVideoMemory`) собираются тем же `MetricsCollector`. csproj включает и WPF, и WinForms (`NotifyIcon` для трея); глобальные using-пространства Forms удалены через `<Using Remove=...>` — в коде их подключают явно.
- Панель «Настройки» клиента: автозапуск пишется в `HKCU\...\CurrentVersion\Run` значением `"<exe>" --minimized` (`StartupManager`); с этим флагом окно при старте сразу уходит в трей. Сворачивание и закрытие окна прячут его в трей (`MinimizeToTray`, по умолчанию вкл.), выход — только из контекстного меню значка (`MainWindow.xaml.cs`, `TrayIconService`).
- Колонка «Оборудование» в таблице: `MetricSettings.Instance` хранит выбранный диск («C:», "" = все → `_Total`) или сетевой адаптер; список даёт `HardwareInventory` (DriveInfo + экземпляры счётчиков «Network Interface», имена из `NetworkInterface` для читаемости). `MetricsCollector.Read(key, instance)` учитывает экземпляр; при выборе устройства автоподпись строки обновляется (`MetricItemViewModel.SyncDeviceLabel`), кастомная подпись не трогается. Тёмная тема `MainWindow.xaml`: фон задаётся и на `Window` (иначе Grid-отступы белые), шапки/ячейки `DataGrid` и `ComboBox` со своими стилями — стандартные светлые невидимы с белым текстом. Колонки с комбобоксами («Цвет», «Оборудование») — только `DataGridTemplateColumn`: `DataGridComboBoxColumn` генерирует `ComboBox` без неявного стиля (белый список с белым текстом).

## Устройство

- `setup()/loop()` в `src/main.cpp` делегируют `App`: экраны Setup/Connecting/Display/Monitor, разбор JSON-команд и вывод текста на TFT.
- `src/monitor.cpp` + `include/monitor.h` — режим монитора производительности: конфигурация показателей и их значения приходят по WS от WPF-клиента из `client/`. Общий JSON-парсер — `src/json_lite.cpp`. Отрисовка тела инкрементальная: полный перерисов только после смены конфигурации/`invalidate()`, при потоке значений перерисовываются лишь изменившиеся ячейки (кэш `drawn*` в `MonitorMetric`) — иначе экран мерцает. Шапки в `main.cpp` тоже кэшируются (`headerLine1_/2_`).
- `src/net.cpp` — единственный владелец Wi-Fi, HTTP (:80), WebSocket (:81), DNS captive portal и NVS; `WebServer` запускается после инициализации Wi-Fi.
- Wi-Fi настраивается только через веб: AP `Shepard-Setup` со случайным паролем из `config.h`; SSID/пароль/URL обязательно выводятся на TFT и в serial. Сенсор, калибровку и экранную клавиатуру не возвращать.
- Endpoint'ы: `/` (отправка текста), `/wifi` (смена сети), `GET /scan`, `GET /status`, `POST /connect` (`ssid`, `pass`), `POST /forget`. Креды пишутся в NVS `shepard` только после успешного подключения; при таймауте/потере сети снова поднимается AP-портал.
- WS-протокол: plain text или JSON с полями `text`, `clear`, `color` (`#RRGGBB`), `font` (1–2); для монитора — `mode:"monitor"` с `config`/`values` и `mode:"display"` для выхода; UTF-8 с кириллицей рендерится своим шрифтом.
- `include/tft_setup.h` подхватывается TFT_eSPI через `build_flags = -Iinclude` из `platformio.ini`; пины и драйвер меняются только там. `TOUCH_CS` убран намеренно.
- `include/Font8x16.h` — сгенерированный файл, не редактировать вручную. Перегенерация: `py -3 tools/gen_font.py` (нужны Pillow и `C:/Windows/Fonts/arial.ttf`).

## Подводные камни

- Не вызывать `WiFi.disconnect(true)` и не запускать `http_.begin()`/AP/DNS до `WiFi.mode(WIFI_STA)`: на этом стеке получали `assert failed: tcpip_send_msg_wait_sem ... Invalid mbox` и ребут до первых `[WiFi]`-логов.
- `/scan` использует асинхронный `WiFi.scanNetworks(true, true)` и опрос `WiFi.scanComplete()`; блокирующий вариант замораживал веб-портал.
- `[TFT] readback=0x0000 (expect 0xF800)` в serial — только диагностика SPI, не причина ребута. Искать `[WiFi] Режим настройки: SSID=... PASS=...` и отсутствие assert'ов.
