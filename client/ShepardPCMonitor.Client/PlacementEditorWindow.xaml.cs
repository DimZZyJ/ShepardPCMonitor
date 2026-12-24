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
    private string? _selected;
    private Point _offset;
    private Border? _dragged;
    private int ScreenWidth => _vm.UiDisplayRotation is 90 or 270 ? 240 : 320;
    private int ScreenHeight => _vm.UiDisplayRotation is 90 or 270 ? 320 : 240;
    private int BodyTop => _vm.UiHeaderEnabled ? 35 : 0;

    public PlacementEditorWindow(MainViewModel vm)
    {
        InitializeComponent();
        _vm = vm;
        _metrics = vm.Metrics.Where(m => m.IsEnabled).Take(10).ToList();
        _items = vm.UiPlacements.Select(p => new UiMetricPlacement { Key = p.Key, X = p.X, Y = p.Y, W = p.W, H = p.H }).ToList();
        Custom.IsChecked = vm.UiCustomLayout;
        Picker.ItemsSource = _metrics;
        if (_metrics.Count > 0) Picker.SelectedIndex = 0;
        Draw();
    }

    private static Brush Color(string color)
    {
        try { return (Brush)new BrushConverter().ConvertFromString(color)!; }
        catch { return Brushes.White; }
    }

    private UiMetricPlacement Rectangle(MetricItemViewModel metric, int index)
    {
        var cols = _vm.UiColumns == 2 && _metrics.Count > 1 ? 2 : 1;
        var top = _vm.UiHeaderEnabled ? 38 : 2;
        var height = Math.Max(20, (ScreenHeight - top - 2) / Math.Max(1, (_metrics.Count + cols - 1) / cols));
        if (!_vm.UiBigValue) height = Math.Min(30, height);
        var width = cols == 2 ? (ScreenWidth - 12) / 2 : ScreenWidth - 8;
        var saved = Custom.IsChecked == true ? _items.FirstOrDefault(p => p.Key == metric.Key) : null;
        var p = saved is null ? new UiMetricPlacement { Key = metric.Key, X = 4 + index % cols * (width + 4), Y = top + index / cols * height, W = width, H = height }
            : new UiMetricPlacement { Key = saved.Key, X = saved.X, Y = saved.Y, W = saved.W, H = saved.H };
        Clamp(p);
        return p;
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
        if (_vm.UiHeaderEnabled)
        {
            var header = new Border { Width = ScreenWidth, Height = 35, Background = Color(_vm.UiPanel),
                Child = new TextBlock { Text = _vm.UiHeaderTitle, Foreground = Color(_vm.UiAccent), FontSize = 14, Margin = new Thickness(4) } };
            Screen.Children.Add(header);
        }
        for (var i = 0; i < _metrics.Count; i++)
        {
            var metric = _metrics[i];
            var p = Rectangle(metric, i);
            var stacked = _vm.UiBigValue && p.H >= 44;
            var content = new Grid { ClipToBounds = true, Margin = new Thickness(2, 0, 2, 1) };
            var value = new TextBlock { Text = "--" + metric.Unit, Foreground = Color(metric.ColorHex), FontFamily = new FontFamily("Consolas"),
                FontSize = stacked ? 28 : 14, HorizontalAlignment = HorizontalAlignment.Right,
                VerticalAlignment = stacked ? VerticalAlignment.Bottom : VerticalAlignment.Top };
            var label = new TextBlock { Text = metric.Label, Foreground = Color(metric.ColorHex), FontSize = 14,
                TextTrimming = TextTrimming.CharacterEllipsis, VerticalAlignment = VerticalAlignment.Top,
                Margin = new Thickness(0, 0, stacked ? 0 : Math.Min(p.W - 4, value.Text.Length * 8 + 4), 0) };
            content.Children.Add(label); content.Children.Add(value);
            if (!_vm.UiBigValue) content.Children.Add(new Border { Height = 2, Background = Color(_vm.UiTrack), VerticalAlignment = VerticalAlignment.Bottom });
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
        _dragged = card; card.CaptureMouse(); e.Handled = true;
    }

    private void Drag(object sender, MouseEventArgs e)
    {
        if (_dragged is null || e.LeftButton != MouseButtonState.Pressed) return;
        var metric = (MetricItemViewModel)_dragged.Tag;
        var p = Rectangle(metric, _metrics.IndexOf(metric));
        var q = e.GetPosition(Screen);
        p.X = (int)Math.Round(q.X - _offset.X); p.Y = (int)Math.Round(q.Y - _offset.Y);
        Clamp(p); Store(p); Custom.IsChecked = true;
        Canvas.SetLeft(_dragged, p.X); Canvas.SetTop(_dragged, p.Y); ShowFields();
    }

    private void EndDrag(object sender, MouseButtonEventArgs e)
    {
        if (_dragged is null) return;
        _dragged.ReleaseMouseCapture(); _dragged = null; Draw();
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
    private void AutoArrange(object sender, RoutedEventArgs e) { Custom.IsChecked = false; _items.Clear(); ShowFields(); Draw(); }
    private async void Reload(object sender, RoutedEventArgs e)
    {
        if (!_vm.IsConnected) { Message.Text = "Сначала подключитесь к плате."; return; }
        await _vm.ReloadUiAsync();
        _items.Clear();
        _items.AddRange(_vm.UiPlacements.Select(p => new UiMetricPlacement { Key = p.Key, X = p.X, Y = p.Y, W = p.W, H = p.H }));
        Custom.IsChecked = _vm.UiCustomLayout; ShowFields(); Draw();
        Message.Text = _vm.StatusText;
    }

    private void Apply(object sender, RoutedEventArgs e)
    {
        _vm.UiCustomLayout = Custom.IsChecked == true;
        _vm.UiPlacements.Clear();
        _vm.UiPlacements.AddRange(_items.Take(10));
        _vm.SavePlacementEditor();
        if (_vm.ApplyUiCommand.CanExecute(null)) { _vm.ApplyUiCommand.Execute(null); Message.Text = "Раскладка сохранена; отправка на плату. Результат — в строке состояния клиента."; }
        else Message.Text = "Раскладка сохранена локально. Подключитесь и нажмите «Применить оформление».";
    }

    private void CloseEditor(object sender, RoutedEventArgs e) => Close();
}
