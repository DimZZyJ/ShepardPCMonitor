"""Пример WebSocket-клиента для отправки текста на дисплей.

Установка:  py -3 -m pip install websocket-client
Примеры:
    py -3 tools/ws_send.py 192.168.1.50 "Привет с ПК"
    py -3 tools/ws_send.py 192.168.1.50 "CPU 42%" --color "#00ff00" --font 2
    py -3 tools/ws_send.py 192.168.1.50 --clear
    py -3 tools/ws_send.py 192.168.1.50 --monitor-config
    py -3 tools/ws_send.py 192.168.1.50 --monitor-values "cpu=42,ram=63"
    py -3 tools/ws_send.py 192.168.1.50 --display
    py -3 tools/ws_send.py 192.168.1.50 --ui
    py -3 tools/ws_send.py 192.168.1.50 --ui-reset
    py -3 tools/ws_send.py 192.168.1.50 --raw '{\"mode\":\"ui\",\"ui\":{\"layout\":{\"columns\":2}}}'
"""

import argparse
import json

import websocket


DEMO_METRICS = [
    {"key": "cpu", "label": "CPU", "unit": "%", "color": "#00ffff", "decimals": 0, "max": 100, "enabled": True},
    {"key": "ram", "label": "ОЗУ", "unit": "%", "color": "#00ff00", "decimals": 0, "max": 100, "enabled": True},
    {"key": "uptime", "label": "Uptime", "unit": "ч", "color": "#ffcc00", "decimals": 1, "max": 168, "enabled": True},
]

# Демонстрационная кастомизация: тёмно-синяя тема, 2 колонки, свой заголовок.
# display.rotation — 0 | 90 | 180 | 270 градусов (только кратные 90).
DEMO_UI = {
    "theme": {"bg": "#04101e", "panel": "#0a2038", "text": "#e8f4ff", "accent": "#4fd6ff"},
    "layout": {"columns": 2, "rowStyle": "bar"},
    "header": {"enabled": True, "title": "Shepard PC", "showIp": True, "showClients": True},
    "display": {"fg": "#e8f4ff", "scale": 1, "rotation": 0},
}


def main() -> None:
    parser = argparse.ArgumentParser(description="Send text to ESP32 TFT display")
    parser.add_argument("host", help="IP-адрес или имя платы")
    parser.add_argument("text", nargs="?", default="", help="текст для вывода")
    parser.add_argument("--port", type=int, default=81)
    parser.add_argument("--color", help="цвет в формате #RRGGBB")
    parser.add_argument("--font", type=int, choices=(1, 2), help="масштаб шрифта")
    parser.add_argument("--clear", action="store_true", help="очистить экран")
    parser.add_argument("--monitor-config", action="store_true", help="включить демо-конфигурацию монитора")
    parser.add_argument("--monitor-values", help='значения, например "cpu=42,ram=63"')
    parser.add_argument("--display", action="store_true", help="вернуться в текстовый режим")
    parser.add_argument("--ui", action="store_true", help="отправить демо-кастомизацию интерфейса")
    parser.add_argument("--ui-reset", action="store_true", help="сбросить кастомизацию к заводской")
    parser.add_argument("--raw", help="готовый JSON-кадр без изменений (для команд ui/sprite)")
    args = parser.parse_args()

    payload = {}
    if args.raw:
        payload = json.loads(args.raw)
    elif args.ui:
        payload = {"mode": "ui", "ui": DEMO_UI}
    elif args.ui_reset:
        payload = {"mode": "ui", "reset": True}
    elif args.monitor_config:
        payload = {"mode": "monitor", "config": {"interval": 1000, "metrics": DEMO_METRICS}}
    elif args.monitor_values:
        values = {}
        for pair in args.monitor_values.split(","):
            key, separator, raw_value = pair.partition("=")
            if separator and key.strip():
                values[key.strip()] = float(raw_value)
        payload = {"mode": "monitor", "values": values}
    elif args.display:
        payload = {"mode": "display"}
    else:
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
