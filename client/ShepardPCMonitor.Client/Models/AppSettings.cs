namespace ShepardPCMonitor.Client.Models;

/// <summary>Настройки одного показателя, сохраняемые между запусками.</summary>
public sealed class MetricSettings
{
    public string Key { get; set; } = "";
    public string Label { get; set; } = "";
    public string Unit { get; set; } = "";
    public string Color { get; set; } = "#00FFFF";
    public int Decimals { get; set; }
    public double Max { get; set; } = 100;
    public bool Enabled { get; set; }

    /// <summary>Выбранное оборудование (диск «C:», сетевой адаптер); "" или null — все сразу.</summary>
    public string? Instance { get; set; }
}

public sealed class AppSettings
{
    public string Host { get; set; } = "192.168.1.50";
    public int Port { get; set; } = 81;
    public int IntervalMs { get; set; } = 1000;
    public bool MinimizeToTray { get; set; } = true;
    public bool StartWithWindows { get; set; }
    public List<MetricSettings> Metrics { get; set; } = [];
}
