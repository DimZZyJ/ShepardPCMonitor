#ifndef JSON_LITE_H
#define JSON_LITE_H

#include <Arduino.h>

// Минимальный разбор JSON для входящих WebSocket-команд.
// Поддерживает строки (включая \uXXXX), числа, bool, объекты и массивы.

int hexDigit(char c);
uint16_t parseColor(const String& value, uint16_t fallback);

// Экранирование строки для вставки в JSON-значение.
String jsonEscape(const String& value);

String jsonString(const String& json, const char* key, bool& found);
bool jsonBool(const String& json, const char* key, bool& found);
int jsonInt(const String& json, const char* key, bool& found);
float jsonNumber(const String& json, const char* key, bool& found);
float jsonParseNumber(const String& token, bool& found);

// Возвращает содержимое объекта/массива без обрамляющих скобок.
String jsonObject(const String& json, const char* key, bool& found);
String jsonArray(const String& json, const char* key, bool& found);

// Возвращает следующий элемент верхнего уровня, сдвигая pos.
String jsonNextToken(const String& json, int& pos);

// Читает пару "ключ": значение из тела объекта, сдвигая pos.
bool jsonNextPair(const String& json, int& pos, String& key, String& value);

#endif
