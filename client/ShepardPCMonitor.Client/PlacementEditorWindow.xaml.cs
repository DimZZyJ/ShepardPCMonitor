using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using ShepardPCMonitor.Client.Models;
using ShepardPCMonitor.Client.ViewModels;

namespace ShepardPCMonitor.Client;

public partial class PlacementEditorWindow : Window
{
    private readonly MainViewModel _vm;
    private readonly List<MetricItemViewModel> _metrics;
    private readonly List<UiMetricPlacement> _items;
    private UiGrid _grid = new();
    private string? _selected;
    private Point _offset;
    private Border? _dragged;
    private List<UiMetricPlacement>? _dragLayout;
    private int ScreenWidth => _vm.UiDisplayRotation is 90 or 270 ? 240 : 320;
    private int ScreenHeight => _vm.UiDisplayRotation is 90 or 270 ? 320 : 240;
    private bool HasHeaderTitle => _vm.UiShowTitle && !string.IsNullOrEmpty(_vm.UiHeaderTitle);
    private int BodyTop
    {
        get
        {
            if (!_vm.UiHeaderEnabled) return 0;
            if (_vm.UiLogo >= 0) return 35;
            var rows = (HasHeaderTitle ? 1 : 0) + (_vm.UiShowIp || _vm.UiShowClients || _vm.UiShowTime ? 1 : 0);
            return rows > 0 ? 3 + 16 * rows : 0;
        }
    }

    public PlacementEditorWindow(MainViewModel vm)
    {
        InitializeComponent();
        _vm = vm;
        _metrics = vm.Metrics.Where(m => m.IsEnabled).Take(10).ToList();
        _items = vm.UiPlacements.Select(p => new UiMetricPlacement { Key = p.Key, X = p.X, Y = p.Y, W = p.W, H = p.H }).ToList();
        LoadGrid();
        Custom.IsChecked = vm.UiCustomLayout;
        Picker.ItemsSource = _metrics;
        if (_metrics.Count > 0) Picker.SelectedIndex = 0;
        Draw();
    }

    private void LoadGrid()
    {
        var g = _vm.PlacementGrid;
        _grid = new UiGrid { Enabled = g.Enabled, Columns = g.Columns, Rows = g.Rows, Gap = g.Gap, Margin = g.Margin };
        GridEnabled.IsChecked = g.Enabled;
        GridColumns.Text = g.Columns.ToString(); GridRows.Text = g.Rows.ToString();
        GridGap.Text = g.Gap.ToString(); GridMargin.Text = g.Margin.ToString();
    }

    private bool ReadGrid()
    {
        if (!int.TryParse(GridColumns.Text, out var columns) || columns is < 1 or > 4 ||
            !int.TryParse(GridRows.Text, out var rows) || rows is < 0 or > 10 ||
            !int.TryParse(GridGap.Text, out var gap) || gap is < 0 or > 16 ||
            !int.TryParse(GridMargin.Text, out var margin) || margin is < 0 or > 16)
        { Message.Text = "Сетка: колонки 1–4, строки 0–10, зазор и отступ 0–16."; return false; }
        _grid = new UiGrid { Enabled = GridEnabled.IsChecked == true, Columns = columns, Rows = rows, Gap = gap, Margin = margin };
        return true;
    }

    private (int Columns, int Rows, int Width, int Height) GridGeometry()
    {
        var maxRows = Math.Max(1, (ScreenHeight - BodyTop - 2 * _grid.Margin + _grid.Gap) / (20 + _grid.Gap));
        var maxColumns = Math.Max(1, (ScreenWidth - 2 * _grid.Margin + _grid.Gap) / (64 + _grid.Gap));
        var columns = Math.Clamp(Math.Max(_grid.Columns, (_metrics.Count + maxRows - 1) / maxRows), 1, maxColumns);
        var rows = Math.Clamp(Math.Max(_grid.Rows, (_metrics.Count + columns - 1) / columns), 1, maxRows);
        return (columns, rows, (ScreenWidth - 2 * _grid.Margin - (columns - 1) * _grid.Gap) / columns,
            (ScreenHeight - BodyTop - 2 * _grid.Margin - (rows - 1) * _grid.Gap) / rows);
    }

    private void UpdateGrid(object sender, RoutedEventArgs e)
    {
        if (!ReadGrid()) return;
        ShowFields(); Draw();
    }

    private static Brush Color(string color)
    {
        try { return (Brush)new BrushConverter().ConvertFromString(color)!; }
        catch { return Brushes.White; }
    }

