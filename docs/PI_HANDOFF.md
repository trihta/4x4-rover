# Rover 4×4: Raspberry Pi side, start here (2026-12-06)

Upload this zip at the start of a new session and say:
**"Build the Raspberry Pi software for the rover, from PI_HANDOFF.md."**

This pack is for the Pi software only. The ESP32 firmware, the boards and the
wiring are handled in the other session; this pack contains everything the Pi
side needs from them.

## What's in the pack

| File | What |
|---|---|
| `PI_HANDOFF.md` | this file |
| `docs/PROTOCOL.md` | **the contract**: the UDP protocol between the ESP32 and the Pi, complete, plus a ROS 2 integration guide (section 10) |
| `tools/rover_proto.py` | packet layouts, encode/decode (standard library only) |
| `tools/rover_link.py` | reference client: class `RoverLink` + command-line tool (monitor, json, why, drive, teleop, gamepad, aux, action, agent ...) |
| `tools/rover_sim.py` | **simulated ESP32**: run it and develop the whole Pi stack without the rover |
| `tools/rover-agent.service` | systemd unit for the shutdown agent |
| `tools/gen_protocol_tables.py` | regenerates the field tables in PROTOCOL.md from rover_proto.py |
| `test/proto/cross_test.py` | checks rover_proto.py against the firmware's C structs byte for byte (needs `src/` and g++) |
| `test/proto/link_test.py` | runs the client against the simulator over real UDP (about 30 checks) |
| `src/protocol.h`, `src/pkcheck.*` | the firmware's side of the protocol, for reference and for the cross test |

Quick check that everything works on a PC or the Pi:

```
python3 tools/rover_sim.py --port 9000 &          # simulated rover
ROVER_IP=127.0.0.1 python3 tools/rover_link.py why
ROVER_IP=127.0.0.1 python3 tools/rover_link.py drive 0.3 0.3 -s 3
python3 test/proto/link_test.py
```

## The owner and how to work with him

- Hobby project, owner in Slovenia (EU), cost-sensitive. Mostly works from a
  phone; sends screenshots and photos. Plain, short English works best.
- His standing rule for the whole rover: **"electrically it should be bullet
  proof"**. For the software that means: safe defaults, nothing moves unless
  explicitly enabled, every failure ends in a stop.
- He likes pictures for anything physical (where to measure, how to mount) and
  editable spreadsheets for measurements he fills in.
- When there are files to install, give him everything ready (scripts, unit files,
  one command per step), not instructions to write them himself.

## The rover in short

- 4×4 skid-steer, 4 hub motors (Robbo Hammer, 36 V, run on a 48 V 13S pack with the
  voltage capped in firmware), 4 ZS-X11H motor controllers.
- **ESP32-S3** (Waveshare ESP32-S3-ETH on the RCB-1 carrier) does all motor control
  and every safety function: E-stop, RC dead-man (FlySky i-BUS transmitter), tilt,
  battery, temperatures, geofence, link timeout, arming, ramps. It reads the IMU
  (GY-521 / MPU-6050), compass (QMC5883L), GNSS (Matek M8Q-5883), battery current
  (INA228), temperatures, and the wheel pulses, and computes odometry.
- **Onboard computer:** the owner plans to use his **old Intel NUC (3rd/4th
  generation Core i3/i5)** instead of a Raspberry Pi 5. Everything here applies
  to it unchanged (x86 Ubuntu 24.04 + ROS 2 Jazzy). Ask for the model number:
  RAM (8 GB wanted), SSD, and its input voltage (the PDB "PI" output is 12 V,
  5 A fuse). This file says "Pi" for whichever computer it is. It does
  navigation and mapping. It talks
  to the ESP32 over **wired Ethernet, UDP port 9000**, protocol version 4.
  ESP32 = 192.168.50.10 (static, default); give the Pi e.g. 192.168.50.2/24.
- **LiDAR:** LDRobot **STL-27L, D800 kit** (ordered 2026-12-06 from OpenELAB).
  2D, 25 m, 10 Hz, 60 klux. Connected to the **Pi's USB** through the kit's USB
  adapter (CP2102, `/dev/ttyUSB0`, 921600 baud), powered from USB. ROS driver:
  LDRobot `ldlidar_stl_ros2`. Not waterproof: it will get a small roof.
- **Pi power and shutdown:** the Pi is powered from a switched output of the
  power board (PDB-1 "PI" output, 12 V, 5 A fuse). **Confirm with the owner how
  12 V becomes 5 V for the Pi** (a 5 V 5 A converter is needed for a Pi 5). The
  ESP32 cuts the Pi's power at shutdown only after the Pi acknowledged (PROTOCOL.md
  8.5); `rover_link.py agent` + `rover-agent.service` do that.
