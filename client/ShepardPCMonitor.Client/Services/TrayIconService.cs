using System.Drawing;
using System.Windows.Forms;

namespace ShepardPCMonitor.Client.Services;

/// <summary>
/// Иконка в системном трее: показывает/скрывает окно, даёт выйти
/// из приложения без обхода закрытия окна в трей.
/// </summary>
public sealed class TrayIconService : IDisposable
{
    private readonly NotifyIcon _icon;
    private bool _disposed;

    public event Action? OpenRequested;
    public event Action? ExitRequested;

    /// <summary>Показана ли иконка (при скрытии в трей — должна быть видна).</summary>
    public bool Visible
    {
        get => !_disposed && _icon.Visible;
        set { if (!_disposed) _icon.Visible = value; }
    }

    public TrayIconService(string tooltip)
    {
        _icon = new NotifyIcon
        {
            Text = tooltip,
            Visible = true,
            Icon = LoadIcon(),
        };

        var menu = new ContextMenuStrip();
        menu.Items.Add("Показать Shepard Monitor", null, (_, _) => OpenRequested?.Invoke());
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("Выход", null, (_, _) => ExitRequested?.Invoke());
        _icon.ContextMenuStrip = menu;

        _icon.DoubleClick += (_, _) => OpenRequested?.Invoke();
    }

    private static Icon LoadIcon()
    {
        try
        {
            // Предпочитаем встроенный ресурс (он же используется как иконка окна/exe).
            var resource = System.Windows.Application.GetResourceStream(
                new Uri("pack://application:,,,/Assets/app.ico"));
            if (resource is not null)
            {
                using (resource.Stream)
                using (var icon = new Icon(resource.Stream))
                {
                    return (Icon)icon.Clone();
                }
            }
        }
        catch
        {
            // Переходим к запасным вариантам.
        }

        try
        {
            var path = Environment.ProcessPath;
            if (!string.IsNullOrEmpty(path))
            {
                var icon = Icon.ExtractAssociatedIcon(path);
                if (icon is not null) return icon;
            }
        }
        catch
        {
            // Запасной вариант ниже.
        }

        return SystemIcons.Application;
    }

    public void ShowBalloon(string title, string text)
    {
        if (_disposed) return;
        try
        {
            _icon.ShowBalloonTip(2500, title, text, ToolTipIcon.Info);
        }
        catch
        {
            // Баллон недоступен в некоторых окружениях Windows.
        }
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        _icon.Visible = false;
        _icon.Dispose();
    }
}
