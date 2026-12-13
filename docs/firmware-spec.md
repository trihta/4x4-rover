# Rover controller firmware spec

Nov 8, 2026 · @Tilen Rihtarsic

## Overview

Firmware v2 makes the ESP32-S3 the rover's safety and power controller: it drives the wheels, guards the battery, switches every load and keeps working when the Pi is off or crashed.

- **ESP32-S3 + W5500 Ethernet:** drive train, battery and energy, aux power switching, front panel, safety logic, statistics, web UI for testing, link to the Pi and the RC receiver.
- **Raspberry Pi:** camera, remote access over WireGuard, later LiDAR, mapping and autonomous driving. It sends drive commands and reads telemetry; it never switches power or overrides a safety stop.
- **Hardware:** chassis Rev 3, four Robbo Hammer hub motors on ZS-X11H controllers, Tattu 6S 12 Ah LiPo, FlySky FS-i6X with FS-iA6B.

Goals of v2: FreeRTOS task layout with a fixed 100 Hz control loop, per-wheel speed control, current and energy measurement, IMU and temperature protection, front control panel with display, aux power switching with orderly shutdown, work-time counter, and a web UI for bench testing and settings.

## Operating modes

The front panel's mode switch picks one of three modes; the RC transmitter can always take over and always stop the rover.

| Mode | Who drives | Arming | Link timeout |
| --- | --- | --- | --- |
| Standalone | Web UI joystick on the ESP32, no Pi needed | Arm button in the web UI | 300 ms without joystick commands |
| RC | FS-i6X sticks | RC arm switch CH5, off then on | 200 ms without i-BUS frames |
| Pi | Pi over UDP | Pi enable flag; with an RC on, its arm switch too | 300 ms without Pi commands |

Rules that apply in every mode:

- **RC override:** with the RC alive and armed, CH6 on hands driving to the RC whatever the mode.
- **RC arm switch off = stop** in every mode while the RC is on.
- **Pi mode without RC** is allowed only when the setting *Require RC in Pi mode* is off. Default: on.
- **Changing mode disarms.** Arming always needs a fresh off-to-on action, also after power-up and after any fault.
- Without a panel fitted, the mode is chosen in the web UI and saved.

States reported to the panel, web UI and Pi: DISARMED, RC, PI, WEB, FAILSAFE, LOWBAT, ESTOP, TILT, SHUTDOWN.

## Front control panel

The panel sits on the front of the deck and lets you power, configure and check the rover without a phone or laptop.

| Element | Part | Behaviour |
| --- | --- | --- |
| Power button | Momentary, illuminated | Short press when off: powers up. Hold 3 s when on: orderly shutdown. Hold 10 s: forced off |
| Mode switch | 3-position rotary or toggle | Standalone / RC / Pi. Read through the MCP23017 |
| E-stop | Red mushroom, NC contact | Cuts the motor contactor in hardware and is read on GPIO 21. Wire break counts as pressed |
| Display | 128 × 64 I²C OLED, SSD1306 (SH1106 selectable) | Status screens, see below |
| Green LED |  | On = ready, blinking = armed and driving |
| Red LED |  | On = fault active, blinking = battery or temperature warning |
| Buzzer | 5 V piezo, driven by GPIO 8 | Beeps on arm, disarm, warnings and shutdown |

Display screens, changed by a short press of the power button:

1. **Main:** mode, state, battery % and voltage, current, top fault.
2. **Drive:** output and speed per wheel, slip and stall flags.
3. **System:** IP address, Pi and RC link, temperatures, tilt.
4. **Counters:** total powered hours, driving hours, odometer, energy used.

## Power architecture

Power flows battery → 40 A fuse → manual isolator → INA226 shunt → power latch → main bus, and every load after that is switched by the ESP32.

- **Power latch:** a Pololu Big Pushbutton Power Switch HP on the logic bus only. The panel button is wired push-on only; the ESP32 switches off by pulsing its OFF pin from GPIO 42 (10 k pull-down) at the end of shutdown.
- **Motor contactor:** relay feeding the four ZS-X11H boards. Its coil runs through the E-stop's NC contact, so the E-stop cuts motor power even if the firmware hangs. Switched off automatically after 5 min parked and disarmed.
- **5 V supply:** one buck converter for the ESP32, switch and RC receiver, always on while the latch is held. The Pi has its own 5 V 5 A buck, switched by an aux channel.

Aux channels, switched by MOSFETs through the MCP23017:

| Bit | Channel | Default at boot | Pi may switch |
| --- | --- | --- | --- |
| 0 | Motor contactor | Off, on when armed | No |
| 1 | Raspberry Pi | On | No |
| 2 | LiDAR | Off | Yes |
| 3 | LED light bar | Off | Yes |
| 4 | Aux 1 (plow actuator later) | Off | Yes |
| 5 | Aux 2 (robot arm later) | Off | Yes |

