"""Загрузка фона/иконки на Shepard Display по WebSocket.

Установка:  py -3 -m pip install websocket-client Pillow
Примеры:
    py -3 tools/ws_sprite.py 192.168.1.50 wallpaper.png --slot 0 --enable
    py -3 tools/ws_sprite.py 192.168.1.50 logo.png --kind icon --slot 0 --size 24
    py -3 tools/ws_sprite.py 192.168.1.50 wallpaper.png --bright 0.5

Формат кадра: u16le w, u16le h, дальше w*h пикселей RGB565 (u16le, как ждёт
прошивка в sprites.cpp). Фон — строго 320x240 (кроpping по центру),
иконка — квадрат --size (<= 32).
"""

import argparse
import json
import math
import struct
import sys

import websocket
from PIL import Image

CHUNK = 8192


def encode(image_path: str, kind: str, size: int, bright: float) -> bytes:
    img = Image.open(image_path).convert("RGB")
    side = (320, 240) if kind == "bg" else (size, size)
    # cover-кроп по центру
    scale = max(side[0] / img.width, side[1] / img.height)
    new = (math.ceil(img.width * scale), math.ceil(img.height * scale))
    img = img.resize(new, Image.LANCZOS)
    left = (new[0] - side[0]) // 2
    top = (new[1] - side[1]) // 2
    img = img.crop((left, top, left + side[0], top + side[1]))
    if bright != 1.0:
        from PIL import ImageEnhance

        img = ImageEnhance.Brightness(img).enhance(bright)

    header = struct.pack("<HH", *side)
    try:
        # RGB565 с переставленными байтами = little-endian, как у прошивки.
        return header + img.tobytes("raw", "RGB565;BF")
    except ValueError:
        data = img.tobytes()
        out = bytearray(header)
        for i in range(0, len(data), 3):
            r, g, b = data[i], data[i + 1], data[i + 2]
            px = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            out += struct.pack("<H", px)
        return bytes(out)


def wait_sprite(ws: websocket.WebSocket) -> dict:
    while True:
        msg = json.loads(ws.recv())
        if "sprite" in msg:
            return msg


def main() -> None:
    parser = argparse.ArgumentParser(description="Upload background/icon to Shepard Display")
    parser.add_argument("host", help="IP-адрес или имя платы")
    parser.add_argument("file", help="PNG/JPEG/BMP")
    parser.add_argument("--port", type=int, default=81)
    parser.add_argument("--kind", choices=("bg", "icon"), default="bg")
    parser.add_argument("--slot", type=int, default=0)
    parser.add_argument("--size", type=int, default=32, help="сторона иконки, px (max 32)")
    parser.add_argument("--bright", type=float, default=0.7, help="яркость фона 0..1")
    parser.add_argument("--enable", action="store_true", help="включить фон/логотип после загрузки")
    args = parser.parse_args()

    if args.kind == "icon" and not 1 <= args.size <= 32:
        parser.error("--size для иконки: 1..32")

    payload = encode(args.file, args.kind, args.size, args.bright)
    w, h = struct.unpack("<HH", payload[:4])
    if args.kind == "bg" and (w, h) != (320, 240):
        parser.error("фон должен быть 320x240")

    url = f"ws://{args.host}:{args.port}/"
    ws = websocket.create_connection(url, timeout=10)
    try:
        ws.send(json.dumps({"mode": "sprite", "kind": args.kind, "slot": args.slot,
                            "w": w, "h": h, "size": len(payload)}))
        reply = wait_sprite(ws)
        if reply.get("sprite") != "ready":
            sys.exit(f"Плата отвергла загрузку: {reply}")

        for off in range(0, len(payload), CHUNK):
            ws.send_binary(payload[off:off + CHUNK])
            done = min(off + CHUNK, len(payload))
            print(f"\r{done * 100 // len(payload)}%", end="", flush=True)
        print()

        ws.send(json.dumps({"mode": "sprite_end"}))
        reply = wait_sprite(ws)
        if reply.get("sprite") != "ok":
            sys.exit(f"Ошибка загрузки: {reply}")

        if args.enable:
            ui = {"background": {"enabled": True, "slot": args.slot}} if args.kind == "bg" \
                else {"header": {"logo": args.slot}}
            ws.send(json.dumps({"mode": "ui", "ui": ui}))
        print("Готово", f"({args.kind}{args.slot}, {len(payload)} байт)",
              "— включён" if args.enable else "")
    finally:
        ws.close()


if __name__ == "__main__":
    main()
