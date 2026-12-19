# Ideas for later (decided, not built yet)

Ideas Tilen and Claude agreed on. Nothing here needs buying or building now.
Newest at the top.

## Trailer with electric brakes (chosen 2026-12-19)

- **Chosen option: electric brakes controlled by the rover.** Small actuators (servo or
  solenoid pulling bicycle brake cables) on the trailer wheels.
  - A plug at the hitch carries power and the brake signal.
  - The ESP32 brakes the trailer whenever it slows the rover. It knows the direction, so
    reversing is no problem.
  - Optional: a force sensor in the drawbar, so the trailer brakes exactly as hard as it pushes.
- Rejected: mechanical overrun brake (it brakes itself when reversing, and a skid-steer
  reverses all the time). Kept in reserve: hub motors on the trailer (brake + drive, about
  the price of a used hoverboard).
- **Breakaway safety:** a cable from rover to trailer brake that applies the brake if the
  trailer comes loose.
- **Hitch:** centre of the rear end piece, 2–3 × M5 into the slots, printed PETG block with
  an M8 steel pin. Low and centred; mast and E-stop to the sides. Pull is grip-limited to
  about 230 N.
- **Trailer:** its own two wheels, balanced so only 1–3 kg presses on the hitch.
- **Limits:**
  - Unbraked trailer: up to about the rover's weight (25–30 kg); about 50 kg only flat,
    paved and at walking pace.
  - With brakes, the limit becomes pulling uphill: about 130 kg on a 10 % paved slope,
    about 50 kg on a 10 % grass slope.
- **Firmware "trailer mode":** lower top speed, gentler acceleration, longer and softer
  braking, turning on the spot locked out (arcs only), trailer brake output, breakaway
  input.

## Remote driving over 5G

- 5G USB stick or router on the Pi/NUC.
- VPN (Tailscale or WireGuard); never expose the ESP32 web UI to the internet.
- The Pi stops sending CMD if no operator packet arrives for about 0.5 s.
  The ESP32's own 300 ms CMD timeout stays as it is.
- An onboard LiDAR stop zone (about 1 m in front) that works without the link.
- Video about 2–4 Mbit/s, so about 1–2 GB per hour.

## Sidewalk use, e.g. food pickup

- Walk-along mode with a hard limit around walking pace (about 5 km/h).
- Lockable food box on the cargo rack, opened from the web UI.
- Horn or light at the front. A yellow beacon may not be allowed in Slovenia; check first.
- Liability: the owner pays for damage even when not at fault. Check household liability
  insurance in writing.
- Slovenian law allows automated vehicles only for testing in marked areas, so a person
  must stay with it.

## Cargo rack over the box

- Its own four 2020 legs on the rail tops, just in front of and behind the box.
- Lifts off with 4 bolts, so the box lid can still open.
- About 5 kg up top keeps tipping margin.
  10 kg brings the tip angle down to about the 35° firmware cut-off.
- Keep the rail-top slot free in front of and behind the box for the leg brackets.

## Computer compartment beside the battery

- Small IP54+ box in one 85 mm side strip: Pi 5 lying flat, or the NUC on its edge.
- Own fuse and converter.
- Ethernet and USB away from the motor cables, which run in the other side strip.
- A filtered vent if it holds the NUC.

## Printed protection

- Skid plate under the battery: cross members' bottom slots, drain holes, lock end free.
  TPU, or 3 mm PETG.
- Four mudguards on the rails' outer slots, 15–20 mm clear of the tyres, below the LiDAR
  scan plane. Two halves each, to fit the Ender 3 bed. ASA best, PETG fine.

## Electrical checks

- The 50 A battery fuse and the 40 A main MIDI fuse must be rated 58 V (or 70 V), not 32 V.
- 5 A and 7.5 A blade fuses on the 48 V side must be 58 V MINI type.
  32 V car fuses are fine only on the 12 V side.
