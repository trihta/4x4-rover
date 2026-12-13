# Rover controller firmware v2

ESP32-S3 + W5500 Ethernet firmware for the 4×4 hub-motor rover. The full
behaviour is described in the **Rover controller firmware spec** doc; this
README covers building, wiring notes and the first test.

## What's new in v2

- **FreeRTOS tasks:** control loop alone on core 1 at exactly 100 Hz with a 1 s watchdog; sensors, network, system and web on core 0.
- **Three modes** from the front panel switch: Standalone (web joystick), RC, Pi. RC CH6 overrides in any mode, the RC arm switch stops in any mode.
- **Per-wheel speed control** (PI loop on the speed pulses), slip and stall detection, turn-in-place cap.
- **INA226** battery current, power, state of charge and energy; ADC divider as backup.
- **MPU-6050/6500** tilt cut-off, IMU data sent to the Pi.
- **ADS1115** with four NTCs: controller and battery temperatures, power halved at 80 °C, stop at 90 °C.
- **Front panel:** power button with power latch, mode switch, E-stop, OLED, two LEDs, buzzer.
- **Aux power switching** for the motor contactor, Pi, LiDAR, light bar and two spare channels.
- **Orderly shutdown:** the Pi is told to power off, counters are saved, then the latch releases.
- **Work-time counter**, driving time, odometer, energy, power cycles, E-stops, and a 32-entry fault log, all kept in flash.
- **Web UI** at http://192.168.50.10: status, joystick, power switches, settings, log, firmware upload.

Every I²C device is optional: anything missing shows as a fault and is retried every 5 s, so you can bench test the bare board.

## Files

| File | Contents |
|---|---|
| `src/config.h` | Pins, I²C addresses, network, timing. Change pins here |
| `src/settings.*` | Bench settings, stored in flash, edited in the web UI |
| `src/state.*` | Shared data between tasks, fault bits, names |
| `src/control.cpp` | Control task: modes, arming, safety, mixing, speed control, outputs |
| `src/sensors.cpp` | Sensor task: IMU, INA226, ADS1115, panel inputs |
| `src/net.cpp` | Network task: Ethernet, UDP protocol v2 |
| `src/system.cpp` | System task: aux power, panel, buzzer, shutdown, SoC, counters, fault log |
| `src/web.cpp`, `web_page.h` | Web task: API and the test page |
| `src/drivers/` | Register-level drivers, no external libraries |
| `tools/rover_link.py` | Pi side: monitor, drive, teleop, aux, shutdown agent |
| `tools/rover-agent.service` | systemd unit for the shutdown agent |

## Build and flash

Open the folder in VS Code with PlatformIO and press Upload (USB). After that, updates can go through the web UI's Firmware tab using `.pio/build/rover/firmware.bin`.

No external libraries are needed; everything uses the Arduino-ESP32 3.x core.

## Wiring notes

- **Speed pulse outputs are 5 V:** 10 k from the controller's S pin to the ESP32 pin, 20 k from the pin to GND.
- **E-stop:** NC contact between GPIO 21 and GND. Use a second NC contact in series with the motor contactor coil, so the E-stop works without the ESP32.
- **Power latch:** the power button closes the main MOSFET or relay directly; GPIO 42 holds it closed. Also wire the button through a diode to MCP23017 GPA0 so the firmware sees presses.
- **IMU orientation:** X forward, Y left, Z up. Keep the rover still for 1 s at power-up while the gyro calibrates.
- **INA226 bus voltage is limited to 36 V.** Fine for 6S; a 36 V e-bike pack needs an INA228.
- **Check GPIO 47 and 48 (I²C)** are free on your ESP32-S3 board. Change them in `config.h` if not.

## First test, step by step

All four wheels off the ground.

1. **USB only.** Serial monitor at 115200: each task reports its devices, then a status line every second.
2. **Web UI.** Connect a laptop to the rover switch with address 192.168.50.1/24 and open http://192.168.50.10. Without a panel, pick the mode on the Drive tab.
3. **Settings.** Open the Settings tab, save once, restart, and check the values stayed.
4. **Standalone driving.** Mode Standalone, Arm, then drag the joystick gently. Fix direction, brake and PWM settings until forward is forward on both sides and Disarm stops the wheels at once.
5. **Stall check.** If the speed wires aren't connected yet, switch "Stall detection" off, or every wheel will report a stall after 1.5 s.
6. **RC.** Mode RC, arm switch off then on, drive with the right stick. Switch the transmitter off: state goes FAILSAFE.
7. **Pi.** Mode Pi, then on the Pi `python3 rover_link.py teleop`, press e to enable. Unplug Ethernet: FAILSAFE within 0.3 s.
8. **Speed control.** Measure pulses per revolution (mark a tyre, 10 turns) and top speed, enter both, enable speed control, then tune Kp and Ki.
9. **Shutdown.** Install the agent on the Pi, hold the power button 3 s, and watch the Pi power off before the latch releases.

## Pi tool

```
python3 tools/rover_link.py monitor
python3 tools/rover_link.py teleop --max 0.3
python3 tools/rover_link.py aux lidar on
python3 tools/rover_link.py agent
```

Set `ROVER_IP` if the ESP32 isn't at 192.168.50.10.
