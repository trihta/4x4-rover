#include "test.h"
#include "pkcheck.h"

// A stand-in signature for the tests: tag[i] = body[i] ^ 0x5A ^ i. The real
// one is HMAC-SHA256 (mbedtls on the ESP32); here we test everything around it.
static bool fakeTag(const uint8_t *body, size_t n, const uint8_t *tag, void *) {
  for (int i = 0; i < 8; i++) if (tag[i] != (uint8_t)(body[i % n] ^ 0x5A ^ i)) return false;
  return true;
}
template <class P> static void sign(P &p) {
  const uint8_t *b = (const uint8_t *)&p;
  size_t n = offsetof(P, tag);
  for (int i = 0; i < 8; i++) p.tag[i] = (uint8_t)(b[i % n] ^ 0x5A ^ i);
}
template <class P> static void seal(P &p) { p.crc = crc16_ccitt((const uint8_t *)&p, sizeof(p) - 2); }

static CmdPacket cmd2(uint16_t seq, int16_t l, int16_t r) {
  CmdPacket p = {};
  p.magic = PROTO_MAGIC; p.version = PROTO_VERSION; p.type = MSG_CMD; p.seq = seq; p.left = l; p.right = r;
  p.flags = CMD_ENABLE; p.aux_mask = 0x0C; p.aux_value = 0x04;
  seal(p);
  return p;
}
static CmdPacketV3 cmd3(uint16_t seq, int16_t l, int16_t r) {
  CmdPacketV3 p = {};
  p.magic = PROTO_MAGIC; p.version = PROTO_V3; p.type = MSG_CMD; p.seq = seq; p.left = l; p.right = r; p.flags = CMD_ENABLE;
  sign(p);
  seal(p);
  return p;
}
template <class P> static PacketResult check(const P &p, bool needKey, uint32_t now, ReplayGuard &rg) {
  return checkPacket((const uint8_t *)&p, sizeof(p), needKey, now, rg, fakeTag, nullptr);
}

TEST(pk_crc_known_value) {
  const uint8_t d[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  CHECK(crc16_ccitt(d, 9) == 0x29B1);   // CRC-16/CCITT-FALSE check value
}

TEST(pk_v2_command_accepted) {
  ReplayGuard rg;
  CmdPacket p = cmd2(7, 500, -300);
  PacketResult r = check(p, false, 1000, rg);
  CHECK(r.reject == nullptr);
  CHECK(r.isCmd && r.version == 2 && r.seq == 7 && r.left == 500 && r.right == -300);
  CHECK(r.flags == CMD_ENABLE && r.auxMask == 0x0C && r.auxValue == 0x04);
  CHECK(!r.signedOk);
}

TEST(pk_v2_refused_when_signing_required) {
  ReplayGuard rg;
  CmdPacket p = cmd2(7, 1, 1);
  CHECK(check(p, true, 1000, rg).reject != nullptr);
}

TEST(pk_ping_v2_and_v3) {
  ReplayGuard rg;
  PingPacket p = {};
  p.magic = PROTO_MAGIC; p.version = PROTO_VERSION; p.type = MSG_PING; p.seq = 3; p.flags = CMD_SHUTDOWN_ACK;
  seal(p);
  PacketResult r = check(p, false, 0, rg);
  CHECK(!r.reject && !r.isCmd && r.flags == CMD_SHUTDOWN_ACK);
  PingPacketV3 q = {};
  q.magic = PROTO_MAGIC; q.version = PROTO_V3; q.type = MSG_PING; q.seq = 4;
  sign(q);
  seal(q);
  r = check(q, true, 5000, rg);
  CHECK(!r.reject && !r.isCmd && r.signedOk);
}

TEST(pk_damaged_packets_refused) {
  ReplayGuard rg;
  CmdPacket p = cmd2(1, 0, 0);
  CmdPacket q = p; q.crc ^= 1;                       CHECK(check(q, false, 0, rg).reject);
  q = p; q.magic = 0x1234; seal(q);                  CHECK(check(q, false, 0, rg).reject);
  q = p; q.version = 9; seal(q);                     CHECK(check(q, false, 0, rg).reject);
  q = p; q.type = MSG_PING; seal(q);                 CHECK(check(q, false, 0, rg).reject);   // ping type, command size
  q = p; q.left = 999;                               CHECK(check(q, false, 0, rg).reject);   // changed without new CRC
  CHECK(checkPacket((const uint8_t *)&p, 5, false, 0, rg, fakeTag, nullptr).reject);         // too short
  CHECK(checkPacket((const uint8_t *)&p, sizeof(p) - 1, false, 0, rg, fakeTag, nullptr).reject);
  CHECK(checkPacket(nullptr, 18, false, 0, rg, fakeTag, nullptr).reject);
  CHECK(checkPacket((const uint8_t *)&p, -1, false, 0, rg, fakeTag, nullptr).reject);
}

TEST(pk_v3_signature) {
  ReplayGuard rg;
  CmdPacketV3 p = cmd3(10, 100, 100);
  CHECK(check(p, true, 5000, rg).reject == nullptr);
  CmdPacketV3 q = cmd3(11, 100, 100);
  q.tag[3] ^= 0x10;
  seal(q);
  CHECK(check(q, true, 5000, rg).reject != nullptr);           // bad signature
  CHECK(checkPacket((const uint8_t *)&p, sizeof(p), true, 5000, rg, nullptr, nullptr).reject);   // no checker = refuse
  // unsigned mode: v3 accepted without looking at the tag
  ReplayGuard rg2;
  CHECK(check(q, false, 5000, rg2).reject == nullptr);
}

TEST(pk_v3_replay_guard) {
  ReplayGuard rg;
  CHECK(!check(cmd3(100, 0, 0), true, 10000, rg).reject);
  CHECK(check(cmd3(100, 0, 0), true, 10020, rg).reject);        // same number again
  CHECK(check(cmd3(99, 0, 0), true, 10040, rg).reject);         // older
  CHECK(!check(cmd3(101, 0, 0), true, 10060, rg).reject);       // newer
  CHECK(!check(cmd3(5, 0, 0), true, 12100, rg).reject);         // after 2 s of silence: a new session
  // wrap-around 65535 -> 0
  ReplayGuard w;
  CHECK(!check(cmd3(65535, 0, 0), true, 20000, w).reject);
  CHECK(!check(cmd3(0, 0, 0), true, 20020, w).reject);
  // the very first packet after power-up is accepted whatever its number
  ReplayGuard f;
  CHECK(!check(cmd3(0, 0, 0), true, 100, f).reject);
}

// Random bytes and bit flips: never crash, and a flipped bit is never accepted
// (the CRC catches every single-bit error).
TEST(pk_fuzz) {
  Rng rng(7);
  uint8_t buf[80];
  for (int i = 0; i < 300000; i++) {
    int n = (int)rng.below(sizeof(buf) + 1);
    for (int k = 0; k < n; k++) buf[k] = (uint8_t)rng.next();
    ReplayGuard rg;
    checkPacket(buf, n, i & 1, i, rg, fakeTag, nullptr);
  }
  for (int i = 0; i < 20000; i++) {
    CmdPacketV3 p = cmd3((uint16_t)i, (int16_t)rng.next(), (int16_t)rng.next());
    uint8_t *b = (uint8_t *)&p;
    int bit = (int)rng.below(sizeof(p) * 8);
    b[bit / 8] ^= (uint8_t)(1 << (bit % 8));
    ReplayGuard rg;
    CHECK(check(p, true, 5000, rg).reject != nullptr);
  }
}
