using System.Diagnostics;
using System.Globalization;
using Microsoft.Win32;
using System.Runtime.InteropServices;

namespace ShepardPCMonitor.Client.Services;

/// <summary>
/// Собирает показатели Windows через PerformanceCounter, системные API и LibreHardwareMonitor.
/// Возвращает null, если показатель недоступен на этом компьютере.
/// </summary>
public sealed class MetricsCollector : IDisposable
{
    private const double BytesPerMb = 1024.0 * 1024.0;

    private readonly object _gate = new();
    private readonly Dictionary<string, PerformanceCounter> _counters = new();
    private readonly Dictionary<string, List<PerformanceCounter>> _networkCounters = new();
    private readonly Dictionary<string, PerformanceCounter> _gpuEngineCounters = new();
    private readonly Dictionary<string, PerformanceCounter> _gpuMemoryCounters = new();
    private readonly HardwareSensorService _sensors = new();
    private bool _disposed;

    public IReadOnlyList<Models.DeviceOption> SensorDevices(string key)
    {
        lock (_gate) return _disposed ? [] : _sensors.Devices(key);
    }

    /// <param name="key">Ключ показателя из <see cref="Models.MetricCatalog"/>.</param>
    /// <param name="instance">
    /// Экземпляр оборудования (том, сетевой адаптер или ID датчика); пусто — агрегировать по умолчанию.
    /// </param>
    /// <param name="displayMode">Для поддерживаемых показателей: "percent" или "value".</param>
    public double? Read(string key, string? instance = null, string? displayMode = null)
    {
        lock (_gate)
        {
            if (_disposed) return null;
            try
            {
                return key switch
                {
                    "cpu" => Counter("Processor", "% Processor Time", "_Total"),
                    "ram" => string.Equals(displayMode, "value", StringComparison.OrdinalIgnoreCase)
                        ? RamUsedMb()
                        : RamLoadPercent(),
                    "gpu" => GpuLoadPercent(),
                    "vram" => string.Equals(displayMode, "percent", StringComparison.OrdinalIgnoreCase)
                        ? GpuDedicatedMemoryPercent()
                        : GpuDedicatedMemoryMb(),
                    "disk_read" => Counter("LogicalDisk", "Disk Read Bytes/sec", DiskInstance(instance)) / BytesPerMb,
                    "disk_write" => Counter("LogicalDisk", "Disk Write Bytes/sec", DiskInstance(instance)) / BytesPerMb,
                    "net_down" => NetworkCounter("Bytes Received/sec", instance) / BytesPerMb,
                    "net_up" => NetworkCounter("Bytes Sent/sec", instance) / BytesPerMb,
                    "disk_used" => DiskSpace(instance, percent: true),
                    "disk_free" => DiskSpace(instance, percent: false),
                    "ram_free" => RamFreeMb(),
                    "cpu_queue" => Counter("System", "Processor Queue Length", ""),
                    "processes" => ProcessCount(),
                    "uptime" => Environment.TickCount64 / 3600000.0,
                    _ when Models.MetricCatalog.ByKey(key)?.Devices == Models.DeviceSource.Sensor => _sensors.Read(key, instance),
                    _ => null,
                };
            }
            catch
            {
                return null;
            }
        }
    }

    // Экземпляр "LogicalDisk": том «C:» или "_Total" по всем томам.
    private static string DiskInstance(string? instance) =>
        string.IsNullOrWhiteSpace(instance) ? "_Total" : instance.Trim().TrimEnd('\\');

    private double Counter(string category, string name, string instance)
    {
        var id = $"{category}/{name}/{instance}";
        if (!_counters.TryGetValue(id, out var counter))
        {
            counter = new PerformanceCounter(category, name, instance, readOnly: true);
            counter.NextValue(); // первое чтение всегда возвращает 0 — разогрев
            _counters[id] = counter;
        }
        return counter.NextValue();
    }

    private static double ProcessCount()
    {
        var processes = Process.GetProcesses();
        try
        {
            return processes.Length;
        }
        finally
        {
            // Process держит системный дескриптор — без Dispose он копится каждые 200 мс.
            foreach (var process in processes) process.Dispose();
        }
    }

