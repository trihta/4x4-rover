#include "drive_logic.h"
#include <math.h>

void driveMix(float throttle, float steer, float &L, float &R) {
  L = throttle + steer;
  R = throttle - steer;
  float m = fmaxf(fabsf(L), fabsf(R));
  if (m > 1.0f) { L /= m; R /= m; }
}

float driveApproach(float cur, float tgt, float step) {
  if (cur < tgt) return (cur + step > tgt) ? tgt : cur + step;
  return (cur - step < tgt) ? tgt : cur - step;
}

void sideStep(SideState &st, float target, bool brakeReq, bool cut, float dt, uint32_t now, const SideParams &p,
              float spd, bool pulsesSeen) {
  if (cut) {
    st.out = 0;
    st.brake = true;
    st.zeroSince = 0;
    return;
  }
  if (!isfinite(target)) target = 0;
  float out = st.out;
  bool wantFwd = target > 0 ? true : (target < 0 ? false : st.fwd);
  bool reversing = wantFwd != st.fwd;
  if (reversing) {
    out = driveApproach(out, 0, p.decel * dt);
  } else {
    float rate = fabsf(target) > fabsf(out) ? p.accel : p.decel;
    out = driveApproach(out, target, rate * dt);
  }
  if (out == 0) {
    if (st.zeroSince == 0) st.zeroSince = now ? now : 1;
  } else {
    st.zeroSince = 0;
  }
  uint32_t zeroFor = st.zeroSince ? now - st.zeroSince : 0;
  float stopPps = fmaxf(3.0f, 0.03f * p.maxPps);
  float slowPps = fmaxf(10.0f, 0.15f * p.maxPps);
  bool slow = pulsesSeen ? spd < slowPps : zeroFor >= p.revPauseMs;
  if (reversing && out == 0) {
    bool stopped = !(p.revWaitStop && pulsesSeen) || spd < stopPps || zeroFor >= p.revMaxWaitMs;
    if (zeroFor >= p.revPauseMs && stopped) {
      st.fwd = wantFwd;
      st.zeroSince = 0;
      reversing = false;
    }
  }
  st.out = out;
  // hold the wheels at standstill so the rover doesn't roll on slopes
  bool releasing = target == 0 || reversing;
  st.brake = (out == 0) && (brakeReq || (releasing && (!p.softBrake || slow)));
}
