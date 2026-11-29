#include "test.h"
#include "telrec.h"

static int columns(const char *line) {
  int n = 1;
  bool quoted = false;
  for (const char *p = line; *p && *p != '\n'; p++) {
    if (*p == '"') quoted = !quoted;
    else if (*p == ',' && !quoted) n++;
  }
  return n;
}

static TelRec typical() {
  TelRec r = {};
  r.unix = 1795000000; r.powered = 3600; r.upMs = 123456; r.vbat_cv = 5120; r.cur_ca = -130; r.soc = 72;
  for (int i = 0; i < 4; i++) r.temp[i] = -128;
  r.temp[0] = 25; r.out[0] = 300; r.pps[0] = 12; r.fix = 2; r.sats = 12; r.lat_e7 = 460569590; r.lon_e7 = 145058000;
  r.inX = -25; r.inY = 80; r.tgt[0] = 40; r.tgt[1] = 60; r.flags = RF_BRAKE_L | RF_ARMED | RF_HDG_OK;
  r.hdg_dd = 1234; r.yaw_ds = -55; r.alt_m = 400; r.hdop_d = 9; r.heapKB = 61; r.loop_ds = 102;
  return r;
}

TEST(telrec_columns_match_header) {
  int head = columns(telCsvHeader());
  CHECK(head == 46);
  char b[TEL_CSV_MAX];
  TelRec r = typical();
  size_t n = telCsvLine(r, b, sizeof(b));
  CHECK(n > 0 && b[n - 1] == '\n' && strlen(b) == n);
  CHECK(columns(b) == head);
  // without fix, input, heading: still the same number of columns
  r.fix = 0; r.inX = -128; r.hdg_dd = 0xFFFF; r.soc = 255;
  n = telCsvLine(r, b, sizeof(b));
  CHECK(n > 0 && columns(b) == head);
}

TEST(telrec_values) {
  char b[TEL_CSV_MAX];
  TelRec r = typical();
  telCsvLine(r, b, sizeof(b));
  std::string s = b;
  CHECK(s.find("2026-11-18") == 0 || s.find("20") == 0);   // ISO time first
  CHECK(s.find(",51.20,-1.30,72,25,") != std::string::npos);
  CHECK(s.find("46.0569590,14.5058000") != std::string::npos);
  CHECK(s.find(",-0.25,0.80,0.40,0.60,1,0,0,0,1,123.4,1,-5.5,400,0.9,61,10.2\n") != std::string::npos);
}

TEST(telrec_extremes_fit) {
  char b[TEL_CSV_MAX];
  TelRec r;
  memset(&r, 0xFF, sizeof(r));            // every field at its extreme
  CHECK(telCsvLine(r, b, sizeof(b)) > 0);
  memset(&r, 0x80, sizeof(r));
  CHECK(telCsvLine(r, b, sizeof(b)) > 0);
  memset(&r, 0, sizeof(r));
  CHECK(telCsvLine(r, b, sizeof(b)) > 0);
  // a buffer that is too small: nothing written past it, 0 returned
  char small[40];
  memset(small, 'x', sizeof(small));
  CHECK(telCsvLine(typical(), small, 20) == 0);
  CHECK(small[0] == 0 && small[20] == 'x');
}

TEST(telrec_random_records_fit) {
  Rng rng(11);
  char b[TEL_CSV_MAX];
  int head = columns(telCsvHeader());
  for (int i = 0; i < 100000; i++) {
    TelRec r;
    uint8_t *p = (uint8_t *)&r;
    for (size_t k = 0; k < sizeof(r); k++) p[k] = (uint8_t)rng.next();
    size_t n = telCsvLine(r, b, sizeof(b));
    CHECK(n > 0);
    if (n) CHECK(columns(b) == head);
  }
}

TEST(event_line_is_bounded_and_quoted) {
  EventMsg e;
  memset(&e, 'A', sizeof(e));             // no terminators anywhere
  e.unix = 0;
  char b[EV_CSV_MAX];
  size_t n = evCsvLine(e, b, sizeof(b));
  CHECK(n > 0 && n < sizeof(b));
  EventMsg q = {};
  strcpy(q.type, "fault");
  strcpy(q.text, "say \"hi\", then\nnew line");
  n = evCsvLine(q, b, sizeof(b));
  CHECK(columns(b) == 5);
  CHECK(strchr(b, '\n') == b + n - 1);     // only the line end
  CHECK(std::string(b).find("\"say 'hi', then new line\"") != std::string::npos);
}
