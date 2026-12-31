#pragma once
#include <ArduinoJson.h>

// Zero-heap RFC 9112 HTTP/1.1 Transfer-Encoding: chunked streaming decoder.
template<class Source>
class ChunkedReader {
  Source& source;
  size_t remaining = 0;
  bool needCrlf = false;
  bool finished = false;
  bool failed = false;

  bool consumeLineEnd() {
    int c = source.read();
    if (c == '\r') c = source.read();
    if (c != '\n') { failed = true; return false; }
    return true;
  }

  bool nextChunk() {
    if (finished || failed) return false;
    if (needCrlf) {
      if (!consumeLineEnd()) return false;
      needCrlf = false;
    }
    size_t size = 0;
    bool haveDigit = false, inExt = false, gotEol = false;
    for (int i = 0; i < 128; ++i) {
      int c = source.read();
      if (c < 0) { failed = true; return false; }
      if (c == '\r') {
        if (source.read() != '\n') { failed = true; return false; }
        gotEol = true;
        break;
      }
      if (c == '\n') { gotEol = true; break; }
      if (inExt) continue;
      if (c == ';' || c == ' ' || c == '\t') { inExt = true; continue; }
      int d = (c >= '0' && c <= '9') ? (c - '0')
            : (c >= 'a' && c <= 'f') ? (c - 'a' + 10)
            : (c >= 'A' && c <= 'F') ? (c - 'A' + 10) : -1;
      if (d < 0 || size > (size_t(1) << 26)) { failed = true; return false; }
      size = (size << 4) | (size_t)d;
      haveDigit = true;
    }
    if (!gotEol || !haveDigit) { failed = true; return false; }
    if (size == 0) {
      // Consume optional trailer headers through the terminating empty line.
      for (int lines = 0; lines < 32; ++lines) {
        int c = source.read();
        if (c < 0) { failed = true; return false; }
        if (c == '\r') {
          if (source.read() != '\n') { failed = true; return false; }
          finished = true;
          return false;
        }
        if (c == '\n') {
          finished = true;
          return false;
        }
        bool lineEnd = false;
        for (int len = 0; len < 512; ++len) {
          c = source.read();
          if (c < 0) { failed = true; return false; }
          if (c == '\r') {
            if (source.read() != '\n') { failed = true; return false; }
            lineEnd = true;
            break;
          }
          if (c == '\n') { lineEnd = true; break; }
        }
        if (!lineEnd) { failed = true; return false; }
      }
      failed = true;
      return false;
    }
    remaining = size;
    needCrlf = true;
    return true;
  }

 public:
  explicit ChunkedReader(Source& input) : source(input) {}

  int read() {
    if (remaining == 0 && !nextChunk()) return -1;
    int c = source.read();
    if (c < 0) { failed = true; remaining = 0; return -1; }
    --remaining;
    return c;
  }

  size_t readBytes(char* dst, size_t n) {
    size_t got = 0;
    while (got < n) {
      if (remaining == 0 && !nextChunk()) break;
      size_t want = n - got;
      if (want > remaining) want = remaining;
      size_t r = source.readBytes(dst + got, want);
      if (r == 0) { failed = true; remaining = 0; break; }
      remaining -= r;
      got += r;
    }
    return got;
  }

  // Drain any trailing bytes after a streaming parser stops early (e.g. after "events":[...])
  // so an HTTP/1.1 keep-alive connection stays cleanly aligned for the next request.
  bool drain(size_t maxBytes = 65536) {
    size_t discarded = 0;
    while (!finished && !failed) {
      if (remaining == 0 && !nextChunk()) break;
      char sink[512];
      size_t want = remaining < sizeof(sink) ? remaining : sizeof(sink);
      if (discarded + want > maxBytes) return false;
      size_t r = source.readBytes(sink, want);
      if (r == 0) { failed = true; return false; }
      remaining -= r;
      discarded += r;
    }
    return finished && !failed;
  }

  bool clean() const { return finished && !failed; }
};

namespace EventStreamDetail {
template<class S>
auto readBlock(S& s, char* dst, size_t n, int) -> decltype(s.readBytes(dst, n)) {
  return s.readBytes(dst, n);
}
template<class S>
size_t readBlock(S& s, char* dst, size_t n, long) {
  size_t i = 0;
  for (; i < n; ++i) {
    int b = s.read();
    if (b < 0) break;
    dst[i] = (char)b;
  }
  return i;
}
}  // namespace EventStreamDetail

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
              if (!n) return 0;
              size_t got = 0;
              if (first) {
                dst[got++] = '{';
                first = false;
              }
              if (got < n) got += EventStreamDetail::readBlock(source, dst + got, n - got, 0);
              return got;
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
