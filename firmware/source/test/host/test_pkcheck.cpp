#include "test.h"
#include "pkcheck.h"

// A stand-in signature for the tests: tag[i] = body[i] ^ 0x5A ^ i (over the
// first 8 bytes, cycling). The real one is HMAC-SHA256 (mbedtls on the ESP32,
// hmac in Python; the cross test checks those agree).
static bool fakeTag(const uint8_t *body, size_t n, const uint8_t *tag, void *) {
  for (int i = 0; i < 8; i++) if (tag[i] != (uint8_t)(body[i % n] ^ 0x5A ^ i)) return false;
  return true;
}
static void fakeSign(const uint8_t *body, size_t n, uint8_t *tag, void *) {
  for (int i = 0; i < 8; i++) tag[i] = (uint8_t)(body[i % n] ^ 0x5A ^ i);
}

static const uint32_t BOOT = 0xB007B007;
static const uint32_t SESS = 0x5E550001;

struct Pkt {
  uint8_t b[128];
  int n = 0;
};

template <class P> static Pkt make(uint8_t type, const P &pl, uint16_t seq, bool sign = true, uint32_t session = SESS,
                                   uint32_t peer = BOOT) {
  Pkt p;
  memcpy(p.b + sizeof(ProtoHeader), &pl, sizeof(pl));
  p.n = (int)sealPacket(p.b, type, sizeof(pl), seq, session, peer, 123456789ULL, sign ? fakeSign : nullptr, nullptr);
  return p;
}
static Pkt cmd(uint16_t seq, float l, float r, bool sign = true, uint32_t session = SESS, uint32_t peer = BOOT) {
  CmdPayload c = {};
  c.flags = CMD_ENABLE;
  c.drive_mode = DRIVE_VELOCITY;
  c.aux_mask = 0x0C;
  c.aux_value = 0x04;
  c.exp_mask = 0x8001;
  c.exp_value = 0x0001;
  c.left = l;
  c.right = r;
  return make(MSG_CMD, c, seq, sign, session, peer);
}
static Pkt ping(uint16_t seq, uint8_t flags, uint32_t peer = BOOT, bool sign = true) {
  PingPayload p = {};
  p.flags = flags;
  p.unix_s = 1790000000;
  return make(MSG_PING, p, seq, sign, SESS, peer);
}
static PacketResult check(const Pkt &p, bool needKey, uint32_t now, ReplayGuard &rg) {
  return checkPacket(p.b, p.n, needKey, BOOT, now, rg, fakeTag, nullptr);
}
static void reseal(Pkt &p) {
  uint16_t crc = crc16_ccitt(p.b, p.n - 2);
  p.b[p.n - 2] = crc & 0xFF;
  p.b[p.n - 1] = crc >> 8;
}

