#include "test.h"
#include "nmea.h"

// Builds "$body*hh" with the right checksum.
static std::string sentence(const std::string &body) {
  uint8_t c = 0;
  for (char ch : body) c ^= (uint8_t)ch;
  char hex[4];
  snprintf(hex, sizeof(hex), "%02X", c);
  return "$" + body + "*" + hex;
}

static void parse(const std::string &s, NmeaFix &fx) {
  std::vector<char> buf(s.begin(), s.end());
  buf.push_back(0);
  nmeaParse(buf.data(), fx);
}

TEST(nmea_checksum) {
  std::string good = sentence("GNGGA,120000.00,4603.41660,N,01430.34800,E,1,08,1.20,295.0,M,44.0,M,,");
  CHECK(nmeaChecksum(good.c_str()));
  std::string bad = good;
  bad[10] = bad[10] == '1' ? '2' : '1';
  CHECK(!nmeaChecksum(bad.c_str()));
  CHECK(!nmeaChecksum("$GNGGA,1,2,3"));          // no star
  CHECK(!nmeaChecksum("$GNGGA*4"));              // one hex digit
  CHECK(!nmeaChecksum("$GNGGA*ZZ"));             // not hex
  CHECK(!nmeaChecksum("GNGGA*00"));              // no $
  CHECK(!nmeaChecksum(""));
  CHECK(!nmeaChecksum(nullptr));
}

TEST(nmea_gga_fix) {
  NmeaFix fx;
  parse(sentence("GNGGA,120000.00,4603.41660,N,01430.34800,E,2,12,0.96,400.4,M,43.1,M,,0000"), fx);
  CHECK(fx.gga);
  CHECK(fx.q == 2);
  CHECK(fx.sats == 12);
  CHECK_NEAR(fx.hdop, 0.96, 1e-4);
  CHECK_NEAR(fx.alt, 400.4, 1e-3);
  CHECK_NEAR(fx.lat, 46.0 + 3.4166 / 60, 1e-7);
  CHECK_NEAR(fx.lon, 14.0 + 30.348 / 60, 1e-7);
  CHECK_NEAR(fx.geoidSep, 43.1, 1e-3);
}

TEST(nmea_gga_south_west) {
  NmeaFix fx;
  parse(sentence("GPGGA,000001.00,3352.12800,S,15112.36000,W,1,05,2.0,10.0,M,0,M,,"), fx);
  CHECK(fx.q == 1);
  CHECK(fx.lat < 0 && fx.lon < 0);
  CHECK_NEAR(fx.lat, -(33 + 52.128 / 60), 1e-7);
}

TEST(nmea_gga_no_fix_and_empty_fields) {
  NmeaFix fx;
  parse(sentence("GNGGA,,,,,,0,00,99.99,,,,,,"), fx);
  CHECK(fx.gga);
  CHECK(fx.q == 0);
  CHECK(std::isnan(fx.lat));
  CHECK_NEAR(fx.hdop, 99.99, 1e-3);
  CHECK(std::isnan(fx.geoidSep));   // empty field: unknown
}

TEST(nmea_gga_short_sentence_no_geoid) {
  NmeaFix fx;
  parse(sentence("GPGGA,120000.00,4603.41660,N,01430.34800,E,1,08,1.20,295.0"), fx);   // ends after altitude
  CHECK(fx.gga && fx.q == 1);
  CHECK(std::isnan(fx.geoidSep));
  parse(sentence("GPGGA,120000.00,4603.41660,N,01430.34800,E,1,08,1.20,295.0,M,-12.5,M,,"), fx);
  CHECK_NEAR(fx.geoidSep, -12.5, 1e-4);
}

TEST(nmea_gga_bad_position_is_no_fix) {
  NmeaFix fx;
  parse(sentence("GNGGA,120000.00,9503.41660,N,01430.34800,E,1,08,1.2,0,M,0,M,,"), fx);   // 95 degrees
  CHECK(fx.q == 0);
  NmeaFix fx2;
  parse(sentence("GNGGA,120000.00,4675.00000,N,01430.34800,E,1,08,1.2,0,M,0,M,,"), fx2);  // 75 minutes
  CHECK(fx2.q == 0);
}

TEST(nmea_hemisphere_must_match) {
  NmeaFix fx;
  parse(sentence("GNGGA,120000.00,4603.41660,E,01430.34800,N,1,08,1.2,0,M,0,M,,"), fx);   // letters swapped
  CHECK(fx.q == 0);
  NmeaFix fx2;
  parse(sentence("GNGGA,120000.00,8959.00000,N,17959.00000,W,1,08,1.2,0,M,0,M,,"), fx2);  // near the limits: fine
  CHECK(fx2.q == 1 && fx2.lat > 89.9 && fx2.lon < -179.9);
}

