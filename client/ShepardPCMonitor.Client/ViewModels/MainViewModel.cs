using System.Collections.ObjectModel;
using System.IO;
using System.Net.Http;
using System.Text.Json;
using System.Windows;
using System.Windows.Threading;
using ShepardPCMonitor.Client.Models;
using ShepardPCMonitor.Client.Services;

namespace ShepardPCMonitor.Client.ViewModels;

public sealed class MainViewModel : ViewModelBase, IAsyncDisposable
{
    private readonly WebSocketClientService _socket = new();
    private readonly MetricsCollector _collector = new();
    private readonly DispatcherTimer _timer;
    private readonly DispatcherTimer _reconnectTimer;
    private Uri? _lastConnectedUri;
    private CancellationTokenSource? _connectCts;
    private Task? _connectTask;
    private bool _reconnectEnabled;
    private bool _disconnecting;
    private bool _disposed;
    private readonly RelayCommand _connectCommand;
    private readonly RelayCommand _disconnectCommand;
    private readonly RelayCommand _applyCommand;
    private readonly RelayCommand _applyUiCommand;
    private readonly RelayCommand _chooseBgCommand;
    private readonly RelayCommand _uploadBgCommand;
    private bool _polling;
    private bool _spriteBusy;
    private TaskCompletionSource<string>? _spriteTcs;

    private string _host;
    private int _port;
    private int _intervalMs;
    private string _statusText = "Не подключено";
    private bool _isConnected;
    private bool _isBusy;
    private bool _minimizeToTray;
    private bool _startWithWindows;

    // Оформление экрана (секция Ui настроек). Реальные значения приходят
    // из SettingsStore в конструкторе, инициализаторы — заглушки для nullable-анализа.
    private string _uiBg = "#000000", _uiPanel = "#101010", _uiPanel2 = "#184C28", _uiText = "#FFFFFF";
    private string _uiDim = "#7C7E7C", _uiAccent = "#00FFFF", _uiTrack = "#184C28";
    private int _uiColumns;
    private bool _uiBigValue;
    private bool _uiHeaderEnabled;
    private string _uiHeaderTitle = "PC Monitor";
    private bool _uiShowTitle = true;
    private bool _uiShowIp, _uiShowClients;
    private bool _uiShowTime;
    private int _uiLogo = -1;
    private string _uiDisplayFg = "#FFFFFF";
    private int _uiDisplayScale = 1;
    private int _uiDisplayRotation;
    private string _uiTimeZone = "UTC0";
    private bool _uiBgEnabled;
    private int _uiBgSlot;
    private string _backgroundFile = "";
    private int _brightness = 50;

