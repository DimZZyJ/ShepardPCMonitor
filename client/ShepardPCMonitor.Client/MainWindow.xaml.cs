using System.Windows;
using ShepardPCMonitor.Client.ViewModels;

namespace ShepardPCMonitor.Client;

public partial class MainWindow : Window
{
    private readonly MainViewModel _viewModel = new();

    public MainWindow()
    {
        InitializeComponent();
        DataContext = _viewModel;
        Closing += (_, _) => _viewModel.Save();
        Closed += async (_, _) => await _viewModel.DisposeAsync();
    }
}
