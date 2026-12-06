# Rover controller firmware v2

ESP32-S3 + W5500 Ethernet firmware for the 4×4 hub-motor rover. The full
behaviour is described in the **Rover controller firmware spec** doc; this
README covers building, wiring notes and the first test.

Built by Tilen with Claude (Anthropic), 2026. See `FROM_CLAUDE.md`.

## New in 2.12.0: Pi link protocol version 4

The UDP link to the Pi is redesigned for navigation and mapping. **Versions 2 and 3 are gone**: update `tools/rover_link.py` on the Pi together with the firmware. Everything is described in **`docs/PROTOCOL.md`**.

- **Velocity commands:** the Pi can ask for side speeds in m/s; the ESP32 converts with the wheel size, pulses per turn and top speed. A brake flag holds the rover. J18 expansion outputs can be switched by the Pi too.
- **Telemetry at 50 Hz** in SI units: wheel ticks and speeds, **odometry** computed on the ESP32 (wheel distance + gyro heading), IMU means over each 20 ms (nothing aliased), gyro yaw, compass heading (also as ENU yaw), GNSS with height above the ellipsoid and fix counter, battery, temperatures, inputs and outputs, sample ages for exact timestamps.
- **"Why can't the Pi drive" bits** (`inhibit`) and **"what limits it" bits** (`limits`) in every packet.
- **Configuration message** (wheel size, top speed, ramps, caps, aux names ...) on connect, on every settings change and every 5 s.
- **Events** (the event log) sent to the Pi as they happen. **Actions** with acknowledgement: shutdown, restart, beep, reset odometry, set and clear the GNSS home. **NACK** with the reason when a packet is refused.
- **Signing** per client session (no more 2 s rule), commands tied to the ESP32's boot id, NTP-style clock echo.
- **Rule change:** an enable flag held on no longer re-arms after a link loss; the Pi must send it off, then on.
- **IMU:** new setting **IMU mounting** (which way the GY-521's X arrow points), chip temperature, gyro offset followed while the rover stands still (2 s still, 20 s time constant).
- **Tools:** `tools/rover_link.py` rewritten (`json`, `config`, `events`, `why`, `action` commands; `drive` in m/s), new `tools/rover_sim.py` (a simulated ESP32 to develop the Pi side against), `test/proto/` (firmware and Python checked byte for byte; client against the simulator).
- Settings layout v11 (adds IMU mounting); older settings are kept.

## New in 2.11.0: brake fade-in

- The controller brake (shorts the motor windings) now fades in instead of switching hard: the brake pins are driven with PWM (1 kHz) and the brake level rises from 0 to full over **Settings › Driving › Brake fade-in time** (default 0.5 s; 0 = at once, the old behaviour). Released at once when you drive again.
- Holds as before at standstill: after the fade-in the brake is fully on.
- Unchanged interlock: a side gets PWM only while its brake is fully off, and its brake only while its PWM is 0.
- The output test still switches the brake fully on or off.
- Settings layout v10 (one field appended); older settings are kept. Fresh defaults now also set the v9 field.
- To check at the first motor test: that the ZS-X11H brake input follows the PWM (braking gets stronger over the fade-in, no buzzing or jerking). If it does not, set the fade-in time to 0.

## New in 2.10.6

- RAM low points name the web request again (2.10.5 showed only "GET" / "POST": the address is cleared once a request is done, so it is now read inside the request).

## New in 2.10.5: console fixes

- USB console: every line now ends in CR LF, so PuTTY no longer draws a staircase (no "Implicit CR in every LF" needed).
- `i2c` command: the live driver scan restarts the I2C driver first, as at boot. Before, a driver that had been in use answered "found" for every other address (51-53 false devices) while the scan by hand found the real 4.

## New in 2.10.4: IMU chip side down

- Settings › Safety › **IMU lies chip side down**. On the Rev 3 carrier the GY-521 can only lie flat over the free area below J17 (towards the "IMU GY-521" label) with its chip facing the carrier: the area above J17 has J21 and SW1. With this on, the firmware turns the readings 180° about the module's X axis, so a level rover reads roll and pitch near 0° instead of 180° (which would be a permanent tilt fault).
- Solder the GY-521 header at 90° so the module lies flat; VCC into J17 pin 1 (left end).
- Settings layout v9 (one field appended); settings from 2.10.3 and older are kept.

## New in 2.10.3: RAM headroom and RAM low-point tracking

- Measured on the Rev 3 carrier (no PSRAM): 49 KB internal RAM free with Bluetooth off, but the lowest point since start was 7 KB, reached within the first minute.
- Task stacks cut to what they were measured to use plus at least 2 KB margin: control 6144 → 5120, sensors 7168 → 5632, net 8192 → 6144, system 8192 → 6144, web 12288 → 9216, ws 6144 → 5120 bytes. About 11 KB back.
- Debug tab › System › Memory now lists the **RAM low points since start**: each time the lowest free RAM drops by 1 KB or more, where the firmware was (boot step, the web request being served, WebSocket, Bluetooth start, or background). The console prints the same.
- The system task checks our task stacks once a second; one that gets within 512 bytes of its end is reported on the console and in the event log.
- The Debug tab showed the sensors task as 6144 bytes; it was 7168 (now 5632).

## New in 2.10.2: output test table

- Drive tab, **Output test** (replaces the 2.10.1 fixed-input card): a table with one row per motor driver signal on J3–J6: PWM FL, RL, FR, RR (0–100 % of the Max duty), direction left and right, brake left and right. Type the values, press **Start test**, and they stay until **Stop**. The **Now** column shows what the pins really do (duty, pin high/low) and the wheel speed pulses; **Note** says why a value is held back. Values are remembered in the browser.
- Interlocks in the firmware, so no combination of values can do harm:
  - only while disarmed; arming is refused while the test runs, and the test is refused while armed;
  - E-stop, tilt, battery cutoff, temperature stop, shutdown and firmware update set all outputs safe (PWM 0, brakes on);
  - a brake that is on holds that side's PWM at 0 (never PWM against a brake);
  - a direction change waits until that side's PWM is 0 and its wheels have been still for 0.5 s;
  - PWM waits until motor power (precharge, contactor) is on and settled, is capped at the Max duty and the motor voltage cap, and ramps 0 → full in 2 s, down in 0.5 s;
  - with a battery connected, a wheel that gets more than 15 % duty but sends no speed pulses is stopped (stall); set it to 0 to try again;
  - the page refreshes the test every 300 ms; it ends 1 s after the last refresh (Stop, Disarm, another tab, a locked phone, a lost connection).
- The header shows **Output test** (amber) while it runs. API: `POST /api/outtest` (in the API docs).

## New in 2.10.0: carrier Rev 3 pin map (the real fix)

The crashes and the silent I2C chips on carrier RCB-1 Rev 3 had one cause: its
J2 socket row (the ESP's IO20…IO33 side) is mirrored end to end. On the real
Waveshare board that row starts with IO20 at the RJ45 end; Rev 3 was drawn
with IO33 there. So every J2 signal reaches a different GPIO than planned, and
three of them (SDA, SCL, brake R) sit on the ESP's PSRAM pins 36, 35, 37,
which corrupted the PSRAM. The VBUS row (J1) and all GND pins are correct.

`env:rover` is now built for Rev 3: pins remapped to where the signals really
are, PSRAM not used. No change to the board.

| Signal | Rev 3 GPIO | Designed GPIO |
|---|---|---|
| PWM FL / RL / FR / RR | 45 / 42 / 41 / 40 | 38 / 39 / 40 / 41 |
| Brake L / R | 38 / 37 | 45 / 46 |
| J10 | 39 | 42 |
| SDA / SCL | 36 / 35 | 47 / 48 |

Without PSRAM: no crash recording, short console/debug history, no GNSS
track on the map. Everything that drives the rover works. `env:rover-rev4`
keeps the designed pin map with PSRAM, for a carrier with J2 corrected.
Changing between builds needs a USB install.

**Which build goes on which board** (a wrong one drives the motor and brake
lines from the wrong pins, so check the "Pin map" line at boot):

| Board | Build |
|---|---|
| RCB-1 Rev 3 as delivered | `env:rover` |
| RCB-1 Rev 3 with the PSRAM mod below | `env:rover-rev3mod` |
| A carrier with the J2 row corrected | `env:rover-rev4` |

### Optional mod: PSRAM back on Rev 3

Not needed to drive. It brings back the crash recording, long console
history and the GNSS track. Picture: `docs/carrier-rev3-psram-mod.png`.

1. On the ESP32-S3-ETH, cut the header pins labelled **IO35, IO36, IO37**
   flush with the black plastic. (They are PSRAM lines; nothing may connect
   to them.)
2. Under the carrier, solder three insulated wires (about 3 cm) between the
   ESP socket pads (J2 row, counted from the RJ45 end):
   - SDA: pad 16 (under IO36) to pad 5 (under IO47)
   - SCL: pad 17 (under IO35) to pad 4 (under IO48)
   - Brake R: pad 15 (under IO37) to pad 6 (under IO46)
3. Install `env:rover-rev3mod` over USB. Its boot line reads "Pin map:
   carrier Rev 3 with the PSRAM mod".
4. Before connecting a motor: console `pins` (all ok) and `i2c` (0x20, 0x21,
   0x48, 0x49), then the J3–J6 output check.

For a future carrier revision: reverse the J2 row (IO20 at the RJ45 end,
IO33 at the far end) and use `env:rover-rev4`.

## New in 2.9.15: quiet console

- Console `status off` stops the once-a-second status line (kept across restarts); `status on` brings it back. `status` still prints it once.

## New in 2.9.14: pin check command

- Console `pins`: for every carrier signal, checks from the ESP side that the carrier's pull resistor is seen on the expected GPIO, then restarts.

## New in 2.9.13: line drive test

- Console `i2c` also checks that the ESP can pull SDA and SCL low and that they come back high.
- Console `i2c hold`: SDA and SCL held low for 30 s, so they can be checked with a meter on the board.

## New in 2.9.12: I2C report you can catch

- The I2C lines from boot are printed again 8 s after start, so the web console (Debug → Console) shows them even without PSRAM, where its history is short.
- New console command `i2c`: the boot I2C report, then a fresh scan with the driver and by hand.

## New in 2.9.11: I2C scan by hand

- At boot, after the bus test, the firmware scans the I2C bus by plain pin toggling (about 10 kHz, no I2C driver), and reports whether the I2C driver started. This separates "the chips don't answer" from "the driver isn't working".

## New in 2.9.10: PSRAM test build, early I2C scan

- **`rover-nopsram` build** (`pio run -e rover-nopsram`): the same firmware with PSRAM not used at all. A bench test for PSRAM signal problems; install over USB only, and go back to the normal build over USB afterwards.
- The boot I2C scan also runs once before the motor, brake and direction outputs are set, and that result is printed too.

## New in 2.9.9: I2C scan retries

- When nothing answers on a healthy bus, the boot scan tries again at 100 kHz and with SDA and SCL swapped, and prints each result.

## New in 2.9.8: crash-loop guard and radio test switches

- **Safe start after a crash loop**: when the last 3 starts all crashed within 30 s, the next start keeps Wi-Fi and Ethernet off and says so on the console, so you can type commands without racing the next crash. A start that runs 30 s, or a normal restart, clears the count.
- **More test switches**: `wifi off|low|on` (off, 2 dBm, or the set power) and `eth off|on` (W5500 not started). `tests` shows all switches, `tests clear` puts everything back to normal. Active switches are listed at boot.

## New in 2.9.7: bus test and test switches

- **I2C bus test at boot** (when the carrier's pull-ups are seen): finds SDA and SCL shorted together or stuck low, and measures how fast each line rises. A faulty bus is switched off until the next restart instead of disturbing the rest. The scan line now counts the kinds of failure (no answer, bus error, timeout).
- **USB console test switches**, kept across restarts: `i2c off|on` leaves the I2C bus alone, `psram off|on` keeps general allocations in internal RAM. For finding what makes a board crash.

## New in 2.9.6: carrier bring-up fixes

- **GNSS input no longer floods the processor when nothing is on J10.** With no receiver connected, the carrier's 10 k pull-down holds J10 pin 2 low, which the UART saw as an endless break: an interrupt flood on core 0 that starved the web server (2.9.1: page never opens) or tripped the interrupt watchdog (2.9.5: crash loop). The UART now only runs while the line idles high (a receiver's TX does), and stops when it stays low for 2 s.
- **Boot pin check on the USB console:** before anything drives them, SDA, SCL, E-stop and J10 are read with the internal pull-down and pull-up, and the console says whether each is pulled up on the board, held low, or floating, and whether the carrier's 3.3 V is seen. Then a full I2C scan lists every address that answers.

## New in 2.9.5: new look, smaller page

- **Design:** colour now only means state. Green working, amber warning, red fault; everything you can press is ink-coloured (the orange accent is gone, it looked like a warning). The header is a **state plate** that stays at the top while you scroll: dark when disarmed, green while driving, red on E-stop, tilt, low battery or failsafe, with a battery gauge. The System overview is an **annunciator panel**: faults light up solid red, warnings amber, working items have a green edge, things that are off are greyed. Larger titles and readouts, 44 px touch targets, crosshair joystick. Light and dark follow the phone or computer. No fonts or images are downloaded: system fonts only.
- **Smaller and faster:** the web page and the API docs are stored and sent gzip-compressed (76 KB -> 26 KB, 11 KB -> 5 KB), 53 KB less flash in total, and the page loads about 3x faster over the hotspot. The browser keeps the page and only asks "still the same?" (ETag), so reloading costs a few hundred bytes until the firmware changes.
- Build step: `tools/gzip_pages.py` (run by PlatformIO before compiling) makes `src/pages_gz.h` from `web_page.h` and `docs_page.h`. Edit those two files as before.

## New in 2.9.4: hardening

- **PC unit tests** (`test/host/run_tests.sh`, needs only `g++`): 46 tests for the NMEA parser, the Pi packet checks (CRC, signature, replay guard), the i-BUS parser, the recorder CSV, settings upgrades and value checks, and the drive ramp, reversing and soft brake. Each part also gets random and damaged input (fuzzing), about 2.5 million cases per run, built with AddressSanitizer and UndefinedBehaviorSanitizer so any out-of-bounds access or undefined arithmetic fails the run. Run them after every change.
- **Found and fixed by the tests:** a huge number in a GNSS coordinate overflowed an integer (undefined behaviour); a damaged N/S letter let a latitude up to 180° through.
- **Also fixed:** settings numbers are parsed strictly (before, "abc" became 0 and was accepted); IP addresses are checked without the Arduino parser; geofence and home coordinates are range-checked; crash file headers are checked (magic, version, terminated text) before use; event text in CSV is bounded and cleaned.
- **Control loop timing:** period and work time per cycle, worst in the last 10 s and since power-up, late cycles (more than 15 ms). In Live data, in the status overview (yellow above 15 ms, red above 50 ms) and in the recorder (`loop_max_ms`). Writing the internal flash briefly stalls both cores; this shows how much.
- **SD card: exFAT** as well as FAT32 and FAT16 (SdFat library instead of the built-in SD driver, which has exFAT switched off). Free space is counted at mount and every 10 minutes (counting is slow on big cards) and tracked in between. The Log tab shows the card's file system.
- **Code split for clarity:** `logstore.cpp` (1170 lines) is now the log task, `logexport.cpp` (downloads), `telrec.*` (record format), `sdcard.*`, `console_tee.cpp`. The logic worth testing moved to Arduino-free modules: `nmea.*`, `pkcheck.*`, `drive_logic.*`, `settings_core.cpp`, `types.h`, `names.*`. Behaviour unchanged apart from the fixes above.
- Recorder format 3 (adds `loop_max_ms`, 46 CSV columns): older telemetry and crash captures on the internal flash are cleared once at the first start, as in 2.9.2.

## New in 2.9.3

- **Free-space safety net on the internal flash.** Each log kind still has its share (events 15 %, telemetry now 55 % (was 60 %), crash captures 20 %), oldest files deleted first. New: before every write at least 5 % of the area (min. 128 KB) is kept free; if not, the oldest telemetry file goes first, then the oldest crash capture (the newest is always kept), then the oldest events. Logged as "internal flash nearly full: deleted N oldest log files" (at most once a minute). Before, a share could be overshot by one file and the file system could run completely full.

## New in 2.9.2

- **More in the recorder** (telemetry and crash captures): driver input (steering and throttle as asked, before the ramp; empty when the Pi drives), side targets after mixing and limits, brake per side, brake requested, power cut, armed, compass heading and whether it is trustworthy, yaw rate, GNSS altitude and HDOP, free internal RAM. 45 CSV columns (was 30).
- The record size changed (76 bytes, was 62). **Telemetry and crash captures from older firmware on the internal flash are cleared once** at the first start of 2.9.2 (logged as an event; events, counters and SD card files are kept). On the SD card the hourly files are now `telem-HH.csv` (was `tel-HH.csv`), so old and new columns never mix in one file.
- **Live data** (Debug › Live data, `GET /api/live`): every value in one list, grouped: system, battery, driver input, wheels, temperatures, IMU, compass, GNSS, safety inputs, aux outputs, RC channels, Pi link, web driving, gamepad, network, expansion, logging, lifetime counters. Updated twice a second, with min/max since the view was opened, a filter, Freeze, and Download (CSV snapshot). Built only on request, nothing runs while nobody looks.

## New in 2.9.1

- **Customizable Status tab:** "Customize this page" at the bottom: move cards up and down, full or normal width, remove them, add them back (also a new Compass card). Saved on the rover (setting `statusCards`, e.g. `sys:w,pos,bat,drv,sen,flt`), so every device shows the same layout; saving needs the web password when one is set. "Default layout" restores the original. Settings from older versions are kept.

## New in 2.9.0

- **System overview** at the top of the Status tab: one tile per subsystem (battery, motors, safety inputs, current monitor, IMU, temperature inputs, front panel, expansion, GNSS, compass, network, Pi link, RC receiver, gamepad, logging, clock, access, J10). Green working, yellow warning, red fault, grey off or not fitted; problems are listed first. Links that the current mode doesn't need (RC receiver outside RC mode, Pi link outside Pi mode) are grey, not red.
- **Position card** on the Status tab: coordinates in decimal and degrees/minutes/seconds, fix type, satellites, HDOP, altitude, speed, heading, Copy, and links to OpenStreetMap and Google Maps.
- `/api/status` adds `dev` (imu, ina, ads, oled, mag, magCal, magDist, padOn, pi = seconds since the last Pi packet) and gnss `alt`, `hdop`, `age`.

## New in 2.8.1

- Debug › GNSS says why it is empty: GNSS reading off (J10 header use is not "GNSS module"), set but not restarted yet, listening with nothing valid yet, or receiving (baud, satellites, fix). `/api/status` gnss has `run` and `baud`.

## New in 2.8.0: compass

- **QMC5883L compass** (the one on the Matek M8Q-5883 GNSS module, I2C 0x0D) on the carrier's I2C bus. Heading on the Status tab, a compass card on the Map tab, and the rover arrow on the map follows the compass once it is calibrated (before that, the GNSS course). `GET /api/compass`, and `hdg` / `hdgOk` in `/api/status`.
- **Calibration** on the Map tab: Calibrate, turn the rover slowly through one or two full circles on level ground, Finish. Stored in the settings; Clear forgets it. `POST /api/compass/cal action=start|finish|cancel|clear`.
- **Settings › Compass:** mounting (direction of the arrow on the module), upside down, declination (Slovenia about +5°).
- The heading is marked unreliable when the field differs more than 25 % from the calibrated one (steel, motor current, magnets nearby). No tilt compensation: on slopes the heading is off by roughly the tilt angle.
- The Pi telemetry packet is unchanged; the Pi can read the heading from `/api/status`.
- Settings from 2.6.x and 2.7.x are kept. Same flash layout: the web update is enough.

**Wiring on the carrier:** 5V and G to J18 pins 19 and 20, TX to J10 pin 2, CL and DA to the spare I2C connector J20 pins 3 (SCL) and 4 (SDA). RX stays unconnected. On a bare ESP32 board for bench tests: DA to GPIO 47 (header pin 25), CL to GPIO 48 (header pin 24), TX to GPIO 42 (header pin 29). Mount it at least 10-15 cm away from the motors, motor cables, battery cables and steel, on a plastic or aluminium mast, arrow pointing forward, flat.

## New in 2.7.0

- **Keyboard driving (Drive tab):** W A S D or arrows. Hold Shift for full speed, hold Space to brake, keys 1 2 3 pick the speed (Slow 25 %, Normal 50 %, Fast 100 %). The speed buttons on the Drive tab set the same limit for the on-screen joystick too. If the browser window loses focus with a key held, the rover stops. Ctrl is not used, because Ctrl+W closes the browser tab.
- **Gamepad or joystick on the laptop:** the Drive tab reads a gamepad or joystick plugged into the computer (USB or Bluetooth) through the browser and sends it like the on-screen joystick. Gamepad: left stick throttle, right stick steering, hold LB to drive, RT boost to full, B brakes, Start arms, Back disarms. Joystick: stick drives, hold the trigger to drive. Works in Edge and Chrome over plain http (some Firefox versions only allow gamepads on https).
- **Gentler reversing and stopping** (Settings › Driving):
  - *Pause before reversing* (default 400 ms, was a fixed 150 ms).
  - *Reverse only once the wheels have stopped* (default on): with the wheel-speed pulses wired, the direction pin only flips once both wheels on that side have stopped (at most 3 s wait). Flipping while they still turn is plugging: a current spike in the controller and a jolt through the frame and the axle clamps.
  - *Stick released: brake only once slow* (default on): the controllers' brake shorts the motor windings, which is harsh at speed. It now comes on below 15 % of top speed (without wheel pulses: after the reverse pause). A requested brake (Space, pad B, failsafe, gamepad dead-man, low battery) is still immediate.
- **Access settings in one place:** the web password and "Pi commands must be signed" are now only on the Access tab, no longer also under Settings.
- `POST /api/drive` takes `b=1` for brake held.
- Settings from 2.6.x are kept; the new ones start at their defaults. Same flash layout: the web update is enough, no erase.

## New in 2.6.6

- **More internal RAM free:**
  - Bluetooth now starts only while a gamepad is paired or being paired, and stops again when you forget the pad or a pairing attempt runs out. The console prints the free internal RAM each time it starts or stops.
  - Every allocation of 512 bytes or more goes to the 8 MB PSRAM instead of the internal RAM, along with the telemetry buffer. Wi-Fi, Ethernet, Bluetooth, the task stacks and the drivers still use internal RAM.

## New in 2.6.5

- **System view** (Debug tab › System, or `GET /api/system`), the closest thing to `top` and `free` on the ESP32:
  - every FreeRTOS task with core, priority, state, CPU share over the last 2 s, and the least stack it ever had free (red when low)
  - processor load per core (core 1 runs only the control loop)
  - internal RAM and PSRAM: free now, lowest ever, largest block
  - program size, uptime, last restart reason, power-ups, chip temperature, ESP-IDF and Arduino core versions
  - the crash dump saved by the last panic, with its task, address and backtrace; download it (ELF) or erase it
- There's no SSH: the ESP32 runs FreeRTOS, not Linux. Log in to the Pi for a shell.

## New in 2.6.4

- **Logging can be switched off:** Settings › Logging › Log storage › Off. Nothing is written to flash or the card; the Debug tab still works.
- **Telemetry only while armed by default.** A rover standing on the bench writes nothing but the occasional event. "Record telemetry while parked" brings back the once-a-second record.
- The Log tab shows the logging mode. Your settings are kept.

## New in 2.6.3

- **No more false "found" chips on a bare board:** without the carrier's pull-ups the I²C bus can look like a chip answered. The MCP23017s are now confirmed by writing a register and reading it back, and the ADS1115s by their reset values, so a bare board no longer logs "expansion MCP23017 found" and "panel found / Panel missing" every 5 s.
- The event log says "UDP secret created" the first time instead of "renewed".

## New in 2.6.2

- **Logs work on a board still on the old flash layout** (2.6 installed through the web page from 2.5): they use the old 1.5 MB area, and the Log tab says to install over USB with Erase Flash for the full 9.8 MB. Log sizes now follow the area's size.
- The Log tab shows how many hours of telemetry the area can hold, and whether PSRAM was found.

## New in 2.6.1

- **Debug tab** with live views: the USB console; the Pi UDP link (every packet decoded, refused packets with the reason, telemetry going back); raw GNSS sentences with bad checksums marked; I²C failures plus a bus scan that names each chip and shows which expected ones are missing; and the RC receiver's 14 channels. The busy views only record while the tab is open. Each view keeps its last 300 lines and can be downloaded. API: `GET /api/debug?ch=con|pi|gnss|i2c|rc&since=N`, admin level.
- **Phone layout fixed:** the tab bar no longer squeezes together, and the aux table becomes one block per output on narrow screens. Every tab is checked at 390 px wide.

## New in 2.6

**Install 2.6 once over USB with "Erase flash" first** (the flash layout changed to use the board's full 16 MB and its 8 MB PSRAM). Settings, counters and logs start fresh. After that, web updates work again.

- **48 V pack, 36 V motors:** defaults for the 13S 17.5 Ah pack, max duty 0.60, current limit 24 A. New setting **Motor rated voltage** (36 V): wheel output is capped at motor voltage ÷ battery voltage (0.66 on a full 54.6 V pack), so the motors never see more than 36 V on average.
- **J10 header use** (Settings › Power, after restart): *Off* for the 1-0-2 main switch, *Pololu power switch*, or *GNSS module*. GPIO 42 is only ever an input, except the 100 ms Pololu OFF pulse, and that pulse is refused if anything drives the line (fault "J10 setting mismatch").
- **1-0-2 switch shutdown:** hold the panel button 3 s (or Power › Shut down): the Pi powers off, the contactor opens, logs are saved, then the OLED shows **SAFE TO SWITCH OFF**, the green lamp stays on and the buzzer beeps twice. A short press then restarts instead.
- **Aux output names** and per-channel options (on at power-up, Pi may switch, off at battery cutoff) on the Power tab. Names show everywhere and on a new OLED screen. `POST /api/aux` takes `name=` too. Channels 0 (contactor) and 1 (Pi) keep their safety roles.
- **Network tab:** Ethernet static or DHCP; Wi-Fi off, hotspot, join a network, or join with hotspot fallback; transmit power; device name (`rover.local` by mDNS); UDP and web ports. Changes are **tested for 2 minutes** and go back unless you click Keep. Lost: hold the panel button 10 s while switching on, or type `net reset` on the USB console.
- **Clock:** set from the browser, internet time (when joined to a network) or GNSS, so logs have real dates.
- **Logs:** event log, telemetry black box (10/s armed, 1/s otherwise, about 3 h of driving in internal flash) and crash captures (the 60 s before every serious fault, 50/s). Stored in internal flash, on the microSD card, or both. Downloads on the Log tab, plus a **support bundle**: one JSON file with settings (no passwords), counters, events, the last 10 minutes, crash captures, I²C scan and console output.
- **API keys** (read, drive, admin; up to 8) and the web password; 10 wrong attempts block an address for 5 minutes. With no password and no keys, access stays open and a red bar says so.
- **API docs on the rover** at `/docs`, built from the firmware's own tables, plus `/api/openapi.json`.
- **Live WebSocket** on port 81 (`/ws`), status 10 times a second. The web page uses it and falls back to polling.
- **UDP protocol v3** (replaced by v4 in 2.12.0): optional signed commands (HMAC-SHA256 with a UDP secret, for the Pi link over Wi-Fi) and GNSS and gamepad fields in telemetry. Version 2 still works.
- **GNSS on J10:** NMEA at any common baud rate, map tab (OpenStreetMap when the phone has internet, a grid otherwise), track, home point, geofence of 3-16 corners: leaving it slows the rover or stops it once (Settings › GNSS).
- **Xbox Wireless Controller** over Bluetooth LE (Drive tab › Pair). Standalone mode: left stick throttle, right stick steering, **hold LB to drive**, hold A 1 s to arm, B disarms, X light bar, Y slow mode, RT boost. Link loss stops the rover within about half a second. PlayStation pads use Bluetooth Classic, which the ESP32-S3 doesn't have: pair them to the Pi and run `rover_link.py gamepad`.
- **Keyboard driving** on the Drive tab: arrow keys or WASD, space stops.
- **USB console commands:** `help`, `status`, `net show`, `net reset`, `wifi`, `access reset`, `restart`.
- **Quieter console:** a missing I²C chip is reported once when found, not every 5 s.
- **NTC B value** setting (3950 default; a 10 k B3950 probe reads about 33.6 kΩ in ice water).

## What's new in v2

- **FreeRTOS tasks:** control loop alone on core 1 at exactly 100 Hz with a 1 s watchdog; sensors, network, system and web on core 0.
- **Three modes** from the front panel switch: Standalone (web joystick), RC, Pi. RC CH6 overrides in any mode, the RC arm switch stops in any mode.
- **Per-wheel speed control** (PI loop on the speed pulses), slip and stall detection, turn-in-place cap.
- **INA228 or INA226** battery current, power, state of charge and energy; ADC divider as backup.
- **MPU-6050/6500** tilt cut-off, IMU data sent to the Pi.
- **ADS1115** with four NTCs: controller and battery temperatures, power halved at 80 °C, stop at 90 °C.
- **Front panel:** power button with power latch, mode switch, E-stop, OLED, two LEDs, buzzer.
- **Aux power switching** for the motor contactor, Pi, LiDAR, light bar and two spare channels.
- **Orderly shutdown:** the Pi is told to power off, counters are saved, then the latch releases.
- **Work-time counter**, driving time, odometer, energy, power cycles, E-stops, and a 32-entry fault log, all kept in flash.
- **Web UI** at http://192.168.50.10: status, joystick, power switches, settings, log, firmware upload.

Every I²C device is optional: anything missing shows as a fault and is retried every 5 s, so you can bench test the bare board.

## New in 2.1

- **Wi-Fi hotspot:** the ESP32 opens its own network, so you can drive from a phone with no Pi or router. Name `Rover-XXXX` (from the chip ID, printed in the serial log), default password `MyRobot123!` (set in `config.h` as `AP_DEFAULT_PASS`, used on first boot or after a flash erase). Both are on the panel's System screen and can be changed in Settings (applies after a restart). Web UI at http://192.168.4.1 over Wi-Fi, http://192.168.50.10 over Ethernet.
- **Pololu power switch:** GPIO 42 drives the Pololu Big Pushbutton Power Switch's OFF pin (a high pulse switches off). Set `POWER_LATCH_POLOLU 0` in `config.h` for a self-built latch that GPIO 42 holds high.
- **MCP23017 address:** (2.5: now fixed at 0x20, see below.)
- Settings layout changed: settings saved by 2.0 are reset to defaults once.

## New in 2.5: carrier board Rev 3 and power board PDB-1

- **OFF button** on MCP23017 #1 **GPA5** (carrier SW2, or a panel button on J12 OFF): hold **1 s** for the orderly shutdown (Pi first, then counters, then the Pololu latch), **10 s** forces power off. The ON button is wired straight to the Pololu A pin.
- **Second ADS1115 at 0x49:** four analog inputs AN0-AN3 on carrier J19 (0-3.3 V, 1 k + 100 nF filter on the board). Read every 400 ms, shown on the Power tab and in `/api/status` as `an` (volts, or `null` when the chip isn't fitted).
- **Expansion MCP23017 at 0x21:** 16 pins on carrier J18 (A0-A7, B0-B7). All inputs with pull-ups by default. Setting **Expansion › pins as inputs** is a bit mask (bit 0 = A0 ... bit 15 = B7, 1 = input; A7 and B7 are always outputs); pins set as outputs can be switched on the Power tab or with `POST /api/exp pin=0..15 on=0|1`. `/api/status` reports `exp: {in, dir, out}`. The panel chip search skips 0x21, so it can never be mistaken for the panel.
- **Panel lamps:** the green and red indicators now also drive the 22 mm panel lamps through transistors on the carrier (J12 LAMP_G, LAMP_R, lamp + = 5 V). The on-board LEDs D5/D6 show the same, so the board works with no panel connected.
- **Contactor and precharge power** now come through the E-stop loop on the power board, so the E-stop drops both coils in hardware. **The E-stop must be a 2NC type:** NC 1 in the PDB J3 loop, NC 2 to carrier J7. The firmware sees NC 2, drops the outputs and restarts with the precharge step after release. With only the loop wired, releasing the E-stop would close the contactor at once without precharge.
- GPIO 21 (E-stop input) also reaches the RGB LED on the Waveshare board, so that LED may change colour when the E-stop is pressed. Harmless.
- **Expander outputs cleared at boot:** the first thing `setup()` does is free the I2C bus (9 clocks, in case a reset hit mid-transfer) and write 0 to both MCP23017 output latches, with retries. An ESP32 software, watchdog or brownout reset doesn't reset the expanders, so they would otherwise keep the contactor on for the ~0.3 s until the firmware got to them.
- **Panel chip at 0x20 only:** the address search is gone, so another I2C device (a PCF8574 LCD backpack at 0x27, say) can never be driven as the panel. A loose MCP23017 module used for bench tests needs its address jumpers set to 0x20.
- **Expansion A7 and B7 are always outputs (J18 pins 10 and 18), driven low unless switched on:** current MCP23017 chips can't use GPA7/GPB7 as inputs, so the firmware ignores the input bit for those two pins. Don't connect anything that drives these two pins.
- **`pwmInvert` removed:** with inverted PWM, the low level the pins sit at during an ESP32 reset would mean full throttle. PWM is now always active-high (ZS-X11H default).
- Settings layout changed (new `expDir`): settings saved by 2.4 are reset to defaults once. Note your battery and controller settings before updating.

## New in 2.4: pin map for the Waveshare ESP32-S3-ETH

The Waveshare board doesn't bring GPIO 4-8 out to its header (4-7 go to the TF card slot), so the motor outputs moved:

| Signal | GPIO | Header pin |
|---|---|---|
| PWM FL, RL, FR, RR | 38, 39, 40, 41 | 34, 32, 31, 30 |
| DIR left, right | 3, 44 | 14, 19 |
| BRAKE left, right | 45, 46 | 27, 26 |
| Speed FL, RL, FR, RR | 15, 16, 17, 18 | 12, 9, 7, 10 |
| Battery divider | 1 | 16 |
| i-BUS | 2 | 15 |
| E-stop | 21 | 6 |
| Pololu OFF | 42 | 29 |
| I²C SDA, SCL | 47, 48 | 25, 24 |
| 5 V in (VSYS), 3V3 out, GND | | 2, 5, 3 |

- **GPIO 3, 45 and 46 are strapping pins.** They are used as outputs only and each needs a **10 k pull-down**: GPIO 45 or 46 held high at reset stops the board from booting.
- **Buzzer:** now an **active** 5 V buzzer on MCP23017 **GPA6** through an NPN transistor (1 k base resistor). GPIO 8 isn't on the header.
- Header pin numbers count like a Raspberry Pi Pico: 1-20 down the VBUS side, 21-40 back up the other side.

## New in 2.3: battery current limit

- **Battery current limit** (Settings, Battery, default 30 A, 0 = off). When the pack current measured by the INA228 goes over it, all four wheels are scaled back together (down within about 0.2 s, back up over about a second), so the pack's BMS never trips. A BMS trip would switch off the ESP32 and the Pi as well. Set it a little below the BMS's continuous rating. The panel and web UI show "Current limit" while it acts.
- **Shunt direction:** the current must read positive while driving. Wire INA IN+ to the battery side of the shunt and IN- to the load side; if the web UI shows negative amps while the wheels spin, swap the two sense wires.

## New in 2.2: 36 V battery

- **Defaults are now for a 36 V (10S) Li-ion e-bike pack:** 10 cells, Li-ion state-of-charge curve, 20 Ah, warn 3.45 V, cutoff 3.30 V, resume 3.50 V per cell, backup divider ratio 21. Settings from 2.1 are reset once. For the 6S LiPo set cells 6, cell type 0, capacity 12000, warn 3.60, cutoff 3.50, resume 3.70.
- **INA228 support:** the firmware detects an INA228 (up to 85 V) or an INA226 (36 V, 6S only) at 0x40. With a 10S pack it prints a warning if it finds an INA226.
- **Precharge before the contactor:** when the motors are switched on, MCP23017 GPA7 turns precharge on for 1.5 s (a relay in 2.2; the BDB-1 MOSFET circuit now), then the contactor closes, then precharge turns off. The panel's System screen shows `Mp` while precharging, and the web UI shows "precharging".

## Power wiring (48 V, 13S pack)

The drawing below still shows the original 36 V plan; with the 48 V pack the path is the same. The BDB-1 surge diode D4 (SMCJ43A) must be removed or replaced by an SMCJ58A, and the main switch is a 1-0-2 switch on PDB-1 J2 instead of the Pololu.


```
Battery + ── MIDI 50 A ── isolator ── shunt (INA228) ──┬── contactor ── BDB-1 J1 stud (BUS) ── F1-F4 15 A ── 4 x ZS-X11H (14 AWG)
                                                       └── 10 A inline ── BDB-1 J3 ──┬── F5 7.5 A ── J15 ── 12 V converter ── Pololu ── 12 V logic bus
                                                                                     └── F6 2 A ── MOSFET precharge (2 x 22 ohm) ── BUS
Battery - ──────────────────────────────────────────── BDB-1 J2 stud ── controllers' and converter's minus
```

- **Main path in 10 AWG** with M5 ring lugs: battery, MIDI fuse, isolator, shunt, contactor, BDB-1 studs (max 2.4 Nm).
- **Shunt right after the isolator**, before the split, so it measures everything. INA228 VBUS to the battery side of the shunt.
- **Battery board BDB-1** (see its README): one 58 V MINI fuse per controller, the 12 V converter feed, the precharge circuit and the battery-sense output for carrier J9. Only 58 V fuses (Littelfuse 0997) on this side: ordinary blade fuses are 32 V.
- **12 V converter: 20-60 V input, 12 V 10 A output, non-isolated** (its input and output minus are common). Everything on the logic side runs from it. It draws a few mA even when the rover is off: open the isolator for storage.
- **Contactor:** sealed DC type with a 12 V coil, contacts rated 48 V or more. If the main terminals are marked + and -, + goes to the battery side. Coil from PDB-1 J10 (CONT).
- **Precharge:** PDB-1 J11 + (PRE) to BDB-1 J5. A MOSFET on BDB-1 connects the bus to the battery through 44 ohm for 1.5 s, then the contactor closes. Check once that the bus reaches 90 % of battery voltage by the end of precharge (BDB-1 README, first power-up step 5); if not, raise `PRECHARGE_MS`.
- **E-stop:** the PDB-1 J3 loop removes power from both the contactor coil and the precharge output in hardware.
- **Backup divider:** 200 k from the battery (after the isolator) to GPIO 1, 10 k from GPIO 1 to GND, 100 nF across the 10 k. Ratio 21, safe up to about 65 V.
- **Pack:** 36 V (10S) with a BMS rated at least 30 A continuous. Charge only above 0 C, so bring it indoors to charge in winter.

## Files

| File | Contents |
|---|---|
| `src/config.h` | Pins, I²C addresses, network, timing. Change pins here |
| `src/settings.*` | Bench settings: flash storage and JSON (`settings.cpp`); table, defaults, upgrades and value checks (`settings_core.cpp`, tested) |
| `src/state.*` | Shared data between tasks (one lock, copied out) |
| `src/types.h`, `src/names.*` | Modes, states, fault bits and their names (no Arduino; also used by the tests) |
| `src/control.cpp` | Control task: modes, arming, safety, speed control, outputs, loop timing |
| `src/drive_logic.*` | Stick mixing, speed ramp, gentle reversing, soft brake (no Arduino; tested) |
| `src/sensors.cpp` | Sensor task: IMU, INA228/INA226, ADS1115, panel inputs |
| `src/system.cpp` | System task: aux power, panel, buzzer, shutdown, SoC, counters, fault log |
| `src/web.cpp`, `web_page.h`, `docs_page.h` | Web task: API, access levels, the web page and the API docs page |
| `src/pages_gz.h`, `tools/gzip_pages.py` | The two pages gzipped at build time (generated, don't edit) |
| `src/net.*` | Network: Ethernet, Wi-Fi modes, test-then-keep, mDNS, Pi link (UDP protocol v4) |
| `src/logstore.cpp` | Log task: events, telemetry black box, crash captures, flash budgets, SD card folders |
| `src/logexport.cpp` | Log downloads, file list, storage status, support bundle |
| `src/telrec.*` | Recorder record and CSV format (no Arduino; tested) |
| `src/sdcard.*` | microSD card through SdFat: FAT16, FAT32, exFAT |
| `src/console_tee.cpp` | USB console copy for the support bundle and the Debug tab |
| `src/live.*` | Live data list (Debug tab, `/api/live`) |
| `src/keys.*` | API keys (hashed) |
| `src/gnss.*` | GNSS reader on J10, home point, geofence, track |
| `src/nmea.*` | NMEA sentence parser (no Arduino; tested) |
| `src/pkcheck.*`, `src/protocol.h` | Pi UDP protocol v4: layouts, packet checks (CRC, signature, replay, peer), sealing (no Arduino; tested) |
| `src/ibus.h` | i-BUS receiver parser (tested) and serial port |
| `src/pad.*` | Xbox Wireless Controller over Bluetooth LE |
| `src/ws.*` | Live status WebSocket (port 81) |
| `src/console.cpp` | USB console commands |
| `partitions.csv` | 16 MB flash layout: two 3 MB program slots, 9.8 MB logs, core dump |
| `src/drivers/` | Register-level drivers, no external libraries |
| `test/host/` | PC unit tests with fuzzing; `test/host/run_tests.sh` |
| `tools/rover_link.py`, `tools/rover_proto.py` | Pi side reference client: monitor, json, config, events, why, drive, teleop, gamepad, aux, action, gnss, shutdown agent |
| `tools/rover_sim.py` | Simulated ESP32 (protocol v4) for developing the Pi software without the rover |
| `docs/PROTOCOL.md` | The Pi link protocol, complete (tables generated by `tools/gen_protocol_tables.py`) |
| `test/proto/` | Protocol cross test (firmware vs Python) and client-against-simulator test |
| `tools/rover-agent.service` | systemd unit for the shutdown agent |

## Build and flash

**Without a toolchain:** flash `firmware.factory.bin` (the "usb-flash-at-0x0" file) at address 0x0 with Espressif's web flasher (https://espressif.github.io/esptool-js/, Chrome or Edge). Click **Erase Flash** first when the release notes say the flash layout changed (2.6 does). On Linux, add yourself to the `dialout` group if the port won't open.

**With PlatformIO:** open the folder in VS Code with the PlatformIO extension and press Upload (USB). `partitions.csv` holds the 16 MB layout.

**Updates afterwards:** Firmware tab in the web page, with `firmware.bin` (the "web-update" file).

The only external library is NimBLE-Arduino (Bluetooth LE for the gamepad), fetched by PlatformIO.

## Wiring notes

- **Speed pulse outputs are 5 V:** 10 k from the controller's S pin to the ESP32 pin, 20 k from the pin to GND.
- **ZS-X11H small 4-pin header (G, S, 5, P):** use it for the ESP32 link.
  - **P** = PWM speed input, from the ESP32 PWM pin. Accepts 2.5-5 V amplitude, so 3.3 V is fine; the firmware uses 10 kHz.
  - **S** = speed pulse output, through the 10 k / 20 k divider to the ESP32 speed pin. If a board has no S pad, take the motor's Hall A wire instead.
  - **G** = ground, common with the ESP32. Leave **5** unconnected.
  - **Turn the blue speed potentiometer fully to minimum** (counter-clockwise) and set the PWM jumper or solder bridge as your board's version requires. Otherwise the wheel can run without a command.
  - Direction (Z/F) and brake go to the screw terminals; both react to a high signal.
- **E-stop (2NC):** one NC contact between GPIO 21 and GND, the other in the 12 V feed to the contactor and precharge relay coils, so the E-stop works without the ESP32.
- **Main switch (2.6): a 1-0-2 switch on PDB-1 J2**, J10 header use = Off. Shut down with a 3 s button press, then switch off when the display says so.
- **Pololu Big Pushbutton (older builds):** J10 header use = Pololu. It sits after the 12 V converter and feeds only the 12 V logic bus; the motor current never goes through it. Panel button to the Pololu **A** pin; the same button through a **1N5819** to MCP23017 GPA0; GPIO 42 (J10 pin 2) to the Pololu **OFF** pin with the carrier's 10 k pull-down.
- **GNSS + compass module (Matek M8Q-5883):** 5V to J18 pin 19, G to J18 pin 20, TX to J10 pin 2 (J10 pins 1 and 3 empty), CL to J20 pin 3 (SCL), DA to J20 pin 4 (SDA); J20 pins 1 (GND) and 2 (3V3) empty. Module RX unconnected. J10 header use = GNSS module, then restart. Keep the I2C wires under about 50 cm. Antenna on top, with a clear view of the sky, at least 10 cm from the Pi, the LiDAR and the ESP32, and 15 cm or more from motors, power cables and steel for the compass.
- **microSD card:** the slot on the Waveshare board (SPI on GPIO 4-7). FAT32, 4-32 GB; a "high endurance" card lasts longest.
- **IMU orientation:** X forward, Y left, Z up. Keep the rover still for 1 s at power-up while the gyro calibrates.
- **INA226 bus voltage is limited to 36 V.** Use an INA228 with the 36 V or 48 V pack; the INA226 is only for 6S.
- **Pin map:** see "New in 2.4". Change pins only in `config.h`.

## First test, step by step

All four wheels off the ground.

1. **USB for the console, 5 V on J11 for the carrier.** On USB alone only the ESP32 is powered; the carrier's 5 V side stays off. Serial monitor at 115200 (`tio /dev/ttyACM0`): each task reports its devices, then a status line every second. Type `help` for the console commands. A bare board shows ESTOP until GPIO 21 is connected to GND (the E-stop's closed contact).
2. **Web UI.** Over Ethernet: laptop at 192.168.50.1/24, open http://192.168.50.10. Over Wi-Fi: join `Rover-XXXX` with `MyRobot123!`, open http://192.168.4.1. Without a panel, pick the mode on the Drive tab.
3. **Access.** Set a web password on the Access tab (the red bar goes away). Create a Drive key for the Pi if it will use the HTTP API.
4. **Settings.** Check the Battery group (13 cells, 17,500 mAh, 24 A) and Driving (max duty 0.60, motor 36 V). Save, restart, and check the values stayed.
5. **Standalone driving.** Mode Standalone, Arm, then drag the joystick gently. Fix direction, brake and PWM settings until forward is forward on both sides and Disarm stops the wheels at once.
6. **Stall check.** If the speed wires aren't connected yet, switch "Stall detection" off, or every wheel will report a stall after 1.5 s.
7. **RC.** Mode RC, arm switch off then on, drive with the right stick. Switch the transmitter off: state goes FAILSAFE.
8. **Pi.** Mode Pi, then on the Pi `python3 rover_link.py teleop`, press e to enable. Unplug Ethernet: FAILSAFE within 0.3 s; plug it back: `why` says the enable must go off and on again.
9. **Gamepad.** Drive tab › Pair gamepad, hold the Xbox pad's pair button. Standalone mode, hold A 1 s to arm, hold LB and push the left stick. Let go of LB: the wheels brake. Switch the pad off while driving: FAILSAFE within about half a second.
10. **GNSS.** J10 header use = GNSS module, restart. The Map tab shows the fix within a few minutes outdoors. Set home, draw a geofence, drive out of it slowly and check it slows or stops as set.
11. **Logs.** Log tab › Support bundle downloads and opens. Choose the SD card in Settings › Logging and check files appear under /rover/.
12. **Speed control.** Measure pulses per revolution (mark a tyre, 10 turns) and top speed, enter both, enable speed control, then tune Kp and Ki.
13. **Shutdown.** Install the agent on the Pi, hold the panel button 3 s, watch the Pi power off, then the display shows SAFE TO SWITCH OFF (or the Pololu releases, with J10 = Pololu).

## Pi tool

```
python3 tools/rover_link.py monitor
python3 tools/rover_link.py why                # why the Pi can't drive right now
python3 tools/rover_link.py drive 0.3 0.3 -s 2 # m/s per side for 2 s (--norm: -1..1)
python3 tools/rover_link.py teleop --max 0.3
python3 tools/rover_link.py gamepad            # PlayStation or other pad paired to the Pi (needs python3-evdev)
python3 tools/rover_link.py aux LiDAR on       # by the name set on the Power tab, or the channel number
python3 tools/rover_link.py action beep        # shutdown, restart, beep, reset-odom, set-home, clear-home
python3 tools/rover_link.py gnss
python3 tools/rover_link.py json               # every telemetry packet as JSON
python3 tools/rover_link.py agent
python3 tools/rover_sim.py                     # a simulated rover on this computer (then ROVER_IP=127.0.0.1)
```

Set `ROVER_IP` if the ESP32 isn't at 192.168.50.10 and `ROVER_UDP_SECRET` (or `--secret`) when signed UDP commands are switched on. The protocol: `docs/PROTOCOL.md`.

Full API reference: open http://192.168.50.10/docs on the rover.
