#include "test.h"
#include "ibus.h"

static std::vector<uint8_t> frame(const uint16_t ch[14]) {
  std::vector<uint8_t> f = {0x20, 0x40};
  for (int i = 0; i < 14; i++) { f.push_back(ch[i] & 0xFF); f.push_back(ch[i] >> 8); }
  uint16_t sum = 0xFFFF;
  for (uint8_t b : f) sum -= b;
  f.push_back(sum & 0xFF);
  f.push_back(sum >> 8);
  return f;
}

TEST(ibus_frame_decoded) {
  uint16_t ch[14];
  for (int i = 0; i < 14; i++) ch[i] = 1000 + i * 50;
  ch[10] = 2000;          // full stick
  ch[13] = 1900;          // switch on
  IBusParser p;
  int done = 0;
  for (uint8_t b : frame(ch)) done += p.feed(b);
  CHECK(done == 1 && p.frames == 1 && p.errors == 0);
  for (int i = 0; i < 14; i++) CHECK(p.ch[i] == ch[i]);
  CHECK_NEAR(p.axis(0), -1.0, 1e-6);          // 1000 us
  CHECK_NEAR(p.axis(10), 1.0, 1e-6);
  CHECK_NEAR(p.axis(5), -0.5, 1e-6);          // 1250 us
  CHECK(!p.on(0) && p.on(13));
  CHECK(p.axis(-1) == 0 && p.axis(99) == 0 && !p.on(99));   // out of range channels are harmless
}

TEST(ibus_bad_checksum_counted) {
  uint16_t ch[14] = {1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500};
  auto f = frame(ch);
  f[5] ^= 1;
  IBusParser p;
  for (uint8_t b : f) p.feed(b);
  CHECK(p.frames == 0 && p.errors == 1);
}

TEST(ibus_resyncs_after_garbage) {
  uint16_t ch[14];
  for (int i = 0; i < 14; i++) ch[i] = 1200;
  IBusParser p;
  const uint8_t junk[] = {0x00, 0x20, 0x41, 0x20, 0x20, 0xFF, 0x13};
  for (uint8_t b : junk) p.feed(b);
  for (uint8_t b : frame(ch)) p.feed(b);
  for (uint8_t b : frame(ch)) p.feed(b);
  CHECK(p.frames >= 1);
  CHECK(p.ch[0] == 1200);
}

TEST(ibus_fuzz) {
  Rng rng(3);
  IBusParser p;
  for (int i = 0; i < 2000000; i++) p.feed((uint8_t)(rng.below(4) == 0 ? (i & 1 ? 0x20 : 0x40) : rng.next()));
  for (int c = 0; c < 14; c++) CHECK(p.ch[c] <= 0x0FFF);
}
