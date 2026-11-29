#pragma once
// Drive logic shared by the control task and the PC unit tests: stick mixing
// and the per-side speed ramp with gentle reversing and soft braking.
// Pure C++, no Arduino, no globals.
#include <stdint.h>

// Throttle and steering (-1..1) to left/right (-1..1), scaled down together
// so neither side exceeds 1.
void driveMix(float throttle, float steer, float &L, float &R);
// Moves cur towards tgt by at most step.
float driveApproach(float cur, float tgt, float step);

struct SideParams {
  float accel = 1.5f, decel = 3.0f;   // per second, in output units (0..1)
  float maxPps = 0;                   // wheel pulses/s at full speed (sets "stopped" and "slow")
  uint16_t revPauseMs = 400;          // standstill pause before the direction flips
  bool revWaitStop = true;            // with wheel pulses: flip only once the wheels have stopped
  bool softBrake = true;              // with wheel pulses: brake on release only once slow
  uint32_t revMaxWaitMs = 3000;       // longest wait for the wheels to stop
};

struct SideState {
  float out = 0;            // ramped output, signed
  bool fwd = true;          // direction pin
  bool brake = true;        // controller brake
  uint32_t zeroSince = 0;   // ms when out reached 0 (0 = not at 0)
};

// One control step for one side (two wheels).
//  - speed changes are ramped (accel when speeding up, decel when slowing)
//  - reversing: ramp to 0, wait the pause and, with wheel pulses, until the
//    wheels have stopped (at most revMaxWaitMs); only then flip direction
//  - brake: requested = at once (once out is 0); on a plain stop only when
//    slow (with pulses) or after the pause (without)
//  - cut: output 0 and brake at once (E-stop, update, tilt)
// spd = the faster wheel of this side in pulses/s; pulsesSeen = pulses wired.
void sideStep(SideState &st, float target, bool brakeReq, bool cut, float dt, uint32_t nowMs, const SideParams &p,
              float spd, bool pulsesSeen);
