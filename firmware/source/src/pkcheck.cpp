#include "pkcheck.h"
#include <string.h>

static PacketResult rejected(const char *why) {
  PacketResult r;
  r.reject = why;
  return r;
}

PacketResult checkPacket(const uint8_t *buf, int n, bool needKey, uint32_t nowMs, ReplayGuard &rg,
                         TagCheck tagOk, void *ctx) {
  if (!buf || n < 6) return rejected("too short");
  uint16_t magic = buf[0] | (buf[1] << 8);
  uint8_t ver = buf[2];
  if (magic != PROTO_MAGIC) return rejected("wrong magic");
  if (ver != PROTO_VERSION && ver != PROTO_V3) return rejected("unknown protocol version");
  if (crc16_ccitt(buf, n - 2) != (uint16_t)(buf[n - 2] | (buf[n - 1] << 8))) return rejected("bad CRC");
  if (ver == PROTO_VERSION && needKey) return rejected("version 2 not accepted: signed commands required");

  PacketResult r;
  r.version = ver;
  r.type = buf[3];
  if (ver == PROTO_V3) {
    size_t body;
    if (buf[3] == MSG_CMD && n == (int)sizeof(CmdPacketV3)) body = offsetof(CmdPacketV3, tag);
    else if (buf[3] == MSG_PING && n == (int)sizeof(PingPacketV3)) body = offsetof(PingPacketV3, tag);
    else return rejected("wrong size for its type");
    uint16_t seq = buf[4] | (buf[5] << 8);
    if (needKey) {
      if (!tagOk || !tagOk(buf, body, buf + body, ctx)) return rejected("bad signature (wrong UDP secret?)");
      bool fresh = !rg.any || (uint32_t)(nowMs - rg.lastMs) > 2000 || (uint16_t)(seq - rg.lastSeq) - 1u < 32767u;
      if (!fresh) return rejected("old sequence number (replay?)");
      rg.any = true;
      rg.lastSeq = seq;
      rg.lastMs = nowMs;
      r.signedOk = true;
    }
    if (buf[3] == MSG_CMD) {
      CmdPacketV3 p;
      memcpy(&p, buf, sizeof(p));
      r.isCmd = true;
      r.seq = p.seq;
      r.left = p.left;
      r.right = p.right;
      r.flags = p.flags;
      r.auxMask = p.aux_mask;
      r.auxValue = p.aux_value;
    } else {
      PingPacketV3 p;
      memcpy(&p, buf, sizeof(p));
      r.seq = p.seq;
      r.flags = p.flags;
    }
    return r;
  }

  if (buf[3] == MSG_CMD && n == (int)sizeof(CmdPacket)) {
    CmdPacket p;
    memcpy(&p, buf, sizeof(p));
    r.isCmd = true;
    r.seq = p.seq;
    r.left = p.left;
    r.right = p.right;
    r.flags = p.flags;
    r.auxMask = p.aux_mask;
    r.auxValue = p.aux_value;
  } else if (buf[3] == MSG_PING && n == (int)sizeof(PingPacket)) {
    PingPacket p;
    memcpy(&p, buf, sizeof(p));
    r.seq = p.seq;
    r.flags = p.flags;
  } else {
    return rejected("wrong size for its type");
  }
  return r;
}
