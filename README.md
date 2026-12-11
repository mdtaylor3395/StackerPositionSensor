# Modbus TCP Compass

Tilt-compensated compass on a SparkFun MicroMod ESP32, served over Modbus TCP (port 502, unit ID ignored)
with a built-in web page at `http://<device-ip>/` (live readings, calibration, settings, network, Modbus map).
The web page has no login, so anyone on the network can change settings (the same is true of Modbus).

## Hardware
- MicroMod ESP32 processor on a **Main Board - Double**
- W5500 Ethernet/PoE function board in **slot 0** (CS=GPIO5, RST=GPIO13, PWR_EN=GPIO32 via ALT PWR EN0 jumper)
- Qwiic: BMA400 accelerometer (0x14), MMC5983MA magnetometer (0x30). 0x50 on the bus is a board EEPROM.
- USB serial: CP2102N (needs the Silicon Labs CP210x driver), 115200 baud
- Pins: `include/config.h`. Sensor axis mapping is set from the web page (HR110–115).
- Code: `src/main.cpp` (sensors, Modbus, settings), `src/web.cpp` (HTTP server), `include/page.h` (web page)

## Build / flash
```
pio run -t upload     # hold BOOT on the Main Board while it connects; auto-reset doesn't work
pio device monitor
```
Serial commands: `c` start cal, `f` finish cal, `x` clear cal, `r` toggle raw output, `i` IP/status, `n` reset network to DHCP (use if a static IP locks you out), `?` help.

## Register map (0-based addresses)

Live data: same values in **Input Registers (FC4)** and **Holding Registers (FC3)** 0–14. Values are int16 unless noted.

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

Out-of-range writes are clamped and return Modbus exception 04, so read the register back to see the stored value.
Network settings (DHCP/static IP) are on the web page only and take effect after a reboot.
The unit requests a DHCP address at every boot and again whenever the Ethernet link drops and comes back
(e.g. moved to another port or VLAN), so it never keeps a stale lease.

## Calibration
Set the axis mapping first. Then mount the compass in its final location (nearby steel and electronics shift the readings), write `1` to HR109, rotate slowly through every orientation (all three axes, including upside down), then write `2`. The calibration finishes on its own after 120 s. It is rejected (status bit 4) if any axis didn't swing at least ±100 mG.
