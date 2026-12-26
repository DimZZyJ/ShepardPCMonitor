using System.IO;
using System.Text.Json;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace ShepardPCMonitor.Client.Services;

/// <summary>
/// Конвертация изображений в формат прошивки (u16le w, u16le h, RGB565 u16le)
/// и чанковая загрузка по WebSocket командой {"mode":"sprite"}.
/// </summary>
public static class SpriteUploader
{
    private const int ChunkSize = 8192;

    /// <summary>
    /// Читает файл, обрезает по центру до w×h («cover») и упаковывает
    /// в RGB565 little-endian с затемнением brightness (0.2..1).
    /// </summary>
    public static byte[] Encode(string path, int w, int h, double brightness)
    {
        var image = new BitmapImage();
        image.BeginInit();
        image.CacheOption = BitmapCacheOption.OnLoad;
        image.CreateOptions = BitmapCreateOptions.IgnoreImageCache;
        image.UriSource = new Uri(Path.GetFullPath(path));
        image.EndInit();
        image.Freeze();

        var visual = new DrawingVisual();
        using (var dc = visual.RenderOpen())
        {
            double scale = Math.Max(w / (double)image.PixelWidth, h / (double)image.PixelHeight);
            double dw = image.PixelWidth * scale;
            double dh = image.PixelHeight * scale;
            dc.DrawRectangle(Brushes.Black, null, new Rect(0, 0, w, h));
            dc.DrawImage(image, new Rect((w - dw) / 2, (h - dh) / 2, dw, dh));
        }
        var target = new RenderTargetBitmap(w, h, 96, 96, PixelFormats.Pbgra32);
        target.Render(visual);

        var px = new byte[w * h * 4];
        target.CopyPixels(px, w * 4, 0);

        double k = Math.Clamp(brightness, 0.2, 1.0);
        var outBuf = new byte[4 + w * h * 2];
        outBuf[0] = (byte)(w & 0xFF);        outBuf[1] = (byte)(w >> 8);
        outBuf[2] = (byte)(h & 0xFF);
        outBuf[3] = (byte)(h >> 8);
        int o = 4;
        for (int i = 0; i < w * h; i++)
        {
            // Pbgra32 поверх чёрной подложки: байты B, G, R, A; альфа = 255.
            byte b = (byte)(px[i * 4] * k);
            byte g = (byte)(px[i * 4 + 1] * k);
            byte r = (byte)(px[i * 4 + 2] * k);
            ushort v = (ushort)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            outBuf[o++] = (byte)(v & 0xFF);
            outBuf[o++] = (byte)(v >> 8);
        }
        return outBuf;
    }

    /// <summary>
    /// Отправляет спрайт: JSON-заголовок, бинарные чанки, sprite_end.
    /// waiting — функция ожидания ack прошивки ("ready"/"ok"/"error");
    /// вызывается после заголовка и после sprite_end.
    /// </summary>
    public static async Task UploadAsync(WebSocketClientService ws, string kind, int slot,
                                         byte[] pixels, Func<Task<string>> waiting)
    {
        int w = pixels[0] | (pixels[1] << 8);
        int h = pixels[2] | (pixels[3] << 8);
        var header = JsonSerializer.Serialize(new
        {
            mode = "sprite",
            kind,
            slot,
            w,
            h,
            size = pixels.Length,
        });

        var ready = waiting();
        await ws.SendAsync(header);
        if (await ready != "ready")
            throw new InvalidOperationException("Неожиданный ответ платы при начале загрузки");

        // Заголовок файла прошивка записывает сама из JSON; передаём только пиксели.
        for (int off = 4; off < pixels.Length; off += ChunkSize)
        {
            int len = Math.Min(ChunkSize, pixels.Length - off);
            await ws.SendBinaryAsync(new ReadOnlyMemory<byte>(pixels, off, len));
            // Пауза между кадрами: прошивка пишет чанк в flash в своём цикле.
            await Task.Delay(15);
        }

        var completed = waiting();
        await ws.SendAsync("{\"mode\":\"sprite_end\"}");
        if (await completed != "ok")
            throw new InvalidOperationException("Плата не приняла спрайт целиком");
    }
}