    private double NetworkCounter(string name, string? instance = null)
    {
        if (!string.IsNullOrWhiteSpace(instance))
            return Counter("Network Interface", name, instance.Trim());

        if (!_networkCounters.TryGetValue(name, out var counters))
        {
            counters = [];
            var category = new PerformanceCounterCategory("Network Interface");
            var instances = category.GetInstanceNames()
                .Where(x => !x.Contains("Loopback", StringComparison.OrdinalIgnoreCase) &&
                            !x.Contains("isatap", StringComparison.OrdinalIgnoreCase) &&
                            !x.Contains("Teredo", StringComparison.OrdinalIgnoreCase))
                .ToArray();
            if (instances.Length == 0) instances = category.GetInstanceNames();

            foreach (var adapter in instances)
            {
                var counter = new PerformanceCounter("Network Interface", name, adapter, readOnly: true);
                counter.NextValue();
                counters.Add(counter);
            }
            _networkCounters[name] = counters;
        }

        var total = 0.0;
        foreach (var counter in counters) total += counter.NextValue();
        return total;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct MemoryStatusEx
    {
        public uint dwLength;
        public uint dwMemoryLoad;
        public ulong ullTotalPhys;
        public ulong ullAvailPhys;
        public ulong ullTotalPageFile;
        public ulong ullAvailPageFile;
        public ulong ullTotalVirtual;
        public ulong ullAvailVirtual;
        public ulong ullAvailExtendedVirtual;
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GlobalMemoryStatusEx(ref MemoryStatusEx status);

    private static double RamLoadPercent()
    {
        var status = new MemoryStatusEx { dwLength = (uint)Marshal.SizeOf<MemoryStatusEx>() };
        return GlobalMemoryStatusEx(ref status) ? status.dwMemoryLoad : double.NaN;
    }

    private static double? RamUsedMb()
    {
        var status = new MemoryStatusEx { dwLength = (uint)Marshal.SizeOf<MemoryStatusEx>() };
        if (!GlobalMemoryStatusEx(ref status) || status.ullTotalPhys == 0) return null;
        var used = status.ullTotalPhys - status.ullAvailPhys;
        return used / BytesPerMb;
    }

    private static double? DiskSpace(string? instance, bool percent)
    {
        var total = 0.0;
        var free = 0.0;
        var selected = string.IsNullOrWhiteSpace(instance) ? null : instance.Trim().TrimEnd('\\');
        foreach (var drive in System.IO.DriveInfo.GetDrives())
        {
            if (selected is not null && !string.Equals(drive.Name.TrimEnd('\\'), selected, StringComparison.OrdinalIgnoreCase))
                continue;
            if (drive.DriveType is not (System.IO.DriveType.Fixed or System.IO.DriveType.Removable)) continue;
            try
            {
                if (!drive.IsReady) continue;
                total += drive.TotalSize;
                free += drive.TotalFreeSpace;
            }
            catch (System.IO.IOException) { }
            catch (UnauthorizedAccessException) { }
        }
        if (total <= 0) return null;
        return percent ? Math.Clamp((total - free) / total * 100, 0, 100) : free / (BytesPerMb * 1024);
    }

    private static double? RamFreeMb()
    {
        var status = new MemoryStatusEx { dwLength = (uint)Marshal.SizeOf<MemoryStatusEx>() };
        return GlobalMemoryStatusEx(ref status) ? status.ullAvailPhys / BytesPerMb : null;
    }

    public static double? TotalPhysicalMemoryMb()
    {
        var status = new MemoryStatusEx { dwLength = (uint)Marshal.SizeOf<MemoryStatusEx>() };
        if (!GlobalMemoryStatusEx(ref status) || status.ullTotalPhys == 0) return null;
        return status.ullTotalPhys / BytesPerMb;
    }

    // Категория "GPU Engine" предоставляется самой Windows (dxgkrnl) и работает
    // с любыми WDDM-драйверами. Экземпляры выглядят как
    // pid_1234_luid_0x0_0xD7DE_phys_0_eng_0_engtype_3D — это загрузка движка
    // одного процесса. Суммируем по процессам внутри одного движка одной видеокарты,
    // а как итог берём самый загруженный движок — так же считает диспетчер задач.
    private double? GpuLoadPercent()
    {
        const string category = "GPU Engine";
        const string counterName = "Utilization Percentage";
        if (!PerformanceCounterCategory.Exists(category)) return null;

        var groups = new Dictionary<string, double>(StringComparer.OrdinalIgnoreCase);
        foreach (var instance in SyncCounters(_gpuEngineCounters, category, counterName))
        {
            var value = instance.Value.NextValue();
            if (value <= 0 || double.IsNaN(value)) continue;
            var group = GpuEngineGroupKey(instance.Key);
            groups.TryGetValue(group, out var sum);
            groups[group] = sum + value;
        }

        if (groups.Count == 0) return 0;
        return Math.Clamp(groups.Values.Max(), 0, 100);
    }

    private static string GpuEngineGroupKey(string instanceName)
    {
        // Группировка: адаптер (luid+phys) и тип движка (engtype_*), процесс опускаем.
        var parts = instanceName.Split('_');
        var luid = Array.IndexOf(parts, "luid");
        var phys = Array.IndexOf(parts, "phys");
        var engtype = Array.IndexOf(parts, "engtype");
        var adapter = luid >= 0 && luid + 2 < parts.Length
            ? parts[luid + 1] + "_" + parts[luid + 2] + (phys >= 0 && phys + 1 < parts.Length ? "_" + parts[phys + 1] : "")
            : instanceName;
        var engine = engtype >= 0 && engtype + 1 < parts.Length ? parts[engtype + 1] : "engine";
        return adapter + "/" + engine;
    }

    // Занятая выделенная видеопамять: категория "GPU Adapter Memory" даёт по одному
    // экземпляру на видеоадаптер (luid_..._phys_N), счётчик "Dedicated Usage" — в байтах.
    private double? GpuDedicatedMemoryMb()
    {
        const string category = "GPU Adapter Memory";
        const string counterName = "Dedicated Usage";
        if (!PerformanceCounterCategory.Exists(category)) return null;

        var totalBytes = 0.0;
        foreach (var instance in SyncCounters(_gpuMemoryCounters, category, counterName))
        {
            var value = instance.Value.NextValue();
            if (double.IsNaN(value) || value <= 0) continue;
            totalBytes += value;
        }
        return totalBytes / BytesPerMb;
    }

    private double? GpuDedicatedMemoryPercent()
    {
        var usedMb = GpuDedicatedMemoryMb();
        var totalMb = TotalDedicatedGpuMemoryMb();
        if (usedMb is null || totalMb is not > 0) return null;
        return Math.Clamp(usedMb.Value / totalMb.Value * 100.0, 0, 100);
    }

    // Полный объём выделенной памяти DirectX берёт из реестра; WMI AdapterRAM
    // врёт на картах больше 4 ГБ (переполнение DWORD).
    public static double? TotalDedicatedGpuMemoryMb()
    {
        try
        {
            using var key = RegistryKey
                .OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Default)
                .OpenSubKey(@"SOFTWARE\Microsoft\DirectX");
            var value = key?.GetValue("MaxDedicatedVideoMemory");
            if (value is long bytes && bytes > 0) return bytes / BytesPerMb;
        }
        catch
        {
            // Реестр может быть недоступен — не критично, Макс можно задать вручную.
        }
        return null;
    }

    // Пересоздаём счётчики под появившиеся/исчезнувшие экземпляры (процессы живут недолго),
    // словарь keyed по имени экземпляра.
    private static IEnumerable<KeyValuePair<string, PerformanceCounter>> SyncCounters(
        Dictionary<string, PerformanceCounter> cache, string category, string counterName)
    {
        var instances = new HashSet<string>(
            new PerformanceCounterCategory(category).GetInstanceNames(),
            StringComparer.OrdinalIgnoreCase);

        foreach (var stale in cache.Keys.Where(name => !instances.Contains(name)).ToArray())
        {
            cache[stale].Dispose();
            cache.Remove(stale);
        }

        foreach (var instance in instances)
        {
            if (cache.ContainsKey(instance)) continue;
            var counter = new PerformanceCounter(category, counterName, instance, readOnly: true);
            counter.NextValue(); // разогрев: первое чтение всегда 0
            cache[instance] = counter;
        }

        return cache;
    }

    public void Dispose()
    {
        lock (_gate)
        {
            if (_disposed) return;
            _disposed = true;
            foreach (var counter in _counters.Values) counter.Dispose();
            _counters.Clear();
            foreach (var counters in _networkCounters.Values)
                foreach (var counter in counters) counter.Dispose();
            _networkCounters.Clear();
            foreach (var counter in _gpuEngineCounters.Values) counter.Dispose();
            _gpuEngineCounters.Clear();
            foreach (var counter in _gpuMemoryCounters.Values) counter.Dispose();
            _gpuMemoryCounters.Clear();
            _sensors.Dispose();
        }
    }
}
