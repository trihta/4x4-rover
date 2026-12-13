#pragma once
// Checks one UDP packet from a client (protocol v4): length, magic, version,
// CRC, type, session, signature, replay and peer. Pure logic (no network, no
// globals): net.cpp feeds it, the PC unit tests drive it directly.
#include <stddef.h>
#include <stdint.h>
#include "protocol.h"

// Replay guard for signed packets: per client session, the sequence number
// must keep going up. A session that is not in the table (new client
// process) starts fresh; the oldest entry makes room. Only correctly signed
// packets touch the table, so nobody without the secret can push entries out.
struct ReplayGuard {
  static const int N = 8;
  struct Entry { uint32_t session = 0; uint16_t lastSeq = 0; uint32_t lastMs = 0; };
  Entry e[N];
};

// The 8-byte signature check: tag = first 8 bytes of HMAC-SHA256(secret, body).
typedef bool (*TagCheck)(const uint8_t *body, size_t bodyLen, const uint8_t *tag, void *ctx);

struct PacketResult {
  uint8_t reject = REJ_NONE;      // REJ_*; REJ_NONE = accepted
  uint8_t type = 0;               // MSG_* (also filled for most rejects, for the NACK)
  uint16_t seq = 0;
  uint32_t session = 0, peer = 0;
  uint64_t timeUs = 0;            // client's header time
  bool signedOk = false;          // signing on and the tag was right
  bool peerOk = false;            // peer = our boot id (or signing off): flags like the shutdown ack count
  CmdPayload cmd = {};
  PingPayload ping = {};
  ActionPayload act = {};
};

// needKey: packets must carry a valid tag, a newer seq for their session and,
// for MSG_CMD and MSG_ACTION, peer = bootId.
PacketResult checkPacket(const uint8_t *buf, int n, bool needKey, uint32_t bootId, uint32_t nowMs, ReplayGuard &rg,
                         TagCheck tagOk, void *ctx);

// Fills the header and trailer of a packet whose payload is already in place
// at buf + sizeof(ProtoHeader). sign = nullptr leaves the tag zero. Returns the length.
typedef void (*TagMake)(const uint8_t *body, size_t bodyLen, uint8_t *tag, void *ctx);
size_t sealPacket(uint8_t *buf, uint8_t type, size_t payloadLen, uint16_t seq, uint32_t session, uint32_t peer,
                  uint64_t timeUs, TagMake sign, void *ctx);
