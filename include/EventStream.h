#pragma once
#include <ArduinoJson.h>

// Scan only top-level keys, ignoring quoted data and nested "events" fields.
// ArduinoJson consumes exactly one object through its closing brace.
template<class Reader, class Visitor>
DeserializationError readBoardEvents(Reader& input, JsonDocument& doc, JsonDocument& filter, Visitor visit) {
  auto token = [&]() {
    int c;
    do { c = input.read(); } while (c == ' ' || c == '\t' || c == '\r' || c == '\n');
    return c;
  };
  if (token() != '{') return DeserializationError::InvalidInput;
  int depth = 1;
  bool key = true;
  while (depth > 0) {
    int c = token();
    if (c < 0) return DeserializationError::IncompleteInput;
    if (c == '"') {
      const char* target = "events";
      bool match = depth == 1 && key;
      while ((c = input.read()) != '"') {
        if (c < 0) return DeserializationError::IncompleteInput;
        if (c == '\\') {
          match = false;
          if (input.read() < 0) return DeserializationError::IncompleteInput;
        } else if (match && *target && c == *target) ++target;
        else match = false;
      }
      if (match && !*target) {
        if (token() != ':' || token() != '[') return DeserializationError::InvalidInput;
        c = token();
        if (c == ']') return DeserializationError::Ok;
        for (;;) {
          if (c != '{') return c < 0 ? DeserializationError::IncompleteInput : DeserializationError::InvalidInput;
          struct ObjectReader {
            Reader& source;
            bool first;
            int read() {
              if (!first) return source.read();
              first = false;
              return '{';
            }
            size_t readBytes(char* dst, size_t n) {
              size_t i = 0;
              for (; i < n; ++i) {
                int b = read();
                if (b < 0) break;
                dst[i] = (char)b;
              }
              return i;
            }
          } object{input, true};
          auto err = deserializeJson(doc, object, DeserializationOption::Filter(filter),
                                     DeserializationOption::NestingLimit(24));
          if (err) return err;
          visit(doc.as<JsonVariantConst>());
          c = token();
          if (c == ']') return DeserializationError::Ok;
          if (c != ',') return c < 0 ? DeserializationError::IncompleteInput : DeserializationError::InvalidInput;
          c = token();
        }
      }
      key = false;
    } else if (c == '[' || c == '{') {
      if (++depth > 24) return DeserializationError::TooDeep;
    } else if (c == ']' || c == '}') --depth;
    else key = depth == 1 && c == ',';
  }
  return DeserializationError::InvalidInput;
}
