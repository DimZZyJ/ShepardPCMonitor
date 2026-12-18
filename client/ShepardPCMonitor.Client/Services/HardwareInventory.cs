using System.Diagnostics;
using System.IO;
using System.Net.NetworkInformation;
using ShepardPCMonitor.Client.Models;

namespace ShepardPCMonitor.Client.Services;

/// <summary>
/// Перечисляет оборудование, между которым можно выбрать источник показателя:
/// логические диски (экземпляры категории "LogicalDisk") и сетевые адаптеры
/// (экземпляры категории "Network Interface").
/// </summary>
public static class HardwareInventory
{
    /// <summary>Диски: тома вида «C:», плюс вариант «все диски» (экземпляр "_Total").</summary>
    public static IReadOnlyList<DeviceOption> Disks()
    {
        var options = new List<DeviceOption> { new("", "Все диски", IsAll: true) };
        try
        {
            foreach (var drive in DriveInfo.GetDrives()
                         .Where(d => d.DriveType is DriveType.Fixed or DriveType.Removable)
                         .OrderBy(d => d.Name, StringComparer.Ordinal))
            {
                var letter = drive.Name.TrimEnd('\\');
                options.Add(new DeviceOption(letter, letter));
            }
        }
        catch
        {
            // Диски недоступны — остаётся только «все».
        }
        return options;
    }

    /// <summary>Сетевые адаптеры из счётчиков производительности (служебные отбрасываются).</summary>
    public static IReadOnlyList<DeviceOption> NetworkAdapters()
    {
        var options = new List<DeviceOption> { new("", "Все адаптеры", IsAll: true) };
        try
        {
            var category = new PerformanceCounterCategory("Network Interface");
            var instances = category.GetInstanceNames()
                .Where(x => !IsVirtualAdapter(x))
                .OrderBy(x => x, StringComparer.OrdinalIgnoreCase)
                .ToArray();
            if (instances.Length == 0) instances = category.GetInstanceNames();

            var friendly = FriendlyNames();
            foreach (var instance in instances)
            {
                var display = friendly.TryGetValue(instance, out var name) ? name : Cleanup(instance);
                options.Add(new DeviceOption(instance, display));
            }
        }
        catch
        {
            // Счётчики недоступны — остаётся только «все».
        }
        return options;
    }

    // Те же исключения, что и при суммарном опросе в MetricsCollector.
    private static bool IsVirtualAdapter(string instance) =>
        instance.Contains("Loopback", StringComparison.OrdinalIgnoreCase) ||
        instance.Contains("isatap", StringComparison.OrdinalIgnoreCase) ||
        instance.Contains("Teredo", StringComparison.OrdinalIgnoreCase);

    // Instance-имя счётчика совпадает с описанием адаптера (Description), а показывать
    // удобнее короткое системное имя («Ethernet», «Wi-Fi»).
    private static Dictionary<string, string> FriendlyNames()
    {
        var map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        try
        {
            foreach (var adapter in NetworkInterface.GetAllNetworkInterfaces())
                if (!string.IsNullOrWhiteSpace(adapter.Description))
                    map.TryAdd(adapter.Description, adapter.Name);
        }
        catch
        {
            // Имя описания недоступно — обойдёмся очищенным именем экземпляра.
        }
        return map;
    }

    private static string Cleanup(string instance)
    {
        var text = instance.Replace("[R]", "", StringComparison.OrdinalIgnoreCase)
                           .Replace("[TM]", "", StringComparison.OrdinalIgnoreCase)
                           .Trim();
        while (text.Contains("  ", StringComparison.Ordinal))
            text = text.Replace("  ", " ", StringComparison.Ordinal);
        return text;
    }
}
