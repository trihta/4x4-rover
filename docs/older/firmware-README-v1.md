# Rover motor controller (ESP32-S3 + Ethernet)

Firmware for the rover's low-level controller. The ESP32 drives four ZS-X11H
hub-motor controllers. It takes commands from the FlySky RC receiver (i-BUS) and
from the Raspberry Pi over Ethernet (UDP), and sends telemetry back to the Pi.

```
 FS-iA6B ──i-BUS──┐
                  ├─ ESP32-S3 ──PWM/DIR/BRAKE──> 4× ZS-X11H ──> 4× hub motor
 battery divider ─┤      │    <──speed pulses──┘
 light relay <────┘      │ Ethernet (W5500)
                    [5-port switch] ── Raspberry Pi (camera, IMU, later LiDAR, WireGuard)
                         └── 4G router / LiDAR / anything else on Ethernet
```

## What it does

- **RC always wins.** CH5 is the arm switch and works as the emergency stop. After power-up, or after any fault, it must be switched off and on again before anything moves.
- **CH6 picks the driver:** RC sticks or the Pi.
- **Skid-steer mixing** from the right stick, with deadband and softer steering.
- **Smooth driving:** limited acceleration, and each side stops and pauses before reversing.
- **Failsafe:** stops if RC frames stop for 200 ms, or Pi commands stop for 300 ms in Pi mode.
- **By default the Pi can only drive while the RC is on and armed** (`REQUIRE_RC_FOR_PI`). Set it to `false` only after the Pi link is well tested.
- **Battery cutoff** at 3.5 V per cell (6S) after 2 s, resumes above 3.7 V and needs re-arming.
- **Holds the brakes at standstill**, so the rover doesn't roll on slopes.
- **Counts wheel pulses** and sends ticks and pulses per second to the Pi for odometry.
- **Lights** from RC CH7 or a flag from the Pi.

## Board

ESP32-S3 with a W5500 Ethernet chip, for example the **Waveshare ESP32-S3-ETH**. The
pin defaults in `src/config.h` follow that board. Check them against your board's
pinout before flashing.

A WT32-ETH01 is not a good fit: it leaves too few free pins for 4 motors.

## Pins

All pins are set in `src/config.h`.

| Function | GPIO | Notes |
|---|---|---|
| PWM front-left / rear-left / front-right / rear-right | 4 / 5 / 6 / 7 | To each controller's PWM speed input |
| Speed pulse FL / RL / FR / RR | 15 / 16 / 17 / 18 | From each controller's S output, **through a divider** |
| Direction left / right | 38 / 39 | Shared by the two controllers on that side |
| Brake left / right | 40 / 41 | Shared by the two controllers on that side |
| i-BUS from receiver | 2 | FS-iA6B "i-BUS servo" port, signal wire |
| Battery voltage | 1 | 100 k / 10 k divider |
| Light relay / MOSFET | 42 | |
| W5500 SCK / MISO / MOSI / CS / INT / RST | 13 / 12 / 11 / 14 / 10 / 9 | On the board already |

## Wiring notes

**Each ZS-X11H:**
- Power from the battery, through the main fuse and switch.
- Motor phases to the three thick motor wires. If a motor runs rough or noisy, swap two phase wires.
- Hall connector (5 V, GND, Ha, Hb, Hc) to the motor's thin Hall wires.
- PWM input, direction, brake and speed output to the ESP32 as in the table.
- **Common ground** between every controller and the ESP32.

**Speed outputs are 5 V.** The ESP32 is 3.3 V, so put a divider on each: 10 k from the controller's S pin to the ESP32 pin, 20 k from the ESP32 pin to GND.

**Control inputs:** the 3.3 V outputs of the ESP32 usually drive the ZS-X11H inputs fine. If a controller ignores direction or brake, add a 74HCT245 buffer powered from 5 V between the ESP32 and the controllers.

**PWM input:** some ZS-X11H versions take speed from the "VR" pin and need the onboard potentiometer removed, or a jumper set to accept PWM. Check the seller's description of your version.

