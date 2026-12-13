#include "pkcheck.h"
#include <math.h>
#include <string.h>

static PacketResult rejected(PacketResult r, uint8_t why) {
  r.reject = why;
  return r;
}

static size_t payloadSize(uint8_t type) {
  switch (type) {
    case MSG_CMD: return sizeof(CmdPayload);
    case MSG_PING: return sizeof(PingPayload);
    case MSG_ACTION: return sizeof(ActionPayload);
    default: return 0;
  }
}

static bool newer(uint16_t seq, uint16_t last) { return (uint16_t)(seq - last) - 1u < 32767u; }

PacketResult checkPacket(const uint8_t *buf, int n, bool needKey, uint32_t bootId, uint32_t nowMs, ReplayGuard &rg,
                         TagCheck tagOk, void *ctx) {
  PacketResult r;
  const int minLen = (int)(sizeof(ProtoHeader) + PROTO_TRAILER);
  if (!buf || n < minLen) return rejected(r, REJ_LENGTH);
  ProtoHeader h;
  memcpy(&h, buf, sizeof(h));
  r.type = h.type;
  r.seq = h.seq;
  r.session = h.session;
  r.peer = h.peer;
  r.timeUs = h.time_us;
  if (h.magic != PROTO_MAGIC) return rejected(r, REJ_MAGIC);
  if (h.version != PROTO_VERSION) return rejected(r, REJ_VERSION);
  if (h.length != n) return rejected(r, REJ_LENGTH);
  if (crc16_ccitt(buf, n - 2) != (uint16_t)(buf[n - 2] | (buf[n - 1] << 8))) return rejected(r, REJ_CRC);
  size_t need = payloadSize(h.type);
  if (!need) return rejected(r, REJ_TYPE);
  if ((size_t)(n - minLen) < need) return rejected(r, REJ_LENGTH);
  if (h.session == 0) return rejected(r, REJ_SESSION);

  const uint8_t *pl = buf + sizeof(ProtoHeader);
  switch (h.type) {
    case MSG_CMD:
      memcpy(&r.cmd, pl, sizeof(r.cmd));
      if (r.cmd.drive_mode > DRIVE_VELOCITY || !isfinite(r.cmd.left) || !isfinite(r.cmd.right))
        return rejected(r, REJ_VALUE);
      break;
    case MSG_PING: memcpy(&r.ping, pl, sizeof(r.ping)); break;
    case MSG_ACTION: memcpy(&r.act, pl, sizeof(r.act)); break;
  }

  if (!needKey) {
    r.peerOk = true;
    return r;
  }
  size_t body = (size_t)n - PROTO_TRAILER;
  if (!tagOk || !tagOk(buf, body, buf + body, ctx)) return rejected(r, REJ_SIGNATURE);
  int slot = -1;
  for (int i = 0; i < ReplayGuard::N; i++)
    if (rg.e[i].session == h.session) { slot = i; break; }
  if (slot >= 0 && !newer(h.seq, rg.e[slot].lastSeq)) return rejected(r, REJ_REPLAY);
  r.peerOk = h.peer == bootId;
  if ((h.type == MSG_CMD || h.type == MSG_ACTION) && !r.peerOk) return rejected(r, REJ_PEER);
  if (slot < 0) {   // new session: an empty entry, else the one heard from longest ago
    slot = 0;
    for (int i = 0; i < ReplayGuard::N; i++) {
      if (rg.e[i].session == 0) { slot = i; break; }
      if ((uint32_t)(nowMs - rg.e[i].lastMs) > (uint32_t)(nowMs - rg.e[slot].lastMs)) slot = i;
    }
    rg.e[slot].session = h.session;
  }
  rg.e[slot].lastSeq = h.seq;
  rg.e[slot].lastMs = nowMs;
  r.signedOk = true;
  return r;
}

size_t sealPacket(uint8_t *buf, uint8_t type, size_t payloadLen, uint16_t seq, uint32_t session, uint32_t peer,
                  uint64_t timeUs, TagMake sign, void *ctx) {
  size_t len = sizeof(ProtoHeader) + payloadLen + PROTO_TRAILER;
  ProtoHeader h;
  h.magic = PROTO_MAGIC;
  h.version = PROTO_VERSION;
  h.type = type;
  h.length = (uint16_t)len;
  h.seq = seq;
  h.session = session;
  h.peer = peer;
  h.time_us = timeUs;
  memcpy(buf, &h, sizeof(h));
  size_t body = len - PROTO_TRAILER;
  memset(buf + body, 0, 8);
  if (sign) sign(buf, body, buf + body, ctx);
  uint16_t crc = crc16_ccitt(buf, len - 2);
  buf[len - 2] = (uint8_t)(crc & 0xFF);
  buf[len - 1] = (uint8_t)(crc >> 8);
  return len;
}
