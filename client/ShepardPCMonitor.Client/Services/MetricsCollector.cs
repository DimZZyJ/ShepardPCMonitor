using System.Diagnostics;
using System.Runtime.InteropServices;

namespace ShepardPCMonitor.Client.Services;

/// <summary>
/// Собирает показатели Windows через PerformanceCounter и системные API.
/// Возвращает null, если показатель недоступен на этом компьютере.
/// </summary>
public sealed class MetricsCollector : IDisposable
{
    private const double BytesPerMb = 1024.0 * 1024.0;

    private readonly object _gate = new();
    private readonly Dictionary<string, PerformanceCounter> _counters = new();
    private readonly Dictionary<string, List<PerformanceCounter>> _networkCounters = new();
    private bool _disposed;

    public double? Read(string key)
    {
        lock (_gate)
        {
            if (_disposed) return null;
            try
            {
                return key switch
                {
                    "cpu" => Counter("Processor", "% Processor Time", "_Total"),
                    "ram" => RamLoadPercent(),
                    "disk_read" => Counter("LogicalDisk", "Disk Read Bytes/sec", "_Total") / BytesPerMb,
                    "disk_write" => Counter("LogicalDisk", "Disk Write Bytes/sec", "_Total") / BytesPerMb,
                    "net_down" => NetworkCounter("Bytes Received/sec") / BytesPerMb,
                    "net_up" => NetworkCounter("Bytes Sent/sec") / BytesPerMb,
                    "processes" => ProcessCount(),
                    "uptime" => Environment.TickCount64 / 3600000.0,
                    _ => null,
                };
            }
            catch
            {
                return null;
            }
        }
    }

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

    private double NetworkCounter(string name)
    {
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

            foreach (var instance in instances)
            {
                var counter = new PerformanceCounter("Network Interface", name, instance, readOnly: true);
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
        }
    }
}
