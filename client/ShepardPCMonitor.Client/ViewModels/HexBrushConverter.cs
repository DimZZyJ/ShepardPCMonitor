using System.Globalization;
using System.Windows.Data;
using System.Windows.Media;

namespace ShepardPCMonitor.Client.ViewModels;

/// <summary>hex-строка (#RRGGBB) → кисточка для образцов цвета; невалидный hex прозрачен.</summary>
public sealed class HexBrushConverter : IValueConverter
{
    public object Convert(object? value, Type targetType, object? parameter, CultureInfo culture)
    {
        try
        {
            return new SolidColorBrush((Color)ColorConverter.ConvertFromString((string?)value ?? ""));
        }
        catch (Exception)
        {
            return Brushes.Transparent;
        }
    }

    public object ConvertBack(object? value, Type targetType, object? parameter, CultureInfo culture) =>
        throw new NotSupportedException();
}
