# Rover firmware 2.6: feature plan

Nov 28, 2026 · @Tilen Rihtarsic

## Summary

Version 2.6 adds names for the aux outputs, full network settings, gamepad control, GNSS position, downloadable logs, built-in API docs and API keys. It also brings in the 48 V and 1-0-2 switch changes we already agreed on. It is built as firmware 2.6.0, with the recommendations below taken as the decisions. It compiles cleanly and its web page was checked in a browser, but it hasn't run on the rover yet.

| Decision | Recommendation | Why |
| --- | --- | --- |
| Which gamepad | Xbox Wireless Controller, paired straight to the ESP32 | The ESP32-S3 only has Bluetooth LE. PlayStation pads use Bluetooth Classic, so they can only work through the Pi. |
| Wi-Fi | Keep the rover's own hotspot as the default, and add an option to join your home Wi-Fi with the hotspot as fallback | Fixed Wi-Fi settings that turn out wrong would otherwise lock you out |
| Carrier header J10: Pololu or GNSS | GNSS, since you're using the 1-0-2 switch | Both use the same pin (GPIO 42), so it's one or the other. A setting picks which. |
| Where logs live | Internal flash, SD card, or both (a setting). Start with internal flash; add a card when you want long logs. | Internal flash needs nothing plugged in. A card holds far more and you can read it on a laptop. |
| API keys | Three levels: read, drive, admin | The Pi only needs to drive. A dashboard only needs to read. |

"Keys" in the request is read here as API keys, the passwords that programs use to talk to the rover. If you meant something else, such as gamepad button mapping, say so.

Everything is in one release, 2.6.0. It needs one USB flash with Erase Flash first, because the flash layout changed; web updates work again after that.

## Aux output names

Each of the six switched outputs gets a name of up to 15 characters, set in Settings. Every other screen and the API use that name. The channel number stays fixed, so the Pi and API clients keep working after a rename.

| Channel | Power board output | Name today | Role (fixed in firmware) |
| --- | --- | --- | --- |
| 0 | J10 CONT | Motor contactor | Motor power with precharge and safety interlocks. Renaming doesn't change what it does. |
| 1 | J12 PI | Raspberry Pi | Kept on during the shutdown wait. The Pi can't switch itself off. |
| 2 | J13 LIDAR | LiDAR | General output, the Pi may switch it |
| 3 | J14 LIGHT | Light bar | General output, the RC light switch drives it |
| 4 | J15 AUX1 | Aux 1 | General output, the Pi may switch it |
| 5 | J16 AUX2 | Aux 2 | General output, the Pi may switch it |

