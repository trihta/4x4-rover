#include "test.h"
#include "drive_logic.h"

// Runs one side for t seconds at 100 Hz. spdFn gives the wheel speed (pulses/s).
struct Sim {
  SideState st;
  SideParams p;
  uint32_t now = 1000;
  float wheel = 0;          // simulated wheel speed in pulses/s, follows the output with lag
  bool pulses = true;
  uint32_t flips = 0, lastFwd = 1;
  uint32_t flippedWhileTurning = 0;
  void run(float target, float seconds, bool brakeReq = false, bool cut = false) {
    int steps = (int)(seconds * 100);
    for (int i = 0; i < steps; i++) {
      now += 10;
      bool fwdBefore = st.fwd;
      sideStep(st, target, brakeReq, cut, 0.01f, now, p, std::fabs(wheel), pulses);
      if (st.fwd != fwdBefore) {
        flips++;
        if (std::fabs(wheel) >= std::fmax(3.0f, 0.03f * p.maxPps)) flippedWhileTurning++;
      }
      // wheel model: drives towards out * maxPps, coasts down slowly at 0, brakes fast
      float goal = (st.fwd ? 1 : -1) * std::fabs(st.out) * p.maxPps;
      float tau = st.brake ? 0.05f : (st.out == 0 ? 1.5f : 0.3f);
      wheel += (goal - wheel) * (0.01f / tau);
    }
  }
};

TEST(drive_mix) {
  float L, R;
  driveMix(1, 0, L, R);   CHECK(L == 1 && R == 1);
  driveMix(0, 1, L, R);   CHECK(L == 1 && R == -1);
  driveMix(1, 1, L, R);   CHECK(L == 1 && R == 0);    // scaled together, never above 1
  driveMix(-1, 0.5f, L, R);
  CHECK(std::fabs(L) <= 1 && std::fabs(R) <= 1);
}

TEST(drive_ramp_up_is_gradual) {
  Sim s;
  s.p.accel = 1.5f;
  s.p.maxPps = 300;
  s.run(1.0f, 0.1f);
  CHECK_NEAR(s.st.out, 0.15, 0.011);       // 0.1 s at 1.5/s
  s.run(1.0f, 1.0f);
  CHECK_NEAR(s.st.out, 1.0, 1e-6);
  CHECK(!s.st.brake);
}

TEST(drive_reverse_waits_for_wheels_to_stop) {
  Sim s;
  s.p.maxPps = 300;
  s.run(1.0f, 3.0f);                       // full speed forward
  CHECK(s.st.fwd && s.wheel > 250);
  s.run(-1.0f, 6.0f);                      // slam into reverse
  CHECK(!s.st.fwd);
  CHECK(s.flips == 1);
  CHECK(s.flippedWhileTurning == 0);       // never flipped while the wheels still turned
  CHECK(s.st.out < -0.5f);                 // and got going in reverse afterwards
}

TEST(drive_reverse_without_pulses_uses_pause) {
  Sim s;
  s.p.maxPps = 300;
  s.p.revPauseMs = 400;
  s.pulses = false;
  s.run(0.5f, 2.0f);
  uint32_t t0 = s.now;
  s.run(-0.5f, 0.2f);                      // ramp to 0 takes ~0.17 s, then the pause
  CHECK(s.st.fwd);                         // not yet
  s.run(-0.5f, 0.5f);
  CHECK(!s.st.fwd);
  CHECK(s.now - t0 >= 400);
}

TEST(drive_reverse_gives_up_waiting) {
  Sim s;
  s.p.maxPps = 300;
  s.run(1.0f, 3.0f);
  // the wheel keeps turning (rolling downhill): flip anyway after revMaxWaitMs
  for (int i = 0; i < 500; i++) {
    s.now += 10;
    sideStep(s.st, -1.0f, false, false, 0.01f, s.now, s.p, 200.0f, true);
  }
  CHECK(!s.st.fwd);
}

TEST(drive_soft_brake) {
  Sim s;
  s.p.maxPps = 300;
  s.run(1.0f, 3.0f);
  s.run(0.0f, 0.4f);                       // let go: output at 0 quickly, wheels still fast
  CHECK(s.st.out == 0);
  CHECK(!s.st.brake);                      // no hard brake at speed
  s.run(0.0f, 5.0f);
  CHECK(s.st.brake);                       // brake once slow, holds on slopes
}

TEST(drive_requested_brake_and_cut) {
  Sim s;
  s.p.maxPps = 300;
  s.run(1.0f, 3.0f);
  s.run(0.0f, 0.5f, true);                 // dead-man released: brake as soon as the output is 0
  CHECK(s.st.brake && s.st.out == 0);
  s.run(1.0f, 1.0f);
  s.run(1.0f, 0.01f, false, true);         // E-stop: output 0 at once
  CHECK(s.st.out == 0 && s.st.brake);
}

TEST(drive_soft_brake_off_brakes_at_once) {
  Sim s;
  s.p.maxPps = 300;
  s.p.softBrake = false;
  s.run(1.0f, 3.0f);
  s.run(0.0f, 0.4f);
  CHECK(s.st.brake);
}

TEST(drive_bad_target_is_stop) {
  Sim s;
  s.p.maxPps = 300;
  s.run(1.0f, 1.0f);
  s.run(std::nanf(""), 2.0f);
  CHECK(std::isfinite(s.st.out) && s.st.out == 0);
}

// Random targets every few steps: the output never jumps more than the ramp
// allows and never flips direction while the wheels still turn.
TEST(drive_fuzz) {
  Rng rng(9);
  Sim s;
  s.p.maxPps = 300;
  for (int i = 0; i < 20000; i++) {
    float target = ((int)rng.below(201) - 100) / 100.0f;
    int steps = 1 + rng.below(40);
    for (int k = 0; k < steps; k++) {
      float before = s.st.out;
      s.run(target, 0.01f);
      CHECK(std::fabs(s.st.out - before) <= s.p.decel * 0.01f + 1e-6f);
      CHECK(std::fabs(s.st.out) <= 1.0f + 1e-6f);
    }
  }
  CHECK(s.flippedWhileTurning == 0);
  CHECK(s.flips > 100);
}
