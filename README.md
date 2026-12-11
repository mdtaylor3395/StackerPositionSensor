# Modbus TCP Compass

Tilt-compensated compass on a SparkFun MicroMod ESP32, served over Modbus TCP (port 502, unit ID ignored)
with a built-in web page at `http://<device-ip>/` (live readings, calibration, settings, network, Modbus map).
The web page has no login, so anyone on the network can change settings (the same is true of Modbus).

## Hardware
- MicroMod ESP32 processor on a **Main Board - Double**
- W5500 Ethernet/PoE function board in **slot 0** (CS=GPIO5, RST=GPIO13, PWR_EN=GPIO32 via ALT PWR EN0 jumper)
- Qwiic: BMA400 accelerometer (0x14), MMC5983MA magnetometer (0x30). 0x50 on the bus is a board EEPROM.
- Qwiic: two SparkFun GPS-16481 (u-blox ZED-F9P) for RTK heading: **base at 0x42, rover at 0x43** (see GPS setup below)
- USB serial: CP2102N (needs the Silicon Labs CP210x driver), 115200 baud
- Pins: `include/config.h`. Sensor axis mapping is set from the web page (HR110–115).
- Code: `src/main.cpp` (sensors, Modbus, settings), `src/gps.cpp` (dual ZED-F9P heading), `src/web.cpp` (HTTP server), `include/page.h` (web page)

## Build / flash
```
pio run -t upload     # hold BOOT on the Main Board while it connects; auto-reset doesn't work
pio device monitor
```
Serial commands: `c` start cal, `f` finish cal, `x` clear cal, `r` toggle raw output, `i` IP/status (incl. GPS), `n` reset network to DHCP (use if a static IP locks you out), `g` one-time GPS rover address change, `d` toggle GPS library error output, `?` help.

## GPS heading (moving-base RTK)
Two ZED-F9P receivers measure the vector from the **base** antenna to the **rover** antenna to within about a centimetre,
so the heading needs no magnetic calibration and isn't affected by steel. Expected accuracy is about 0.5° ÷ baseline in metres
(1 m ≈ 0.5°, 3 m ≈ 0.15°) with a fixed RTK solution.

**One-time setup** (both modules ship at I²C 0x42):
1. Connect **only one** GPS module to the Qwiic bus, open the serial monitor and send `g`. It moves to 0x43 (saved in its flash) and becomes the **rover**. Label it.
2. Connect the other module (stays at 0x42, the **base**).
3. Wire **base TX2 → rover RX2**. Ground is already shared through the Qwiic cables. The link runs at 460800 baud (set at every boot).

**Mounting:** the heading points **from the base antenna to the rover antenna**. Mount the base at the tail/pivot and the rover at the
head/discharge end, or set the GPS heading offset (HR116) to 180. Use the same antenna model on both, with a clear sky view.
Keep the boards near the ESP32 and run antenna coax out to the two antenna positions: I²C does not work reliably over metres of Qwiic cable.

Both modules are configured at every boot (RAM/BBR only, except the address). A module that stops reporting is reconfigured every 10 s.
The modules are polled from their own task (core 0), so a blocking DHCP retry in the main loop doesn't interrupt them.
The rover only sends relative-position data (and so a heading) while it receives corrections from the base.
**Only use the heading while GPS status bit 2 (heading valid) is set**: it means RTK fixed, heading valid and data less than 2 s old.
When it clears, register 20 holds the last good value.

## Register map (0-based addresses)

Live data: same values in **Input Registers (FC4)** and **Holding Registers (FC3)**: compass 0–14, GPS 20–37 (15–19 read as 0, so 0–37 can be read in one request). Values are int16 unless noted.

| Addr | Value | Units |
|---|---|---|
| 0 | True heading (magnetic + declination + offset) | deg ×10, 0–3599 |
| 1 | Pitch (nose up +) | deg ×10 |
| 2 | Roll (right side down +) | deg ×10 |
| 3 | Magnetic heading (offset applied, no declination) | deg ×10, 0–3599 |
| 4–6 | Calibrated magnetic field X, Y, Z | mG |
| 7–9 | Acceleration X, Y, Z | milli-g |
| 10 | Field magnitude \|B\| | mG |
| 11 | Status bits: 0 accel OK, 1 mag OK, 2 calibrating, 3 cal stored, 4 last cal rejected | — |
| 12 | Sample counter (20 Hz, wraps) | — |
| 13–14 | Uptime (high word, low word) | s |
| 20 | **GPS heading**, base → rover, + HR116 offset (last good value when invalid) | deg ×10, 0–3599 |
| 21 | GPS heading accuracy | deg ×100, unsigned |
| 22 | Baseline length (3D) | mm, unsigned |
| 23 | Baseline pitch (rover above base +) | deg ×10 |
| 24–26 | Rover relative to base: north, east, down | mm |
| 27 | RTK solution: 0 none, 1 float, 2 fixed | — |
| 28 | GPS status bits: 0 base ok, 1 rover ok, **2 heading valid**, 3 rel. position valid, 4 RTK float, 5 RTK fixed, 6 base 3D fix, 7 rover 3D fix, 8 corrections missing (check TX2→RX2), 9 stale | — |
| 29–30 | Satellites used: base, rover | unsigned |
| 31–32 | Base latitude (high word, low word) | int32, deg ×1e7 |
| 33–34 | Base longitude (high word, low word) | int32, deg ×1e7 |
| 35 | Base horizontal accuracy (standalone fix) | mm, unsigned |
| 36 | Age of the rover's relative position | ms, unsigned |
| 37 | GPS update counter (5 Hz, wraps) | unsigned |

Configuration: **Holding Registers**, saved to flash when written.

| Addr | Setting | Units / default |
|---|---|---|
| 100 | Magnetic declination (east +) | deg ×10, 0 |
| 101 | Heading mounting offset | deg ×10, 0 |
| 102–104 | Hard-iron offset X, Y, Z | mG, 0 |
| 105–107 | Soft-iron scale X, Y, Z | ×1000, 1000 |
| 108 | Smoothing (share of previous value kept) | 0–95 %, 50 |
| 109 | Command: 1 start cal, 2 finish cal, 3 cancel, 4 clear cal | write-only |
| 110–112 | Accel axis feeding body X (fwd), Y (left), Z (up) | ±1=X, ±2=Y, ±3=Z; default 1,2,3 |
| 113–115 | Magnetometer axis feeding body X, Y, Z | same; default 1,2,3 |
| 116 | GPS heading offset (added to HR20) | deg ×10, 0 |

Out-of-range writes are clamped and return Modbus exception 04, so read the register back to see the stored value.
Network settings (DHCP/static IP) are on the web page only and take effect after a reboot.
The unit requests a DHCP address at every boot and again whenever the Ethernet link drops and comes back
(e.g. moved to another port or VLAN), so it never keeps a stale lease.

## Calibration
Set the axis mapping first. Then mount the compass in its final location (nearby steel and electronics shift the readings), write `1` to HR109, rotate slowly through every orientation (all three axes, including upside down), then write `2`. The calibration finishes on its own after 120 s. It is rejected (status bit 4) if any axis didn't swing at least ±100 mG.
