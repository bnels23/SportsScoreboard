#pragma once
// Minimal host shim so firmware headers (Config.h, Font5x7.h, FrameBuffer.h, RotationEngine.h)
// can be compiled and unit-tested natively on PC with g++.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#ifdef _WIN32
inline struct tm* localtime_r(const time_t* timer, struct tm* buf) {
  struct tm* r = std::localtime(timer);
  if (r && buf) *buf = *r;
  return r ? buf : nullptr;
}
#endif
inline int portableStrCaseCmp(const char* a, const char* b) {
  while (*a && *b) {
    int d = std::tolower((unsigned char)*a) - std::tolower((unsigned char)*b);
    if (d != 0) return d;
    ++a; ++b;
  }
  return std::tolower((unsigned char)*a) - std::tolower((unsigned char)*b);
}

using std::max;
using std::min;

template <typename T>
inline T constrain(T x, T a, T b) {
  return x < a ? a : (x > b ? b : x);
}

inline uint32_t millis() { return 1000; }

class String {
  std::string s_;
 public:
  String() = default;
  String(const char* c) : s_(c ? c : "") {}
  String(const std::string& s) : s_(s) {}
  explicit String(int v) : s_(std::to_string(v)) {}
  explicit String(unsigned long v) : s_(std::to_string(v)) {}
  const char* c_str() const { return s_.c_str(); }
  size_t length() const { return s_.size(); }
  bool isEmpty() const { return s_.empty(); }
  char operator[](size_t i) const { return s_[i]; }
  bool operator==(const String& o) const { return s_ == o.s_; }
  bool operator==(const char* c) const { return s_ == (c ? c : ""); }
  bool operator!=(const String& o) const { return s_ != o.s_; }
  String operator+(const String& o) const { return String(s_ + o.s_); }
  String operator+(const char* c) const { return String(s_ + (c ? c : "")); }
  String& operator+=(char c) { s_.push_back(c); return *this; }
  String& operator+=(const char* c) { if (c) s_ += c; return *this; }
  void trim() {
    while (!s_.empty() && std::isspace((unsigned char)s_.front())) s_.erase(s_.begin());
    while (!s_.empty() && std::isspace((unsigned char)s_.back())) s_.pop_back();
  }
  void toUpperCase() {
    for (auto& c : s_) c = (char)std::toupper((unsigned char)c);
  }
  bool startsWith(const char* p) const { return s_.rfind(p, 0) == 0; }
  int indexOf(const char* p) const {
    auto pos = s_.find(p);
    return pos == std::string::npos ? -1 : (int)pos;
  }
  String substring(size_t from, size_t to = std::string::npos) const {
    if (from >= s_.size()) return String("");
    return String(s_.substr(from, to == std::string::npos ? to : to - from));
  }
  bool equalsIgnoreCase(const char* o) const { return o && portableStrCaseCmp(s_.c_str(), o) == 0; }
};

using SemaphoreHandle_t = void*;
constexpr uint32_t portMAX_DELAY = 0xFFFFFFFF;
inline SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { return nullptr; }
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return nullptr; }
inline void xSemaphoreTakeRecursive(SemaphoreHandle_t, uint32_t) {}
inline void xSemaphoreGiveRecursive(SemaphoreHandle_t) {}
inline void xSemaphoreTake(SemaphoreHandle_t, uint32_t) {}
inline void xSemaphoreGive(SemaphoreHandle_t) {}

struct DummySerial {
  void print(const char*) {}
  void println(const char*) {}
  void write(const uint8_t*, size_t) {}
};
static DummySerial Serial;
