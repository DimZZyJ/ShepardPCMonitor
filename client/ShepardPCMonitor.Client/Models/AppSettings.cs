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

    /// <summary>Режим отображения: "percent" или "value". Пусто/null — использовать значение из каталога.</summary>
    public string? DisplayMode { get; set; }
}

public sealed class AppSettings
{
    public string Host { get; set; } = "192.168.1.50";
    public int Port { get; set; } = 81;
    public int IntervalMs { get; set; } = 1000;
    public bool MinimizeToTray { get; set; } = true;
    public bool StartWithWindows { get; set; }
    public List<MetricSettings> Metrics { get; set; } = [];
    public UiSection Ui { get; set; } = new();
}

/// <summary>
/// Оформление дисплея (команда {"mode":"ui","ui":{...}}). Совпадает со схемой
/// UiSettings на прошивке (include/ui_settings.h): цвета — #RRGGBB,
/// поля вне сообщения на плате не меняются.
/// </summary>
public sealed class UiSection
{
    public UiTheme Theme { get; set; } = new();
    public UiLayout Layout { get; set; } = new();
    public UiHeader Header { get; set; } = new();
    public UiDisplay Display { get; set; } = new();
    public UiBackground Background { get; set; } = new();

    /// <summary>Путь к исходному файлу фона — чтобы перечитать при загрузке.</summary>
    public string BackgroundFile { get; set; } = "";

    /// <summary>Затемнение фона при конвертации, 20..100 (%).</summary>
    public int Brightness { get; set; } = 70;
}

public sealed class UiTheme
{
    public string Bg { get; set; } = "#000000";
    public string Panel { get; set; } = "#101010";
    public string Panel2 { get; set; } = "#184C28";
    public string Text { get; set; } = "#FFFFFF";
    public string Dim { get; set; } = "#7C7E7C";
    public string Accent { get; set; } = "#00FFFF";
    public string Track { get; set; } = "#184C28";
}

public sealed class UiLayout
{
    public int Columns { get; set; } = 1;
    /// <summary>"bar" — строка с полосой, "big" — крупное число без полосы.</summary>
    public string RowStyle { get; set; } = "bar";
    public bool Custom { get; set; }
    public UiGrid Grid { get; set; } = new();
    public List<UiMetricPlacement> Items { get; set; } = [];
}

public sealed class UiGrid
{
    public bool Enabled { get; set; }
    public int Columns { get; set; } = 2;
    public int Rows { get; set; }
    public int Gap { get; set; } = 4;
    public int Margin { get; set; } = 4;
}

public sealed class UiMetricPlacement
{
    public string Key { get; set; } = "";
    public int X { get; set; }
    public int Y { get; set; } = 38;
    public int W { get; set; } = 150;
    public int H { get; set; } = 30;
}

public sealed class UiHeader
{
    public bool Enabled { get; set; } = true;
    public string Title { get; set; } = "PC Monitor";
    public bool ShowTitle { get; set; } = true;
    public bool ShowIp { get; set; } = true;
    public bool ShowClients { get; set; } = true;
    /// <summary>Отображение текущего времени (NTP) в шапке.</summary>
    public bool ShowTime { get; set; }
    /// <summary>POSIX TZ, например "UTC0" или "MSK-3".</summary>
    public string TimeZone { get; set; } = "UTC0";
    /// <summary>Номер иконки-логотипа 0..7, -1 — без иконки.</summary>
    public int Logo { get; set; } = -1;
}

public sealed class UiDisplay
{
    public string Fg { get; set; } = "#FFFFFF";
    public int Scale { get; set; } = 1;
    /// <summary>Поворот всего изображения на дисплее: 0, 90, 180 или 270 градусов.</summary>
    public int Rotation { get; set; }
}

public sealed class UiBackground
{
    public bool Enabled { get; set; }
    public int Slot { get; set; }
}

/// <summary>Ответ GET /ui/config с платы.</summary>
public sealed class UiConfigResponse
{
    public UiSection? Ui { get; set; }
    public SpriteFlags? Sprites { get; set; }
}

public sealed class SpriteFlags
{
    public List<bool> Bg { get; set; } = [];
    public List<bool> Icon { get; set; } = [];
}
