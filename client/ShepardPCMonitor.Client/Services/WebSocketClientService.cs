using System.IO;
using System.Net.WebSockets;
using System.Text;

namespace ShepardPCMonitor.Client.Services;

/// <summary>Тонкая обёртка над ClientWebSocket: отправка текста и получение ответов.</summary>
public sealed class WebSocketClientService : IDisposable
{
    private readonly SemaphoreSlim _sendLock = new(1, 1);
    private ClientWebSocket? _socket;
    private CancellationTokenSource? _receiveCts;
    private Task? _receiveTask;

    public bool IsConnected => _socket?.State == WebSocketState.Open;

    public event Action<string>? TextReceived;
    public event Action<string?>? Disconnected;

    public async Task ConnectAsync(Uri uri, CancellationToken cancellationToken)
    {
        await DisconnectAsync();

        var socket = new ClientWebSocket();
        socket.Options.KeepAliveInterval = TimeSpan.FromSeconds(5);
        socket.Options.KeepAliveTimeout = TimeSpan.FromSeconds(5);
        try
        {
            await socket.ConnectAsync(uri, cancellationToken);
        }
        catch
        {
            socket.Dispose();
            throw;
        }

        _socket = socket;
        _receiveCts = new CancellationTokenSource();
        _receiveTask = ReceiveLoopAsync(socket, _receiveCts.Token);
    }

    public async Task SendAsync(string text, CancellationToken cancellationToken = default)
    {
        var socket = _socket;
        if (socket is null || socket.State != WebSocketState.Open)
            throw new InvalidOperationException("Нет WebSocket-подключения");

        var bytes = Encoding.UTF8.GetBytes(text);
        await _sendLock.WaitAsync(cancellationToken);
        try
        {
            await socket.SendAsync(new ArraySegment<byte>(bytes), WebSocketMessageType.Text,
                                   endOfMessage: true, cancellationToken);
        }
        finally
        {
            _sendLock.Release();
        }
    }

    /// <summary>Бинарный кадр (чанк спрайта). Лок общий с текстом — порядок сохраняется.</summary>
    public async Task SendBinaryAsync(ReadOnlyMemory<byte> data, CancellationToken cancellationToken = default)
    {
        var socket = _socket;
        if (socket is null || socket.State != WebSocketState.Open)
            throw new InvalidOperationException("Нет WebSocket-подключения");

        await _sendLock.WaitAsync(cancellationToken);
        try
        {
            await socket.SendAsync(data, WebSocketMessageType.Binary, endOfMessage: true,
                                   cancellationToken);
        }
        finally
        {
            _sendLock.Release();
        }
    }

    public async Task DisconnectAsync()
    {
        _receiveCts?.Cancel();
        var socket = _socket;
        if (socket is not null && socket.State == WebSocketState.Open)
        {
            try
            {
                using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(2));
                await socket.CloseAsync(WebSocketCloseStatus.NormalClosure, "client",
                                        timeout.Token);
            }
            catch
            {
                // Соединение могло упасть раньше — это нормально.
            }
        }

        if (_receiveTask is not null)
        {
            try { await _receiveTask; }
            catch { /* ошибки уже переданы через Disconnected */ }
        }

        _receiveCts?.Dispose();
        _receiveCts = null;
        _receiveTask = null;
        socket?.Dispose();
        _socket = null;
    }

    private async Task ReceiveLoopAsync(ClientWebSocket socket, CancellationToken token)
    {
        string? error = null;
        var buffer = new byte[4096];
        try
        {
            while (socket.State == WebSocketState.Open && !token.IsCancellationRequested)
            {
                using var message = new MemoryStream();
                WebSocketReceiveResult result;
                do
                {
                    result = await socket.ReceiveAsync(new ArraySegment<byte>(buffer), token);
                    if (result.MessageType == WebSocketMessageType.Close)
                    {
                        await socket.CloseAsync(WebSocketCloseStatus.NormalClosure, "ok",
                                                CancellationToken.None);
                        return;
                    }
                    message.Write(buffer, 0, result.Count);
                } while (!result.EndOfMessage);

                if (result.MessageType == WebSocketMessageType.Text)
                    TextReceived?.Invoke(Encoding.UTF8.GetString(message.ToArray()));
            }
        }
        catch (OperationCanceledException) { }
        catch (Exception ex) { error = ex.Message; }
        finally
        {
            Disconnected?.Invoke(error);
        }
    }

    public void Dispose()
    {
        _receiveCts?.Cancel();
        _socket?.Dispose();
        _receiveCts?.Dispose();
        _sendLock.Dispose();
    }
}
