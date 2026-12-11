#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------------
// Hardware: MicroMod ESP32 processor on a Main Board - Double,
//           W5500 Ethernet/PoE function board in function slot 0.
// ---------------------------------------------------------------------------
// If the Ethernet board is moved to slot 1: CS -> CS1, INT -> D1 (27),
// RST -> PWM1 (12), PWR_EN -> G6 (33).
constexpr uint8_t PIN_ETH_CS     = 5;   // CS0
constexpr uint8_t PIN_ETH_INT    = 14;  // D0  (not used; polled)
constexpr uint8_t PIN_ETH_RST    = 13;  // PWM0
constexpr uint8_t PIN_FUNC_PWREN = 32;  // G5, via the Main Board "ALT PWR EN0" jumper

constexpr uint8_t PIN_I2C_SDA = 21;     // Qwiic
constexpr uint8_t PIN_I2C_SCL = 22;
constexpr uint32_t I2C_HZ     = 400000;

constexpr uint8_t BMA400_ADDR = 0x14;   // 0x15 if the ADR jumper is changed

// Two SparkFun GPS-16481 (ZED-F9P) on Qwiic, moving-base RTK heading.
// Both ship at 0x42; one must be moved to 0x43 once (serial command 'g').
// Base TX2 -> rover RX2. Heading points from the base antenna to the rover antenna.
constexpr uint8_t  GPS_BASE_ADDR  = 0x42;
constexpr uint8_t  GPS_ROVER_ADDR = 0x43;
constexpr uint32_t GPS_UART2_BAUD = 460800;  // base->rover RTCM link
constexpr uint8_t  GPS_NAV_HZ     = 5;       // moving-base solution rate (ZED-F9P moving base: keep <= 5)
constexpr uint32_t GPS_STALE_MS   = 2000;    // no data for this long = stale
constexpr uint32_t GPS_RETRY_MS   = 10000;   // reconnect/reconfigure interval for a silent module

constexpr uint16_t MODBUS_PORT = 502;
constexpr uint16_t HTTP_PORT   = 80;
constexpr uint32_t SAMPLE_PERIOD_MS = 50;  // 20 Hz

// Axis mapping (default; changeable at runtime from the web page / Modbus):
// compass body frame is +X forward, +Y left, +Z up. Each entry picks a sensor
// axis (1=X, 2=Y, 3=Z) with a sign. Lying flat, accel Z should read ~+1000 mg.
