using System.Globalization;
using ShepardPCMonitor.Client.Models;

namespace ShepardPCMonitor.Client.ViewModels;

/// <summary>Вариант отображения показателя.</summary>
public sealed class DisplayModeOption
{
    public string Value { get; init; } = "";
    public string Label { get; init; } = "";
}

/// <summary>Одна строка таблицы настроек показателя.</summary>
public sealed class MetricItemViewModel : ViewModelBase
{
    private static readonly IReadOnlyList<DisplayModeOption> PercentValueModes =
    [
        new() { Value = "percent", Label = "Проценты" },
        new() { Value = "value", Label = "Число" },
    ];

    private string _label;
    private string _unit;
    private string _colorHex;
    private int _decimals;
    private double _max;
    private bool _isEnabled;
    private string _instance;
    private string? _autoLabel;
    private string _valueText = "--";
    private double _progress;
    private string _displayMode;
    private double? _rawValue;

    public MetricItemViewModel(MetricSettings settings, IReadOnlyList<DeviceOption>? devices = null)
    {
        Key = settings.Key;
        _label = settings.Label;
        _unit = settings.Unit;
        _colorHex = settings.Color;
        _decimals = settings.Decimals;
        _max = settings.Max;
        _isEnabled = settings.Enabled;
        _instance = settings.Instance ?? "";
        Devices = devices ?? [];
        var def = MetricCatalog.ByKey(Key);
        SupportsDisplayMode = def?.SupportsDisplayMode ?? false;
        _displayMode = NormalizeDisplayMode(settings.DisplayMode, def);
        SyncDeviceLabel();
    }

    public string Key { get; }

    /// <summary>Варианты оборудования для этого показателя; пусто, если выбор не нужен.</summary>
    public IReadOnlyList<DeviceOption> Devices { get; }

    public bool HasDevices => Devices.Count > 0;

    public bool SupportsDisplayMode { get; }

    public IReadOnlyList<DisplayModeOption> DisplayModes => PercentValueModes;

    /// <summary>
    /// true, если строка добавлена из каталога, а не восстановлена из сохранённых
    /// настроек: такие строки получают автоопределённые значения (например, объём VRAM).
    /// </summary>
    public bool IsNew { get; set; }

    /// <summary>Режим отображения: "percent" или "value".</summary>
    public string DisplayMode
    {
        get => _displayMode;
        set
        {
            var normalized = NormalizeDisplayMode(value, MetricCatalog.ByKey(Key));
            if (!SetProperty(ref _displayMode, normalized)) return;
            ApplyDisplayModeDefaults();
            // Значение было получено в старом режиме — сбросим, чтобы не показать
            // проценты как мегабайты (или наоборот) до следующего опроса.
            _rawValue = null;
            ResetValue();
            OnPropertyChanged(nameof(DisplayModeIndex));
        }
    }

    public int DisplayModeIndex
    {
        get => _displayMode == "value" ? 1 : 0;
        set => DisplayMode = value == 1 ? "value" : "percent";
    }

    public string Label
    {
        get => _label;
        set => SetProperty(ref _label, value);
    }

    public string Unit
    {
        get => _unit;
        set
        {
            if (SetProperty(ref _unit, value)) RefreshDisplay();
        }
    }

    public string ColorHex
    {
        get => _colorHex;
        set => SetProperty(ref _colorHex, value);
    }

    public int Decimals
    {
        get => _decimals;
        set
        {
            if (SetProperty(ref _decimals, Math.Clamp(value, 0, 2))) RefreshDisplay();
        }
    }

    public double Max
    {
        get => _max;
        set
        {
            if (SetProperty(ref _max, value > 0 ? value : 100)) RefreshDisplay();
        }
    }

    public bool IsEnabled
    {
        get => _isEnabled;
        set => SetProperty(ref _isEnabled, value);
    }

