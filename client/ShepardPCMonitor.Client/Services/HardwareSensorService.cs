using System.Diagnostics;
using LibreHardwareMonitor.Hardware;
using ShepardPCMonitor.Client.Models;

namespace ShepardPCMonitor.Client.Services;

/// <summary>Единый снимок аппаратных датчиков; обновление не чаще одного раза в секунду.</summary>
public sealed class HardwareSensorService : IDisposable
{
    private readonly Computer _computer = new()
    {
        IsCpuEnabled = true,
        IsGpuEnabled = true,
        IsMemoryEnabled = true,
        IsMotherboardEnabled = true,
        IsStorageEnabled = true,
        IsControllerEnabled = true,
    };
    private readonly List<SensorReading> _readings = [];
    private bool _opened;
    private bool _disposed;
    private long _lastUpdate;

    private sealed record SensorReading(string Id, string Label, string Group, SensorType Type, double? Value);

    public IReadOnlyList<DeviceOption> Devices(string key)
    {
        Refresh();
        var options = new List<DeviceOption> { new("", "Авто (максимум)", IsAll: true) };
        options.AddRange(Matching(key).OrderBy(s => s.Label, StringComparer.OrdinalIgnoreCase)
            .Select(s => new DeviceOption(s.Id, s.Label)));
        return options;
    }

    public double? Read(string key, string? instance)
    {
        Refresh();
        var sensors = Matching(key);
        if (!string.IsNullOrWhiteSpace(instance))
            return sensors.FirstOrDefault(s => s.Id == instance)?.Value;
        return sensors.Where(s => s.Value.HasValue).Select(s => s.Value).DefaultIfEmpty(null).Max();
    }

    private IEnumerable<SensorReading> Matching(string key) => _readings.Where(s => key switch
    {
        "temperature" => s.Type == SensorType.Temperature,
        "cpu_temp" => s.Group == "cpu" && s.Type == SensorType.Temperature,
        "gpu_temp" => s.Group == "gpu" && s.Type == SensorType.Temperature,
        "storage_temp" => s.Group == "storage" && s.Type == SensorType.Temperature,
        "board_temp" => s.Group == "board" && s.Type == SensorType.Temperature,
        "ram_temp" => s.Group == "memory" && s.Type == SensorType.Temperature,
        "cpu_clock" => s.Group == "cpu" && s.Type == SensorType.Clock,
        "gpu_clock" => s.Group == "gpu" && s.Type == SensorType.Clock,
        "cpu_power" => s.Group == "cpu" && s.Type == SensorType.Power,
        "gpu_power" => s.Group == "gpu" && s.Type == SensorType.Power,
        "fan" => s.Type == SensorType.Fan,
        "voltage" => s.Type == SensorType.Voltage,
        _ => false,
    });

    private void Refresh()
    {
        if (_disposed) return;
        if (_lastUpdate != 0 && Stopwatch.GetElapsedTime(_lastUpdate).TotalSeconds < 1) return;
        _readings.Clear();
        try
        {
            if (!_opened)
            {
                _computer.Open();
                _opened = true;
            }
            foreach (var hardware in _computer.Hardware) Update(hardware, "", "");
        }
        catch (Exception ex)
        {
            Trace.TraceWarning("Аппаратные датчики недоступны: {0}", ex.Message);
        }
        finally
        {
            _lastUpdate = Stopwatch.GetTimestamp();
        }
    }

    private void Update(IHardware hardware, string parentGroup, string parentName)
    {
        var group = hardware.HardwareType.ToString() switch
        {
            "Cpu" => "cpu",
            "GpuNvidia" or "GpuAmd" or "GpuIntel" => "gpu",
            "Storage" => "storage",
            "Memory" => "memory",
            "Motherboard" or "SuperIO" => "board",
            _ => parentGroup,
        };
        var name = string.IsNullOrEmpty(parentName) ? hardware.Name : parentName + " / " + hardware.Name;
        try
        {
            hardware.Update();
            foreach (var sensor in hardware.Sensors)
            {
                double? value = sensor.Value;
                if (value.HasValue && (!double.IsFinite(value.Value) ||
                    (sensor.SensorType is SensorType.Temperature or SensorType.Clock && value.Value <= 0)))
                    value = null;
                _readings.Add(new SensorReading(sensor.Identifier.ToString(), name + " · " + sensor.Name,
                    group, sensor.SensorType, value));
            }
        }
        catch (Exception ex)
        {
            // Сбой одного устройства не должен скрывать датчики остальных устройств.
            Trace.TraceWarning("Не удалось прочитать {0}: {1}", name, ex.Message);
        }
        foreach (var child in hardware.SubHardware) Update(child, group, name);
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        _readings.Clear();
        _computer.Close();
    }
}