- **Firmware version** with protocol v4: **2.12.0** (2026-12-06). Built and tested
  on the PC (unit tests, protocol cross test, client against the simulator), **not
  yet run on the rover**. The owner's ESP32 still runs 2.10.5 (protocol v3) until he
  installs 2.12.0. Versions 2 and 3 of the protocol are gone; ignore any older
  `rover_link.py`.

## What to build (suggested order)

1. **Pi setup:** OS (Ubuntu 24.04 + ROS 2 Jazzy on a Pi 5 is the simplest), static
   Ethernet address, time sync, SSH. Script it.
2. **`rover_bridge` ROS 2 package** (Python, rclpy), reusing `rover_link.py` /
   `rover_proto.py` unchanged. Everything in PROTOCOL.md section 10: CMD at 50 Hz
   from a timer, PING at 1 Hz, `/cmd_vel` → side speeds with an effective track
   width parameter, `/odom` (+ optional TF), `/imu/data_raw`, `/imu/data`,
   `/gps/fix`, `/battery`, `/joint_states`, `/diagnostics`, a status topic with the
   inhibit/limit names, events to the ROS log, services: enable, brake, aux, actions.
   Parameters: ESP32 address and port, UDP secret, track width, frame names,
   covariances, cmd_vel timeout, auto re-arm policy (default off).
   Develop and test against `rover_sim.py`; add launch tests with the simulator.
3. **Robot description:** a small URDF (or static transforms) for `base_link`,
   `imu_link`, `gps_link`, `laser`. Positions to be measured by the owner: give him
   a drawing and a spreadsheet to fill in.
4. **LiDAR** driver launch, udev rule for a stable device name.
5. **robot_localization** (local EKF, navsat_transform, global EKF), then
   **slam_toolbox** (mapping), then **Nav2**.
6. **Shutdown agent** installed as a service (or built into the bridge: when
   `flags.shutdown`, ack and power off).
7. Teleop for testing (keyboard or the owner's PlayStation pad via
   `rover_link.py gamepad` or `teleop_twist_joy`).

## Later: a robot to talk to, and auto charging

The owner's final goal is a rover you can talk to. Plan: a "talking brain" node
using Claude through the API with tools (go to a named place, look = camera photo,
status, stop, come back, light, beep, remember a place) that only give goals to
Nav2 and use the bridge's services; never motor commands. Needs a camera, a
microphone and speaker (local speech-to-text and text-to-speech), internet.
Also planned: auto charging with a dock (Nav2 `opennav_docking`). Leave room for
both: named places, a goal interface, a status summary the brain can read.

## Values that are not known yet

| Value | Where it lives | How it gets known |
|---|---|---|
| Pulses per wheel turn (`ppr`, default 90) | ESP32 setting, in CONFIG | owner marks a tyre, turns 10 times, counts |
| Top speed (`max_pps`, default 600) | ESP32 setting | wheels off the ground, full output, read wheel_speed |
| Wheel diameter (default 0.22 m) | ESP32 setting | measure |
| Effective track width | Pi parameter | calibrate with the gyro (PROTOCOL.md 10.3) |
| Speed control on/off, Kp, Ki | ESP32 settings | tuned at the first motor tests; for navigation it should be on |
| IMU, GNSS antenna, LiDAR positions | Pi URDF | owner measures |
| IMU orientation settings | ESP32 settings "IMU lies chip side down" (on, for the Rev 3 carrier) and "IMU mounting" | depends on how the carrier sits in the box |
| Compass calibration | ESP32, web page | owner turns the rover a full circle |

The Pi side should read these from CONFIG at run time (never hard-code them) and
re-read when `cfg_hash` changes.

## Rules for this session

- **Don't change the protocol from the Pi side.** If something is missing in
  TELEM or CONFIG, write down exactly what and why, and ask the owner to bring it
  to the firmware session. Fields are only ever appended (PROTOCOL.md 3.5), so
  the Pi code must accept longer packets (`rover_proto.unseal` does).
- Only the bridge sends CMD. Never two processes.
- First motor tests with the wheels off the ground and the RC transmitter's arm
  switch (the dead-man) in the owner's hand.
- Don't re-arm automatically after a safety stop (PROTOCOL.md 10.6).
- The simulator approximates the firmware (flat ground, no slip, small noise). It
  is for getting the software right, not for tuning.
