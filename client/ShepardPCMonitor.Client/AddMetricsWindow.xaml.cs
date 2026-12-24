using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using ShepardPCMonitor.Client.Models;
using ShepardPCMonitor.Client.ViewModels;

namespace ShepardPCMonitor.Client;

public partial class AddMetricsWindow : Window
{
    private readonly MainViewModel _vm;

    public AddMetricsWindow(MainViewModel vm)
    {
        InitializeComponent();
        _vm = vm;
        var remaining = Math.Max(0, 10 - vm.AddedMetrics.Count);
        Capacity.Text = $"Выберите показатели. Свободно мест: {remaining} из 10.";
        foreach (var metric in vm.Metrics.Where(m => !m.IsEnabled))
            Choices.Children.Add(new CheckBox
            {
                Content = $"{MetricCatalog.ByKey(metric.Key)?.Title ?? metric.Label} ({metric.Key})",
                Tag = metric, Foreground = Brushes.White, Margin = new Thickness(4, 7, 4, 7),
                IsEnabled = remaining > 0,
            });
        if (Choices.Children.Count == 0) Message.Text = "Все доступные показатели уже добавлены.";
    }

    private void AddSelected(object sender, RoutedEventArgs e)
    {
        var selected = Choices.Children.OfType<CheckBox>().Where(c => c.IsChecked == true)
            .Select(c => (MetricItemViewModel)c.Tag).ToList();
        if (selected.Count == 0) { Message.Text = "Выберите хотя бы один показатель."; return; }
        if (!_vm.AddMetrics(selected)) { Message.Text = "Можно добавить не более 10 показателей суммарно."; return; }
        DialogResult = true;
    }
}
