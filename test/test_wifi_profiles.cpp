#include <cassert>
#include <cstdio>
#include "../include/WifiProfiles.h"

int main() {
  WifiProfiles wifi{};
  wifi.clear();
  assert(wifi.valid() && wifi.count == 0);

  assert(wifi.remember("Home", "home-pass-1"));
  assert(wifi.remember("Cabin", "cabin-pass-1"));
  assert(wifi.count == 2);
  assert(strcmp(wifi.entries[0].ssid, "Cabin") == 0);
  assert(strcmp(wifi.entries[1].ssid, "Home") == 0);

  // Updating an SSID replaces its password without creating a duplicate.
  assert(wifi.remember("Home", "home-pass-2"));
  assert(wifi.count == 2);
  assert(strcmp(wifi.entries[0].ssid, "Home") == 0);
  assert(strcmp(wifi.entries[0].pass, "home-pass-2") == 0);
  assert(strcmp(wifi.entries[1].ssid, "Cabin") == 0);

  assert(!wifi.remember("", "home-pass-3"));
  assert(!wifi.remember("Open", "short"));
  assert(!wifi.remember("This SSID is much longer than thirty two chars", "long-pass-1"));
  assert(!wifi.remember("LongPass", "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz"));
  assert(wifi.count == 2);

  assert(wifi.promote(1));
  assert(strcmp(wifi.entries[0].ssid, "Cabin") == 0);
  assert(strcmp(wifi.entries[1].ssid, "Home") == 0);
  assert(!wifi.promote(wifi.count));

  const unsigned additional = WIFI_PROFILE_LIMIT - wifi.count;
  for (unsigned i = 0; i < additional; ++i) {
    char ssid[12];
    snprintf(ssid, sizeof(ssid), "Place%u", i);
    assert(wifi.remember(ssid, "place-pass-1"));
  }
  assert(wifi.count == WIFI_PROFILE_LIMIT && wifi.valid());
  assert(!wifi.remember("Extra", "extra-pass-1"));
  assert(strcmp(wifi.entries[0].ssid, "Place5") == 0);
  assert(strcmp(wifi.entries[WIFI_PROFILE_LIMIT - 1].ssid, "Home") == 0);

  WifiProfiles corrupt = wifi;
  corrupt.count = WIFI_PROFILE_LIMIT + 1;
  assert(!corrupt.valid());
  corrupt = wifi;
  corrupt.version++;
  assert(!corrupt.valid());

  WifiFastHint hint{};
  hint.clear();
  assert(!hint.valid() && !hint.matches("Home"));
  const uint8_t mac[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01};
  const uint8_t zeroMac[6] = {0, 0, 0, 0, 0, 0};
  assert(!hint.set("Home", 0, mac));
  assert(!hint.set("Home", 15, mac));
  assert(!hint.set("Home", 6, zeroMac));
  assert(!hint.set("", 6, mac));
  assert(hint.set("Home", 6, mac));
  assert(hint.valid() && hint.matches("Home") && !hint.matches("Cabin"));
  assert(hint.channel == 6 && memcmp(hint.bssid, mac, 6) == 0);
  hint.version++;
  assert(!hint.valid() && !hint.matches("Home"));

  printf("[PASS] remembered WiFi profiles, fast-connect hint, ordering, update and capacity\n");
}
