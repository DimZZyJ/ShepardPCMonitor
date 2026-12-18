using System.Globalization;
using ShepardPCMonitor.Client.Models;

namespace ShepardPCMonitor.Client.ViewModels;

/// <summary>Одна строка таблицы настроек показателя.</summary>
public sealed class MetricItemViewModel : ViewModelBase
{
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
        SyncDeviceLabel();
    }

    public string Key { get; }

    /// <summary>Варианты оборудования для этого показателя; пусто, если выбор не нужен.</summary>
    public IReadOnlyList<DeviceOption> Devices { get; }

    public bool HasDevices => Devices.Count > 0;

    /// <summary>
    /// true, если строка добавлена из каталога, а не восстановлена из сохранённых
    /// настроек: такие строки получают автоопределённые значения (например, объём VRAM).
    /// </summary>
    public bool IsNew { get; set; }

    public string Label
    {
        get => _label;
        set => SetProperty(ref _label, value);
    }

    public string Unit
    {
        get => _unit;
        set => SetProperty(ref _unit, value);
    }

    public string ColorHex
    {
        get => _colorHex;
        set => SetProperty(ref _colorHex, value);
    }

    public int Decimals
    {
        get => _decimals;
        set => SetProperty(ref _decimals, Math.Clamp(value, 0, 2));
    }

    public double Max
    {
        get => _max;
        set => SetProperty(ref _max, value > 0 ? value : 100);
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
            : $"{definition.Title} · {option.Display}";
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

    public void SetValue(double value)
    {
        ValueText = value.ToString($"F{Decimals}", CultureInfo.InvariantCulture) + Unit;
        Progress = Math.Clamp(value / (Max > 0 ? Max : 100), 0, 1);
    }

    public void ResetValue()
    {
        ValueText = "--";
        Progress = 0;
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
    };
}