TEST(pk_crc_known_values) {
  const uint8_t d[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  CHECK(crc16_ccitt(d, 9) == 0x29B1);        // CRC-16/CCITT-FALSE check value
  CHECK(crc32_ieee(d, 9) == 0xCBF43926u);    // CRC-32 (zlib) check value
}

TEST(pk_sizes) {
  CHECK(PKT_SIZE(CmdPayload) == 54);
  CHECK(PKT_SIZE(PingPayload) == 42);
  CHECK(PKT_SIZE(ActionPayload) == 46);
  CHECK(PKT_SIZE(TelemPayload) == 434);
  CHECK(PKT_SIZE(ConfigPayload) == 370);
  CHECK(PKT_SIZE(EventPayload) == 158);
}

TEST(pk_command_accepted_unsigned) {
  ReplayGuard rg;
  Pkt p = cmd(7, 0.5f, -0.25f, false, SESS, 0);   // peer unknown: fine without signing
  PacketResult r = check(p, false, 1000, rg);
  CHECK(r.reject == REJ_NONE);
  CHECK(r.type == MSG_CMD && r.seq == 7 && r.session == SESS && r.peer == 0 && r.timeUs == 123456789ULL);
  CHECK(r.cmd.flags == CMD_ENABLE && r.cmd.drive_mode == DRIVE_VELOCITY);
  CHECK(r.cmd.left == 0.5f && r.cmd.right == -0.25f);
  CHECK(r.cmd.aux_mask == 0x0C && r.cmd.aux_value == 0x04 && r.cmd.exp_mask == 0x8001 && r.cmd.exp_value == 1);
  CHECK(!r.signedOk && r.peerOk);
}

TEST(pk_signed_command) {
  ReplayGuard rg;
  PacketResult r = check(cmd(10, 1, 1), true, 5000, rg);
  CHECK(r.reject == REJ_NONE && r.signedOk && r.peerOk);
  Pkt q = cmd(11, 1, 1);
  q.b[q.n - 10 + 3] ^= 0x10;   // tag
  reseal(q);
  CHECK(check(q, true, 5000, rg).reject == REJ_SIGNATURE);
  CHECK(checkPacket(q.b, q.n, true, BOOT, 5000, rg, nullptr, nullptr).reject == REJ_SIGNATURE);   // no checker: refuse
  ReplayGuard rg2;
  CHECK(check(q, false, 5000, rg2).reject == REJ_NONE);   // signing off: tag not looked at
  Pkt u = cmd(12, 1, 1, false);
  CHECK(check(u, true, 5000, rg).reject == REJ_SIGNATURE);   // zero tag
}

TEST(pk_peer_rules) {
  ReplayGuard rg;
  CHECK(check(cmd(1, 0, 0, true, SESS, 0), true, 100, rg).reject == REJ_PEER);          // ESP32 boot id unknown
  CHECK(check(cmd(2, 0, 0, true, SESS, 0x1234), true, 100, rg).reject == REJ_PEER);     // previous boot
  PacketResult r = check(ping(3, PING_SHUTDOWN_ACK, 0), true, 100, rg);                 // ping: subscribes anyway
  CHECK(r.reject == REJ_NONE && !r.peerOk && r.ping.flags == PING_SHUTDOWN_ACK);
  r = check(ping(4, PING_SHUTDOWN_ACK, BOOT), true, 100, rg);
  CHECK(r.reject == REJ_NONE && r.peerOk);
  ActionPayload a = {};
  a.action = ACT_BEEP;
  a.action_id = 77;
  CHECK(check(make(MSG_ACTION, a, 5, true, SESS, 0), true, 100, rg).reject == REJ_PEER);
  r = check(make(MSG_ACTION, a, 6), true, 100, rg);
  CHECK(r.reject == REJ_NONE && r.type == MSG_ACTION && r.act.action == ACT_BEEP && r.act.action_id == 77);
}

TEST(pk_replay_guard_per_session) {
  ReplayGuard rg;
  CHECK(check(cmd(100, 0, 0), true, 10000, rg).reject == REJ_NONE);
  CHECK(check(cmd(100, 0, 0), true, 10020, rg).reject == REJ_REPLAY);      // same number
  CHECK(check(cmd(99, 0, 0), true, 10040, rg).reject == REJ_REPLAY);       // older
  CHECK(check(cmd(101, 0, 0), true, 10060, rg).reject == REJ_NONE);
  CHECK(check(cmd(50, 0, 0), true, 60000, rg).reject == REJ_REPLAY);       // silence doesn't reopen a session
  // a second client (other session) has its own numbers
  CHECK(check(cmd(5, 0, 0, true, 0x22222222), true, 60010, rg).reject == REJ_NONE);
  CHECK(check(cmd(102, 0, 0), true, 60020, rg).reject == REJ_NONE);
  CHECK(check(cmd(6, 0, 0, true, 0x22222222), true, 60030, rg).reject == REJ_NONE);
  // wrap-around 65535 -> 0
  ReplayGuard w;
  CHECK(check(cmd(65535, 0, 0), true, 20000, w).reject == REJ_NONE);
  CHECK(check(cmd(0, 0, 0), true, 20020, w).reject == REJ_NONE);
  // rejected packets don't move the guard
  ReplayGuard g2;
  CHECK(check(cmd(10, 0, 0), true, 100, g2).reject == REJ_NONE);
  CHECK(check(cmd(500, 0, 0, true, SESS, 0x9999), true, 100, g2).reject == REJ_PEER);
  CHECK(check(cmd(11, 0, 0), true, 100, g2).reject == REJ_NONE);
}

TEST(pk_replay_table_eviction) {
  ReplayGuard rg;
  for (uint32_t s = 1; s <= 9; s++)   // 9 sessions, 8 places: session 1 (oldest) goes
    CHECK(check(cmd(10, 0, 0, true, s), true, s * 100, rg).reject == REJ_NONE);
  CHECK(check(cmd(10, 0, 0, true, 9), true, 2000, rg).reject == REJ_REPLAY);    // 9 is remembered
  CHECK(check(cmd(10, 0, 0, true, 2), true, 2000, rg).reject == REJ_REPLAY);    // 2 too
  CHECK(check(cmd(10, 0, 0, true, 1), true, 2000, rg).reject == REJ_NONE);      // 1 was pushed out
}

TEST(pk_damaged_packets_refused) {
  ReplayGuard rg;
  Pkt p = cmd(1, 0, 0, false);
  Pkt q = p; q.b[q.n - 1] ^= 1;                              CHECK(check(q, false, 0, rg).reject == REJ_CRC);
  q = p; q.b[0] = 0x34; reseal(q);                           CHECK(check(q, false, 0, rg).reject == REJ_MAGIC);
  q = p; q.b[2] = 3; reseal(q);                              CHECK(check(q, false, 0, rg).reject == REJ_VERSION);
  q = p; q.b[3] = MSG_TELEM; reseal(q);                      CHECK(check(q, false, 0, rg).reject == REJ_TYPE);
  q = p; q.b[3] = 0x77; reseal(q);                           CHECK(check(q, false, 0, rg).reject == REJ_TYPE);
  q = p; q.b[4] = 99; reseal(q);                             CHECK(check(q, false, 0, rg).reject == REJ_LENGTH);
  q = p; q.b[30] ^= 1;                                       CHECK(check(q, false, 0, rg).reject == REJ_CRC);
  CHECK(checkPacket(p.b, 5, false, BOOT, 0, rg, fakeTag, nullptr).reject == REJ_LENGTH);
  CHECK(checkPacket(p.b, p.n - 1, false, BOOT, 0, rg, fakeTag, nullptr).reject == REJ_LENGTH);
  CHECK(checkPacket(nullptr, 54, false, BOOT, 0, rg, fakeTag, nullptr).reject == REJ_LENGTH);
  CHECK(checkPacket(p.b, -1, false, BOOT, 0, rg, fakeTag, nullptr).reject == REJ_LENGTH);
  // a ping type with too short a payload for a command
  Pkt s = ping(1, 0, BOOT, false);
  s.b[3] = MSG_CMD; reseal(s);
  CHECK(check(s, false, 0, rg).reject == REJ_LENGTH);
  // session 0
  CHECK(check(cmd(1, 0, 0, false, 0), false, 0, rg).reject == REJ_SESSION);
}

TEST(pk_values_checked) {
  ReplayGuard rg;
  CHECK(check(cmd(1, NAN, 0, false), false, 0, rg).reject == REJ_VALUE);
  CHECK(check(cmd(2, 0, INFINITY, false), false, 0, rg).reject == REJ_VALUE);
  CmdPayload c = {};
  c.drive_mode = 2;
  CHECK(check(make(MSG_CMD, c, 3, false), false, 0, rg).reject == REJ_VALUE);
  CHECK(check(cmd(4, 99, -99, false), false, 0, rg).reject == REJ_NONE);   // big values are clamped later, not refused
}

TEST(pk_longer_packets_accepted) {
  // a newer client may append fields: extra payload bytes before the tag are ignored
  ReplayGuard rg;
  struct Bigger { CmdPayload c; uint32_t extra[3]; } big = {};
  big.c.drive_mode = DRIVE_NORMALIZED;
  big.c.left = 0.3f;
  big.extra[0] = 0xDEADBEEF;
  PacketResult r = check(make(MSG_CMD, big, 9), true, 0, rg);
  CHECK(r.reject == REJ_NONE && r.cmd.left == 0.3f);
}

// Random bytes and bit flips: never crash, and a flipped bit is never accepted
// (the CRC catches every single-bit error).
TEST(pk_fuzz) {
  Rng rng(7);
  uint8_t buf[96];
  for (int i = 0; i < 300000; i++) {
    int n = (int)rng.below(sizeof(buf) + 1);
    for (int k = 0; k < n; k++) buf[k] = (uint8_t)rng.next();
    if (n >= 6 && (i & 3) == 0) { buf[0] = 0x52; buf[1] = 0x56; buf[2] = PROTO_VERSION; buf[4] = n & 0xFF; buf[5] = n >> 8; }
    ReplayGuard rg;
    checkPacket(buf, n, i & 1, BOOT, i, rg, fakeTag, nullptr);
  }
  for (int i = 0; i < 20000; i++) {
    Pkt p = cmd((uint16_t)i, (float)(rng.next() % 2000) / 1000.0f - 1, 0.1f);
    int bit = (int)rng.below(p.n * 8);
    p.b[bit / 8] ^= (uint8_t)(1 << (bit % 8));
    ReplayGuard rg;
    CHECK(check(p, true, 5000, rg).reject != REJ_NONE);
  }
}