    public MainViewModel()
    {
        var settings = SettingsStore.Load();
        _host = settings.Host;
        _port = settings.Port;
        _intervalMs = Math.Clamp(settings.IntervalMs, 200, 10000);
        _minimizeToTray = settings.MinimizeToTray;
        _startWithWindows = settings.StartWithWindows;

        var disks = HardwareInventory.Disks();
        var adapters = HardwareInventory.NetworkAdapters();
        foreach (var item in settings.Metrics)
        {
            var def = MetricCatalog.ByKey(item.Key);
            if (def is null) continue;
            SanitizeMetricSettings(item, def);
            Metrics.Add(new MetricItemViewModel(item, DevicesFor(def.Key, disks, adapters)));
        }
        foreach (var definition in MetricCatalog.All)
            if (!Metrics.Any(x => x.Key == definition.Key))
                Metrics.Add(new MetricItemViewModel(ToSettings(definition),
                    DevicesFor(definition.Key, disks, adapters)) { IsNew = true });
        ApplyDetectedGpuMax();
        foreach (var item in Metrics.Where(x => x.SupportsDisplayMode))
            item.ApplyDisplayModeDefaults();

        // Если exe переехал, запись автозапуска должна указывать на текущий путь.
        StartupManager.Set(_startWithWindows);

        _connectCommand = new RelayCommand(_ => _ = ConnectAsync(), _ => !IsConnected && !IsBusy && !_disconnecting);
        _disconnectCommand = new RelayCommand(_ => _ = DisconnectAsync(),
            _ => !_disconnecting && (IsConnected || IsBusy || _reconnectEnabled));
        _applyCommand = new RelayCommand(_ => _ = ApplyAsync(), _ => IsConnected);
        _applyUiCommand = new RelayCommand(_ => _ = ApplyUiAsync(), _ => IsConnected && !IsBusy);
        _chooseBgCommand = new RelayCommand(_ => ChooseBackground());
        _uploadBgCommand = new RelayCommand(_ => _ = UploadBackgroundAsync(),
                                            _ => IsConnected && !IsBusy && File.Exists(BackgroundFile));
        MoveUpCommand = new RelayCommand(parameter => Move(parameter, -1));
        MoveDownCommand = new RelayCommand(parameter => Move(parameter, 1));
        ResetCommand = new RelayCommand(_ => ResetSettings());
        RemoveMetricCommand = new RelayCommand(parameter =>
        {
            if (parameter is not MetricItemViewModel item) return;
            item.IsEnabled = false;
            item.ResetValue();
            RefreshAddedMetrics();
            Save();
        });
        RefreshAddedMetrics();

        _timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(IntervalMs) };
        _timer.Tick += Timer_Tick;
        _reconnectTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(5) };
        _reconnectTimer.Tick += ReconnectTimer_Tick;

        ApplyUiSection(settings.Ui);
        _socket.TextReceived += OnSocketText;
        _socket.Disconnected += OnSocketDisconnected;
    }

    public bool IsAdministrator
    {
        get
        {
            using var identity = System.Security.Principal.WindowsIdentity.GetCurrent();
            return new System.Security.Principal.WindowsPrincipal(identity)
                .IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);
        }
    }

    public string SensorAccessWarning
    {
        get
        {
            if (!LibreHardwareMonitor.PawnIo.PawnIo.IsInstalled)
                return "Для температуры CPU и других низкоуровневых датчиков требуется драйвер PawnIO. Он не установлен. Установите его с официального сайта https://pawnio.eu, затем полностью перезапустите клиент. Запуск от администратора не заменяет установку драйвера.";
            return IsAdministrator
                ? ""
                : "PawnIO установлен. Если температура CPU недоступна, нажмите «Перезапустить от администратора» внизу окна.";
        }
    }

    public bool HasSensorAccessWarning => SensorAccessWarning.Length > 0;

    public ObservableCollection<MetricItemViewModel> Metrics { get; } = [];
    public ObservableCollection<MetricItemViewModel> AddedMetrics { get; } = [];
    public RelayCommand RemoveMetricCommand { get; }

    private void RefreshAddedMetrics()
    {
        AddedMetrics.Clear();
        foreach (var item in Metrics.Where(m => m.IsEnabled).Take(10)) AddedMetrics.Add(item);
    }

    public bool AddMetrics(IEnumerable<MetricItemViewModel> selected)
    {
        var items = selected.Where(m => Metrics.Contains(m) && !m.IsEnabled).Distinct().ToList();
        if (Metrics.Count(m => m.IsEnabled) + items.Count > 10) return false;
        foreach (var item in items) item.IsEnabled = true;
        RefreshAddedMetrics();
        Save();
        return true;
    }

    private IReadOnlyList<DeviceOption> DevicesFor(
        string key, IReadOnlyList<DeviceOption> disks, IReadOnlyList<DeviceOption> adapters) =>
        MetricCatalog.ByKey(key)?.Devices switch
        {
            DeviceSource.Disk => disks,
            DeviceSource.Network => adapters,
            DeviceSource.Sensor => _collector.SensorDevices(key),
            _ => Array.Empty<DeviceOption>(),
        };

    public RelayCommand ConnectCommand => _connectCommand;
    public RelayCommand DisconnectCommand => _disconnectCommand;
    public RelayCommand ApplyCommand => _applyCommand;
    public RelayCommand ApplyUiCommand => _applyUiCommand;
    public RelayCommand ChooseBackgroundCommand => _chooseBgCommand;
    public RelayCommand UploadBackgroundCommand => _uploadBgCommand;
    public RelayCommand MoveUpCommand { get; }
    public RelayCommand MoveDownCommand { get; }
    public RelayCommand ResetCommand { get; }

    public string Host
    {
        get => _host;
        set => SetProperty(ref _host, value.Trim());
    }

    public int Port
    {
        get => _port;
        set => SetProperty(ref _port, value);
    }

    public int IntervalMs
    {
        get => _intervalMs;
        set => SetProperty(ref _intervalMs, value);
    }

    /// <summary>Прятать окно в трей при сворачивании и закрытии.</summary>
    public bool MinimizeToTray
    {
        get => _minimizeToTray;
        set
        {
            if (SetProperty(ref _minimizeToTray, value)) Save();
        }
    }

    /// <summary>Запуск клиента при старте Windows (HKCU Run, скрытно в трей).</summary>
    public bool StartWithWindows
    {
        get => _startWithWindows;
        set
        {
            if (!SetProperty(ref _startWithWindows, value)) return;
            if (!StartupManager.Set(value))
            {
                // Реестр недоступен — откатываем галочку, чтобы она не врала.
                _startWithWindows = !value;
                OnPropertyChanged(nameof(StartWithWindows));
                StatusText = "Не удалось изменить запись автозапуска в реестре";
                return;
            }
            Save();
        }
    }

    public string StatusText
    {
        get => _statusText;
        private set => SetProperty(ref _statusText, value);
    }

    // ------------------------------------------------------------------
    // Оформление экрана.
    // ------------------------------------------------------------------

    public string UiBg { get => _uiBg; set { if (SetProperty(ref _uiBg, value)) Save(); } }
    public string UiPanel { get => _uiPanel; set { if (SetProperty(ref _uiPanel, value)) Save(); } }
    public string UiPanel2 { get => _uiPanel2; set { if (SetProperty(ref _uiPanel2, value)) Save(); } }
    public string UiText { get => _uiText; set { if (SetProperty(ref _uiText, value)) Save(); } }
    public string UiDim { get => _uiDim; set { if (SetProperty(ref _uiDim, value)) Save(); } }
    public string UiAccent { get => _uiAccent; set { if (SetProperty(ref _uiAccent, value)) Save(); } }
    public string UiTrack { get => _uiTrack; set { if (SetProperty(ref _uiTrack, value)) Save(); } }
    public string UiDisplayFg { get => _uiDisplayFg; set { if (SetProperty(ref _uiDisplayFg, value)) Save(); } }
    public string UiHeaderTitle { get => _uiHeaderTitle; set { if (SetProperty(ref _uiHeaderTitle, value)) Save(); } }
    public string BackgroundFile
    {
        get => _backgroundFile;
        set
        {
            if (!SetProperty(ref _backgroundFile, value)) return;
            _uploadBgCommand.RaiseCanExecuteChanged();
            Save();
        }
    }

    public int UiColumns { get => _uiColumns; set { if (SetProperty(ref _uiColumns, Math.Clamp(value, 1, 2))) Save(); } }
    public int UiDisplayScale { get => _uiDisplayScale; set { if (SetProperty(ref _uiDisplayScale, Math.Clamp(value, 1, 2))) Save(); } }
    public int UiDisplayRotation { get => _uiDisplayRotation; set { if (SetProperty(ref _uiDisplayRotation, NormalizeRotation(value))) Save(); } }
    public int UiLogo { get => _uiLogo; set { if (SetProperty(ref _uiLogo, Math.Clamp(value, -1, 7))) Save(); } }
    public int UiBgSlot { get => _uiBgSlot; set { if (SetProperty(ref _uiBgSlot, Math.Clamp(value, 0, 3))) Save(); } }
    public int Brightness { get => _brightness; set { if (SetProperty(ref _brightness, Math.Clamp(value, 20, 100))) Save(); } }

    public bool UiBigValue { get => _uiBigValue; set { if (SetProperty(ref _uiBigValue, value)) Save(); } }
    public bool UiHeaderEnabled { get => _uiHeaderEnabled; set { if (SetProperty(ref _uiHeaderEnabled, value)) Save(); } }
    public bool UiShowTitle { get => _uiShowTitle; set { if (SetProperty(ref _uiShowTitle, value)) Save(); } }
    public bool UiShowIp { get => _uiShowIp; set { if (SetProperty(ref _uiShowIp, value)) Save(); } }
    public bool UiShowClients { get => _uiShowClients; set { if (SetProperty(ref _uiShowClients, value)) Save(); } }
    public bool UiShowTime { get => _uiShowTime; set { if (SetProperty(ref _uiShowTime, value)) Save(); } }
    public string UiTimeZone { get => _uiTimeZone; set { if (SetProperty(ref _uiTimeZone, string.IsNullOrWhiteSpace(value) ? "UTC0" : value.Trim())) Save(); } }
    public bool UiBgEnabled { get => _uiBgEnabled; set { if (SetProperty(ref _uiBgEnabled, value)) Save(); } }

    // Индексы для ComboBox (0-based соответствие спискам в XAML).
    public int UiColumnsIndex { get => UiColumns - 1; set => UiColumns = value + 1; }
    public int UiRowStyleIndex { get => UiBigValue ? 1 : 0; set => UiBigValue = value == 1; }
    public int UiDisplayScaleIndex { get => UiDisplayScale - 1; set => UiDisplayScale = value + 1; }
    public int UiDisplayRotationIndex { get => NormalizeRotation(UiDisplayRotation) / 90; set => UiDisplayRotation = value * 90; }
    public int UiLogoIndex { get => UiLogo + 1; set => UiLogo = value - 1; }

    // Прошивка принимает только кратные 90; прочее считываем как 0.
    private static int NormalizeRotation(int degrees) => degrees is 90 or 180 or 270 ? degrees : 0;

    public UiGrid PlacementGrid { get; set; } = new();
    public bool UiCustomLayout { get; set; }
    public List<UiMetricPlacement> UiPlacements { get; private set; } = [];
    public void SavePlacementEditor() => Save();
    public Task ReloadUiAsync() => FetchUiConfigAsync();

    private void ApplyUiSection(UiSection ui)
    {
        UiBg = ui.Theme.Bg;
        UiPanel = ui.Theme.Panel;
        UiPanel2 = ui.Theme.Panel2;
        UiText = ui.Theme.Text;
        UiDim = ui.Theme.Dim;
        UiAccent = ui.Theme.Accent;
        UiTrack = ui.Theme.Track;
        PlacementGrid = ui.Layout.Grid ?? new UiGrid();
        UiCustomLayout = ui.Layout.Custom;
        UiPlacements = ui.Layout.Items ?? [];
        UiColumns = ui.Layout.Columns;
        UiBigValue = ui.Layout.RowStyle == "big";
        UiHeaderEnabled = ui.Header.Enabled;
        UiHeaderTitle = ui.Header.Title;
        UiShowTitle = ui.Header.ShowTitle;
        UiShowIp = ui.Header.ShowIp;
        UiShowClients = ui.Header.ShowClients;
        UiShowTime = ui.Header.ShowTime;
        UiTimeZone = ui.Header.TimeZone;
        UiLogo = ui.Header.Logo;
        UiDisplayFg = ui.Display.Fg;
        UiDisplayScale = ui.Display.Scale;
        UiDisplayRotation = ui.Display.Rotation;
        UiBgEnabled = ui.Background.Enabled;
        UiBgSlot = ui.Background.Slot;
        BackgroundFile = ui.BackgroundFile;
        Brightness = ui.Brightness;
    }

    private UiSection CollectUiSection() => new()
    {
        Theme = new UiTheme
        {
            Bg = UiBg, Panel = UiPanel, Panel2 = UiPanel2, Text = UiText,
            Dim = UiDim, Accent = UiAccent, Track = UiTrack,
        },
        Layout = new UiLayout
        {
            Columns = UiColumns,
            Custom = UiCustomLayout,
            Grid = PlacementGrid,
            Items = UiPlacements,
            RowStyle = UiBigValue ? "big" : "bar",
        },
        Header = new UiHeader
        {
            Enabled = UiHeaderEnabled, Title = UiHeaderTitle, ShowTitle = UiShowTitle, ShowIp = UiShowIp,
            ShowClients = UiShowClients, ShowTime = UiShowTime, TimeZone = UiTimeZone, Logo = UiLogo,
        },
        Display = new UiDisplay
        {
            Fg = UiDisplayFg, Scale = UiDisplayScale, Rotation = NormalizeRotation(UiDisplayRotation),
        },
        Background = new UiBackground { Enabled = UiBgEnabled, Slot = UiBgSlot },
        BackgroundFile = BackgroundFile,
        Brightness = Brightness,
    };

    private string BuildUiMessage()
    {
        // Схема полей совпадает с UiSettings::applyFromJson на прошивке.
        var ui = new
        {
            theme = new { bg = UiBg, panel = UiPanel, panel2 = UiPanel2, text = UiText,
                          dim = UiDim, accent = UiAccent, track = UiTrack },
            layout = new { columns = UiColumns, rowStyle = UiBigValue ? "big" : "bar",
                custom = UiCustomLayout,
                grid = new { enabled = PlacementGrid.Enabled, columns = PlacementGrid.Columns, rows = PlacementGrid.Rows, gap = PlacementGrid.Gap, margin = PlacementGrid.Margin },
                items = UiPlacements.Select(p => new { key = p.Key, x = p.X, y = p.Y, w = p.W, h = p.H }) },
            header = new { enabled = UiHeaderEnabled, title = UiHeaderTitle, showTitle = UiShowTitle, showIp = UiShowIp,
                           showClients = UiShowClients, showTime = UiShowTime, timeZone = UiTimeZone, logo = UiLogo },
            display = new { fg = UiDisplayFg, scale = UiDisplayScale, rotation = NormalizeRotation(UiDisplayRotation) },
            background = new { enabled = UiBgEnabled, slot = UiBgSlot },
        };
        return JsonSerializer.Serialize(new { mode = "ui", ui });
    }

    private async Task ApplyUiAsync()
    {
        Save();
        try
        {
            await _socket.SendAsync(BuildUiMessage());
            StatusText = "Оформление отправлено на плату";
        }
        catch (Exception ex)
        {
            HandleConnectionLost("Ошибка отправки оформления: " + ex.Message);
        }
    }

    private void ChooseBackground()
    {
        var dialog = new Microsoft.Win32.OpenFileDialog
        {
            Title = "Фон для дисплея",
            Filter = "Изображения|*.png;*.jpg;*.jpeg;*.bmp|Все файлы|*.*",
        };
        if (dialog.ShowDialog() == true) BackgroundFile = dialog.FileName;
    }

    private async Task UploadBackgroundAsync()
    {
        if (_spriteBusy || !IsConnected) return;
        if (string.IsNullOrWhiteSpace(BackgroundFile) || !File.Exists(BackgroundFile))
        {
            StatusText = "Выберите файл фона";
            return;
        }
        _spriteBusy = true;
        StatusText = "Загрузка фона…";
        try
        {
            // WPF-классы рисования привязаны к UI-потоку, кодирование быстрое.
            // Фон обязан совпадать с текущей ориентацией экрана платы (проверка в sprites.cpp).
            var portrait = NormalizeRotation(UiDisplayRotation) is 90 or 270;
            var (bw, bh) = portrait ? (240, 320) : (320, 240);
            var pixels = SpriteUploader.Encode(BackgroundFile, bw, bh, Brightness / 100.0);
            await _socket.SendAsync(BuildUiMessage());
            await SpriteUploader.UploadAsync(_socket, "bg", UiBgSlot, pixels, () => WaitForSpriteAsync());
            UiBgEnabled = true;
            await _socket.SendAsync(BuildUiMessage());
            StatusText = $"Фон загружен в слот {UiBgSlot} и включён";
        }
        catch (Exception ex)
        {
            StatusText = "Фон не загружен: " + ex.Message;
        }
        finally
        {
            _spriteBusy = false;
        }
    }

    private void OnSocketText(string text)
    {
        // Прошивка отвечает {"sprite":"ready"|"ok"|"error"} на шаги загрузки.
        if (!text.StartsWith("{\"sprite\"") || _spriteTcs is null) return;
        try
        {
            using var doc = JsonDocument.Parse(text);
            if (doc.RootElement.TryGetProperty("sprite", out var status))
            {
                var tcs = Interlocked.Exchange(ref _spriteTcs, null);
                if (status.GetString() == "error")
                {
                    var reason = doc.RootElement.TryGetProperty("reason", out var value)
                        ? value.GetString() : null;
                    tcs?.TrySetException(new InvalidOperationException(
                        "Плата отвергла загрузку: " + (reason ?? "причина не указана")));
                }
                else
                {
                    tcs?.TrySetResult(status.GetString() ?? "unknown");
                }
            }
        }
        catch (JsonException)
        {
            // Чужое сообщение — игнорируем.
        }
    }

    private async Task<string> WaitForSpriteAsync(int timeoutMs = 25000)
    {
        var tcs = new TaskCompletionSource<string>(TaskCreationOptions.RunContinuationsAsynchronously);
        _spriteTcs = tcs;
        var completed = await Task.WhenAny(tcs.Task, Task.Delay(timeoutMs));
        Interlocked.CompareExchange(ref _spriteTcs, null, tcs);
        if (completed != tcs.Task)
            throw new TimeoutException("Плата не ответила на команду загрузки за 25 секунд");
        return await tcs.Task;
    }

    /// <summary>
    /// Читает фактические настройки с платы (GET /ui/config), чтобы панель
    /// показывала то, что задано в том числе через веб-интерфейс.
    /// </summary>
    private async Task FetchUiConfigAsync()
    {
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(4) };
            var json = await http.GetStringAsync($"http://{Host}/ui/config");
            var cfg = JsonSerializer.Deserialize<UiConfigResponse>(json, new JsonSerializerOptions { PropertyNameCaseInsensitive = true });
            if (cfg?.Ui is { } ui && IsConnected && !_disconnecting && !_disposed)
            {
                ui.BackgroundFile = BackgroundFile;
                ui.Brightness = Brightness;
                ApplyUiSection(ui);
                StatusText = "Оформление синхронизировано с платой";
            }
        }
        catch
        {
            // Старая прошивка без /ui/config или недоступный HTTP — не беда.
        }
    }

    public bool IsConnected
    {
        get => _isConnected;
        private set
        {
            if (SetProperty(ref _isConnected, value)) RefreshCommands();
        }
    }

    private bool IsBusy
    {
        get => _isBusy;
        set
        {
            if (SetProperty(ref _isBusy, value)) RefreshCommands();
        }
    }

    /// <summary>Автоподключение при запуске по сохранённым настройкам.</summary>
    public async Task AutoConnectOnStartupAsync()
    {
        if (IsConnected || IsBusy) return;
        if (string.IsNullOrWhiteSpace(Host)) return;
        await ConnectAsync();
    }

    private Task ConnectAsync()
    {
        if (IsBusy || IsConnected || _disconnecting || _disposed) return Task.CompletedTask;
        if (string.IsNullOrWhiteSpace(Host))
        {
            StatusText = "Укажите IP-адрес или имя платы";
            return Task.CompletedTask;
        }
        if (Port is < 1 or > 65535)
        {
            StatusText = "Неверный номер порта";
            return Task.CompletedTask;
        }
        if (!Uri.TryCreate($"ws://{Host}:{Port}/", UriKind.Absolute, out var uri))
        {
            StatusText = "Неверный адрес платы";
            return Task.CompletedTask;
        }

        return _connectTask = ConnectToAsync(uri);
    }

    private async Task ConnectToAsync(Uri uri)
    {
        IsBusy = true;
        StatusText = $"Подключение к {uri.Host}:{uri.Port}...";
        using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(5));
        _connectCts = timeout;
        try
        {
            await _socket.ConnectAsync(uri, timeout.Token);
            timeout.Token.ThrowIfCancellationRequested();
            await SendConfigAsync(timeout.Token);
            timeout.Token.ThrowIfCancellationRequested();

            _lastConnectedUri = uri;
            _reconnectEnabled = true;
            _reconnectTimer.Stop();
            IsConnected = true;
            StatusText = "Подключено — режим PC Monitor";
            Save();
            StartTimer();
            _ = FetchUiConfigAsync();
        }
        catch (Exception ex)
        {
            await _socket.DisconnectAsync();
            if (!_disconnecting && !_disposed)
                HandleConnectionLost("Ошибка подключения: " + ex.Message);
        }
        finally
        {
            _connectCts = null;
            IsBusy = false;
        }
    }

    private void ReconnectTimer_Tick(object? sender, EventArgs e)
    {
        if (!_reconnectEnabled || _lastConnectedUri is null || IsConnected || IsBusy || _disconnecting || _disposed)
            return;
        _connectTask = ConnectToAsync(_lastConnectedUri);
    }

    private void OnSocketDisconnected(string? error)
    {
        _timer.Dispatcher.BeginInvoke(new Action(() =>
        {
            if (_disposed || _disconnecting || IsBusy || !IsConnected || _socket.IsConnected) return;
            HandleConnectionLost(error is null ? "Соединение с платой потеряно" : "Соединение потеряно: " + error);
        }));
    }

    private async Task DisconnectAsync()
    {
        if (_disconnecting) return;
        _disconnecting = true;
        _reconnectEnabled = false;
        _reconnectTimer.Stop();
        _timer.Stop();
        IsConnected = false;
        _connectCts?.Cancel();
        RefreshCommands();
        try
        {
            if (_connectTask is not null) await _connectTask;
            await _socket.DisconnectAsync();
            HandleConnectionLost("Отключено");
            Save();
        }
        finally
        {
            _disconnecting = false;
            RefreshCommands();
        }
    }

    private async Task ApplyAsync()
    {
        Save();
        if (!IsConnected)
        {
            StatusText = "Сначала подключитесь к плате";
            return;
        }
        try
        {
            await SendConfigAsync();
            StartTimer();
            StatusText = "Настройки отправлены на плату";
        }
        catch (Exception ex)
        {
            HandleConnectionLost("Ошибка отправки: " + ex.Message);
        }
    }

    private string? BuildConfigMessage()
    {
        var metrics = Metrics.Where(x => x.IsEnabled).Take(10)
            .Select(x => new
            {
                key = x.Key,
                label = x.Label,
                unit = x.Unit,
                color = x.ColorHex,
                decimals = x.Decimals,
                max = x.Max,
                enabled = true,
            }).ToArray();
        var config = new { interval = Math.Clamp(IntervalMs, 200, 10000), metrics };
        return JsonSerializer.Serialize(new { mode = "monitor", config });
    }

    private async Task SendConfigAsync(CancellationToken cancellationToken = default)
    {
        var message = BuildConfigMessage();
        if (message is null) return;
        await _socket.SendAsync(message, cancellationToken);
    }

    private void StartTimer()
    {
        _timer.Stop();
        _timer.Interval = TimeSpan.FromMilliseconds(Math.Clamp(IntervalMs, 200, 10000));
        _timer.Start();
    }

    private async void Timer_Tick(object? sender, EventArgs e)
    {
        // Отправка идёт в фоне, поэтому следующий тик может наступить до завершения:
        // не допускаем параллельного опроса и перестановки сообщений.
        if (!IsConnected || _polling) return;
        if (!_socket.IsConnected)
        {
            HandleConnectionLost("Соединение с платой потеряно");
            return;
        }

        _polling = true;
        var values = new Dictionary<string, double>(StringComparer.Ordinal);
        try
        {
            var requested = Metrics.Where(x => x.IsEnabled)
                .Select(item => (Item: item, Instance: item.Instance, Mode: item.DisplayMode)).ToArray();
            var readings = await Task.Run(() => requested.Select(request =>
                (Request: request, Value: _collector.Read(request.Item.Key, request.Instance, request.Mode))).ToArray());
            if (!IsConnected) return;
            foreach (var reading in readings)
            {
                var item = reading.Request.Item;
                if (!item.IsEnabled || item.Instance != reading.Request.Instance || item.DisplayMode != reading.Request.Mode)
                    continue;
                var value = reading.Value;
                if (value.HasValue && double.IsFinite(value.Value))
                {
                    item.SetValue(value.Value);
                    values[item.Key] = Math.Round(value.Value, 3);
                }
                else
                {
                    item.ResetValue();
                }
            }
            if (values.Count > 0)
                await _socket.SendAsync(JsonSerializer.Serialize(new { mode = "monitor", values }));
        }
        catch (Exception ex)
        {
            HandleConnectionLost("Ошибка опроса показателей: " + ex.Message);
        }
        finally
        {
            _polling = false;
        }
    }

    private void HandleConnectionLost(string message)
    {
        _timer.Stop();
        IsConnected = false;
        foreach (var item in Metrics) item.ResetValue();
        if (_reconnectEnabled && _lastConnectedUri is not null && !_disconnecting && !_disposed)
        {
            StatusText = $"{message}. Повторное подключение к {_lastConnectedUri.Host}:{_lastConnectedUri.Port} каждые 5 секунд";
            if (!_reconnectTimer.IsEnabled) _reconnectTimer.Start();
        }
        else
        {
            StatusText = message;
        }
        RefreshCommands();
    }

    private void Move(object? parameter, int delta)
    {
        if (parameter is not MetricItemViewModel item) return;
        var added = Metrics.Where(m => m.IsEnabled).ToList();
        var index = added.IndexOf(item);
        var target = index + delta;
        if (index < 0 || target < 0 || target >= added.Count) return;
        Metrics.Move(Metrics.IndexOf(item), Metrics.IndexOf(added[target]));
        RefreshAddedMetrics();
        Save();
    }

    private void ResetSettings()
    {
        var defaults = SettingsStore.Default();
        foreach (var item in Metrics)
        {
            var definition = MetricCatalog.ByKey(item.Key);
            if (definition is null) continue;
            item.Instance = "";
            item.Label = definition.Title;
            item.Unit = definition.Unit;
            item.ColorHex = definition.Color;
            item.Decimals = definition.Decimals;
            item.Max = definition.Max;
            item.SyncDeviceLabel();
            if (definition.SupportsDisplayMode)
                item.DisplayMode = definition.DefaultDisplayMode;
        }
        Host = defaults.Host;
        Port = defaults.Port;
        IntervalMs = defaults.IntervalMs;
        for (var i = 0; i < MetricCatalog.All.Count; i++)
        {
            var current = Metrics.ToList().FindIndex(x => x.Key == MetricCatalog.All[i].Key);
            if (current >= 0 && current != i) Metrics.Move(current, i);
        }
        var enabled = defaults.Metrics.Where(x => x.Enabled).Select(x => x.Key).ToHashSet();
        foreach (var item in Metrics)
        {
            item.IsEnabled = enabled.Contains(item.Key);
            item.IsNew = item.Key == "vram"; // при сбросе снова подставляем реальный объём VRAM
        }
        ApplyDetectedGpuMax();
        foreach (var item in Metrics.Where(x => x.SupportsDisplayMode))
            item.ApplyDisplayModeDefaults();
        ApplyUiSection(defaults.Ui);
        RefreshAddedMetrics();
        if (IsConnected) _ = _socket.SendAsync("{\"mode\":\"ui\",\"reset\":true}");
        Save();
    }

    // Для только что появившихся строк "Видеопамять" подставляем реальный объём
    // VRAM вместо круглой заглушки из каталога.
    private void ApplyDetectedGpuMax()
    {
        foreach (var item in Metrics.Where(x => x.IsNew && x.Key == "vram"))
        {
            var totalMb = MetricsCollector.TotalDedicatedGpuMemoryMb();
            if (totalMb is > 0)
            {
                item.Max = Math.Round(totalMb.Value);
                item.ApplyDisplayModeDefaults();
            }
        }
    }

    private static MetricSettings ToSettings(MetricDefinition definition) => new()
    {
        Key = definition.Key,
        Label = definition.Title,
        Unit = definition.Unit,
        Color = definition.Color,
        Decimals = definition.Decimals,
        Max = definition.Max,
        Enabled = false,
        DisplayMode = definition.SupportsDisplayMode ? definition.DefaultDisplayMode : null,
    };

    /// <summary>
    /// Чинит настройки, повреждённые старой записью файла в неверной кодировке:
    /// если Unit/Label содержит '?' или пуст для показателя, у которого есть значение в каталоге,
    /// берём безопасные значения из каталога.
    /// </summary>
    private static void SanitizeMetricSettings(MetricSettings settings, MetricDefinition def)
    {
        if (string.IsNullOrWhiteSpace(settings.Label)
            || settings.Label.Contains("??", StringComparison.Ordinal)
            || settings.Label.Contains('?', StringComparison.Ordinal))
            settings.Label = def.Title;

        if (string.IsNullOrWhiteSpace(settings.Unit) && !string.IsNullOrEmpty(def.Unit))
            settings.Unit = def.Unit;
        else if (settings.Unit.Contains('?', StringComparison.Ordinal)
                 || settings.Unit.Contains('\uFFFD', StringComparison.Ordinal))
            settings.Unit = def.Unit;

        if (def.SupportsDisplayMode && string.IsNullOrWhiteSpace(settings.DisplayMode))
            settings.DisplayMode = def.DefaultDisplayMode;
    }

    private void RefreshCommands()
    {
        _connectCommand.RaiseCanExecuteChanged();
        _disconnectCommand.RaiseCanExecuteChanged();
        _applyCommand.RaiseCanExecuteChanged();
        _applyUiCommand.RaiseCanExecuteChanged();
        _uploadBgCommand.RaiseCanExecuteChanged();
    }

    public void Save()
    {
        SettingsStore.Save(new AppSettings
        {
            Host = Host,
            Port = Port,
            IntervalMs = IntervalMs,
            MinimizeToTray = MinimizeToTray,
            StartWithWindows = StartWithWindows,
            Metrics = Metrics.Select(x => x.ToSettings()).ToList(),
            Ui = CollectUiSection(),
        });
    }

    public async ValueTask DisposeAsync()
    {
        _disposed = true;
        _socket.Disconnected -= OnSocketDisconnected;
        _socket.TextReceived -= OnSocketText;
        _reconnectEnabled = false;
        _reconnectTimer.Stop();
        _timer.Stop();
        _connectCts?.Cancel();
        try
        {
            if (_connectTask is not null) await _connectTask;
            await _socket.DisconnectAsync();
        }
        catch
        {
            // Закрытие окна не должно падать из-за соединения.
        }
        _socket.Dispose();
        _collector.Dispose();
    }
}