Shutdown sequence after a 3 s hold of the power button, or a web UI request:

1. Stop and brake, disarm, show "Shutting down" on the display.
2. Set the shutdown request flag in telemetry; the Pi agent answers with an acknowledgement and powers itself off.
3. Wait 15 s after the acknowledgement, or 30 s without one.
4. Save counters and the fault log, switch off all aux channels, then release the power latch.

Estimated draw at standstill: about 9–12 W with the Pi streaming, 3–4 W less once the contactor drops after 5 min parked.

## Drive control

Every source ends up as a left and right speed (−1…+1); the control loop turns that into a speed per wheel at a fixed 100 Hz.

- **Mixing:** left = throttle + steer, right = throttle − steer, scaled back if either passes 1. RC steering is softened by a gain of 0.8 and a 4 % deadband.
- **Turn in place:** zero throttle with steering drives one side forward and the other back. Detected when the sides have opposite sign, and capped by its own limit (default 50 %), because four scrubbing tyres need the most torque.
- **Ramps:** acceleration 1.5 /s, deceleration 3 /s (full speed to stop in about 0.3 s).
- **Reversing:** a side ramps to zero, waits 150 ms, then flips its direction pin. Direction and brake are shared by the two wheels of a side.
- **Speed cap:** maximum PWM duty 80 %.
- **Per-wheel speed control (optional, off until calibrated):** a PI loop per wheel holds the target speed from the speed pulses. Feed-forward = target × max duty, then Kp and Ki correct it. Needs pulses per revolution and the top speed in pulses per second, both measured on the bench.
- **Slip detection:** one wheel of a side runs more than 1.5 × its partner above 30 pulses/s. Reported as a fault flag; with speed control on, the faster wheel is capped at 1.2 × the slower one.
- **Stall detection:** duty above 25 % with fewer than 5 pulses/s for 1.5 s. That wheel's side is cut and braked until the command returns to zero.
- **Holding brake:** brakes on at standstill so the rover doesn't roll on slopes.

## Safety functions

Every stop below needs a fresh arm action before the rover moves again; the E-stop and contactor work in hardware even without the ESP32.

| Trigger | Condition | Reaction |
| --- | --- | --- |
| E-stop button | GPIO 21 high (contact open or wire broken) | Motor power cut in hardware, PWM 0, brakes on, state ESTOP |
| RC arm switch off | RC alive, CH5 off | Immediate stop and brake |
| Link lost | Source silent past its timeout | Decelerate to zero, brake, state FAILSAFE |
| Tilt | Roll or pitch above 35° for 0.5 s | Stop and brake, state TILT, clears when level |
| Battery cutoff | Below 3.5 V per cell for 2 s | Stop and brake, state LOWBAT, clears above 3.7 V per cell |
| Controller temperature | 70 °C warn, 80 °C halve the speed cap, 90 °C stop | As listed |
| Battery temperature | Below 0 °C warn (no charging), above 55 °C stop | As listed |
| Stall | See Drive control | That side cut and braked |
| Bumper (optional) | Front or rear switch closed | Stop, and only allow driving away from that side |
| Firmware hang | Control task misses its watchdog for 1 s | ESP32 resets; outputs boot in brake |

On reset or power-up, the outputs start with brakes on and zero PWM before any task runs.

## Battery and energy

An INA226 on the main shunt measures voltage, current and power 10 times a second; the ADC divider on GPIO 1 stays as a backup.

- **Shunt:** 75 mV / 50 A (1.5 mΩ) in the negative lead. The INA226 bus input is limited to 36 V, which suits 6S (25.2 V full); a 36 V e-bike pack would need an INA228 instead.
- **State of charge:** at power-up, estimated from the resting voltage with a LiPo curve, then counted from current (coulomb counting) against the set capacity, 12,000 mAh.
- **Warnings:** below 20 % or 3.6 V per cell → red LED blinks, buzzer every 30 s, warning flag. Cutoff as in Safety functions.
- **Counters:** mAh and Wh used since power-up, and total Wh over the rover's life.
- **No battery sensed** (below 5 V, USB bench test): battery logic is skipped and a flag is set.

## Hardware and pinout

The board is an ESP32-S3 with a W5500 (Waveshare ESP32-S3-ETH defaults); all slow I/O moves to one I²C bus because only four GPIOs were left free.

GPIO use on the ESP32-S3:

| GPIO | Function | Notes |
| --- | --- | --- |
| 4, 5, 6, 7 | PWM front-left, rear-left, front-right, rear-right | 10 kHz, 10 bit |
| 15, 16, 17, 18 | Speed pulses FL, RL, FR, RR | 10 k / 20 k divider from 5 V |
| 38, 39 | Direction left, right |  |
| 40, 41 | Brake left, right |  |
| 2 | i-BUS from FS-iA6B | 115200 baud |
| 1 | Battery divider, backup | 100 k / 10 k |
| 42 | Pololu power switch OFF pin | High pulse = power off; 10 k pull-down |
| 21 | E-stop sense | Pull-up, NC contact to GND |
| 8 | Buzzer | LEDC tone |
| 47, 48 | I²C SDA, SCL | 400 kHz. Check these pins are free on your board |
| 9–14 | W5500 Ethernet | On the board |

I²C devices:

| Address | Chip | Role |
| --- | --- | --- |
| 0x20 | MCP23017 | Panel inputs and aux outputs; found at any address 0x20-0x27 |
| 0x3C | SSD1306 / SH1106 OLED | Panel display |
| 0x40 | INA226 | Battery current, voltage, power |
| 0x48 | ADS1115 | Four NTC temperature inputs |
| 0x68 | MPU-6050 / MPU-6500 | Tilt, acceleration, rotation |

MCP23017 pins:

| Pin | Direction | Function |
| --- | --- | --- |
| GPA0 | In | Power button sense (via diode, pressed = low) |
| GPA1 | In | Mode switch: Standalone |
| GPA2 | In | Mode switch: Pi (neither = RC) |
| GPA3, GPA4 | In | Bumper front, rear |
| GPA5–GPA7 | In | Spare |
| GPB0–GPB5 | Out | Aux channels 0–5 to MOSFET drivers |
| GPB6, GPB7 | Out | Green LED, red LED |

ADS1115 inputs: A0 left controllers, A1 right controllers, A2 battery, A3 ambient. Each is a 10 kΩ B3950 NTC with a 10 kΩ resistor to 3.3 V.

## Pi link protocol v2

UDP port 9000, little-endian, packed; every packet starts with magic 0x5652, version 2 and a type byte, and ends with CRC16-CCITT (init 0xFFFF) over everything before it.

| Packet | Direction | Size | Rate | Contents |
| --- | --- | --- | --- | --- |
| Command (type 1) | Pi → ESP32 | 18 B | 20–50 Hz | seq, left and right −1000…1000, flags (bit 0 enable, bit 2 shutdown acknowledge), aux mask + aux value |
| Telemetry (type 2) | ESP32 → Pi | 86 B | 20 Hz | seq, state, mode, drive source, flags, 32-bit faults, battery mV, current in 10 mA, SoC %, 4 temperatures °C, roll and pitch in 0.01°, acceleration in mg, rotation in 0.1 °/s, output, ticks and pulses/s per wheel, aux state, uptime, total powered seconds, last command seq |
| Ping (type 3) | Pi → ESP32 | 10 B | 1 Hz | seq, flags (bit 2 shutdown acknowledge). Subscribes to telemetry without driving |

- Telemetry goes to up to four subscribers: anyone who sent a command or ping in the last 3 s.
- Telemetry flags: bit 0 armed, bit 1 shutdown requested, bit 2 standalone mode active.
- Aux mask: only channels marked "Pi may switch" in Power architecture are accepted.

Fault bits: 0 RC lost, 1 Pi lost, 2 web joystick lost, 3 battery low, 4 battery cutoff, 5 re-arm needed, 6 no battery, 7 Ethernet down, 8 E-stop, 9 tilt, 10–13 stall FL / RL / FR / RR, 14–15 slip left / right, 16 temperature warning, 17 temperature limit, 18 temperature cutoff, 19 bumper, 20 IMU missing, 21 INA226 missing, 22 panel missing, 23 ADS1115 missing, 24 battery cold, 25 shutting down.

## Web UI

The ESP32 serves one page at http://192.168.50.10 for bench testing, settings and firmware updates, reachable on the rover network, through WireGuard, or at http://192.168.4.1 on the ESP32's own Wi-Fi hotspot.

- **Status:** state, mode, battery, current, SoC, temperatures, tilt, wheel outputs and speeds, active faults. Refreshed 5 times a second.
- **Drive:** arm and disarm buttons and a touch joystick. Works only in Standalone mode; releasing the joystick stops at once.
- **Power:** a switch per aux channel, and a shutdown button with a confirm step.
- **Settings:** every setting in the Settings section, saved on the ESP32.
- **Log:** counters and the last 32 faults.
- **Firmware:** upload a new .bin; the ESP32 checks it, installs it and restarts.

| Endpoint | Method | Purpose |
| --- | --- | --- |
| / | GET | The page |
| /api/status | GET | Live status as JSON |
| /api/drive | POST | x, y joystick values, sent at 10 Hz while touched |
| /api/arm | POST | on = 1 or 0 |
| /api/aux | POST | ch, on |
| /api/mode | POST | mode, used only without a panel |
| /api/settings | GET, POST | Read or save settings |
| /api/log | GET | Counters and fault log |
| /api/shutdown | POST | Start the shutdown sequence |
| /api/update | POST | Firmware upload |