    private UiMetricPlacement Rectangle(MetricItemViewModel metric, int index)
    {
        var cols = _vm.UiColumns == 2 && _metrics.Count > 1 ? 2 : 1;
        var top = BodyTop > 0 ? BodyTop + 3 : 2;
        var height = Math.Max(20, (ScreenHeight - top - 2) / Math.Max(1, (_metrics.Count + cols - 1) / cols));
        if (!_vm.UiBigValue) height = Math.Min(30, height);
        var width = cols == 2 ? (ScreenWidth - 12) / 2 : ScreenWidth - 8;
        var saved = Custom.IsChecked == true || _grid.Enabled ? _items.FirstOrDefault(p => p.Key == metric.Key) : null;
        var p = saved is null ? new UiMetricPlacement { Key = metric.Key, X = 4 + index % cols * (width + 4), Y = top + index / cols * height, W = width, H = height }
            : new UiMetricPlacement { Key = saved.Key, X = saved.X, Y = saved.Y, W = saved.W, H = saved.H };
        if (saved is null && _grid.Enabled)
        {
            var g = GridGeometry();
            p.X = _grid.Margin + index % g.Columns * (g.Width + _grid.Gap);
            p.Y = BodyTop + _grid.Margin + index / g.Columns * (g.Height + _grid.Gap);
            p.W = g.Width; p.H = g.Height;
        }
        Snap(p);
        Clamp(p);
        return p;
    }

    private void Snap(UiMetricPlacement p)
    {
        if (!_grid.Enabled || Custom.IsChecked == true) return;
        var g = GridGeometry();
        var column = Math.Clamp((int)Math.Floor((double)(p.X - _grid.Margin) / (g.Width + _grid.Gap) + 0.5), 0, g.Columns - 1);
        var row = Math.Clamp((int)Math.Floor((double)(p.Y - BodyTop - _grid.Margin) / (g.Height + _grid.Gap) + 0.5), 0, g.Rows - 1);
        p.X = _grid.Margin + column * (g.Width + _grid.Gap);
        p.Y = BodyTop + _grid.Margin + row * (g.Height + _grid.Gap);
        p.W = g.Width; p.H = g.Height;
    }

    private void Clamp(UiMetricPlacement p)
    {
        p.W = Math.Clamp(p.W, 64, ScreenWidth);
        p.H = Math.Clamp(p.H, 20, ScreenHeight - BodyTop);
        p.X = Math.Clamp(p.X, 0, ScreenWidth - p.W);
        p.Y = Math.Clamp(p.Y, BodyTop, ScreenHeight - p.H);
    }

    private void Store(UiMetricPlacement p)
    {
        _items.RemoveAll(item => item.Key == p.Key);
        _items.Add(p);
    }