**Battery sense:** 100 k from battery + to GPIO 1, 10 k from GPIO 1 to GND, and a 100 nF capacitor from GPIO 1 to GND. With 6S (25.2 V full) the pin sees at most about 2.3 V.

**RC receiver:** i-BUS servo port signal to GPIO 2, + to 5 V, − to GND.

## Transmitter setup (FS-i6X)

1. In Functions setup → Aux channels, set CH5 = SwA (arm), CH6 = SwB (RC / Pi), CH7 = SwC or SwD (lights).
2. Check in the servo display that each switch goes to 2000 in the "on" position. Reverse the channel if not.
3. **Set a failsafe** in Functions setup → Failsafe: CH5 to its off position (1000), CH1 and CH2 centered. The receiver may keep sending its last values when it loses signal, so this matters. The firmware also stops if frames stop entirely.

## Building and flashing

**PlatformIO (recommended):** open this folder in VS Code with the PlatformIO extension and press Upload. `platformio.ini` uses the pioarduino platform for Arduino-ESP32 core 3.x, which the Ethernet code needs.

**Arduino IDE:** install the "esp32 by Espressif" boards package version 3.x. Create a sketch folder named `rover`, copy `config.h`, `ibus.h` and `protocol.h` into it, and copy `main.cpp` as `rover.ino`. Choose "ESP32S3 Dev Module" and enable "USB CDC On Boot".

## First test, step by step

Do this with **all four wheels off the ground**.

1. **USB only.** Open the serial monitor at 115200. It prints a status line every second. `no battery sensed` is normal on USB.
2. **RC.** Turn on the transmitter. The rc frame counter should climb. Flip the arm switch off and on: state goes from DISARMED to RC.
3. **Battery and controllers.** Connect power through the fuse and switch, then arm and push the stick gently forward.
   - Wheels spin at full speed with the stick centered: set `PWM_INVERT` to `true`.
   - A side runs backwards: flip that side in `INVERT_SIDE`.
   - Both sides run backwards: flip `DIR_FORWARD_LEVEL`.
   - Disarming doesn't stop the wheels quickly, or nothing turns at all: flip `BRAKE_ON_LEVEL`.
4. **Battery reading.** Compare the printed voltage with a multimeter. Adjust `VBAT_DIVIDER` if it's off.
5. **Pi link.** Give the Pi's Ethernet port the address 192.168.50.1/24 and connect it to the switch. Run `python3 tools/rover_link.py monitor`. Telemetry should appear.
6. **Pi driving.** Switch CH6 to Pi and run `python3 tools/rover_link.py teleop`. Drive with w/a/s/d. The speed cap starts at 40 %.
7. **Wheel pulses.** Mark a tyre, drive slowly for 10 turns and note how far `ticks` moved. Divide by 10 for pulses per wheel revolution. The Pi needs this for odometry.

## Pi ↔ ESP32 protocol

UDP port 9000, little-endian, CRC16-CCITT (init 0xFFFF) at the end of every packet. Defined in `src/protocol.h` and mirrored in `tools/rover_link.py`.

**Command, Pi → ESP32, 14 bytes, send at 20–50 Hz:** magic `0x5652`, version 1, type 1, sequence, left and right speed (−1000..1000, positive = forward), flags (bit 0 enable, bit 1 lights), reserved, CRC.

**Telemetry, ESP32 → Pi, 52 bytes, 20 Hz:** sent to whoever sent the last command. Contains state, lights, fault bits, battery mV, applied output per wheel, signed tick counts, pulses per second, uptime and the last command sequence number.

`RoverLink` in `tools/rover_link.py` can be imported as-is into a ROS 2 node later. That node would turn `cmd_vel` into left/right and publish odometry from the ticks.

## Safety

- Test with the wheels off the ground after every change to `config.h`.
- Keep `REQUIRE_RC_FOR_PI = true` until the Pi side is solid.
- The main fuse goes right at the battery. Never run the LiPo below 3.5 V per cell.