Access: an optional password (HTTP basic auth) in Settings. Empty by default; set one before using the rover outside your own network.

## Statistics, work time and fault log

Lifetime counters live in the ESP32's flash, are saved every 2 minutes and at shutdown, and show on the panel's Counters screen and in the web UI.

| Counter | Counts | Unit |
| --- | --- | --- |
| Total work time | Time the power latch was on | hours:minutes |
| Driving time | Time any wheel had output | hours:minutes |
| Odometer | Average wheel distance from pulses, pulses per revolution and wheel diameter | km |
| Energy used | Integrated battery power | Wh |
| Power cycles | Boots | count |
| E-stops | E-stop activations | count |

- A sudden power loss loses at most 2 minutes of counting.
- **Fault log:** the last 32 faults with their fault name and the total work time when they happened, kept across power cycles. Each fault is logged when it appears, at most once per second.
- Counters can't be reset from the web UI, so the work-time total stays trustworthy; a reset needs a reflash with the erase option.

## FreeRTOS task layout

The control task runs alone on core 1 so network or display work can never delay the motors; all other tasks share core 0.

&#91;embedded content: FreeRTOS tasks · 5 tasks on 2 cores, one shared state\]

Tasks exchange data only through the shared state: each task locks it briefly, copies what it needs and writes its results. The control task reads its inputs once at the start of each 10 ms tick, and only it writes to the motor pins. The I²C bus has its own lock shared by the sensor and system tasks.

## Settings

Settings are edited in the web UI and saved on the ESP32, so the bench calibration needs no reflashing; pins and the IP address stay in the source code.

| Group | Setting | Default |
| --- | --- | --- |
| Controllers | Invert left side / right side | no / yes |
| Controllers | Direction forward level, brake on level, PWM inverted | high, high, no |
| Controllers | Wheel trim FL / RL / FR / RR | 1.00 each |
| Driving | Max duty, turn-in-place cap | 80 %, 50 % |
| Driving | Acceleration, deceleration | 1.5 /s, 3.0 /s |
| Driving | Steering gain | 0.8 |
| Speed control | Enabled, Kp, Ki | off, 0.4, 1.5 |
| Speed control | Pulses per wheel revolution, top speed | 90, 600 pulses/s |
| Speed control | Wheel diameter | 220 mm |
| Battery | Cells, capacity | 6, 12,000 mAh |
| Battery | Warn / cutoff / resume per cell | 3.60 / 3.50 / 3.70 V |
| Battery | Shunt, backup divider ratio | 1.5 mΩ, 11.0 |
| Safety | Require RC in Pi mode | on |
| Safety | Tilt limit, stall time | 35°, 1.5 s |
| Safety | Controller temperature warn / limit / stop | 70 / 80 / 90 °C |
| Power | Contactor off after parked | 300 s |
| Power | Pi shutdown wait | 15 s |
| Power | Aux channels on at boot | Pi |
| Panel | Display type | SSD1306 |
| Web | Password | empty |

Pulses per revolution and top speed are placeholders until measured. The Wi-Fi hotspot is on by default, named Rover-XXXX with a random password made at first boot; both show on the panel's System screen and can be changed here (applies after a restart).

## Bench test plan and open questions

Test in this order, with all four wheels off the ground; each step must pass before the next.

- [ ] USB only: serial log shows each task starting and every I²C device found or reported missing.
- [ ] Web UI loads; status refreshes; settings save and survive a restart.
- [ ] Panel: mode switch, power button screen change, LEDs, buzzer.
- [ ] E-stop: contactor drops in hardware, state ESTOP, re-arm needed.
- [ ] Battery on: INA226 voltage matches a multimeter within 0.1 V; current reads near zero at rest.
- [ ] Standalone mode: web joystick drives each side; fix direction, brake and PWM settings.
- [ ] RC mode: sticks, arm switch, override switch, transmitter switched off → FAILSAFE.
- [ ] Pi mode: `rover_link.py teleop`, then unplug Ethernet → FAILSAFE within 0.3 s.
- [ ] Measure pulses per revolution and top speed; enable speed control; tune Kp and Ki.
- [ ] Hold a wheel: stall detected within 1.5 s. Tilt the rover past 35°: TILT.
- [ ] Shutdown: Pi agent acknowledges and powers off; latch releases; counters kept.
- [ ] Firmware upload through the web UI.

Open questions:

- "Standalone" is assumed to mean driving from the ESP32 web UI without the Pi. Confirm, or say if it should mean something else.
- Are GPIO 47 and 48 free on the chosen ESP32-S3 board?
- 0.96" SSD1306 or 1.3" SH1106 display?
- Which MOSFET boards for the aux channels and which relay for the motor contactor (contact rating at least 40 A DC)?
