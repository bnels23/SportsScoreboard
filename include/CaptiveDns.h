#pragma once
#include <Arduino.h>
#include <WiFiUdp.h>

// Lightweight captive-portal DNS responder for ESP32 SoftAP.
// Unlike Arduino-ESP32's stock DNSServer, this accepts modern EDNS0 queries
// (ARCOUNT > 0 from iOS/Android/Windows), returns clean NODATA for AAAA/HTTPS/SVCB
// instead of NXDOMAIN or malformed A records, and performs zero heap allocations.
class CaptiveDnsServer {
 public:
  bool start(uint16_t port, const IPAddress& ip) {
    _ip = ip;
    _running = (_udp.begin(port) == 1);
    return _running;
  }

  void stop() {
    if (_running) {
      _udp.stop();
      _running = false;
    }
  }

  // Pure wire-format builder: given a raw DNS query packet, writes a valid DNS reply
  // into resp (up to respCap bytes) and returns its length, or 0 to ignore the packet.
  static size_t buildResponse(const uint8_t* req, size_t reqLen, const IPAddress& ip,
                              uint8_t* resp, size_t respCap) {
    if (!req || !resp || reqLen < 12 || respCap < 12) return 0;
    // Standard query only: QR=0, OPCODE=0, QDCOUNT=1.
    // Deliberately allows ARCOUNT > 0 (EDNS0 OPT records sent by modern iOS/Android).
    if ((req[2] & 0xF8) != 0) return 0;
    uint16_t qdCount = ((uint16_t)req[4] << 8) | req[5];
    if (qdCount != 1) return 0;

    // Bounds-checked walk over QNAME labels.
    size_t pos = 12;
    size_t nameBytes = 0;
    while (pos < reqLen) {
      uint8_t len = req[pos];
      if (len == 0) {
        pos++;
        nameBytes++;
        break;
      }
      if ((len & 0xC0) != 0) return 0;  // reject compressed/reserved label in query
      if (pos + 1 + len >= reqLen) return 0;
      pos += 1 + len;
      nameBytes += 1 + len;
      if (nameBytes > 255) return 0;
    }
    if (pos + 4 > reqLen) return 0;  // need QTYPE + QCLASS

    uint16_t qtype = ((uint16_t)req[pos] << 8) | req[pos + 1];
    uint16_t qclass = ((uint16_t)req[pos + 2] << 8) | req[pos + 3];
    size_t qEnd = pos + 4;
    if (qEnd > respCap) return 0;

    // Echo header + question verbatim, then set response flags and counts.
    memcpy(resp, req, qEnd);
    resp[2] = (uint8_t)(0x84 | (req[2] & 0x01));  // QR=1, AA=1, echo RD
    resp[3] = 0x80;                               // RA=1, RCODE=0 (NOERROR)
    resp[4] = 0x00; resp[5] = 0x01;               // QDCOUNT = 1
    resp[6] = 0x00; resp[7] = 0x00;               // ANCOUNT = 0 (updated below for A/ANY)
    resp[8] = 0x00; resp[9] = 0x00;               // NSCOUNT = 0
    resp[10] = 0x00; resp[11] = 0x00;             // ARCOUNT = 0

    // Answer A (1) and ANY (255) queries for class IN (1) with the SoftAP IPv4 address.
    // For AAAA (28), HTTPS (65), SVCB (64), etc., return NOERROR + ANCOUNT=0 (clean NODATA)
    // so mobile resolvers immediately use the IPv4 A answer instead of caching NXDOMAIN.
    if (qclass == 1 && (qtype == 1 || qtype == 255)) {
      if (qEnd + 16 > respCap) return 0;
      resp[7] = 0x01;  // ANCOUNT = 1
      uint8_t* a = resp + qEnd;
      a[0] = 0xC0; a[1] = 0x0C;  // pointer to QNAME at offset 12
      a[2] = 0x00; a[3] = 0x01;  // TYPE = A
      a[4] = 0x00; a[5] = 0x01;  // CLASS = IN
      a[6] = 0x00; a[7] = 0x00; a[8] = 0x00; a[9] = 0x3C;  // TTL = 60s
      a[10] = 0x00; a[11] = 0x04;  // RDLENGTH = 4
      a[12] = ip[0]; a[13] = ip[1]; a[14] = ip[2]; a[15] = ip[3];
      return qEnd + 16;
    }
    return qEnd;
  }

  void processNextRequest() {
    if (!_running) return;
    // Drain bursts of parallel A / AAAA / HTTPS queries from phones in a single loop tick.
    for (int iter = 0; iter < 8; iter++) {
      int pktLen = _udp.parsePacket();
      if (pktLen <= 0) break;
      uint8_t req[512];
      uint8_t resp[512];
      int toRead = pktLen > (int)sizeof(req) ? (int)sizeof(req) : pktLen;
      int n = _udp.read(req, toRead);
      if (pktLen > toRead) _udp.flush();
      if (n < 12) continue;
      size_t outLen = buildResponse(req, (size_t)n, _ip, resp, sizeof(resp));
      if (outLen > 0) {
        _udp.beginPacket(_udp.remoteIP(), _udp.remotePort());
        _udp.write(resp, outLen);
        _udp.endPacket();
      }
    }
  }

 private:
  WiFiUDP _udp;
  IPAddress _ip;
  bool _running = false;
};
