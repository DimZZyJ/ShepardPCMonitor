using System.Collections.ObjectModel;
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
    private readonly RelayCommand _connectCommand;
    private readonly RelayCommand _disconnectCommand;
    private readonly RelayCommand _applyCommand;
    private bool _polling;

    private string _host;
    private int _port;
    private int _intervalMs;
    private string _statusText = "Не подключено";
    private bool _isConnected;
    private bool _isBusy;
    private bool _minimizeToTray;
    private bool _startWithWindows;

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
            if (MetricCatalog.ByKey(item.Key) is not null)
                Metrics.Add(new MetricItemViewModel(item, DevicesFor(item.Key, disks, adapters)));
        foreach (var definition in MetricCatalog.All)
            if (!Metrics.Any(x => x.Key == definition.Key))
                Metrics.Add(new MetricItemViewModel(ToSettings(definition),
                    DevicesFor(definition.Key, disks, adapters)) { IsNew = true });
        ApplyDetectedGpuMax();

        // Если exe переехал, запись автозапуска должна указывать на текущий путь.
        StartupManager.Set(_startWithWindows);

        _connectCommand = new RelayCommand(_ => _ = ConnectAsync(), _ => !IsConnected && !IsBusy);
        _disconnectCommand = new RelayCommand(_ => _ = DisconnectAsync(), _ => IsConnected);
        _applyCommand = new RelayCommand(_ => _ = ApplyAsync(), _ => IsConnected);
        MoveUpCommand = new RelayCommand(parameter => Move(parameter, -1));
        MoveDownCommand = new RelayCommand(parameter => Move(parameter, 1));
        ResetCommand = new RelayCommand(_ => ResetSettings());

        _timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(IntervalMs) };
        _timer.Tick += Timer_Tick;
    }

    public ObservableCollection<MetricItemViewModel> Metrics { get; } = [];

    private static IReadOnlyList<DeviceOption> DevicesFor(
        string key, IReadOnlyList<DeviceOption> disks, IReadOnlyList<DeviceOption> adapters) =>
        MetricCatalog.ByKey(key)?.Devices switch
        {
            DeviceSource.Disk => disks,
            DeviceSource.Network => adapters,
            _ => Array.Empty<DeviceOption>(),
        };

    public RelayCommand ConnectCommand => _connectCommand;
    public RelayCommand DisconnectCommand => _disconnectCommand;
    public RelayCommand ApplyCommand => _applyCommand;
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

    private async Task ConnectAsync()
    {
        if (IsBusy || IsConnected) return;
        if (string.IsNullOrWhiteSpace(Host))
        {
            StatusText = "Укажите IP-адрес или имя платы";
            return;
        }
        if (Port is < 1 or > 65535)
        {
            StatusText = "Неверный номер порта";
            return;
        }

        IsBusy = true;
        StatusText = $"Подключение к {Host}:{Port}...";
        try
        {
            await _socket.DisconnectAsync();
            using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(5));
            await _socket.ConnectAsync(new Uri($"ws://{Host}:{Port}/"), timeout.Token);

            IsConnected = true;
            StatusText = "Подключено — режим PC Monitor";
            Save();
            await SendConfigAsync();
            StartTimer();
        }
        catch (Exception ex)
        {
            await _socket.DisconnectAsync();
            HandleConnectionLost("Ошибка подключения: " + ex.Message);
        }
        finally
        {
            IsBusy = false;
        }
    }

    private async Task DisconnectAsync()
    {
        if (!IsConnected && !IsBusy) return;
        _timer.Stop();
        await _socket.DisconnectAsync();
        HandleConnectionLost("Отключено");
        Save();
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
        if (metrics.Length == 0)
        {
            StatusText = "Включите хотя бы один показатель";
            return null;
        }
        var config = new { interval = Math.Clamp(IntervalMs, 200, 10000), metrics };
        return JsonSerializer.Serialize(new { mode = "monitor", config });
    }

    private async Task SendConfigAsync()
    {
        var message = BuildConfigMessage();
        if (message is null) return;
        await _socket.SendAsync(message);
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
            foreach (var item in Metrics.Where(x => x.IsEnabled))
            {
                var value = _collector.Read(item.Key, item.Instance);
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
        IsBusy = false;
        foreach (var item in Metrics) item.ResetValue();
        StatusText = message;
    }

    private void Move(object? parameter, int delta)
    {
        if (parameter is not MetricItemViewModel item) return;
        var index = Metrics.IndexOf(item);
        var target = index + delta;
        if (index < 0 || target < 0 || target >= Metrics.Count) return;
        Metrics.Move(index, target);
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
        Save();
    }

    // Для только что появившихся строк "Видеопамять" подставляем реальный объём
    // VRAM вместо круглой заглушки из каталога.
    private void ApplyDetectedGpuMax()
    {
        foreach (var item in Metrics.Where(x => x.IsNew && x.Key == "vram"))
        {
            var totalMb = MetricsCollector.TotalDedicatedGpuMemoryMb();
            if (totalMb is > 0) item.Max = Math.Round(totalMb.Value);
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
    };

    private void RefreshCommands()
    {
        _connectCommand.RaiseCanExecuteChanged();
        _disconnectCommand.RaiseCanExecuteChanged();
        _applyCommand.RaiseCanExecuteChanged();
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
        });
    }

    public async ValueTask DisposeAsync()
    {
        _timer.Stop();
        try
        {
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
