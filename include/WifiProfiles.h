#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Fixed-size, ordered credential table. It is also written as one NVS blob,
// so a power loss cannot leave half of a credential or a mismatched count.
constexpr uint8_t WIFI_PROFILE_LIMIT = 8;
constexpr size_t WIFI_SSID_CAP = 33;
constexpr size_t WIFI_PASS_CAP = 64;
constexpr uint8_t WIFI_PROFILES_VERSION = 1;

inline size_t wifiBoundedLength(const char* text, size_t cap) {
  size_t length = 0;
  while (length < cap && text[length]) ++length;
  return length;
}

struct WifiProfile {
  char ssid[WIFI_SSID_CAP];
  char pass[WIFI_PASS_CAP];
};

struct WifiProfiles {
  uint8_t version;
  uint8_t count;
  uint8_t reserved[2];
  WifiProfile entries[WIFI_PROFILE_LIMIT];

  void clear() { memset(this, 0, sizeof(*this)); version = WIFI_PROFILES_VERSION; }

  bool valid() const {
    if (version != WIFI_PROFILES_VERSION || count > WIFI_PROFILE_LIMIT) return false;
    for (uint8_t i = 0; i < count; ++i) {
      if (!entries[i].ssid[0] || !memchr(entries[i].ssid, '\0', WIFI_SSID_CAP) ||
          !memchr(entries[i].pass, '\0', WIFI_PASS_CAP)) return false;
    }
    return true;
  }

  // Adds a new network at the front or updates the existing SSID in place.
  // Returns false for invalid credentials or when all slots are occupied.
  bool remember(const char* ssid, const char* pass) {
    if (!ssid || !pass) return false;
    size_t ssidLen = wifiBoundedLength(ssid, WIFI_SSID_CAP);
    size_t passLen = wifiBoundedLength(pass, WIFI_PASS_CAP);
    if (ssidLen == 0 || ssidLen >= WIFI_SSID_CAP ||
        passLen >= WIFI_PASS_CAP || (passLen != 0 && passLen < 8)) return false;

    uint8_t found = count;
    for (uint8_t i = 0; i < count; ++i) {
      if (strcmp(entries[i].ssid, ssid) == 0) { found = i; break; }
    }
    if (found == count && count == WIFI_PROFILE_LIMIT) return false;
    if (found == count) ++count;
    for (uint8_t i = found; i > 0; --i) entries[i] = entries[i - 1];
    WifiProfile& first = entries[0];
    memset(&first, 0, sizeof(first));
    memcpy(first.ssid, ssid, ssidLen);
    memcpy(first.pass, pass, passLen);
    return true;
  }

  bool promote(uint8_t index) {
    if (index >= count) return false;
    WifiProfile selected = entries[index];
    for (uint8_t i = index; i > 0; --i) entries[i] = entries[i - 1];
    entries[0] = selected;
    return true;
  }
};

static_assert(sizeof(WifiProfiles) == 4 + WIFI_PROFILE_LIMIT * (WIFI_SSID_CAP + WIFI_PASS_CAP),
              "WiFi profile table must remain a compact, stable NVS record");