    private void Draw()
    {
        Screen.Width = ScreenWidth;
        Screen.Height = ScreenHeight;
        Screen.Background = Color(_vm.UiBg);
        Screen.Children.Clear();
        if (BodyTop > 0)
        {
            var content = new Canvas();
            var textX = _vm.UiLogo >= 0 ? 36 : 4;
            if (_vm.UiLogo >= 0)
            {
                var logo = new Border { Width = 32, Height = 32, BorderBrush = Color(_vm.UiAccent), BorderThickness = new Thickness(1) };
                Canvas.SetLeft(logo, 2);
                Canvas.SetTop(logo, (BodyTop - 32) / 2.0);
                content.Children.Add(logo);
            }
            void AddLine(string text, int y, string color)
            {
                var line = new TextBlock { Text = text, Foreground = Color(color), FontSize = 12 };
                Canvas.SetLeft(line, textX);
                Canvas.SetTop(line, y);
                content.Children.Add(line);
            }
            if (HasHeaderTitle) AddLine(_vm.UiHeaderTitle, 2, _vm.UiAccent);
            var info = new List<string>();
            if (_vm.UiShowIp) info.Add("IP: …");
            if (_vm.UiShowClients) info.Add("WS: 1");
            if (_vm.UiShowTime) info.Add("--:--");
            AddLine(string.Join("  ", info), HasHeaderTitle ? 18 : 2, _vm.UiDim);
            var header = new Border { Width = ScreenWidth, Height = BodyTop, Background = Color(_vm.UiPanel),
                Child = content, ClipToBounds = true };
            Screen.Children.Add(header);
        }
        if (_grid.Enabled)
        {
            var g = GridGeometry();
            for (var i = 0; i < g.Columns * g.Rows; i++)
            {
                var cell = new Border { Width = g.Width, Height = g.Height, BorderBrush = Brushes.SlateGray,
                    BorderThickness = new Thickness(0.5), IsHitTestVisible = false };
                Canvas.SetLeft(cell, _grid.Margin + i % g.Columns * (g.Width + _grid.Gap));
                Canvas.SetTop(cell, BodyTop + _grid.Margin + i / g.Columns * (g.Height + _grid.Gap));
                Screen.Children.Add(cell);
            }
        }
        for (var i = 0; i < _metrics.Count; i++)
        {
            var metric = _metrics[i];
            var p = Rectangle(metric, i);
            var stacked = p.H >= 38;
            var scale = _vm.UiBigValue && p.H >= 54 && (2 + metric.Unit.Length) * 16 <= p.W - 4 ? 2 : 1;
            var valueHeight = 16 * scale;
            var spare = p.H - (stacked ? 20 + valueHeight : 17) - 7;
            var useful = metric.Key is "cpu" or "gpu" or "ram" or "vram" or "disk_read" or "disk_write" or "net_down" or "net_up";
            var graphHeight = useful && stacked && spare >= 18 ? Math.Max(18, spare / 2) : 0;
            var graphY = graphHeight > 0 ? p.H - 3 - graphHeight : 0;
            var barHeight = !_vm.UiBigValue && graphHeight == 0 && p.H >= 22 ? 2 : 0;
            var valueBottom = graphHeight > 0 ? graphY - 4 : p.H - 2 - (barHeight > 0 ? 5 : 0);
            var valueY = stacked ? 19 + (valueBottom - 19 - valueHeight) / 2 : 1;
            var content = new Grid { ClipToBounds = true, Margin = new Thickness(2, 0, 2, 1) };
            var value = new TextBlock { Text = "--" + metric.Unit, Foreground = Color(metric.ColorHex), FontFamily = new FontFamily("Consolas"),
                FontSize = scale == 2 ? 28 : 14, HorizontalAlignment = HorizontalAlignment.Right,
                VerticalAlignment = VerticalAlignment.Top, Margin = new Thickness(0, valueY, 0, 0),
                MaxWidth = Math.Max(0, p.W - 6), TextTrimming = TextTrimming.CharacterEllipsis };
            var label = new TextBlock { Text = metric.Label, Foreground = Color(metric.ColorHex), FontSize = 14,
                TextTrimming = TextTrimming.CharacterEllipsis, VerticalAlignment = VerticalAlignment.Top,
                Margin = new Thickness(0, 0, stacked ? 0 : Math.Min(p.W - 4, value.Text.Length * 8 + 4), 0) };
            content.Children.Add(label); content.Children.Add(value);
            if (graphHeight > 0) content.Children.Add(new Border { Height = graphHeight, BorderBrush = Color(_vm.UiTrack),
                BorderThickness = new Thickness(0.5), VerticalAlignment = VerticalAlignment.Top, Margin = new Thickness(0, graphY, 0, 0),
                Child = new TextBlock { Text = "История · 48 замеров", FontSize = 10, Foreground = Brushes.SlateGray,
                    TextTrimming = TextTrimming.CharacterEllipsis } });
            if (barHeight > 0) content.Children.Add(new Border { Height = barHeight, Background = Color(_vm.UiTrack), VerticalAlignment = VerticalAlignment.Bottom });
            var card = new Border { Width = p.W, Height = p.H, Background = Color(_vm.UiBg),
                BorderBrush = metric.Key == _selected ? Brushes.Gold : Brushes.DimGray,
                BorderThickness = new Thickness(1), Child = content, Tag = metric, Cursor = Cursors.SizeAll };
            Canvas.SetLeft(card, p.X); Canvas.SetTop(card, p.Y);
            card.MouseLeftButtonDown += BeginDrag;
            card.MouseMove += Drag;
            card.MouseLeftButtonUp += EndDrag;
            Screen.Children.Add(card);
        }
    }

    private void ShowFields()
    {
        var index = _metrics.FindIndex(m => m.Key == _selected);
        if (index < 0) return;
        var p = Rectangle(_metrics[index], index);
        PosX.Text = p.X.ToString(); PosY.Text = p.Y.ToString(); SizeW.Text = p.W.ToString(); SizeH.Text = p.H.ToString();
    }

