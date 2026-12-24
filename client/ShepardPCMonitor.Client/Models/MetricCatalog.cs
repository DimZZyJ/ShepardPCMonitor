namespace ShepardPCMonitor.Client.Models;

/// <summary>Какое оборудование можно выбрать источником для показателя.</summary>
public enum DeviceSource
{
    None,
    Disk,
    Network,
    Sensor,
}

/// <summary>Описание показателя, который умеет собирать клиент.</summary>
public sealed class MetricDefinition
{
    public required string Key { get; init; }
    public required string Title { get; init; }
    public string Unit { get; init; } = "";
    public double Max { get; init; } = 100;
    public int Decimals { get; init; }
    public string Color { get; init; } = "#00FFFF";
    public DeviceSource Devices { get; init; } = DeviceSource.None;

    /// <summary>Показатель поддерживает переключение "проценты / число".</summary>
    public bool SupportsDisplayMode { get; init; }

    /// <summary>Режим по умолчанию: "percent" или "value".</summary>
    public string DefaultDisplayMode { get; init; } = "value";
}

public static class MetricCatalog
{
    public static readonly IReadOnlyList<MetricDefinition> All =
    [
        new() { Key = "cpu",        Title = "CPU",             Unit = "%",    Max = 100, Decimals = 0, Color = "#00FFFF" },
        new() { Key = "ram",        Title = "ОЗУ",             Unit = "%",    Max = 100, Decimals = 0, Color = "#00FF00", SupportsDisplayMode = true, DefaultDisplayMode = "percent" },
        new() { Key = "gpu",        Title = "GPU",             Unit = "%",    Max = 100, Decimals = 0, Color = "#B57BFF" },
        new() { Key = "vram",       Title = "Видеопамять",     Unit = "МБ",   Max = 8192, Decimals = 0, Color = "#FF4D6D", SupportsDisplayMode = true, DefaultDisplayMode = "value" },
        new() { Key = "disk_read",  Title = "Диск чтение",     Unit = "МБ/с", Max = 100, Decimals = 1, Color = "#FFCC00", Devices = DeviceSource.Disk },
        new() { Key = "disk_write", Title = "Диск запись",     Unit = "МБ/с", Max = 100, Decimals = 1, Color = "#FF8800", Devices = DeviceSource.Disk },
        new() { Key = "net_down",   Title = "Сеть входящая",   Unit = "МБ/с", Max = 50,  Decimals = 1, Color = "#7B9CFF", Devices = DeviceSource.Network },
        new() { Key = "net_up",     Title = "Сеть исходящая",  Unit = "МБ/с", Max = 50,  Decimals = 1, Color = "#FF66CC", Devices = DeviceSource.Network },
        new() { Key = "temperature", Title = "Температурный датчик", Unit = "°C", Max = 100, Decimals = 1, Color = "#FF8800", Devices = DeviceSource.Sensor },
        new() { Key = "cpu_temp", Title = "Температура CPU", Unit = "°C", Max = 100, Decimals = 1, Color = "#FF8800", Devices = DeviceSource.Sensor },
        new() { Key = "gpu_temp", Title = "Температура GPU", Unit = "°C", Max = 100, Decimals = 1, Color = "#FF4D6D", Devices = DeviceSource.Sensor },
        new() { Key = "storage_temp", Title = "Температура SSD/HDD", Unit = "°C", Max = 80, Decimals = 1, Color = "#FFCC00", Devices = DeviceSource.Sensor },
        new() { Key = "board_temp", Title = "Температура платы", Unit = "°C", Max = 100, Decimals = 1, Color = "#FF66CC", Devices = DeviceSource.Sensor },
        new() { Key = "ram_temp", Title = "Температура памяти", Unit = "°C", Max = 100, Decimals = 1, Color = "#00FF00", Devices = DeviceSource.Sensor },
        new() { Key = "cpu_clock", Title = "Частота CPU", Unit = "МГц", Max = 6000, Decimals = 0, Color = "#00FFFF", Devices = DeviceSource.Sensor },
        new() { Key = "gpu_clock", Title = "Частота GPU", Unit = "МГц", Max = 3500, Decimals = 0, Color = "#B57BFF", Devices = DeviceSource.Sensor },
        new() { Key = "cpu_power", Title = "Мощность CPU", Unit = "Вт", Max = 250, Decimals = 1, Color = "#FF8800", Devices = DeviceSource.Sensor },
        new() { Key = "gpu_power", Title = "Мощность GPU", Unit = "Вт", Max = 450, Decimals = 1, Color = "#FF4D6D", Devices = DeviceSource.Sensor },
        new() { Key = "fan", Title = "Вентилятор", Unit = "об/м", Max = 3000, Decimals = 0, Color = "#7B9CFF", Devices = DeviceSource.Sensor },
        new() { Key = "voltage", Title = "Напряжение", Unit = "В", Max = 12, Decimals = 2, Color = "#FFCC00", Devices = DeviceSource.Sensor },
        new() { Key = "disk_used", Title = "Диск занят", Unit = "%", Max = 100, Decimals = 1, Color = "#FFCC00", Devices = DeviceSource.Disk },
        new() { Key = "disk_free", Title = "Диск свободно", Unit = "ГБ", Max = 1000, Decimals = 1, Color = "#00FF00", Devices = DeviceSource.Disk },
        new() { Key = "ram_free", Title = "ОЗУ свободно", Unit = "МБ", Max = 32768, Decimals = 0, Color = "#00FF00" },
        new() { Key = "cpu_queue", Title = "Очередь CPU", Unit = "", Max = 32, Decimals = 0, Color = "#00FFFF" },
        new() { Key = "processes",  Title = "Процессы",        Unit = "",     Max = 500, Decimals = 0, Color = "#FFFFFF" },
        new() { Key = "uptime",     Title = "Время работы",    Unit = "ч",    Max = 168, Decimals = 1, Color = "#FFFFFF" },
    ];

    public static MetricDefinition? ByKey(string key) =>
        All.FirstOrDefault(item => item.Key == key);
}
