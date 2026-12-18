using Microsoft.Win32;

namespace ShepardPCMonitor.Client.Services;

/// <summary>
/// Управление запуском клиента при старте Windows через ключ
/// HKCU\Software\Microsoft\Windows\CurrentVersion\Run (пользовательский,
/// без прав администратора).
/// </summary>
public static class StartupManager
{
    private const string RunKeyPath = @"Software\Microsoft\Windows\CurrentVersion\Run";
    private const string ValueName = "ShepardPCMonitor";

    public static bool IsEnabled()
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(RunKeyPath, writable: false);
            return key?.GetValue(ValueName) is not null;
        }
        catch
        {
            return false;
        }
    }

    /// <summary>
    /// Включает или выключает автозапуск. При включении добавляет --minimized,
    /// чтобы автостарт после загрузки Windows не показывал окно.
    /// </summary>
    public static bool Set(bool enabled)
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(RunKeyPath, writable: true)
                            ?? Registry.CurrentUser.CreateSubKey(RunKeyPath, writable: true);
            if (key is null) return false;

            if (!enabled)
            {
                if (key.GetValue(ValueName) is not null) key.DeleteValue(ValueName, throwOnMissingValue: false);
                return true;
            }

            var path = Environment.ProcessPath;
            if (string.IsNullOrEmpty(path)) return false;
            key.SetValue(ValueName, $"\"{path}\" --minimized", RegistryValueKind.String);
            return true;
        }
        catch
        {
            return false;
        }
    }

    public static bool IsMinimizedStartRequested() =>
        Environment.GetCommandLineArgs().Any(arg =>
            string.Equals(arg, "--minimized", StringComparison.OrdinalIgnoreCase));
}
