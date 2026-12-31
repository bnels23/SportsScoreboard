// g++ -std=c++17 -I include -I .pio/libdeps/esp32_hub75/ArduinoJson/src test/test_event_stream.cpp
#include "EventStream.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>

int main() {
  auto check = [](std::string body, int expected, bool success) {
    std::istringstream stream(body);
    struct Input {
      std::istream& s;
      int read() { return s.get(); }
    } reader{stream};
    JsonDocument filter, doc;
    filter["id"] = true;
    int count = 0;
    auto err = readBoardEvents(reader, doc, filter, [&](JsonVariantConst ev) {
      assert(ev["id"].as<int>() == ++count);
      assert(ev["unused"].isNull());
    });
    assert(!err == success && count == expected);
  };
  check(R"({"leagues":[{"events":[{}]}],"text":"\"events\"","events" : [ ],"other":true})", 0, true);
  check(R"({"events":[{"id":1},)", 1, false);
  check(R"({"events":[{"id":1})", 1, false);
  check(R"({"events":[{"id":1},]})", 1, false);
  check(R"({"other":{"events":[]}})", 0, false);
  std::string board = "{\"events\":[";
  for (int i = 1; i <= 80; ++i) {
    if (i > 1) board += ",\n";
    board += "{\"id\":" + std::to_string(i) + ",\"unused\":[{}]}";
  }
  check(board + "]}", 80, true);

  // Verify zero-heap HTTP/1.1 ChunkedReader decoding, extensions, trailers and early-stop draining.
  auto makeChunked = [](const std::string& payload, size_t chunkSize, bool ext = false, bool trailer = false) {
    std::string out;
    for (size_t i = 0; i < payload.size(); i += chunkSize) {
      size_t n = std::min(chunkSize, payload.size() - i);
      char hdr[32];
      snprintf(hdr, sizeof(hdr), "%x%s\r\n", (unsigned)n, ext ? ";ext=1" : "");
      out += hdr;
      out.append(payload, i, n);
      out += "\r\n";
    }
    out += "0\r\n";
    if (trailer) out += "X-Trailer: ok\r\n";
    out += "\r\n";
    return out;
  };
  struct ChunkInput {
    std::string data;
    size_t pos = 0;
    int read() { return pos < data.size() ? (unsigned char)data[pos++] : -1; }
    size_t readBytes(char* dst, size_t n) {
      size_t k = std::min(n, data.size() - pos);
      if (k) { memcpy(dst, data.data() + pos, k); pos += k; }
      return k;
    }
  };
  {
    std::string trailing(400, ' ');
    std::string json = R"({"leagues":[],"events":[{"id":1},{"id":2},{"id":3}],"provider":{"name":"espn"}})" + trailing;
    ChunkInput src{makeChunked(json, 7, true, true)};
    ChunkedReader<ChunkInput> chunked(src);
    JsonDocument filter, doc;
    filter["id"] = true;
    int count = 0;
    auto err = readBoardEvents(chunked, doc, filter, [&](JsonVariantConst ev) {
      assert(ev["id"].as<int>() == ++count);
    });
    assert(!err && count == 3);
    assert(chunked.drain(1024) && chunked.clean() && src.pos == src.data.size());
  }
  {
    // Malformed chunk header must fail cleanly and report !clean().
    ChunkInput bad{"ZZ\r\nabc\r\n0\r\n\r\n"};
    ChunkedReader<ChunkInput> chunked(bad);
    assert(chunked.read() == -1 && !chunked.clean());
  }
  {
    // Truncated stream missing final 0\r\n\r\n must fail drain().
    ChunkInput trunc{"5\r\nhello\r\n"};
    ChunkedReader<ChunkInput> chunked(trunc);
    char buf[5];
    assert(chunked.readBytes(buf, 5) == 5 && memcmp(buf, "hello", 5) == 0);
    assert(!chunked.drain(128) && !chunked.clean());
  }
}