    /// <summary>Выбранное оборудование ("" — все устройства суммируются).</summary>
    public string Instance
    {
        get => _instance;
        set
        {
            if (!SetProperty(ref _instance, value ?? "")) return;
            var previousAuto = _autoLabel;
            SyncDeviceLabel();
            var definition = MetricCatalog.ByKey(Key);
            // Подпись перезаписываем, только если она ещё каталожная или сгенерирована нами:
            // пользовательскую строку менять нельзя.
            if (definition is not null && (_label == definition.Title || _label == previousAuto))
                Label = _autoLabel ?? Label;
        }
    }

    /// <summary>Кэширует автоподпись вида «Диск чтение · C:» по текущему выбору.</summary>
    public void SyncDeviceLabel()
    {
        var definition = MetricCatalog.ByKey(Key);
        if (definition is null || Devices.Count == 0) return;
        var option = Devices.FirstOrDefault(d => d.Value == _instance);
        _autoLabel = option is null || option.IsAll
            ? definition.Title
            : $"{definition.Title} \u00b7 {option.Display}";
    }

    public string ValueText
    {
        get => _valueText;
        private set => SetProperty(ref _valueText, value);
    }

    public double Progress
    {
        get => _progress;
        private set => SetProperty(ref _progress, value);
    }

    /// <summary>Устанавливает "сырое" значение в текущем режиме отображения.</summary>
    public void SetValue(double value)
    {
        _rawValue = value;
        RefreshDisplay();
    }

    public void ResetValue()
    {
        _rawValue = null;
        ValueText = "--";
        Progress = 0;
    }

    /// <summary>Пересчитывает режим после изменения настроек (например, после автоопределения max VRAM).</summary>
    public void ApplyDisplayModeDefaults()
    {
        var def = MetricCatalog.ByKey(Key);
        if (def is null || !SupportsDisplayMode) return;

        if (Key == "ram")
        {
            if (_displayMode == "percent")
            {
                _unit = "%";
                _max = 100;
                _decimals = 0;
            }
            else
            {
                _unit = "\u041c\u0411";
                _max = Services.MetricsCollector.TotalPhysicalMemoryMb() ?? 32768;
                _decimals = 0;
            }
        }
        else if (Key == "vram")
        {
            if (_displayMode == "percent")
            {
                _unit = "%";
                _max = 100;
                _decimals = 0;
            }
            else
            {
                _unit = "\u041c\u0411";
                var totalMb = Services.MetricsCollector.TotalDedicatedGpuMemoryMb();
                if (totalMb is > 0) _max = Math.Round(totalMb.Value);
                else if (_max <= 0) _max = 8192;
                _decimals = 0;
            }
        }

        OnPropertyChanged(nameof(Unit));
        OnPropertyChanged(nameof(Max));
        OnPropertyChanged(nameof(Decimals));
    }

    private void RefreshDisplay()
    {
        if (!_rawValue.HasValue)
        {
            ValueText = "--";
            Progress = 0;
            return;
        }

        var value = _rawValue.Value;
        ValueText = value.ToString($"F{Decimals}", CultureInfo.InvariantCulture) + Unit;
        Progress = Math.Clamp(value / (Max > 0 ? Max : 100), 0, 1);
    }

    private static string NormalizeDisplayMode(string? value, MetricDefinition? def)
    {
        if (def is null || !def.SupportsDisplayMode) return "value";
        if (string.Equals(value, "percent", StringComparison.OrdinalIgnoreCase)) return "percent";
        if (string.Equals(value, "value", StringComparison.OrdinalIgnoreCase)) return "value";
        return def.DefaultDisplayMode == "percent" ? "percent" : "value";
    }

    public MetricSettings ToSettings() => new()
    {
        Key = Key,
        Label = Label,
        Unit = Unit,
        Color = ColorHex,
        Decimals = Decimals,
        Max = Max,
        Enabled = IsEnabled,
        Instance = _instance,
        DisplayMode = SupportsDisplayMode ? DisplayMode : null,
    };
}
