// g++ -std=c++17 -I include -I .pio/libdeps/esp32_hub75/ArduinoJson/src test/test_event_stream.cpp
#include "EventStream.h"
#include <cassert>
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
}