    private void SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (Picker.SelectedItem is not MetricItemViewModel m) return;
        _selected = m.Key; ShowFields(); Draw();
    }

    private void BeginDrag(object sender, MouseButtonEventArgs e)
    {
        var card = (Border)sender;
        var metric = (MetricItemViewModel)card.Tag;
        Picker.SelectedItem = metric;
        // Выбор пересоздаёт превью: захватываем актуальную карточку.
        card = Screen.Children.OfType<Border>().First(b => b.Tag == metric);
        var q = e.GetPosition(Screen);
        _offset = new Point(q.X - Canvas.GetLeft(card), q.Y - Canvas.GetTop(card));
        _dragLayout = _grid.Enabled && Custom.IsChecked != true
            ? _metrics.Select((m, i) => Rectangle(m, i)).ToList() : null;
        if (_dragLayout is not null)
            foreach (var p in _dragLayout)
                Store(new UiMetricPlacement { Key = p.Key, X = p.X, Y = p.Y, W = p.W, H = p.H });
        Panel.SetZIndex(card, 1);
        _dragged = card; card.CaptureMouse(); e.Handled = true;
    }

    private void Drag(object sender, MouseEventArgs e)
    {
        if (_dragged is null || e.LeftButton != MouseButtonState.Pressed) return;
        var metric = (MetricItemViewModel)_dragged.Tag;
        var p = Rectangle(metric, _metrics.IndexOf(metric));
        var q = e.GetPosition(Screen);
        p.X = (int)Math.Round(q.X - _offset.X); p.Y = (int)Math.Round(q.Y - _offset.Y);
        if (!_grid.Enabled) Custom.IsChecked = true;
        Snap(p); Clamp(p); Store(p);
        Canvas.SetLeft(_dragged, p.X); Canvas.SetTop(_dragged, p.Y); ShowFields();
    }

    private void EndDrag(object sender, MouseButtonEventArgs e)
    {
        if (_dragged is null) return;
        if (_dragLayout is not null)
        {
            var metric = (MetricItemViewModel)_dragged.Tag;
            var target = Rectangle(metric, _metrics.IndexOf(metric));
            var origin = _dragLayout.First(p => p.Key == metric.Key);
            var occupied = _dragLayout.FirstOrDefault(p => p.Key != metric.Key && p.X == target.X && p.Y == target.Y);
            if (occupied is not null)
                Store(new UiMetricPlacement { Key = occupied.Key, X = origin.X, Y = origin.Y, W = origin.W, H = origin.H });
        }
        _dragLayout = null;
        _dragged.ReleaseMouseCapture(); _dragged = null; ShowFields(); Draw();
    }

    private void UpdateRectangle(object sender, RoutedEventArgs e)
    {
        var index = _metrics.FindIndex(m => m.Key == _selected);
        if (index < 0) return;
        if (!int.TryParse(PosX.Text, out var x) || !int.TryParse(PosY.Text, out var y) ||
            !int.TryParse(SizeW.Text, out var w) || !int.TryParse(SizeH.Text, out var h))
        { Message.Text = "Введите целые числа для координат и размеров."; return; }
        var p = new UiMetricPlacement { Key = _selected!, X = x, Y = y, W = w, H = h };
        Clamp(p); Store(p); Custom.IsChecked = true; ShowFields(); Draw();
    }

    private void CustomChanged(object sender, RoutedEventArgs e) { ShowFields(); Draw(); }
    private void AutoArrange(object sender, RoutedEventArgs e)
    {
        if (!ReadGrid()) return;
        Custom.IsChecked = false; _items.Clear(); ShowFields(); Draw();
    }
    private async void Reload(object sender, RoutedEventArgs e)
    {
        if (!_vm.IsConnected) { Message.Text = "Сначала подключитесь к плате."; return; }
        await _vm.ReloadUiAsync();
        _items.Clear();
        _items.AddRange(_vm.UiPlacements.Select(p => new UiMetricPlacement { Key = p.Key, X = p.X, Y = p.Y, W = p.W, H = p.H }));
        LoadGrid();
        Custom.IsChecked = _vm.UiCustomLayout; ShowFields(); Draw();
        Message.Text = _vm.StatusText;
    }

    private void Apply(object sender, RoutedEventArgs e)
    {
        if (!ReadGrid()) return;
        _vm.PlacementGrid = _grid;
        _vm.UiCustomLayout = Custom.IsChecked == true;
        _vm.UiPlacements.Clear();
        _vm.UiPlacements.AddRange(_items.Take(10));
        _vm.SavePlacementEditor();
        if (_vm.ApplyUiCommand.CanExecute(null)) { _vm.ApplyUiCommand.Execute(null); Message.Text = "Раскладка сохранена; отправка на плату. Результат — в строке состояния клиента."; }
        else Message.Text = "Раскладка сохранена локально. Подключитесь и нажмите «Применить оформление».";
    }

    private void CloseEditor(object sender, RoutedEventArgs e) => Close();
}
