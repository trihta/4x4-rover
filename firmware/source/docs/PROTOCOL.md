# Rover ESP32 ⇄ Raspberry Pi: UDP protocol, version 4

Firmware 2.12.0 and later. This document is the contract between the rover's
ESP32 controller and any software on the Raspberry Pi (or a laptop). It is
complete: a Pi-side implementation needs nothing else.

Machine-checked companions:

- `src/protocol.h`: the firmware's definition (C structs).
- `tools/rover_proto.py`: the same layouts in Python, with encode and decode.
- `tools/rover_link.py`: the reference client (class `RoverLink`) and a command-line tool.
- `tools/rover_sim.py`: a simulated ESP32 that speaks this protocol, to develop against without the rover.
- `test/proto/cross_test.py`: checks byte for byte that the firmware and the Python files agree.
- `test/proto/link_test.py`: runs the client against the simulator over real UDP.

The field tables below are generated from `rover_proto.py` by `tools/gen_protocol_tables.py`.

---

## 1. The system in one page

```
 Raspberry Pi (ROS 2)                        ESP32-S3 controller (RCB-1 carrier)
 ───────────────────────                     ─────────────────────────────────────
 navigation, mapping, LiDAR      UDP 9000    drives the 4 motor controllers (ZS-X11H),
 bridge node  ──── CMD 50 Hz ─────────────►  owns every safety decision:
              ──── PING 1 Hz ─────────────►  E-stop, RC dead-man, tilt, battery, temperature,
              ──── ACTION ────────────────►  geofence, link timeout, arming
              ◄─── TELEM 50 Hz ───────────   reads IMU, compass, GNSS, battery, wheel pulses
              ◄─── CONFIG on change, 5 s ──  computes odometry
              ◄─── EVENT, ACK, NACK ───────
```

- The ESP32 is the only thing that moves the motors. The Pi asks: it sends wanted
  side speeds; the ESP32 applies its limits, ramps and safety rules and reports
  back what it did and why.
- The Pi never needs to know the motor controller pins, PWM, brake timing or
  direction logic. It needs: how to ask for motion, how to arm, and how to read
  the sensors and odometry. That is this document.
- Everything the Pi might want to tune (top speed, ramps, wheel size) is a
  setting on the ESP32 (web page, Settings tab), reported to the Pi in `CONFIG`.

### Rover facts that matter on the Pi side

