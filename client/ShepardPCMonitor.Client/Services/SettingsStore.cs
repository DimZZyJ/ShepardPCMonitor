using System.IO;
using System.Text.Json;
using ShepardPCMonitor.Client.Models;

namespace ShepardPCMonitor.Client.Services;

/// <summary>Хранит настройки клиента в %LOCALAPPDATA%\ShepardPCMonitor\settings.json.</summary>
public static class SettingsStore
{
    private static readonly JsonSerializerOptions Options = new()
    {
        WriteIndented = true,
    };

    public static string FilePath { get; } = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "ShepardPCMonitor",
        "settings.json");

    public static AppSettings Load()
    {
        try
        {
            if (!File.Exists(FilePath)) return Default();

            var settings = JsonSerializer.Deserialize<AppSettings>(File.ReadAllText(FilePath), Options);
            return settings is null || settings.Metrics.Count == 0 ? Default() : settings;
        }
        catch
        {
            return Default();
        }
    }

    public static void Save(AppSettings settings)
    {
        try
        {
            var directory = Path.GetDirectoryName(FilePath);
            if (!string.IsNullOrEmpty(directory)) Directory.CreateDirectory(directory);
            File.WriteAllText(FilePath, JsonSerializer.Serialize(settings, Options));
        }
        catch
        {
            // Недоступное хранилище не должно мешать работе клиента.
        }
    }

    public static AppSettings Default()
    {
        var enabledByDefault = new HashSet<string> { "cpu", "ram", "gpu", "vram", "disk_read", "net_down" };
        return new AppSettings
        {
            Metrics = MetricCatalog.All.Select(item => new MetricSettings
            {
                Key = item.Key,
                Label = item.Title,
                Unit = item.Unit,
                Color = item.Color,
                Decimals = item.Decimals,
                Max = item.Max,
                Enabled = enabledByDefault.Contains(item.Key),
            }).ToList(),
        };
    }
}
