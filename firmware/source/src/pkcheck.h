#pragma once
// Checks one UDP packet from the Pi: size, magic, version, CRC, signature and
// replay guard. Pure logic (no network, no globals): net.cpp feeds it, the PC
// unit tests drive it directly.
#include <stddef.h>
#include <stdint.h>
#include "protocol.h"

// Replay guard for signed (version 3) packets: a newer sequence number, or a
// new session after 2 s of silence.
struct ReplayGuard {
  uint16_t lastSeq = 0;
  uint32_t lastMs = 0;
  bool any = false;
};

// The 8-byte signature check: tag = first 8 bytes of HMAC-SHA256(secret, body).
typedef bool (*TagCheck)(const uint8_t *body, size_t bodyLen, const uint8_t *tag, void *ctx);

struct PacketResult {
  const char *reject = nullptr;   // nullptr = accepted, else the reason
  uint8_t version = 0, type = 0;
  bool isCmd = false;             // command, else ping
  bool signedOk = false;          // version 3 with a valid signature
  uint16_t seq = 0;
  int16_t left = 0, right = 0;
  uint8_t flags = 0;
  uint16_t auxMask = 0, auxValue = 0;
};

// needKey: unsigned (version 2) and badly signed packets are refused.
PacketResult checkPacket(const uint8_t *buf, int n, bool needKey, uint32_t nowMs, ReplayGuard &rg,
                         TagCheck tagOk, void *ctx);