| Item | Value |
|---|---|
| Drive | 4 wheels, skid steering: left pair and right pair each get one speed. Hub motors, ZS-X11H controllers. |
| Wheel speed sensing | One pulse line per wheel (the controller's speed output). Pulses carry no direction: the firmware signs them with the commanded direction. |
| Pulses per wheel turn (`ppr`) | Setting, default 90. **Not measured yet**: check `CONFIG.ppr` and `CONFIG.m_per_tick`. |
| Wheel diameter | Setting, default 0.220 m. **Check**: `CONFIG.wheel_diam`. |
| Top speed (`max_pps`) | Setting, default 600 pulses/s. **Not measured yet**. |
| Track width | Not known to the ESP32. Skid steering needs an *effective* track width, tuned on the Pi (section 10.3). |
| IMU | MPU-6050 (GY-521), read at 100 Hz, ±4 g, ±500 °/s, 44 Hz low-pass. The firmware turns its axes into rover axes (settings "IMU lies chip side down" and "IMU mounting"). |
| Compass | QMC5883L on the GNSS module, 20 Hz, calibrated on the web page, no tilt compensation. |
| GNSS | u-blox M8 class (Matek M8Q-5883), NMEA, usually 1 Hz (5-10 Hz if configured). No RTK. |
| LiDAR | LDRobot STL-27L (D800 kit), on the **Pi's** USB, not through the ESP32. See 10.8. |
| Battery | 13S Li-ion, 48 V nominal (54.6 V full), 17.5 Ah, with a current monitor (INA2xx) on the carrier. |
| Network | ESP32 W5500 Ethernet, static 192.168.50.10/24 by default; the Pi on the same switch. |

---

## 2. Network

| | Default | Where to change |
|---|---|---|
| ESP32 Ethernet address | 192.168.50.10/24, gateway 192.168.50.1 | web page, Network tab |
| ESP32 UDP port | 9000 | web page, Network tab ("Pi UDP port") |
| ESP32 name | `rover.local` (mDNS) | web page, Network tab |
| ESP32 Wi-Fi hotspot | `Rover-XXXX`, 192.168.4.1 | web page, Network tab |
| ESP32 web page and HTTP API | port 80 | web page, Network tab |
| Pi | suggest a static 192.168.50.2/24 on the rover's Ethernet | Pi |

- Use the wired Ethernet for the Pi. Wi-Fi works too (same protocol), but switch
  signing on (section 5) when commands travel over Wi-Fi.
- The client may use any local UDP port. The ESP32 answers to the address and
  port each packet came from.
- The largest packet is 434 bytes: no fragmentation anywhere.

---

## 3. Packet format

Every packet, both directions:

```
 0        24                      24+P     24+P+8   24+P+10
 ┌────────┬───────────────────────┬────────┬────────┐
 │ header │ payload (P bytes)     │ tag[8] │ crc16  │
 └────────┴───────────────────────┴────────┴────────┘
```

- **Byte order:** little-endian.
- **Floats:** IEEE-754, `f32` single, `f64` double (only latitude and longitude).
- **Units:** SI (m, m/s, rad, rad/s, m/s², V, A, W, Ah, Wh), temperatures in °C,
  magnetic field in µT. Angles are radians everywhere in this protocol.
- **Unknown:** a float field that is not available is **NaN**. Integer
  "unknown" values are given per field (0xFFFF, 0xFFFFFFFF).
- **Strings:** fixed size, zero-terminated (zero-padded), UTF-8 (in practice ASCII).
- **`reserved` fields:** send 0, ignore on receipt.

### 3.1 Header

<!-- TABLE:HEADER -->
| Offset | Field | Type | Unit | Meaning |
|---:|---|---|---|---|
| 0 | `magic` | u16 |  | 0x5652 (bytes 'R','V') |
| 2 | `version` | u8 |  | 4 |
| 3 | `type` | u8 |  | message type |
| 4 | `length` | u16 | bytes | whole packet, header to CRC |
| 6 | `seq` | u16 |  | sender's packet counter, +1 per packet (ESP32: per subscriber) |
| 8 | `session` | u32 |  | sender's random non-zero id: ESP32 boot id, or the client's per-process id |
| 12 | `peer` | u32 |  | the other side's session as last seen, 0 = not known yet |
| 16 | `time_us` | u64 | µs | sender's monotonic clock (ESP32: since boot) |
<!-- END TABLE -->

### 3.2 Message types

| Type | Name | Direction | Size | Sent |
|---|---|---|---:|---|
| 0x01 | CMD | client → ESP32 | 54 | 20-50 Hz by the one client in charge of driving |
| 0x02 | PING | client → ESP32 | 42 | about 1 Hz by every client |
| 0x03 | ACTION | client → ESP32 | 46 | when needed |
| 0x10 | TELEM | ESP32 → client | 434 | 50 Hz to every subscriber |
| 0x11 | CONFIG | ESP32 → client | 370 | on subscribe, on change, every 5 s, on request |
| 0x12 | EVENT | ESP32 → client | 158 | when an event is logged |
| 0x13 | ACK | ESP32 → client | 42 | answer to an ACTION |
| 0x14 | NACK | ESP32 → client | 42 | a packet from this address was refused (at most 2 a second) |

### 3.3 CRC

CRC-16/CCITT-FALSE over every byte before the CRC (header, payload and tag):
polynomial 0x1021, initial value 0xFFFF, no reflection, no final XOR. Check
value: the ASCII bytes `123456789` give 0x29B1. Stored little-endian.

```python
def crc16_ccitt(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc
```

### 3.4 Tag (signature)

`tag` = the first 8 bytes of HMAC-SHA256(key = UDP secret, message = every byte
before the tag). The UDP secret is 32 bytes, shown as 64 hex characters on the
web page (Access tab) or by `GET /api/udp-secret` (admin level). When signing is
off (the default), the tag is 8 zero bytes and nobody checks it. Section 5.

### 3.5 Receiving rules (both sides)

A receiver drops a packet unless: it has at least 34 bytes; `magic` = 0x5652;
`version` = 4; `length` = the UDP payload size; the CRC is right; `type` is one
it expects; the payload is at least the size listed for that type.

**Packets may grow.** A newer firmware or client may append fields at the end
of a payload, never change or move existing ones. A receiver accepts a packet
longer than it knows for its type, reads the fields it knows and ignores the
rest. The tag is always at `length - 10` and the CRC at `length - 2`. A change
that breaks this rule gets a new `version`.

---

## 4. Sessions, subscriptions and sequence numbers

- **Session id.** Every client picks a random non-zero 32-bit `session` when its
  process starts, and keeps it until it exits. The ESP32's `session` is its
  **boot id**: random, new at every ESP32 start.
- **Peer.** Each side puts the other side's session in `peer`. A client learns the
  ESP32's boot id from the `session` field of any packet the ESP32 sends. Until
  then it sends `peer` = 0. Telemetry carries the client's own session as `peer`.
- **ESP32 restart.** When the boot id in the ESP32's packets changes, the ESP32 has
  restarted: wheel ticks, odometry, integrals and counters all start again from 0,
  and the client must arm again. The client should forget the old configuration
  and wait for a new CONFIG (it comes immediately).
- **Subscribing.** Any packet the ESP32 accepts (CMD, PING or ACTION) subscribes
  its sender (IP address and port) for 3 s (`CONFIG.sub_timeout_ms`). Subscribers
  get TELEM at 50 Hz, CONFIG and EVENT. Up to 4 subscribers; a fifth replaces the
  one heard from longest ago. A client that wants telemetry sends a PING about
  once a second (CMD packets also count).
- **seq.** Each sender counts its packets: +1 per packet, wrapping 65535 → 0.
  The client uses one counter for all its packets. The ESP32 counts per
  subscriber (all message types together), so a gap in the `seq` of the packets
  a client receives means lost packets. TELEM also has `telem_index`, +1 per
  telemetry cycle and the same for every subscriber.

---

## 5. Signing ("Pi UDP commands need the UDP secret")

Off by default: on a private wired network the CRC is enough. Switch it on (web
page, Access tab) when commands travel over Wi-Fi or a shared network.

With signing **on**:

1. Every client packet must carry a valid tag (3.4). Wrong tag → NACK `signature`.
2. Per client session, `seq` must be newer than the last accepted one
   (`(seq - last) mod 65536` in 1..32767). Older or equal → NACK `replay`. A new
   session starts fresh. The ESP32 remembers 8 sessions; only correctly signed
   packets enter that table. A client must never reuse a session id with a lower
   `seq` (pick a new random session at every start).
3. CMD and ACTION must carry `peer` = the ESP32's current boot id → else NACK
   `peer`. A PING with an unknown or old peer is still accepted, so a new client
   can subscribe and learn the boot id, but its flags (shutdown ack) and clock are
   ignored.
4. The ESP32 signs everything it sends with the same secret. A client with the
   secret should check the tag of incoming packets when `CONFIG.signing` = 1
   (`TELEM.flags` bit `signing` says the same).

With signing **off** the tag is zero, nobody checks it, `peer` and `seq` are not
checked. Clients should still fill them correctly: then switching signing on
needs no code change.

---

## 6. Timing

| What | Value | Notes |
|---|---|---|
| TELEM rate | 50 Hz (`CONFIG.telem_hz`) | every 20 ms, to each subscriber |
| CMD rate, client | 20-50 Hz, **50 Hz recommended** | send continuously while in charge, also when standing still |
| Command timeout | 300 ms (`CONFIG.cmd_timeout_ms`) | no valid CMD for this long: link lost, brakes, disarmed |
| PING rate | about 1 Hz | every client, always; keeps the subscription |
| Subscription | 3 s (`CONFIG.sub_timeout_ms`) after the last accepted packet | |
| CONFIG | on subscribe, on change (checked every 1 s), every 5 s, on PING `WANT_CONFIG` | |
| Motor power-up | about 2 s after arming | precharge 1.5 s, contactor, controllers boot 0.5 s; `TELEM.inhibit` bit `motor power coming on` meanwhile |
| Contactor off | `CONFIG.motors_off_s` after disarming (default 300 s) | re-arming within that time skips the 2 s |
| ESP32 control loop | 100 Hz | ramps, safety, odometry |
| IMU readings | 100 Hz | TELEM gives the mean over each 20 ms |

---

## 7. Client → ESP32

### 7.1 CMD (0x01): drive command

<!-- TABLE:CMD -->
| Offset | Field | Type | Unit | Meaning |
|---:|---|---|---|---|
| 24 | `flags` | u8 |  | bit 0 ENABLE, bit 1 BRAKE, bit 2 SHUTDOWN_ACK |
| 25 | `drive_mode` | u8 |  | 0 normalized (-1..1), 1 velocity (m/s per side) |
| 26 | `reserved` | u16 |  | 0 |
| 28 | `aux_mask` | u16 |  | aux channels (bit 0-5) to set |
| 30 | `aux_value` | u16 |  | their new state |
| 32 | `exp_mask` | u16 |  | expansion J18 pins (bit 0-15) to set |
| 34 | `exp_value` | u16 |  | their new state |
| 36 | `left` | f32 | 1 or m/s | left side, forward positive |
| 40 | `right` | f32 | 1 or m/s | right side, forward positive |
| 44 | `tag` | u8[8] | | signature |
| 52 | `crc` | u16 | | CRC-16 |

Payload 20 bytes, whole packet **54 bytes**.
<!-- END TABLE -->

**Flags**

| Bit | Name | Meaning |
|---|---|---|
| 0 (0x01) | ENABLE | Arm request. The rover arms when this goes **0 → 1** (section 8). 0 disarms. |
| 1 (0x02) | BRAKE | Stop and hold: both sides ramp to 0 (at the decel rate), then the brakes come on and stay on. `left`/`right` are ignored. Stays armed. |
| 2 (0x04) | SHUTDOWN_ACK | The Pi is ready to lose power (answer to the `shutdown` flag, section 8.5). |

**Drive modes**

- `drive_mode` 1, **velocity** (recommended): `left` and `right` are side speeds in
  m/s, forward positive. The ESP32 divides by `CONFIG.max_speed`
  (= `max_pps` × `m_per_tick`) to get normalized values.
- `drive_mode` 0, **normalized**: `left` and `right` in -1..1 of full output.

**What the ESP32 does with them, in order** (all in normalized units):

1. If either side is above 1 (in size), both are scaled down by the same factor, so
   the ratio between them (the curve) stays. `TELEM.limits` bit `speed clipped`.
2. BRAKE flag: both 0, brakes requested.
3. Outside the geofence with "slow down": both scaled so neither exceeds
   `CONFIG.fence_slow` (bit `geofence slow`).
4. Front bumper pressed: forward motion of each side set to 0. Rear bumper: reverse.
5. Sides turning in opposite directions (turning in place): both scaled so
   neither exceeds `CONFIG.turn_cap` (bit `turn-in-place cap`).
6. Motor power not ready yet: both 0 (inhibit bit `motor power coming on`).
7. A side whose wheel stalled is held at 0 until its command goes back to 0.
8. **Ramp** per side: towards the target at `CONFIG.accel_norm` per second when
   speeding up and `decel_norm` when slowing down.
9. **Changing direction** of a side: it ramps to 0, waits `rev_pause_ms`
   (default 400 ms) and, when `rev_wait_stop` is set and wheel pulses are wired,
   until its wheels have stopped (at most 3 s); then it starts the other way.
   Meanwhile `limits` bit `left reversing` / `right reversing`.
10. **Brakes**: a side at 0 brakes when asked (BRAKE flag, or when its command is 0
    and the wheels are slow, with `soft_brake`). Releasing the brake is instant;
    applying it fades in over `brake_ramp_s`.
11. **Output** per wheel: with `CONFIG.drive_flags` bit `speed_ctl` (per-wheel speed
    control), the target is |output| × trim × `max_pps` pulses/s, held by a PI
    loop (`kp`, `ki`). Without it (open loop), the PWM duty is |output| × trim ×
    max duty. The max duty is `max_duty`, capped to `motor_volts` / battery volts,
    halved when a controller is hot and reduced by the battery current limit.

So in **open loop** (speed control off, the default until the motors are tuned),
"1.0" means full duty, and the real speed depends on load, slope and battery
voltage; `max_pps` is then only the scale for velocity mode. Measure it (wheels
off the ground, full output, read `TELEM.wheel_speed`) and set it, or switch speed
control on. For navigation, speed control should be on.

**Aux outputs and expansion pins.** Every accepted CMD also applies
`aux_mask`/`aux_value` and `exp_mask`/`exp_value`, whatever the mode and
whether armed or not. Only channels allowed for the Pi are changed
(`CONFIG.aux_pi_mask`; set on the web page, Power tab, "Pi may switch"; the
motor contactor and the Pi's own power can never be switched by the Pi). Only J18
pins set as outputs (`CONFIG.exp_dir` bit = 0) are changed. A mask bit of 0
leaves that output as it is. To leave everything alone, send masks of 0.

| Aux bit | Default name | Note |
|---|---|---|
| 0 | Motor contactor | ESP32 only |
| 1 | Raspberry Pi | ESP32 only |
| 2 | LiDAR | 12 V, 2 A fuse, on the PDB. Free (the STL-27L runs from the Pi's USB) |
| 3 | Light bar | 12 V, 5 A |
| 4 | Aux 1 | 12 V, 5 A |
| 5 | Aux 2 | 12 V, 5 A |

Names come from `CONFIG.aux_name`.

**One driver at a time.** The ESP32 obeys the newest valid CMD from any client.
Only one client (the ROS bridge) should send CMD. Monitors send PING only.

Bad values: `drive_mode` other than 0 or 1, or NaN or infinite `left`/`right` →
NACK `value`, the packet is ignored.

### 7.2 PING (0x02): subscribe, keep alive, clock

<!-- TABLE:PING -->
| Offset | Field | Type | Unit | Meaning |
|---:|---|---|---|---|
| 24 | `flags` | u8 |  | bit 2 SHUTDOWN_ACK, bit 3 WANT_CONFIG |
| 25 | `reserved` | u8[3] |  | 0 |
| 28 | `unix_s` | u32 | s | client's UTC clock, 0 = unknown |
| 32 | `tag` | u8[8] | | signature |
| 40 | `crc` | u16 | | CRC-16 |

Payload 8 bytes, whole packet **42 bytes**.
<!-- END TABLE -->

- Bit 2 (0x04) SHUTDOWN_ACK: same as in CMD, for clients that don't drive.
- Bit 3 (0x08) WANT_CONFIG: send a CONFIG now.
- `unix_s`: if the ESP32 doesn't know the time yet (no internet, no GNSS, no
  browser), it takes it from here (logs and SD card folder names use it).
  Send 0 if the Pi's own clock isn't set. With signing on, the clock and the
  shutdown ack are only taken from a PING whose `peer` is the current boot id.

### 7.3 ACTION (0x03): one-shot actions

<!-- TABLE:ACTION -->
| Offset | Field | Type | Unit | Meaning |
|---:|---|---|---|---|
| 24 | `action` | u8 |  | 1 shutdown, 2 restart, 3 beep, 4 reset odometry, 5 set home, 6 clear home |
| 25 | `reserved` | u8[3] |  | 0 |
| 28 | `action_id` | u32 |  | chosen by the client, echoed in ACK |
| 32 | `arg` | f32 |  | 0 (unused so far) |
| 36 | `tag` | u8[8] | | signature |
| 44 | `crc` | u16 | | CRC-16 |

Payload 12 bytes, whole packet **46 bytes**.
<!-- END TABLE -->

| Action | Name | Effect | Results |
|---|---|---|---|
| 1 | shutdown | Orderly power-off of the whole rover, as the panel's OFF button: sets `TELEM.flags` shutdown, waits for the Pi's ack (section 8.5) | started; refused: not possible now (already shutting down) |
| 2 | restart | Restarts the ESP32 (new boot id) after sending the ACK | done; refused: armed (also while the web page's output test runs) |
| 3 | beep | Two short beeps on the panel buzzer (find the rover, confirm a step) | done |
| 4 | reset odometry | `odom_x`, `odom_y`, `odom_yaw` back to 0 here and now; `odom_resets` +1 | done |
| 5 | set home | GNSS home = current position (distance in `home_dist`) | done; refused: no GNSS fix |
| 6 | clear home | removes the home point | done |

Each ACTION is answered by an ACK with the same `action_id`. If no ACK arrives
within about 0.3 s, send the **same packet content again** (same `action_id`, new
`seq`): the ESP32 remembers the last action it did and answers a repeat with the
same result without doing it twice. Use a new `action_id` for every new action.

---

## 8. Arming, driving, stopping

### 8.1 Who may drive

The ESP32 takes the Pi's commands only when all of these hold. Each one that
doesn't is a bit in `TELEM.inhibit` (0 = nothing stops the Pi):

| Bit | Name | Condition / remedy |
|---:|---|---|
| 0 | not Pi mode | The mode is not Pi. Mode = panel switch (Standalone / RC / Pi) or, without a panel, the web page. |
| 1 | RC override | The RC transmitter's override switch (CH6) is on: RC drives. |
| 2 | RC arm switch off | RC transmitter on, but its arm switch (CH5) is off. The RC arm switch is the Pi's **dead-man switch**. |
| 3 | RC required but off | Setting "Require RC in Pi mode" (default on) and no RC signal. |
| 4 | no command (link) | No valid CMD for 300 ms. |
| 5 | enable off | Last CMD had ENABLE = 0. |
| 6 | enable must go 0 then 1 | ENABLE is 1 but the rover isn't armed: after a link loss, mode change, safety stop or disarm, ENABLE must be 0 in at least one CMD, then 1 again. |
| 7 | E-stop | Emergency stop button pressed (also cuts motor power in hardware). |
| 8 | tilt | Tilted past `CONFIG.tilt_limit` for 0.5 s; clears when back 5° inside. |
| 9 | battery cutoff | Cell voltage under the cutoff for 2 s; clears above the resume voltage. |
| 10 | too hot | A controller above `temp_cutoff`, or the battery above `bat_temp_max`. |
| 11 | shutdown | Shutdown running. |
| 12 | firmware update | Update being installed. |
| 13 | geofence stop | Left the geofence with action "stop", or no fix with "stop if the fix is lost". Re-arm (0 → 1) to drive back; outside the fence speed is capped to `fence_slow`. |
| 14 | motor power coming on | Armed, contactor not ready yet (about 2 s). Normal after arming. |
| 15 | output test | The web page's output test is running. |
| 16 | no battery | No battery voltage. Informative: arming works, motors can't turn. |

Bit 1 hands control to the RC transmitter for as long as its override switch is on; the Pi stays armed and drives again when the switch goes off. Bits 14 and 16 are information only. Every other bit disarms (or prevents arming).

### 8.2 Arming

The rover arms for the Pi when, in Pi mode with nothing in the way, a CMD's
ENABLE flag goes from 0 to 1. It stays armed while CMDs keep coming (each within
300 ms) with ENABLE = 1 and nothing in 8.1 happens.

It disarms when: ENABLE = 0, CMDs stop for 300 ms, the mode changes, or any safety
stop. After a disarm it needs a fresh 0 → 1. **ENABLE held at 1 never re-arms
by itself**: after a link loss (Pi busy, cable pulled) or a safety stop, the
rover stays disarmed until the Pi sends ENABLE = 0 and then 1. Whether that
happens automatically is a decision for the Pi software (see 10.6).

`TELEM.state` = 2 (PI) and `TELEM.src` = 2 and `flags` bits `armed` and
`pi_driving` tell that the Pi is driving.

### 8.3 Recommended client loop

```
start:  pick random session; peer = 0; seq = 0
        PING (WANT_CONFIG) every 0.2 s until TELEM and CONFIG arrive → boot id known
loop at 50 Hz:
        CMD(left, right, VELOCITY, ENABLE = want_armed, BRAKE = want_hold, aux, exp)
        every 1 s: PING (with unix_s)
        read everything waiting: TELEM, CONFIG, EVENT, ACK, NACK
        if TELEM.session (boot id) changed: ESP32 restarted → reset everything, re-arm needed
        if TELEM.inhibit has "enable must go 0 then 1" and re-arming is wanted: send ENABLE = 0 once, then 1
on exit: CMD with ENABLE = 0 a few times
```

### 8.4 Stopping

| How | What happens |
|---|---|
| CMD 0, 0 (ENABLE = 1) | Sides ramp to 0 at `decel`, brakes come on once slow (`soft_brake`). Stays armed. |
| CMD with BRAKE | Same ramp, then brakes held. Stays armed. Use this for "parked". |
| CMD with ENABLE = 0 | Disarmed: output 0 at once, brakes on (fading in over `brake_ramp_s`). |
| No CMD for 300 ms | Disarmed; both sides ramp to 0 at `decel`, then the brakes hold. State FAILSAFE (in Pi mode), fault `Pi lost`. |
| RC arm switch off, E-stop, tilt | Output cut at once, brakes. |

### 8.5 Shutdown handshake

When the rover shuts down (OFF button held 1 s, power button 3 s, web page, or
ACTION shutdown):

1. `TELEM.flags` bit `shutdown` (0x02) comes on, state SHUTDOWN, the rover brakes
   and disarms. `shutdown_left_s` counts down.
2. The Pi saves what it needs, then sends SHUTDOWN_ACK (CMD flag or PING flag; with
   signing on, from a client whose `peer` is the current boot id), a few times.
3. Then it powers itself off (`systemctl poweroff`).
4. The ESP32 waits `CONFIG.pi_wait_s` (default 15 s) after the first ack, then
   switches every output off (Pi power included) and the rover off. Without an ack
   it waits 30 s from the start.

`rover_link.py agent` does steps 2-3 (with `tools/rover-agent.service`).

---

## 9. ESP32 → client

### 9.1 TELEM (0x10): telemetry, 50 Hz

<!-- TABLE:TELEM -->
| Offset | Field | Type | Unit | Meaning |
|---:|---|---|---|---|
| 24 | `telem_index` | u32 |  | +1 per telemetry cycle since boot (same for all subscribers) |
| 28 | `uptime_ms` | u32 | ms | ESP32 uptime |
| 32 | `period_us` | u32 | µs | time since the previous cycle (the averaging interval) |
| 36 | `state` | u8 |  | STATES |
| 37 | `mode` | u8 |  | MODES |
| 38 | `src` | u8 |  | SOURCES: who drives |
| 39 | `flags` | u8 |  | TF_NAMES bits |
| 40 | `faults` | u32 |  | FAULTS bits |
| 44 | `inhibit` | u32 |  | INHIBIT_NAMES bits: why Pi commands don't move the rover (0 = nothing) |
| 48 | `limits` | u32 |  | LIMIT_NAMES bits: what changes the command now |
| 52 | `inputs` | u16 |  | INPUT_NAMES bits |
| 54 | `shutdown_left_s` | u16 | s | 0xFFFF = no shutdown running |
| 56 | `echo_time_us` | u64 | µs | header time_us of this client's last packet |
| 64 | `echo_rx_us` | u64 | µs | ESP32 time when that packet arrived |
| 72 | `last_cmd_seq` | u16 |  | seq of the last valid CMD (any client) |
| 74 | `cmd_mode` | u8 |  | its drive_mode |
| 75 | `cmd_flags` | u8 |  | its flags |
| 76 | `cmd_age_ms` | u32 | ms | age of the last valid CMD, 0xFFFFFFFF = none since boot |
| 80 | `side_target` | f32[2] |  | left, right: after conversion and limits, before the ramp, normalized |
| 88 | `side_out` | f32[2] |  | left, right: ramped output, normalized |
| 96 | `side_flags` | u8[2] |  | left, right: SIDE_FLAG_NAMES bits |
| 98 | `reserved1` | u16 |  |  |
| 100 | `ticks` | i32[4] |  | FL RL FR RR speed pulses since boot, signed by the commanded direction |
| 116 | `wheel_speed` | f32[4] | m/s | FL RL FR RR, filtered |
| 132 | `duty` | f32[4] |  | FL RL FR RR PWM duty 0..1 |
| 148 | `wheel_age_us` | u32 | µs | age of ticks and odometry at send time |
| 152 | `odom_x` | f32 | m | odometry x (odom frame) |
| 156 | `odom_y` | f32 | m | odometry y |
| 160 | `odom_yaw` | f32 | rad | odometry yaw, -pi..pi, from the gyro |
| 164 | `odom_v` | f32 | m/s | forward speed, mean of the four wheels |
| 168 | `odom_w` | f32 | rad/s | turn rate, gyro Z, counter-clockwise positive |
| 172 | `odom_dist` | f32 | m | distance driven since boot |
| 176 | `odom_resets` | u16 |  | +1 per reset-odometry action |
| 178 | `imu_flags` | u8 |  | IMU_FLAG_NAMES bits |
| 179 | `mag_flags` | u8 |  | MAG_FLAG_NAMES bits |
| 180 | `accel` | f32[3] | m/s² | X Y Z, rover frame, mean over the cycle, gravity included |
| 192 | `gyro` | f32[3] | rad/s | X Y Z, rover frame, mean over the cycle, bias removed |
| 204 | `roll` | f32 | rad | ESP32 filter, left side up positive |
| 208 | `pitch` | f32 | rad | ESP32 filter, nose down positive |
| 212 | `yaw_gyro` | f32 | rad | integrated gyro Z since boot, continuous |
| 216 | `gyro_bias` | f32[3] | rad/s | bias being removed |
| 228 | `imu_temp` | f32 | °C | IMU chip temperature |
| 232 | `imu_samples` | u32 |  | IMU readings since boot |
| 236 | `imu_age_us` | u32 | µs | age of the newest IMU reading at send time |
| 240 | `heading` | f32 | rad | compass, from true north, clockwise |
| 244 | `mag_yaw_enu` | f32 | rad | compass as ENU yaw = pi/2 - heading |
| 248 | `mag_h` | f32 | µT | horizontal field after calibration |
| 252 | `mag_raw` | f32[3] | µT | chip axes, uncorrected |
| 264 | `mag_age_us` | u32 | µs | age of the compass reading at send time |
| 268 | `reserved2` | u32 |  |  |
| 272 | `lat` | f64 | ° | latitude WGS84, NaN = never had a fix |
| 280 | `lon` | f64 | ° | longitude WGS84 |
| 288 | `alt_msl` | f32 | m | altitude above mean sea level |
| 292 | `geoid_sep` | f32 | m | ellipsoid height = alt_msl + geoid_sep |
| 296 | `gnss_speed` | f32 | m/s | speed over ground |
| 300 | `gnss_course` | f32 | rad | course over ground, true north, clockwise |
| 304 | `hdop` | f32 |  | horizontal dilution of precision |
| 308 | `fix_age_ms` | u32 | ms | age of lat/lon, 0xFFFFFFFF = never |
| 312 | `fix_count` | u16 |  | +1 per new position |
| 314 | `fix` | u8 |  | 0 none, 1 GPS, 2 DGPS/SBAS, 4 RTK fixed, 5 RTK float, 6 estimated |
| 315 | `sats` | u8 |  | satellites used |
| 316 | `gnss_flags` | u8 |  | GNSS_FLAG_NAMES bits |
| 317 | `reserved3` | u8[3] |  |  |
| 320 | `home_dist` | f32 | m | distance to home, NaN = no home |
| 324 | `vbat` | f32 | V | battery voltage |
| 328 | `current` | f32 | A | battery current, discharge positive |
| 332 | `power` | f32 | W | battery power |
| 336 | `soc` | f32 |  | state of charge 0..1 |
| 340 | `used_ah` | f32 | Ah | used since power-up |
| 344 | `used_wh` | f32 | Wh | used since power-up |
| 348 | `temps` | f32[4] | °C | left controller, right controller, battery, ambient |
| 364 | `cpu_temp` | f32 | °C | ESP32 chip |
| 368 | `aux_state` | u16 |  | applied aux outputs, bit 8 = precharge relay |
| 370 | `aux_wanted` | u16 |  | requested aux outputs |
| 372 | `exp_in` | u16 |  | J18 pin levels |
| 374 | `exp_out` | u16 |  | J18 outputs driven |
| 376 | `an` | f32[4] | V | J19 AN0-AN3 |
| 392 | `free_heap` | u32 | bytes | free internal RAM |
| 396 | `min_heap` | u32 | bytes | lowest free internal RAM since boot |
| 400 | `loop_late` | u32 |  | control cycles started late since boot |
| 404 | `loop_max_us` | u32 | µs | worst control period, last 10 s |
| 408 | `rx_ok` | u32 |  | client packets accepted since boot |
| 412 | `rx_bad` | u32 |  | client packets rejected since boot |
| 416 | `last_reject` | u8 |  | reason of the last rejected packet |
| 417 | `subscribers` | u8 |  | clients receiving telemetry |
| 418 | `reserved4` | u16 |  |  |
| 420 | `event_seq` | u32 |  | number of the newest event |
| 424 | `tag` | u8[8] | | signature |
| 432 | `crc` | u16 | | CRC-16 |

Payload 400 bytes, whole packet **434 bytes**.
<!-- END TABLE -->

#### Status codes

`state`:

| Value | Name | Meaning |
|---:|---|---|
| 0 | DISARMED | nobody drives |
| 1 | RC | RC transmitter drives |
| 2 | PI | the Pi drives |
| 3 | WEB | web page joystick drives |
| 4 | FAILSAFE | the selected driver's link is lost (or too hot): brakes |
| 5 | LOWBAT | battery cutoff: brakes |
| 6 | ESTOP | emergency stop |
| 7 | TILT | tilt stop |
| 8 | SHUTDOWN | shutting down |
| 9 | PAD | the ESP32's own Bluetooth gamepad drives |
| 10 | TEST | web page output test |

`mode`: 0 Standalone (web joystick or gamepad), 1 RC, 2 Pi.
`src` (who drives now): 0 none, 1 RC, 2 Pi, 3 web, 4 gamepad.

`flags`:

| Bit | Name | Meaning |
|---|---|---|
| 0x01 | armed | some driver is in control |
| 0x02 | shutdown | shutdown running: save, ack, power off (8.5) |
| 0x04 | pi_driving | the Pi is the driver |
| 0x08 | clock_set | the ESP32 knows the real time |
| 0x10 | update | firmware update running |
| 0x20 | signing | packets must be signed (section 5) |
| 0x40 | motor_power | contactor closed and controllers booted |
| 0x80 | precharge | precharge relay on (motor power coming) |

`faults` (bit: name): 0 RC lost, 1 Pi lost (no CMD for 300 ms, set in any mode),
2 web joystick lost, 3 battery low, 4 battery cutoff, 5 re-arm needed, 6 no battery,
7 Ethernet down, 8 E-stop, 9 tilt, 10-13 stall FL / RL / FR / RR, 14-15 slip left /
right, 16 temperature warning, 17 temperature limit (half power), 18 temperature
cutoff, 19 bumper, 20 IMU missing, 21 current monitor missing, 22 panel missing,
23 ADS1115 (temperatures) missing, 24 battery cold (< 0 °C), 25 shutting down,
26 current limit active, 27 J10 setting mismatch, 28 outside geofence, 29 no GNSS
fix, 30 log card problem, 31 gamepad lost.

`inhibit`: section 8.1.

`limits`:

| Bit | Name | Meaning |
|---:|---|---|
| 0 | speed clipped | asked for more than top speed |
| 1 | turn-in-place cap | sides in opposite directions capped to `turn_cap` |
| 2 | geofence slow | outside the fence, capped to `fence_slow` |
| 3 | front bumper | forward blocked |
| 4 | rear bumper | reverse blocked |
| 5 | battery current limit | power reduced to keep the pack under `max_amps` |
| 6 | controller hot | half power |
| 8, 9 | left / right stall | a wheel got PWM but no pulses for `stall_s`: side held at 0 until its command is 0 |
| 10, 11 | left / right slip | the two wheels of a side turn at very different speeds |
| 12, 13 | left / right reversing | side waiting to change direction |

`inputs`: 0 E-stop pressed, 1 front bumper, 2 rear bumper, 3 panel button, 4 OFF
button, 5 RC signal present, 6 RC arm switch on, 7 RC override switch on, 8 RC light
switch on, 9 gamepad connected, 10 gamepad dead-man (LB) held, 11 panel present
(mode comes from its switch).

`side_flags[s]`: 0x01 brake on, 0x02 direction forward (as the direction pin is
now), 0x04 stalled, 0x08 slipping, 0x10 waiting to reverse.

`imu_flags`: 0x01 IMU present and reading, 0x02 standstill (gyro bias being
tracked), 0x04 tilt stop latched.
`mag_flags`: 0x01 compass present, 0x02 calibrated, 0x04 disturbed (field differs
more than 25 % from the calibrated one: heading unreliable), 0x08 calibration
running.
`gnss_flags`: 0x01 GNSS enabled (setting J10 = GNSS), 0x02 data arriving, 0x04 fix
fresh (< 3 s), 0x08 geofence set, 0x10 outside the fence, 0x20 home set.

#### Meaning of the measurement fields

**Timestamps.** `header.time_us` is the ESP32 clock when the packet was built.
Each sensor group has its age at that moment: `wheel_age_us` (ticks, wheel
speeds, odometry; at most 10 ms), `imu_age_us`, `mag_age_us`, `fix_age_ms`. The
sample time on the ESP32 clock is `time_us - age`. Section 9.6 turns that into Pi
time. 0xFFFFFFFF = no sample yet.

**Wheels** (order FL, RL, FR, RR; F front, R rear, L left, R right).
- `ticks`: pulses counted since boot, signed with the direction the side was
  commanded to turn (the pulse line has no direction). A wheel pushed or rolling
  backwards against the command counts the wrong way; with the brakes holding at
  standstill this is rare. Distance = ticks × `CONFIG.m_per_tick`. int32: wraps
  after about 2³¹ pulses (thousands of km).
- `wheel_speed`: pulses per second, filtered (first order, time constant about
  45 ms), × `m_per_tick`, signed.
- `duty`: PWM duty applied, 0..1.

**Odometry** (computed by the ESP32 at 100 Hz):
- distance step = mean of (mean of the left wheels, mean of the right wheels);
- heading = integrated gyro Z (`yaw_gyro`) minus its value at the last reset;
- position: `x += d·cos(yaw)`, `y += d·sin(yaw)` with the yaw at the middle of the step.
The `odom` frame starts at the ESP32's start (or the last reset action) with
x forward, y left, z up (REP-105). Skid steering slips sideways in turns, so the
heading comes from the gyro, not the wheels. Without an IMU the heading stays
where it was and `odom_w` = 0. `odom_v` = mean of the four `wheel_speed`;
`odom_w` = gyro Z now. `odom_dist` adds up |distance|.

**IMU** (rover frame: X forward, Y left, Z up; REP-103):
- `accel`: m/s², including gravity: level and still = (0, 0, +9.81).
- `gyro`: rad/s, counter-clockwise positive about each axis. Bias removed.
- `accel` and `gyro` are the **mean** over the time since the previous telemetry
  (about 2 readings), computed from running integrals, so nothing is missed or
  aliased. If no new reading came in that cycle, the newest reading.
- NaN when the IMU is missing (`imu_flags` bit 0 clear).
- `roll`, `pitch`: the ESP32's complementary filter (0.98 gyro, 0.02 accelerometer,
  100 Hz). REP-103 Euler angles: roll positive = left side up; pitch positive =
  nose **down**. The same values drive the tilt stop.
- `yaw_gyro`: integral of gyro Z since boot, continuous (not wrapped), relative
  (no north). It drifts (the gyro bias changes with temperature); measure the
  drift on the rover before relying on it for long straight runs.
- `gyro_bias`: what is being subtracted. At power-up the gyro is averaged for 1 s
  (**keep the rover still for the first second**). After that, whenever the
  wheels have been still (no pulses, no PWM) for 2 s and the gyro is quiet, the
  bias follows slowly (time constant 20 s); `imu_flags` bit `stationary` is set
  meanwhile.
- `imu_temp`: chip temperature (bias changes with it).

**Compass**:
- `heading`: rad from **true** north (the declination setting is added),
  **clockwise** (compass convention), 0..2π. NaN without a compass.
- `mag_yaw_enu`: the same as an ENU yaw (counter-clockwise from east):
  `π/2 - heading`, wrapped to -π..π. This is what ROS wants.
- No tilt compensation: on a slope the heading is off by roughly the tilt.
  Trust it when `mag_flags` = calibrated and not disturbed, and the rover is
  roughly level. Motors and steel nearby disturb it.

**GNSS**:
- `lat`, `lon`: the last fix (kept when the fix is lost). NaN until the first fix.
  `fix_age_ms` tells how old. `fix` is 0 when the newest fix is older than 3 s.
- `fix_count`: +1 for every new position from the receiver. Publish a new
  NavSatFix when it changes, not at 50 Hz.
- `alt_msl` + `geoid_sep` = height above the WGS84 ellipsoid (what NavSatFix wants).
  `geoid_sep` is NaN if the receiver doesn't send it.
- `hdop`: 99 when unknown. There is no accuracy estimate in metres;
  for a u-blox M8 without SBAS, σ ≈ 2.5 m × hdop is a fair guess.
- `gnss_speed`, `gnss_course`: from the receiver; the course is meaningless when
  slow.

**Battery**: `vbat` V; `current` A (positive = discharging, NaN without the
current monitor); `soc` 0..1 (NaN until known: estimated from the cell voltage at
rest, then counted); `used_ah`, `used_wh` since power-up.
`temps`: left controller, right controller, battery, ambient; NaN = no sensor.

**Outputs and inputs**: `aux_state` bits 0-5 as the aux table in 7.1, bit 8 the
precharge relay; `aux_wanted` what is asked; `exp_in`/`exp_out` the J18 pins;
`an` J19 analog inputs in volts (NaN if that ADC isn't fitted).

**System and link**: `free_heap`, `min_heap` internal RAM in bytes;
`loop_late`, `loop_max_us` control loop health (nominal 10000 µs);
`rx_ok`, `rx_bad`, `last_reject` (reason code, see 9.5); `subscribers`;
`event_seq` (newest event number).

### 9.2 CONFIG (0x11): configuration

<!-- TABLE:CONFIG -->
| Offset | Field | Type | Unit | Meaning |
|---:|---|---|---|---|
| 24 | `cfg_hash` | u32 |  | CRC-32 of the rest of the payload; changes when anything changes |
| 28 | `proto_version` | u8 |  | 4 |
| 29 | `telem_hz` | u8 | Hz | telemetry rate (50) |
| 30 | `signing` | u8 |  | 1 = commands must be signed |
| 31 | `panel_ok` | u8 |  | 1 = mode from the panel switch, 0 = from the web setting |
| 32 | `cmd_timeout_ms` | u16 | ms | no valid CMD for this long = link lost (300) |
| 34 | `sub_timeout_ms` | u16 | ms | subscription lasts this long after the last packet (3000) |
| 36 | `fw_version` | char[24] |  | firmware version and build variant |
| 60 | `hostname` | char[24] |  | device name (name.local) |
| 84 | `build` | char[24] |  | compile date and time |
| 108 | `wheel_diam` | f32 | m | wheel diameter |
| 112 | `ppr` | f32 |  | speed pulses per wheel revolution |
| 116 | `m_per_tick` | f32 | m | distance per pulse = pi * wheel_diam / ppr |
| 120 | `max_pps` | f32 | 1/s | pulses per second at normalized 1.0 |
| 124 | `max_speed` | f32 | m/s | speed at normalized 1.0 = max_pps * m_per_tick |
| 128 | `accel_norm` | f32 | 1/s | ramp up, normalized units per second |
| 132 | `decel_norm` | f32 | 1/s | ramp down |
| 136 | `accel` | f32 | m/s² | ramp up = accel_norm * max_speed |
| 140 | `decel` | f32 | m/s² | ramp down |
| 144 | `turn_cap` | f32 |  | sides turning opposite ways: both capped to this (normalized) |
| 148 | `max_duty` | f32 |  | PWM duty cap |
| 152 | `motor_volts` | f32 | V | output capped at motor_volts / battery volts (0 = off) |
| 156 | `brake_ramp_s` | f32 | s | brake fade-in time |
| 160 | `fence_slow` | f32 |  | normalized speed cap outside the geofence |
| 164 | `tilt_limit` | f32 | rad | tilt stop |
| 168 | `rev_pause_ms` | u16 | ms | standstill pause before a side changes direction |
| 170 | `drive_flags` | u8 |  | bit 0 speed_ctl, 1 rev_wait_stop, 2 soft_brake, 3 require_rc, 4 stall_check, 5 fix_lost_stop |
| 171 | `fence_action` | u8 |  | 0 ignore, 1 slow down, 2 stop |
| 172 | `stall_s` | f32 | s | stall detection time |
| 176 | `kp` | f32 |  | per-wheel speed control P gain |
| 180 | `ki` | f32 | 1/s | per-wheel speed control I gain |
| 184 | `cells` | u8 |  | battery cells in series |
| 185 | `chem` | u8 |  | 0 LiPo, 1 Li-ion |
| 186 | `j10_mode` | u8 |  | 0 off, 1 Pololu switch, 2 GNSS |
| 187 | `reserved1` | u8 |  |  |
| 188 | `capacity` | f32 | Ah | battery capacity |
| 192 | `cell_warn` | f32 | V | warning per cell |
| 196 | `cell_cutoff` | f32 | V | cutoff per cell |
| 200 | `cell_resume` | f32 | V | resume per cell |
| 204 | `max_amps` | f32 | A | battery current limit (0 = off) |
| 208 | `temp_warn` | f32 | °C | controller warning |
| 212 | `temp_limit` | f32 | °C | controller half power |
| 216 | `temp_cutoff` | f32 | °C | controller stop |
| 220 | `bat_temp_max` | f32 | °C | battery stop |
| 224 | `imu_flip` | u8 |  | GY-521 chip side down |
| 225 | `imu_mount` | u8 |  | GY-521 X arrow: 0 forward, 1 right, 2 back, 3 left |
| 226 | `mag_mount` | u8 |  | compass arrow: 0 forward, 1 right, 2 back, 3 left |
| 227 | `mag_flip` | u8 |  | compass upside down |
| 228 | `mag_decl` | f32 | rad | magnetic declination, east positive |
| 232 | `mag_field` | f32 | µT | calibrated horizontal field (0 = not calibrated) |
| 236 | `aux_pi_mask` | u8 |  | aux channels the Pi may switch |
| 237 | `aux_boot` | u8 |  | aux channels on at power-up |
| 238 | `aux_low_off` | u8 |  | aux channels off at battery cutoff |
| 239 | `reserved2` | u8 |  |  |
| 240 | `exp_dir` | u16 |  | J18 pins: bit 1 = input, 0 = output |
| 242 | `reserved3` | u16 |  |  |
| 244 | `aux_name` | char[6][16] |  | aux channel names |
| 340 | `trim` | f32[4] |  | per-wheel output trim FL RL FR RR |
| 356 | `motors_off_s` | u16 | s | contactor opens this long after disarming |
| 358 | `pi_wait_s` | u16 | s | shutdown: power is cut this long after the Pi's ack |
| 360 | `tag` | u8[8] | | signature |
| 368 | `crc` | u16 | | CRC-16 |

Payload 336 bytes, whole packet **370 bytes**.
<!-- END TABLE -->

`cfg_hash` is a CRC-32 (as zlib's `crc32`) of the payload bytes after it. When it
changes, someone changed a setting on the web page: re-read the values (top speed,
ramps, wheel size) and adapt.

### 9.3 EVENT (0x12): event log line

<!-- TABLE:EVENT -->
| Offset | Field | Type | Unit | Meaning |
|---:|---|---|---|---|
| 24 | `event_seq` | u32 |  | 1, 2, 3 ... since boot |
| 28 | `uptime_ms` | u32 | ms | when it happened |
| 32 | `unix_s` | u32 | s | UTC, 0 = ESP32 clock not set |
| 36 | `type` | char[12] |  | category: power, sensor, pi, gnss ... |
| 48 | `text` | char[100] |  | message |
| 148 | `tag` | u8[8] | | signature |
| 156 | `crc` | u16 | | CRC-16 |

Payload 124 bytes, whole packet **158 bytes**.
<!-- END TABLE -->

Every line of the ESP32's event log (the same as on the web page, Log tab), sent
once to each subscriber when it happens, while at least one client is
subscribed. The ESP32 keeps the last 8 for sending. A gap in `event_seq` (or
`TELEM.event_seq` ahead of the last received) means lost events: the full log is
at `GET /api/log/events.csv`. Good to forward to ROS as log messages.

### 9.4 ACK (0x13)

<!-- TABLE:ACK -->
| Offset | Field | Type | Unit | Meaning |
|---:|---|---|---|---|
| 24 | `action_id` | u32 |  | from the ACTION |
| 28 | `action` | u8 |  | from the ACTION |
| 29 | `result` | u8 |  | 0 done, 1 started, 2 refused: armed, 3 refused: not possible now, 4 unknown |
| 30 | `reserved` | u16 |  |  |
| 32 | `tag` | u8[8] | | signature |
| 40 | `crc` | u16 | | CRC-16 |

Payload 8 bytes, whole packet **42 bytes**.
<!-- END TABLE -->

### 9.5 NACK (0x14): a packet was refused

<!-- TABLE:NACK -->
| Offset | Field | Type | Unit | Meaning |
|---:|---|---|---|---|
| 24 | `reason` | u8 |  | reject reason (REJECT_NAMES) |
| 25 | `rej_type` | u8 |  | type byte of the rejected packet |
| 26 | `rej_seq` | u16 |  | its seq |
| 28 | `rej_session` | u32 |  | its session |
| 32 | `tag` | u8[8] | | signature |
| 40 | `crc` | u16 | | CRC-16 |

Payload 8 bytes, whole packet **42 bytes**.
<!-- END TABLE -->

Sent to the address of the refused packet, at most 2 per second in total, for
every reason except `length` and `magic` (those are probably not meant for us).
`header.peer` = the refused packet's session.

| Reason | Name | Meaning |
|---:|---|---|
| 1 | length | too short, `length` field wrong, or payload too short for its type |
| 2 | magic | |
| 3 | version | not version 4 |
| 4 | CRC | |
| 5 | type | unknown, or an ESP32 → client type |
| 6 | signature | signing on, tag wrong: wrong or missing UDP secret |
| 7 | replay | signing on, `seq` not newer than the last of this session |
| 8 | peer | signing on, CMD or ACTION whose `peer` isn't the current boot id |
| 9 | value | drive mode not 0/1, or NaN or infinite speed |
| 10 | session | session id 0 |

### 9.6 Clock and timestamps

Two ways to put an ESP32 sample on the Pi's clock:

**Simple** (good to about 1 ms on Ethernet): `t_sample = t_received - age`,
with `t_received` the Pi's clock when the TELEM arrived and `age` the sample's
age field. Ignores the network delay (well under 1 ms on the wired link).

**Exact** (NTP-style, `RoverLink._clock()` does it): every TELEM echoes the
`time_us` of the last packet this client sent (`echo_time_us`, client clock,
`t1`) and when the ESP32 received it (`echo_rx_us`, ESP32 clock, `t2`); its own
header has `time_us` (`t3`, ESP32 clock); the client notes the arrival time `t4`
(client clock).

```
round trip = (t4 - t1) - (t3 - t2)
offset     = ((t2 - t1) + (t3 - t4)) / 2        # ESP32 clock - client clock
client time of an ESP32 time T = T - offset
```

Keep the offset from the round trips that were fastest (the reference client
smooths it). The ESP32 clock is a crystal: drift between the two clocks is a few
µs per second; keep updating.

---

## 10. ROS 2 integration guide

Recommendations for the Pi side (ROS 2 Jazzy or Humble on a Raspberry Pi 5).
None of this is required by the protocol; it is the shortest way to a working
navigation stack.

### 10.1 One bridge node

A single node (Python is enough at these rates; reuse `RoverLink`) that owns the
UDP socket, sends CMD at 50 Hz from a timer, PING at 1 Hz, and publishes
everything below. Only this node sends CMD.

### 10.2 Frames (REP-103, REP-105)

| Frame | What | Published by |
|---|---|---|
| `map` | global, from SLAM or GNSS | slam_toolbox or robot_localization (global) |
| `odom` | continuous, drifts | robot_localization (local EKF), or the bridge (`odom_*`) if no EKF |
| `base_link` | rover centre on the ground plane, X forward, Y left, Z up | |
| `imu_link` | the GY-521; axes already turned to rover axes by the firmware, so only its position differs | static transform |
| `gps_link` | GNSS antenna | static transform |
| `laser` | STL-27L | static transform |

Measure the positions of the IMU, GNSS antenna and LiDAR relative to `base_link`
and publish them with `robot_state_publisher` (a small URDF) or
`static_transform_publisher`. The IMU frame needs **no rotation** as long as the
"IMU lies chip side down" and "IMU mounting" settings are right on the ESP32
(check: level and still, `accel` ≈ (0, 0, +9.8); nose down → `pitch` > 0; turning
left → `gyro[2]` > 0).

### 10.3 cmd_vel → CMD

Skid steering as a differential drive with an **effective** track width `B`:

```
v_left  = v - ω · B / 2
v_right = v + ω · B / 2            (m/s, drive_mode = VELOCITY)
```

`B` is larger than the real distance between the wheel centres, because the
wheels scrub sideways when turning; typically 1.3-2 × the geometric track, and it
changes with the ground. Calibrate: command ω = 0.5 rad/s in place for 10 s,
compare with `gyro[2]` (or `yaw_gyro`), adjust `B` until they agree.

Limits to give Nav2 (controller and velocity smoother), from CONFIG:

- max linear speed ≤ `max_speed` (and leave margin for turning: a side at
  `max_speed` can't go faster on the outside of a curve);
- turning in place: each side ≤ `turn_cap × max_speed`, so
  ω_max ≈ 2 × `turn_cap` × `max_speed` / `B`;
- acceleration ≤ `accel`, deceleration ≤ `decel` (m/s²). The ESP32 ramps anyway;
  matching limits keep the controllers' predictions right.
- direction changes of a side take at least `rev_pause_ms` (default 400 ms)
  standing still: avoid oscillating between forward and reverse at low speed.

When `cmd_vel` stops arriving (Nav2 inactive, > 0.5 s), send 0, 0 (or BRAKE),
still with ENABLE as wanted: never stop sending CMD.

### 10.4 Topics to publish

| Topic | Type | From | Notes |
|---|---|---|---|
| `/odom` (or `/wheel/odometry` when an EKF publishes `/odom`) | nav_msgs/Odometry | `odom_x/y/yaw`, `odom_v`, `odom_w` | stamp = sample time of `wheel_age_us`; frame `odom` → `base_link`; twist: vx = `odom_v`, vy = 0, wz = `odom_w`. Covariance: vx 0.01-0.05 (m/s)², wz 0.001-0.01; pose grows with distance. Publish TF only if no EKF does. |
| `/imu/data_raw` | sensor_msgs/Imu | `accel`, `gyro` | stamp from `imu_age_us`; orientation covariance[0] = -1 (none). Angular velocity covariance about 1e-4, linear acceleration about 0.01. |
| `/imu/data` | sensor_msgs/Imu | + orientation from `roll`, `pitch` and a yaw | Yaw: `mag_yaw_enu` when the compass is calibrated, not disturbed and the rover level (absolute, for navsat_transform); otherwise publish the orientation with only roll/pitch trusted (large yaw covariance). |
| `/gps/fix` | sensor_msgs/NavSatFix | `lat`, `lon`, `alt_msl + geoid_sep` | publish when `fix_count` changes; status: `fix` 0 → NO_FIX, 1 → FIX, 2 → SBAS_FIX, 4/5 → GBAS_FIX; covariance diagonal (2.5 × hdop)² for x, y and about 4× that for z, type APPROXIMATED. |
| `/gps/vel` (optional) | geometry_msgs/TwistWithCovarianceStamped | `gnss_speed`, `gnss_course` | ENU: vx = speed·sin(course), vy = speed·cos(course) |
| `/battery` | sensor_msgs/BatteryState | `vbat`, `current` (ROS: negative = discharging), `soc` (percentage 0..1), `temps[2]` | |
| `/joint_states` (optional) | sensor_msgs/JointState | `ticks`, `wheel_speed` | wheel angle = ticks / ppr × 2π, for a URDF with turning wheels |
| `/diagnostics` | diagnostic_msgs/DiagnosticArray | faults, inhibit, limits, temperatures, heap, link | at 1 Hz |
| `/rover/status` | own message, or std_msgs/String JSON | state, mode, flags, inhibit and limit names | the UI and behaviour trees need "why can't I drive" |
| `/rosout` | log | EVENT | level INFO, or WARN for "power", "sensor" types |

### 10.5 Services and topics to offer

- `~/enable` (std_srvs/SetBool): arm / disarm. Arming = ENABLE 0 for 2 CMDs, then 1.
- `~/brake` (std_srvs/SetBool): hold the brakes.
- `~/aux` (own service or a topic): set aux channels by name.
- `~/action` (own service): beep, reset odometry, set/clear home, restart, shutdown.

### 10.6 Re-arming policy

The ESP32 never re-arms by itself (8.2). The bridge should **not** re-arm
automatically after a safety stop (E-stop, tilt, RC dead-man, battery, geofence).
After a pure link loss (`inhibit` showed only `no command (link)` and nothing else
changed), automatic re-arming is a design choice: safer is to require the operator
(or the mission logic) to call `~/enable` again.

### 10.7 robot_localization (suggested start)

- Local EKF (`odom` frame, `world_frame: odom`, 30-50 Hz): `odom0` = the wheel
  odometry with vx and vyaw (`odom0_config`: only vx, vyaw true; differential false);
  `imu0` = `/imu/data_raw` with vyaw (and roll, pitch if published), `imu0_remove_gravitational_acceleration: true` if ax is used (usually leave accelerations out).
- `navsat_transform_node`: `/gps/fix` + `/imu/data` (absolute ENU yaw from the
  compass; `magnetic_declination_radians: 0` because the ESP32 already adds it,
  `yaw_offset: 0` because the yaw is already ENU) + the local EKF's odometry →
  `/odometry/gps`.
- Global EKF (`map` frame): wheel odometry + IMU + `/odometry/gps`.
- With slam_toolbox (LiDAR mapping) the `map` frame can come from SLAM instead;
  then GNSS is only for the global fix outdoors, or left out.

### 10.8 LiDAR (STL-27L, D800 kit)

- Connected to the **Pi's USB** through the kit's USB adapter board (CP2102, shows
  as `/dev/ttyUSB0`); powered from the same USB (under 300 mA). Not through the ESP32.
- Driver: LDRobot's `ldlidar_stl_ros2` (product `LDLiDAR_STL27L`, 921600 baud),
  publishes `sensor_msgs/LaserScan` in its frame (`base_laser` by default).
- 25 m range, 10 Hz, 60 klux ambient light. Not waterproof: needs a roof that
  leaves the window free. Mount level, at the highest point, nothing in the scan
  plane.
- The PDB's switched 12 V "LiDAR" aux output (bit 2) is unused by it.

### 10.9 Safety reminders for the Pi software

- First drives with the wheels off the ground, RC transmitter in hand (its arm
  switch is the dead-man: off = immediate stop).
- Never send CMD from two processes.
- Keep sending CMD at a steady 50 Hz from a timer, not from a callback chain that
  can stall.
- React to `inhibit`/`limits`/`faults` in the UI; they say exactly why the rover
  doesn't do what was asked.

---

## 11. HTTP API (complement)

The ESP32's web server (port 80) has a JSON API, described at
`GET /api/openapi.json` and on the web page under Docs. Authentication: none while
access is open; otherwise an API key in `X-Api-Key: <key>` (or
`Authorization: Bearer <key>`), or HTTP basic auth `admin:<web password>`.
Levels: read, drive, admin. Useful from the Pi:

| Request | Level | Use |
|---|---|---|
| `GET /api/settings` | read | every setting with its current value |
| `POST /api/settings` (form `key=value&...`) | admin | change settings (e.g. `maxPps`, `ppr`, `wheelDiam`, `speedCtl`) |
| `GET /api/udp-secret` | admin | the UDP secret (hex) |
| `GET /api/aux` | read | aux channels, names, which the Pi may switch |
| `GET /api/log/events.csv` | read | the whole event log |
| `GET /api/gnss` | read | position, home, geofence |
| `POST /api/time` (`t=<unix>`) | read | set the ESP32 clock |
| `GET /api/live` | read | every live value as name/value rows |

Settings keys that matter for the drive: `wheelDiam` (mm), `ppr`, `maxPps`,
`speedCtl`, `kp`, `ki`, `accel`, `decel`, `turnCap`, `revPauseMs`, `maxDuty`,
`requireRc`, `imuFlip`, `imuMount`, `magMount`, `magDecl` (degrees),
`udpKey` (signing).

---

## 12. Tools

```
python3 tools/rover_link.py monitor          # status line twice a second
python3 tools/rover_link.py json             # each TELEM as a JSON line (all fields)
python3 tools/rover_link.py config           # the CONFIG fields
python3 tools/rover_link.py events           # event log as it happens
python3 tools/rover_link.py why              # why the Pi can't drive now
python3 tools/rover_link.py drive 0.3 0.3 -s 2      # m/s, both sides, 2 s (--norm for -1..1)
python3 tools/rover_link.py teleop           # keyboard
python3 tools/rover_link.py action beep      # shutdown, restart, beep, reset-odom, set-home, clear-home
python3 tools/rover_link.py agent            # shutdown agent (tools/rover-agent.service)
python3 tools/rover_sim.py --port 9000       # simulated ESP32 on this computer
ROVER_IP=127.0.0.1 python3 tools/rover_link.py monitor     # ... and talk to it
python3 test/proto/cross_test.py             # firmware and Python agree (needs g++)
python3 test/proto/link_test.py              # client against the simulator
```

Options: `--ip` (or `ROVER_IP`), `--port`, `--secret` (or `ROVER_UDP_SECRET`).

The ESP32's web page, Debug tab, "Pi link" view shows every packet it receives,
decoded, with the reason when one is refused (`net pi` on the USB console).

---

## 13. Changes from version 3

Version 4 replaces versions 2 and 3 completely (no compatibility): new header
with length, session, peer and time; SI units and floats; velocity commands; brake
flag; J18 outputs; telemetry at 50 Hz with odometry, IMU means, compass, GNSS
altitude above the ellipsoid, sample ages, inhibit and limit bits; configuration,
event, action, ACK and NACK messages; per-session replay protection; NTP-style
clock echo. Rule change: an ENABLE held at 1 no longer re-arms after a link loss.