TEST(nmea_gga_too_few_fields_ignored) {
  NmeaFix fx;
  parse(sentence("GNGGA,120000.00,4603.4166,N"), fx);
  CHECK(!fx.gga);
}

TEST(nmea_rmc_speed_course_time) {
  NmeaFix fx;
  parse(sentence("GNRMC,122735.00,A,4603.41660,N,01430.34800,E,10.0,87.5,291126,,,D"), fx);
  CHECK(fx.rmc);
  CHECK_NEAR(fx.speed, 5.14444, 1e-4);   // 10 knots
  CHECK_NEAR(fx.course, 87.5, 1e-4);
  CHECK(fx.timeOk);
  CHECK(fx.tmv.tm_hour == 12 && fx.tmv.tm_min == 27 && fx.tmv.tm_sec == 35);
  CHECK(fx.tmv.tm_mday == 29 && fx.tmv.tm_mon == 10 && fx.tmv.tm_year == 126);
}

TEST(nmea_rmc_invalid_or_bad_time) {
  NmeaFix fx;
  parse(sentence("GNRMC,122735.00,V,,,,,,,291126,,,N"), fx);        // V = not valid
  CHECK(fx.rmc && !fx.timeOk);
  NmeaFix fx2;
  parse(sentence("GNRMC,12x735.00,A,4603.4,N,01430.3,E,0,0,291126,,,A"), fx2);   // letter in the time
  CHECK(!fx2.timeOk);
  NmeaFix fx3;
  parse(sentence("GNRMC,256000.00,A,4603.4,N,01430.3,E,0,0,291126,,,A"), fx3);   // hour 25
  CHECK(!fx3.timeOk);
  NmeaFix fx4;
  parse(sentence("GNRMC,120000.00,A,4603.4,N,01430.3,E,0,0,291326,,,A"), fx4);   // month 13
  CHECK(!fx4.timeOk);
}

TEST(nmea_split_limits_fields) {
  char line[200];
  memset(line, ',', 150);
  line[150] = 0;
  char *f[24];
  int n = nmeaSplit(line, f, 24);
  CHECK(n == 24);
  for (int i = 0; i < n; i++) CHECK(f[i] >= line && f[i] <= line + 150);
}

// Random and damaged input: must never crash or read out of bounds (run
// with AddressSanitizer). Lines are at most 99 characters, like the reader.
TEST(nmea_fuzz) {
  Rng rng(1);
  const char alphabet[] = "$GPNMARCSV,*.0123456789ENWS-";
  const std::string valid[] = {
    sentence("GNGGA,120000.00,4603.41660,N,01430.34800,E,2,12,0.96,400.4,M,43.1,M,,0000"),
    sentence("GNRMC,122735.00,A,4603.41660,N,01430.34800,E,10.0,87.5,291126,,,D"),
  };
  for (int i = 0; i < 200000; i++) {
    std::string s;
    if (i % 3 == 0) {
      int len = 1 + rng.below(99);
      for (int k = 0; k < len; k++) s += (char)(i % 6 == 0 ? (1 + rng.below(255)) : alphabet[rng.below(sizeof(alphabet) - 1)]);
    } else {
      s = valid[i % 2];
      int edits = 1 + rng.below(6);
      for (int k = 0; k < edits; k++) {
        size_t p = rng.below((uint32_t)s.size());
        switch (rng.below(3)) {
          case 0: s[p] = alphabet[rng.below(sizeof(alphabet) - 1)]; break;
          case 1: s.erase(p, 1); break;
          default: if (s.size() < 99) s.insert(p, 1, ','); break;
        }
      }
      if (rng.below(2)) {   // give it a correct checksum so the parser sees it
        size_t star = s.find('*');
        std::string body = s.substr(1, star == std::string::npos ? std::string::npos : star - 1);
        s = sentence(body);
        if (s.size() > 99) s.resize(99);
      }
    }
    std::vector<char> buf(s.begin(), s.end());
    buf.push_back(0);
    NmeaFix fx;
    if (nmeaChecksum(buf.data())) nmeaParse(buf.data(), fx);
    else nmeaParse(buf.data(), fx);   // the parser must survive even unchecked input
    if (fx.gga && fx.q) CHECK(std::fabs(fx.lat) <= 90 && std::fabs(fx.lon) <= 180);
  }
}
