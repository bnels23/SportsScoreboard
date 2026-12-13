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

  printf("[PASS] remembered WiFi profiles, ordering, update and capacity\n");
}
