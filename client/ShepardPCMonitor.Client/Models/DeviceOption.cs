namespace ShepardPCMonitor.Client.Models;

/// <summary>
/// Вариант оборудования в списке источника показателя (диск, сетевой адаптер).
/// Value — имя экземпляра счётчика производительности ("" — суммировать все устройства),
/// Display — человекочитаемая подпись в выпадающем списке.
/// </summary>
public sealed record DeviceOption(string Value, string Display, bool IsAll = false);
