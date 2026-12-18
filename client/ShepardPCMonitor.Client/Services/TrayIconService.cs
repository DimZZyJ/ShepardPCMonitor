using System.Drawing;
using System.Windows.Forms;

namespace ShepardPCMonitor.Client.Services;

/// <summary>
/// Иконка в системном трее: двойной клик возвращает окно, меню содержит
/// «Показать» и «Выход». Создаётся один раз на время жизни окна.
/// </summary>
public sealed class TrayIconService : IDisposable
{
    private readonly NotifyIcon _icon;
    private bool _disposed;

    public event Action? OpenRequested;
    public event Action? ExitRequested;

    /// <summary>Иконка видима только пока окно спрятано в трей.</summary>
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
            var path = Environment.ProcessPath;
            if (!string.IsNullOrEmpty(path))
            {
                var icon = Icon.ExtractAssociatedIcon(path);
                if (icon is not null) return icon;
            }
        }
        catch
        {
            // Значок не извлечён — используем системный.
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
            // Блокировка уведомлений в Windows не должна ломать работу клиента.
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
