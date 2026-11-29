#include "telrec.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "names.h"

void isoTime(uint32_t unix, char *out, size_t n) {
  if (!n) return;
  if (!unix) { out[0] = 0; return; }
  time_t t = unix;
  struct tm tmv;
  gmtime_r(&t, &tmv);
  strftime(out, n, "%Y-%m-%d %H:%M:%S", &tmv);
}

const char *telCsvHeader() {
  return "time,powered_s,uptime_s,state,source,mode,battery_V,current_A,soc_pct,temp_left_C,temp_right_C,"
         "temp_battery_C,temp_ambient_C,roll_deg,pitch_deg,out_FL,out_RL,out_FR,out_RR,pps_FL,pps_RL,pps_FR,pps_RR,"
         "aux,faults,lat,lon,speed_mps,fix,sats,input_steer,input_throttle,target_L,target_R,brake_L,brake_R,"
         "brake_requested,power_cut,armed,heading_deg,heading_ok,yaw_rate_dps,altitude_m,hdop,free_ram_KB,loop_max_ms\n";
}

size_t telCsvLine(const TelRec &r, char *out, size_t cap) {
  char t[24];
  isoTime(r.unix, t, sizeof(t));
  char soc[6] = "";
  if (r.soc != 255) snprintf(soc, sizeof(soc), "%u", r.soc);
  char tc[4][6];
  for (int i = 0; i < 4; i++) {
    if (r.temp[i] == -128) tc[i][0] = 0;
    else snprintf(tc[i], sizeof(tc[i]), "%d", r.temp[i]);
  }
  char pos[48] = ",";
  if (r.fix) snprintf(pos, sizeof(pos), "%.7f,%.7f", r.lat_e7 / 1e7, r.lon_e7 / 1e7);
  char in[24] = ",";
  if (r.inX != -128) snprintf(in, sizeof(in), "%.2f,%.2f", r.inX / 100.0, r.inY / 100.0);
  char hdg[12] = "";
  if (r.hdg_dd != 0xFFFF) snprintf(hdg, sizeof(hdg), "%.1f", r.hdg_dd / 10.0);
  char gx[24] = ",";
  if (r.fix) snprintf(gx, sizeof(gx), "%d,%.1f", r.alt_m, r.hdop_d / 10.0);
  int n = snprintf(out, cap,
                   "%s,%lu,%.2f,%s,%s,%u,%.2f,%.2f,%s,%s,%s,%s,%s,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%d,0x%02X,0x%08lX,"
                   "%s,%.2f,%u,%u,%s,%.2f,%.2f,%u,%u,%u,%u,%u,%s,%u,%.1f,%s,%u,%.1f\n",
                   t, (unsigned long)r.powered, r.upMs / 1000.0, stateName(r.state), srcName(r.src), r.mode,
                   r.vbat_cv / 100.0, r.cur_ca / 100.0, soc, tc[0], tc[1], tc[2], tc[3], r.roll_cd / 100.0,
                   r.pitch_cd / 100.0, r.out[0] / 1000.0, r.out[1] / 1000.0, r.out[2] / 1000.0, r.out[3] / 1000.0,
                   r.pps[0], r.pps[1], r.pps[2], r.pps[3], r.aux, (unsigned long)r.faults, pos, r.speed_cms / 100.0,
                   r.fix, r.sats, in, r.tgt[0] / 100.0, r.tgt[1] / 100.0, !!(r.flags & RF_BRAKE_L),
                   !!(r.flags & RF_BRAKE_R), !!(r.flags & RF_BRAKE_REQ), !!(r.flags & RF_CUT), !!(r.flags & RF_ARMED),
                   hdg, !!(r.flags & RF_HDG_OK), r.yaw_ds / 10.0, gx, r.heapKB, r.loop_ds / 10.0);
  if (n < 0 || (size_t)n >= cap) {
    if (cap) out[0] = 0;
    return 0;
  }
  return (size_t)n;
}

const char *evCsvHeader() { return "time,powered_s,uptime_s,type,text\n"; }

size_t evCsvLine(const EventMsg &e, char *out, size_t cap) {
  char t[24];
  isoTime(e.unix, t, sizeof(t));
  char type[sizeof(e.type) + 1], text[sizeof(e.text) + 1];
  // the message may come from anywhere: bounded copies, quotes made harmless
  size_t i = 0;
  for (; i < sizeof(e.type) && e.type[i]; i++) type[i] = (e.type[i] == '"' || e.type[i] == ',') ? '\'' : e.type[i];
  type[i] = 0;
  for (i = 0; i < sizeof(e.text) && e.text[i]; i++) text[i] = e.text[i] == '"' ? '\'' : (e.text[i] == '\n' ? ' ' : e.text[i]);
  text[i] = 0;
  int n = snprintf(out, cap, "%s,%lu,%.1f,%s,\"%s\"\n", t, (unsigned long)e.powered, e.ms / 1000.0, type, text);
  if (n < 0 || (size_t)n >= cap) {
    if (cap) out[0] = 0;
    return 0;
  }
  return (size_t)n;
}
