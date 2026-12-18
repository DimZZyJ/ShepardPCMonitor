#include "json_lite.h"

#include <ctype.h>
#include <string.h>

namespace {

void appendUtf8(String& out, uint16_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// Ищем именно имя члена объекта: кавычки перед ключом должны стоять на
// границе объекта, а после них должен идти ':'. Иначе совпадение внутри
// строкового значения (например, {"text":"mode"}) ломает разбор.
int findJsonKey(const String& json, const char* key) {
  const String needle = String("\"") + key + "\"";
  int pos = json.indexOf(needle);
  while (pos >= 0) {
    int before = pos - 1;
    while (before >= 0 && isspace(static_cast<unsigned char>(json[before]))) before--;
    const bool memberStart = before < 0 || json[before] == '{' || json[before] == ',';

    int after = pos + needle.length();
    while (after < json.length() && isspace(static_cast<unsigned char>(json[after]))) after++;
    if (memberStart && after < json.length() && json[after] == ':') return pos;

    pos = json.indexOf(needle, pos + 1);
  }
  return -1;
}

// Индекс первого символа значения для ключа верхнего уровня.
int valueStart(const String& json, const char* key) {
  const int keyPos = findJsonKey(json, key);
  if (keyPos < 0) return -1;
  int pos = json.indexOf(':', keyPos + static_cast<int>(strlen(key)) + 2);
  if (pos < 0) return -1;
  pos++;
  while (pos < json.length() && isspace(static_cast<unsigned char>(json[pos]))) pos++;
  return pos;
}

// Содержимое объектов/массивов между парными скобками, без самих скобок.
String enclosedValue(const String& json, const char* key, char open, char close,
                     bool& found) {
  found = false;
  const int start = valueStart(json, key);
  if (start < 0 || start >= json.length() || json[start] != open) return "";

  int depth = 0;
  bool inString = false;
  bool escaped = false;
  for (int pos = start; pos < json.length(); pos++) {
    const char c = json[pos];
    if (inString) {
      if (escaped) escaped = false;
      else if (c == '\\') escaped = true;
      else if (c == '"') inString = false;
      continue;
    }
    if (c == '"') inString = true;
    else if (c == open) depth++;
    else if (c == close) {
      depth--;
      if (depth == 0) {
        found = true;
        return json.substring(start + 1, pos);
      }
    }
  }
  return "";
}

}  // namespace

int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

uint16_t parseColor(const String& value, uint16_t fallback) {
  if (value.length() != 7 || value[0] != '#') return fallback;
  int r = 0, g = 0, b = 0;
  for (int i = 0; i < 3; i++) {
    const int h1 = hexDigit(value[1 + i * 2]);
    const int h2 = hexDigit(value[2 + i * 2]);
    if (h1 < 0 || h2 < 0) return fallback;
    if (i == 0) r = (h1 << 4) | h2;
    else if (i == 1) g = (h1 << 4) | h2;
    else b = (h1 << 4) | h2;
  }
  return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

String jsonEscape(const String& value) {
  String out;
  out.reserve(value.length() + 4);
  for (int i = 0; i < value.length(); i++) {
    const char c = value[i];
    if (c == '"' || c == '\\') out += '\\';
    else if (c == '\n') { out += "\\n"; continue; }
    else if (c == '\r') { out += "\\r"; continue; }
    else if (c == '\t') { out += "\\t"; continue; }
    out += c;
  }
  return out;
}

String jsonString(const String& json, const char* key, bool& found) {
  found = false;
  const int start = valueStart(json, key);
  if (start < 0 || start >= json.length() || json[start] != '"') return "";

  int pos = start + 1;
  String result;
  while (pos < json.length()) {
    const char c = json[pos++];
    if (c == '"') {
      found = true;
      break;
    }
    if (c == '\\' && pos < json.length()) {
      const char esc = json[pos++];
      if (esc == 'n') result += '\n';
      else if (esc == 't') result += '\t';
      else if (esc == 'r') result += '\r';
      else if (esc == 'u' && pos + 3 < json.length()) {
        uint16_t cp = 0;
        bool ok = true;
        for (int i = 0; i < 4; i++) {
          const int d = hexDigit(json[pos + i]);
          if (d < 0) { ok = false; break; }
          cp = static_cast<uint16_t>((cp << 4) | d);
        }
        if (ok) {
          pos += 4;
          appendUtf8(result, cp);
        }
      } else {
        result += esc;
      }
    } else {
      result += c;
    }
  }
  return result;
}

bool jsonBool(const String& json, const char* key, bool& found) {
  found = false;
  const int start = valueStart(json, key);
  if (start < 0) return false;
  if (json.substring(start, start + 4) == "true") {
    found = true;
    return true;
  }
  if (json.substring(start, start + 5) == "false") {
    found = true;
    return false;
  }
  return false;
}

float jsonParseNumber(const String& token, bool& found) {
  found = false;
  int pos = 0;
  while (pos < token.length() && isspace(static_cast<unsigned char>(token[pos]))) pos++;
  const int start = pos;
  if (pos < token.length() && (token[pos] == '-' || token[pos] == '+')) pos++;

  bool digits = false;
  while (pos < token.length() && isdigit(static_cast<unsigned char>(token[pos]))) {
    pos++;
    digits = true;
  }
  if (pos < token.length() && token[pos] == '.') {
    pos++;
    while (pos < token.length() && isdigit(static_cast<unsigned char>(token[pos]))) {
      pos++;
      digits = true;
    }
  }
  if (!digits) return 0.0f;
  if (pos < token.length() && (token[pos] == 'e' || token[pos] == 'E')) {
    const int expStart = pos++;
    if (pos < token.length() && (token[pos] == '-' || token[pos] == '+')) pos++;
    bool expDigits = false;
    while (pos < token.length() && isdigit(static_cast<unsigned char>(token[pos]))) {
      pos++;
      expDigits = true;
    }
    if (!expDigits) pos = expStart;
  }
  found = true;
  return token.substring(start, pos).toFloat();
}

float jsonNumber(const String& json, const char* key, bool& found) {
  found = false;
  const int start = valueStart(json, key);
  if (start < 0) return 0.0f;
  int pos = start;
  while (pos < json.length() && !isspace(static_cast<unsigned char>(json[pos])) &&
         json[pos] != ',' && json[pos] != '}' && json[pos] != ']') {
    pos++;
  }
  return jsonParseNumber(json.substring(start, pos), found);
}

int jsonInt(const String& json, const char* key, bool& found) {
  const float value = jsonNumber(json, key, found);
  return static_cast<int>(value);
}

String jsonObject(const String& json, const char* key, bool& found) {
  return enclosedValue(json, key, '{', '}', found);
}

String jsonArray(const String& json, const char* key, bool& found) {
  return enclosedValue(json, key, '[', ']', found);
}

String jsonNextToken(const String& json, int& pos) {
  while (pos < json.length() &&
         (isspace(static_cast<unsigned char>(json[pos])) || json[pos] == ',')) {
    pos++;
  }
  if (pos >= json.length()) return "";

  const int start = pos;
  const char c = json[pos];
  if (c == '"') {
    pos++;
    while (pos < json.length()) {
      if (json[pos] == '\\' && pos + 1 < json.length()) {
        pos += 2;
        continue;
      }
      if (json[pos] == '"') {
        pos++;
        break;
      }
      pos++;
    }
  } else if (c == '{' || c == '[') {
    const char close = (c == '{') ? '}' : ']';
    int depth = 0;
    bool inString = false;
    bool escaped = false;
    while (pos < json.length()) {
      const char ch = json[pos++];
      if (inString) {
        if (escaped) escaped = false;
        else if (ch == '\\') escaped = true;
        else if (ch == '"') inString = false;
        continue;
      }
      if (ch == '"') inString = true;
      else if (ch == c) depth++;
      else if (ch == close) {
        depth--;
        if (depth == 0) break;
      }
    }
  } else {
    while (pos < json.length() &&
           !isspace(static_cast<unsigned char>(json[pos])) && json[pos] != ',' &&
           json[pos] != '}' && json[pos] != ']') {
      pos++;
    }
  }
  return json.substring(start, pos);
}

bool jsonNextPair(const String& json, int& pos, String& key, String& value) {
  while (pos < json.length() &&
         (isspace(static_cast<unsigned char>(json[pos])) || json[pos] == ',')) {
    pos++;
  }
  if (pos >= json.length() || json[pos] != '"') return false;

  const String rawKey = jsonNextToken(json, pos);
  if (rawKey.length() < 2) return false;
  key = rawKey.substring(1, rawKey.length() - 1);

  while (pos < json.length() && isspace(static_cast<unsigned char>(json[pos]))) pos++;
  if (pos >= json.length() || json[pos] != ':') return false;
  pos++;
  value = jsonNextToken(json, pos);
  return value.length() > 0;
}
