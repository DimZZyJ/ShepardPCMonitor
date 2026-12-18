"""Пример WebSocket-клиента для отправки текста на дисплей.

Установка:  py -3 -m pip install websocket-client
Примеры:
    py -3 tools/ws_send.py 192.168.1.50 "Привет с ПК"
    py -3 tools/ws_send.py 192.168.1.50 "CPU 42%" --color "#00ff00" --font 2
    py -3 tools/ws_send.py 192.168.1.50 --clear
"""

import argparse
import json

import websocket


def main() -> None:
    parser = argparse.ArgumentParser(description="Send text to ESP32 TFT display")
    parser.add_argument("host", help="IP-адрес или имя платы")
    parser.add_argument("text", nargs="?", default="", help="текст для вывода")
    parser.add_argument("--port", type=int, default=81)
    parser.add_argument("--color", help="цвет в формате #RRGGBB")
    parser.add_argument("--font", type=int, choices=(1, 2), help="масштаб шрифта")
    parser.add_argument("--clear", action="store_true", help="очистить экран")
    args = parser.parse_args()

    payload = {}
    if args.clear:
        payload["clear"] = True
    if args.color:
        payload["color"] = args.color
    if args.font:
        payload["font"] = args.font
    if args.text:
        payload["text"] = args.text
    if not payload:
        parser.error("укажите текст или хотя бы одну команду")

    url = f"ws://{args.host}:{args.port}/"
    ws = websocket.create_connection(url, timeout=5)
    try:
        ws.send(json.dumps(payload, ensure_ascii=False))
        print(f"Sent {json.dumps(payload, ensure_ascii=False)} -> {url}")
    finally:
        ws.close()


if __name__ == "__main__":
    main()