- **Where names show:** the Power tab buttons, a new OLED screen listing all six with their state, `/api/status`, the log export, and the API docs page.
- **New per-channel settings:** on at boot (replaces today's bit mask), whether the Pi may switch it, and whether it switches off when the battery is low. Channels 0 and 1 keep their safety roles whatever is set.
- **API:** `POST /api/aux` takes the channel number (`ch=2`) or the name (`name=LiDAR`). `GET /api/aux` lists number, name, state and permissions.
- **Pi tool:** `rover_link.py aux lidar on` reads the names from the rover, so a renamed channel works by its new name.

## Network settings

Ethernet and Wi-Fi become fully configurable from a new Network tab. A recovery path means a wrong setting can never lock you out. Today the Ethernet address is fixed in the code at 192.168.50.10, and Wi-Fi can only be the rover's own hotspot.

**Ethernet** (the cable to the Pi)

| Setting | Default | Options |
| --- | --- | --- |
| Address mode | Static | Static, or automatic (DHCP) for plugging into a home router |
| IP address / mask / gateway | 192.168.50.10 / 255.255.255.0 / 192.168.50.1 | Any |
| DNS server | none | Only needed for internet time |

**Wi-Fi**

| Setting | Default | Options |
| --- | --- | --- |
| Mode | Hotspot | Off · Hotspot · Join a network · Join, with hotspot as fallback |
| Hotspot name / password / channel | Rover-XXXX / <redacted> / 6 | Name, password of 8+ characters, channel 1–13 |
| Network to join | none | Network name and password, DHCP or static address |
| Fallback delay | 20 s | How long to try joining before opening the hotspot instead |
| Transmit power | full | Lower it if the rover sits next to the Pi's Wi-Fi |

**Shared**

- **Device name** `rover` (changeable), so `http://rover.local` works on laptops and phones on the same network without knowing the address.
- **UDP port** for the Pi link (9000) and **web port** (80) become settings.
- **Time:** the clock is set from your browser each time the web page opens, or from the internet when joined to a network. Log entries then carry real dates instead of seconds since power-up.

**Lock-out protection**

1. Network changes are applied with a **Test** button first. The rover tries the new settings for 2 minutes and returns to the old ones unless you click **Keep**.
2. Hold the panel button for 10 s at power-up to reset only the network settings to the defaults above.
3. Over USB, the console accepts `net reset` and `net show`.

## Gamepad and other ways to drive

The recommended choice is an Xbox Wireless Controller paired straight to the ESP32. PlayStation controllers can still be used, but only through the Pi. The [ESP32-S3 supports Bluetooth LE only, not Classic](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/ble/overview.html), and DualShock 4 and DualSense pads [only talk Classic](https://bluepad32.readthedocs.io/en/latest/FAQ/). Xbox Wireless Controllers on current controller firmware also speak BLE, and the firmware reads them through the NimBLE Bluetooth stack.

| Way to drive | Hardware | Rough range | In 2.5 | Best for |
| --- | --- | --- | --- | --- |
| RC transmitter (i-BUS) | FlySky receiver, already planned | Hundreds of metres | Yes | Safety override, driving far away |
| Web joystick | Phone or laptop on the rover's Wi-Fi | 30–50 m | Yes | Bench tests, short moves |
| Pi over UDP | Pi on Ethernet | Any, via the Pi's own link | Yes | Autonomy, teleop from a laptop |
| **Xbox pad, direct** | Xbox Wireless Controller, about €50–60 | About 10 m | New | Driving nearby, no phone needed |
| PlayStation pad via Pi | DS4 or DualSense paired to the Pi | About 10 m | New, Pi side only | If you already own one |
| Keyboard in the web page | Laptop | Same as Wi-Fi | New, small | Desk testing: arrow keys, space to stop |
| Hand remote, ESP-NOW | Second ESP32 with a joystick, battery and E-stop | 100 m or more | Idea only | A custom remote later, if RC isn't wanted |

**How the Xbox pad works on the rover**

- **Pairing:** click **Pair gamepad** on the Drive tab, then hold the pad's pair button. The rover remembers that one pad and ignores all others.
- **Controls:** left stick throttle, right stick steering. Hold **LB** to drive: let go and the rover brakes (dead-man button). **A** held for 1 s arms, **B** disarms at once, **X** light bar, **Y** toggles slow mode, **RT** gives a boost above the normal speed limit.
- **Feedback:** the pad rumbles on a fault, low battery or link loss.
- **Safety:** losing the Bluetooth link stops the rover within about half a second (supervision timeout 400 ms, and the pad may raise it to 600 ms at most). The E-stop and the RC override always win.
- **Radio:** Wi-Fi and Bluetooth share the ESP32's one 2.4 GHz radio. The web joystick may feel a little slower while a pad is connected. Ethernet to the Pi is not affected.

**PlayStation pad through the Pi:** a new `rover_link.py gamepad` command reads any pad Linux recognises (DS4, DualSense, Switch Pro, Xbox over USB) and sends the same drive commands as teleop. The ESP32 sees it as Pi control, so the Pi's failsafe rules apply.

**Which control source wins**

Only one source drives at a time. The panel mode switch picks the main source, and the overrides in the diagram below sit on top of it.

&#91;embedded content: control sources · mode switch, RC override, safety gate\]

Every source passes through the same safety gate. A new source like the Xbox pad gets the same stop rules as RC and the Pi, plus its own dead-man button.

## GNSS position

A u-blox M10 GNSS module connects to carrier header J10 with a plain cable, with no board change. J10 was the Pololu header, and a setting picks what it's used for. Both uses need GPIO 42, so it's Pololu or GNSS, never both.

| Setting "J10 header use" | Pin 1 | Pin 2 (GPIO 42) | Pin 3 |
| --- | --- | --- | --- |
| Off (default) | not used | not used | GND |
| Pololu power switch | Pololu A (button sense) | Output to the Pololu OFF pin | GND |
| GNSS | not used | Input from the GNSS TX wire | GND |

**Protection against a wrong setting:** in GNSS or Off mode the firmware never drives pin 2. In Pololu mode it first listens to pin 2 for 2 s at power-up. If it hears GNSS data there, it won't drive the pin and shows the fault "J10 setting doesn't match what's connected", so a GNSS module can't be damaged by the wrong setting.

**Wiring**

| GNSS wire | Goes to | Note |
| --- | --- | --- |
| TX | J10 pin 2 | The module's data out |
| GND | J10 pin 3 |  |
| VCC | J18 pin 19 (5 V) or pin 1 (3.3 V) | Check the module's voltage range; J18 pin 20 is another GND |
| RX | not connected | The module's factory settings are fine |
| Compass SDA / SCL | not connected | The motors and battery currents would throw a compass off |

**What the firmware does with it**

- **Reads the module** at any common speed (9600, 38400 or 115200 baud, found automatically), in NMEA or u-blox format, at the module's update rate.
- **Shows** fix type, satellites, position, speed and heading on the Status tab, the OLED system screen and in `/api/status`.
- **Logs** position and speed with every telemetry record, and sets the clock from the satellites, so logs have real dates even with no network.
- **Map tab:** draws the track and the rover's position. With internet on the phone or laptop it uses OpenStreetMap; without, a plain grid with a scale.
- **Home point and geofence:** a home point saved at a click, with distance to home. A geofence of up to 16 corners drawn on the map; leaving it either slows the rover to walking speed or stops it (a setting). The geofence only acts with a good fix. A separate setting, "Stop if the fix is lost", is off by default.
- **To the Pi:** UDP protocol v3 adds latitude, longitude, altitude, speed, heading, fix type, satellites and accuracy to telemetry. `rover_link.py gnss` can pass that to gpsd or ROS.

**Antenna:** on top of the rover, on the lid or a short mast, with a clear view of the sky. Keep it at least 10 cm from the Pi, the LiDAR and the ESP32.

**Later, RTK (centimetre accuracy):** a ZED-F9P board goes on the Pi over USB, with correction data through the Pi's internet. The ESP32 then gets position from the Pi instead of J10.

## Logs and export

The rover will keep three logs in its own flash, on an SD card, or both, and the Log tab gets download buttons. One of them, **Download support bundle**, makes a single file to send me when something goes wrong. Today there are only the last 32 faults and the lifetime counters, and they can only be viewed.

| Log | What it records | Kept | Download as |
| --- | --- | --- | --- |
| Events | Power-up and why it restarted (including brown-outs), arm and disarm, mode and source changes, faults appearing and clearing, aux switching, settings changes (old → new, passwords hidden), firmware updates, network and gamepad connects | The last 20,000 events | CSV |
| Telemetry (black box) | Battery voltage and current, each wheel's output and speed, temperatures, tilt, state and source. 10 times a second while armed, once a second otherwise. | About 3 hours of driving in internal flash, then oldest first is overwritten; far more on an SD card | CSV for a chosen time range |
| Crash capture | The 60 s before every fault, E-stop or failsafe, 50 times a second | The last 10 captures | CSV |

**Support bundle** (one JSON file): firmware version, settings with passwords removed, counters, the fault list, the last 500 events, the last 10 minutes of telemetry, all crash captures, which chips were found on the I2C bus, the last 64 KB of console messages, free memory and restart reasons. That one file usually tells me what happened without asking you anything.

**Storage:** the board has [16 MB of flash and 8 MB of PSRAM](https://docs.waveshare.com/ESP32-S3-ETH). The firmware is built for a generic 8 MB board today and doesn't use the PSRAM. Moving to the full 16 MB layout leaves a 9 MB log area. That change needs **one USB flash with erase**; web updates work again afterwards. The crash capture lives in PSRAM until it is saved.

**Sizes:** a telemetry record is 62 bytes. At 10 a second that is 2.2 MB per hour of driving. 6 MB of the log area is for telemetry, about 3 hours; the rest holds events and up to 10 crash captures. Flash wear isn't a concern: rewriting the whole area once per 3 hours of driving is far inside the flash's 100,000-cycle life.

**SD card option:** the board has a microSD slot, already wired on its own pins (GPIO 4–7), so nothing needs connecting. A setting, **Log storage**, chooses Internal flash (default), SD card, or Both.

- **Card:** microSD, 4–32 GB, FAT32. A "high endurance" card, the kind made for dashcams, lasts longest with constant writing.
- **Files:** one folder per day, holding `events.csv`, one telemetry CSV per hour, and one file per crash capture. Put the card in a laptop and they open straight in LibreOffice or Excel.
- **Space:** telemetry on the card is plain CSV, about 7 MB per hour of driving, so a 32 GB card still holds thousands of hours. When it's full, the oldest days are deleted first.
- **Downloads** from the Log tab work the same whichever storage is chosen.
- **Taking the card out:** click **Eject card** on the Log tab first, or shut down with the 3-second button press. Pulling it out mid-write can lose the file being written.
- **If the card is missing, full or faulty,** logging carries on in internal flash, and the Status tab and OLED show a "Log card" warning.
- **Always kept internally as well:** crash captures and the support bundle, so they survive a bad card.

**On the Log tab:** filters by type and time, a **Clear logs** button (admin key or password only), and the counters (work time, driving time, distance, energy, power-ups, E-stops).

## API docs and API keys

The rover will serve its own API documentation at `/docs`, linked from the web page header, so it works on the rover's Wi-Fi with no internet. API keys let each program get exactly the access it needs.

**What the docs page covers**

- **HTTP API:** every endpoint with method, parameters, the key level it needs, an example `curl` line and an example reply.
- **Live data (new):** a WebSocket `on port 81 (ws://rover.local:81/ws, with a one-use token from /api/ws-token)` that pushes status 10 times a second, so the web page and dashboards stop polling.
- **UDP protocol** for the Pi: packet layouts, byte by byte, with units and the CRC.
- **Codes:** states, modes, sources, fault bits, and aux channels with their current names.
- **Other interfaces:** USB console commands, the i-BUS receiver, the gamepad, and the expansion connector pins.
- **Machine-readable copy** at `/api/openapi.json`, which tools like Postman or Home Assistant can import.

The docs page is built from the same tables the firmware uses, so it can't fall out of date. A Markdown copy goes into the README with each release.

**Key levels**

| Level | Allowed | Typical user |
| --- | --- | --- |
| Read | Status, live data, logs, settings with passwords hidden, docs | A dashboard, Home Assistant |
| Drive | Read, plus arm, drive, mode, and the aux channels marked as allowed | The Pi, the gamepad tool |
| Admin | Everything, including settings, firmware updates, keys and clearing logs | You |

**How keys work**

- Up to 8 keys, each with a name ("pi", "dashboard"), a level, its creation date and when it was last used. Delete one and that program is locked out at once.
- A new key is a random 32-character string, shown **once** when created. The rover stores only a hash of it.
- Programs send it as the header `X-Api-Key: <key>` or `Authorization: Bearer <key>`.
- The web page keeps the password login, which counts as Admin. With no password and no keys set, everything stays open as it is now, and a red banner says so.
- After 10 wrong attempts in a minute from one address, that address is blocked for 5 minutes.
- **UDP from the Pi** stays without a key by default, since it runs on its own cable. An option, "UDP needs a key", adds an 8-byte signature to each packet (protocol v3) for when the Pi link runs over Wi-Fi.

The web page uses plain HTTP, not HTTPS. On the rover's Wi-Fi the Wi-Fi password protects the traffic; on a shared network, someone else on it could read the keys. HTTPS on the ESP32 is possible but slows every request, so it isn't planned.

## Changes already decided

These come first, in 2.6.0, because the bench tests on the 48 V pack depend on them.

| Change | What the firmware does | Setting and default |
| --- | --- | --- |
| 1-0-2 switch instead of the Pololu | Power is the switch. Holding the panel button 3 s shuts the Pi down, opens the contactor, then shows "Safe to switch off" on the OLED with a steady green LED. GPIO 42 is freed for GNSS. | J10 header use: GNSS, Pololu or Off (see GNSS position) |
| 48 V pack, 13S | Battery limits and charge level for 13 Li-ion cells, 17.5 Ah | Cells 13, capacity 17,500 mAh |
| 36 V motors on 48 V | Caps wheel output at motor voltage ÷ battery voltage, so the motors never see more than 36 V on average. That's 0.66 on a full pack (54.6 V). | Motor voltage 36 V. Max output stays 0.60 for the first tests. |
| Battery current limit | Reduces output when the INA228 reads more than the limit | 24 A (was 30) |
| NTC sensors | Temperature from the B value. Check one probe in ice water: about 33.6 kΩ means B3950. | NTC B value 3950 |
| Quieter console | A missing chip is reported once, and again only when it appears, instead of every 5 s | none |
| Wi-Fi on the console | Wi-Fi name and password printed at power-up | none |

The settings layout changes in this version, so **all settings go back to their defaults** after the 2.6.0 update. Note any values you've changed before updating.

## Reference: the interfaces in 2.5.1

This is the API of 2.5.1. 2.6.0 keeps every endpoint working and adds the ones described above; the rover's own /docs page lists them all. Without a web password set, nothing asks for a login. With one set, the user name is `admin`.

**HTTP** (port 80, on Ethernet at 192.168.50.10 and on the hotspot at 192.168.4.1)

| Endpoint | Method | Parameters | Does |
| --- | --- | --- | --- |
| `/` | GET | none | The web page |
| `/api/status` | GET | none | Live state as JSON: state, mode, battery, wheels, temperatures, aux, faults |
| `/api/drive` | POST | `x`, `y` from −1 to 1 | Joystick input. Must repeat within 400 ms or the rover stops. |
| `/api/arm` | POST | `on=1` or `0` | Arm or disarm web driving |
| `/api/aux` | POST | `ch=0…5`, `on=1/0` | Switch an aux output |
| `/api/mode` | POST | `mode=0/1/2` (Standalone, RC, Pi) | Mode when no panel switch is fitted |
| `/api/exp` | POST | `pin=0…15`, `on=1/0` | Set an expansion pin that is an output |
| `/api/shutdown` | POST | none | Start the shutdown sequence |
| `/api/settings` | GET | none | All settings, passwords hidden |
| `/api/settings` | POST | `key=value` pairs | Change settings, saved at once |
| `/api/log` | GET | none | Counters and the last 32 faults, newest first |
| `/api/update` | POST | firmware file (multipart) | Install new firmware, then restart |

**UDP protocol v2** (port 9000, little-endian, CRC16-CCITT starting at 0xFFFF over all bytes before the CRC)

| Packet | Direction and rate | Size | Contents |
| --- | --- | --- | --- |
| Command | Pi → rover, 20–50 Hz | 18 bytes | Left and right −1000…1000, enable flag, aux mask and values (LiDAR, light bar, Aux 1, Aux 2 only) |
| Ping | Pi → rover, about 1 Hz | 10 bytes | Subscribe to telemetry without driving |
| Telemetry | Rover → every subscriber, 20 Hz | 86 bytes | State, mode, source, faults, battery V, A and %, 4 temperatures, roll and pitch, accelerometer and gyro, wheel outputs, encoder ticks and speeds, aux state, uptime, work time, last command number |

No Command for 300 ms means FAILSAFE. A subscriber that sends nothing for 3 s stops getting telemetry. RC times out after 200 ms. Packet layouts are in `src/protocol.h` and mirrored in `tools/rover_link.py`.

**USB console:** 115200 baud. At power-up each part of the firmware reports what it found, then one status line a second follows.

## Memory, risks and testing

There is plenty of room: the firmware uses 1.17 MB of a 3.3 MB program slot and 52 KB of 320 KB RAM today. As built, 2.6.0 uses 1.58 MB of the new 3 MB slot, about half.

**New 16 MB flash layout**

| Area | Size | Holds |
| --- | --- | --- |
| Settings (NVS) | 24 KB | Settings, counters, keys, paired gamepad |
| Program A and B | 3 MB each | Running firmware and the web update slot, so a failed update falls back to the old one |
| Logs | 9 MB | Events, telemetry, crash captures |
| Crash dump | 64 KB | Written if the firmware itself crashes, and added to the support bundle |

**Program size:** 2.5 was 1.17 MB; 2.6.0 is 1.58 MB, with the Bluetooth stack as the largest addition.

**Risks**

| Risk | Effect | Fallback |
| --- | --- | --- |
| The Xbox pad's report layout differs from what the decoder expects | Wrong sticks or buttons | Test with the wheels off the ground first; the decoder is a few lines to adjust |
| Older Xbox pad without BLE firmware | Pad isn't found when scanning | Update the pad from the Xbox Accessories app first, or use it through the Pi |
| Wi-Fi and Bluetooth sharing the radio | Web joystick slightly laggier while a pad is connected | Drive with one or the other. Ethernet and RC aren't affected. |
| Flash layout change | Settings and logs are wiped once | One USB flash with erase, then re-enter settings |
| A wrong network setting | Can't reach the rover | Test-then-keep, the button reset, the USB console (see Network settings) |
| J10 set to Pololu with a GNSS module wired | The ESP32 could drive against the module's output | The 2-second listen at power-up refuses to drive the pin and raises a fault |
| SD card pulled out or failing | The file being written is lost | Eject button, automatic fallback to internal flash, crash captures kept internally |

**Bench test for each release** (wheels off the ground)

1. Flash, then check the USB console shows the new version and the devices found.
2. Web page loads on Ethernet and on the hotspot. Settings survive a restart.
3. The new feature's own check: rename an aux output and see the new name everywhere; download each log and the support bundle; create a Read key and check it can't drive; pair the pad and check that letting go of LB stops the wheels.
4. Safety regression: E-stop, failsafe on unplugging Ethernet, RC override, low battery cut-off. All must behave exactly as in 2.5.
5. Send me the support bundle. I check it before you drive on the ground.
