using System.Windows;
using ShepardPCMonitor.Client.Services;
using ShepardPCMonitor.Client.ViewModels;

namespace ShepardPCMonitor.Client;

public partial class MainWindow : Window
{
    private readonly MainViewModel _viewModel = new();
    private TrayIconService? _tray;
    private bool _exiting;
    private bool _trayHintShown;

    public MainWindow()
    {
        InitializeComponent();
        DataContext = _viewModel;

        Closing += OnClosing;
        Closed += OnClosed;
        Loaded += async (_, _) => await _viewModel.AutoConnectOnStartupAsync();
        StateChanged += (_, _) =>
        {
            // Сворачивание кнопкой «min» прячет окно в трей, а не на панель.
            if (!_exiting && WindowState == WindowState.Minimized && _viewModel.MinimizeToTray)
                HideToTray();
        };
    }

    protected override void OnSourceInitialized(EventArgs e)
    {
        base.OnSourceInitialized(e);
        // Автостарт из реестра передаёт --minimized: окно сразу уходит в трей,
        // чтобы не мигать при каждой загрузке Windows.
        if (StartupManager.IsMinimizedStartRequested() && _viewModel.MinimizeToTray)
            HideToTray();
    }

    private void OnClosing(object? sender, System.ComponentModel.CancelEventArgs e)
    {
        _viewModel.Save();
        if (!_exiting && _viewModel.MinimizeToTray)
        {
            e.Cancel = true;
            HideToTray();
            return;
        }
        _tray?.Dispose();
        _tray = null;
    }

    private async void OnClosed(object? sender, EventArgs e)
    {
        _tray?.Dispose();
        _tray = null;
        await _viewModel.DisposeAsync();
    }

    private void HideToTray()
    {
        _tray ??= CreateTray();
        _tray.Visible = true;
        Visibility = Visibility.Hidden;
        if (!_trayHintShown)
        {
            _trayHintShown = true;
            _tray.ShowBalloon("Shepard Monitor", "Клиент свёрнут в трей. Двойной клик по значку — открыть окно.");
        }
    }

    private TrayIconService CreateTray()
    {
        var tray = new TrayIconService("Shepard Monitor");
        tray.OpenRequested += ShowFromTray;
        tray.ExitRequested += ExitApp;
        return tray;
    }

    private void ShowFromTray()
    {
        Visibility = Visibility.Visible;
        WindowState = WindowState.Normal;
        if (_tray is not null) _tray.Visible = false;
        Activate();
        // Приём с Topmost поднимает окно поверх всех, даже если оно ушло под стек.
        Topmost = true;
        Topmost = false;
    }

    private void AddMetrics(object sender, RoutedEventArgs e)
    {
        new AddMetricsWindow(_viewModel) { Owner = this }.ShowDialog();
    }

    private void OpenPlacementEditor(object sender, RoutedEventArgs e)
    {
        var editor = new PlacementEditorWindow(_viewModel) { Owner = this };
        editor.ShowDialog();
    }

    private void RestartAsAdministrator(object sender, RoutedEventArgs e)
    {
        if (_viewModel.IsAdministrator) return;
        try
        {
            _viewModel.Save();
            var executable = Environment.ProcessPath
                ?? throw new InvalidOperationException("Не удалось определить путь клиента.");
            if (string.Equals(System.IO.Path.GetFileNameWithoutExtension(executable), "dotnet", StringComparison.OrdinalIgnoreCase))
                executable = System.IO.Path.ChangeExtension(typeof(App).Assembly.Location, ".exe");
            var startInfo = new System.Diagnostics.ProcessStartInfo(executable)
            {
                UseShellExecute = true,
                Verb = "runas",
                WorkingDirectory = AppContext.BaseDirectory
            };
            using var process = System.Diagnostics.Process.Start(startInfo);
            if (process is null)
                throw new InvalidOperationException("Не удалось запустить клиент от администратора.");
            ExitApp();
        }
        catch (System.ComponentModel.Win32Exception ex) when (ex.NativeErrorCode == 1223)
        {
            // Отмена запроса UAC оставляет текущий клиент открытым.
        }
        catch (Exception ex)
        {
            MessageBox.Show(this, "Не удалось перезапустить клиент: " + ex.Message,
                "Запуск от администратора", MessageBoxButton.OK, MessageBoxImage.Error);
        }
    }

    private void ExitApp()
    {
        _exiting = true;
        _tray?.Dispose();
        _tray = null;
        Close();
    }
}
