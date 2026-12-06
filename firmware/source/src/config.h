#pragma once
// ============================================================================
//  Fixed configuration: pins, network, timing.
//  Anything you tune on the bench lives in settings (web UI), not here.
//  Wheel order: 0 front-left, 1 rear-left, 2 front-right, 3 rear-right
//  Side order:  0 left, 1 right
// ============================================================================
#include <Arduino.h>

#ifndef FW_VARIANT
#define FW_VARIANT ""
#endif
#define FW_VERSION "2.12.0" FW_VARIANT

// ---------------------------------------------------------------- Ethernet --
// W5500 on SPI. Defaults match the Waveshare ESP32-S3-ETH.
#define ETH_SPI_SCK    13
#define ETH_SPI_MISO   12
#define ETH_SPI_MOSI   11
#define ETH_CS         14
#define ETH_INT        10
#define ETH_RST         9
#define ETH_SPI_MHZ    20

// Addresses, ports and Wi-Fi are settings (Network tab). Defaults: Ethernet
// 192.168.50.10/24, gateway .1, UDP 9000, web 80, hotspot 192.168.4.1.
#define AP_IP       IPAddress(192, 168, 4, 1)
#define AP_MASK     IPAddress(255, 255, 255, 0)
#define AP_MAX_CLIENTS 4
#define AP_DEFAULT_PASS "MyRobot123!"   // used on first boot, after a flash erase or a network reset
#define WS_PORT     81                  // live status WebSocket, ws://<rover>:81/ws
#define NET_TEST_S  120                 // network test: settings revert unless kept within this time

// ------------------------------------------------------------------- GPIO --
// Waveshare ESP32-S3-ETH header. Not on the header or not usable:
// GPIO 4-7 (TF card), 8-14 (TF/W5500), 19/20 (USB), 0 (BOOT strap),
// 43 (UART0 TX, toggles at boot), 33-37 (octal PSRAM, unless PSRAM is off).
// GPIO 3, 45, 46 are strapping pins: used here as outputs only, with 10 k
// pull-downs where wired (45 must be low at reset).
//
// Carrier RCB-1 Rev 3 (CARRIER_REV3): its J2 socket row is mirrored end to end
// against the real board. The ESP's IO20..IO33 row runs IO20 at the RJ45 end;
// Rev 3 was laid out with IO33 there. So each J2 signal lands on another GPIO,
// and SDA, SCL and brake R land on PSRAM pins 36, 35 and 37. This build maps
// the pins to where the signals really are and runs without PSRAM.
//   J2 pos (from RJ45 end): 7 PWM FL=IO45, 9 PWM RL=IO42, 10 PWM FR=IO41,
//   11 PWM RR=IO40, 12 J10=IO39, 14 BRK L=IO38, 15 BRK R=IO37, 16 SDA=IO36,
//   17 SCL=IO35. J1 (VBUS row) is correct as designed.
//
// CARRIER_REV3MOD: Rev 3 with the optional PSRAM mod (README): ESP pins IO35,
// IO36, IO37 cut, and wires under the carrier from those socket pads to the
// IO47, IO48, IO46 pads. Then SDA, SCL and brake R come in on 47, 48, 46 and
// the PSRAM can run. Never install this build on an unmodified Rev 3.
#if defined(CARRIER_REV3) || defined(CARRIER_REV3MOD)
static const int PIN_PWM[4]   = {45, 42, 41, 40};   // FL RL FR RR (IO45 is the VDD_SPI strap: R1 pulls it low)
#define PIN_J10       39
#ifdef CARRIER_REV3MOD
static const int PIN_BRAKE[2] = {38, 46};            // L R (R8 pulls the GPIO46 strap low)
#define PIN_SDA       47
#define PIN_SCL       48
#else
static const int PIN_BRAKE[2] = {38, 37};            // L R
#define PIN_SDA       36
#define PIN_SCL       35
#endif
#else
static const int PIN_PWM[4]   = {38, 39, 40, 41};   // header pins 34, 32, 31, 30
static const int PIN_BRAKE[2] = {45, 46};            // header pins 27, 26
#define PIN_J10       42
#define PIN_SDA       47
#define PIN_SCL       48
#endif
static const int PIN_SPEED[4] = {15, 16, 17, 18};   // 10 k / 15 k divider from 5 V (3.0 V)
static const int PIN_DIR[2]   = {3, 44};             // header pins 14, 19
#define PIN_IBUS_RX    2
#define PIN_VBAT       1     // backup battery divider (ADC1), 200 k / 10 k for up to 60 V
// Carrier J10 pin 2 (PIN_J10 above), with a 10 k pull-down. The j10Mode setting
// picks its use: Off (1-0-2 main switch), Pololu power switch (a high pulse
// on its OFF pin switches everything off) or GNSS module (its TX wire, UART RX).
// microSD slot on the Waveshare board (SPI, own bus)
#define SD_SCK         7
#define SD_MISO        5
#define SD_MOSI        6
#define SD_CS          4
#define SD_SPI_MHZ    20
#define PIN_ESTOP     21     // NC contact to GND; HIGH = pressed or wire broken
#define I2C_HZ    400000

// ------------------------------------------------------------- I2C devices --
#define ADDR_MCP23017  0x20   // panel/aux chip (carrier U3). Only this address is used, so another
                              // I2C device (e.g. a PCF8574 at 0x27) is never driven as the panel.
                              // A loose bench module must have its address jumpers set to 0x20.
#define ADDR_OLED      0x3C
#define ADDR_INA       0x40   // INA228 (10S) or INA226 (6S only), detected at boot
#define ADDR_ADS1115   0x48   // NTC inputs
#define ADDR_ADS_EXP   0x49   // carrier Rev 3: analog inputs AN0-AN3 on J19 (0-3.3 V)
#define ADDR_MCP_EXP   0x21   // carrier Rev 3: expansion MCP23017 on J18 (never used as the panel chip)
#define ADDR_MPU       0x68
#define ADDR_QMC       0x0D   // QMC5883L compass (on the Matek M8Q-5883 GNSS module)

// MCP23017 port A inputs (active low, internal pull-ups)
#define PANEL_BTN_BIT        0
#define PANEL_MODE_SA_BIT    1   // standalone position
#define PANEL_MODE_PI_BIT    2   // Pi position (neither = RC)
#define PANEL_BUMP_FRONT_BIT 3
#define PANEL_BUMP_REAR_BIT  4
#define PANEL_OFF_BIT        5   // OFF button (carrier SW2 / panel), hold 1 s = orderly shutdown
// MCP23017 port A outputs: buzzer and precharge relay
// (GPA7 can only be an output on newer chips anyway)
#define PANEL_BUZZER_BIT     6   // active buzzer through a transistor
#define PANEL_PRECHARGE_BIT  7
#define PANEL_OUT_A_MASK     ((1 << PANEL_PRECHARGE_BIT) | (1 << PANEL_BUZZER_BIT))
// MCP23017 port B outputs: bits 0..5 aux channels, 6 green LED, 7 red LED
#define PANEL_LED_GREEN_BIT  6
#define PANEL_LED_RED_BIT    7

// --------------------------------------------------------------- RC (i-BUS) --
// Channels counted from 0. Switch "on" = the position that outputs 2000 us.
#define RC_CH_STEER     0   // CH1
#define RC_CH_THROTTLE  1   // CH2
#define RC_CH_ARM       4   // CH5: arm / emergency stop
#define RC_CH_OVERRIDE  5   // CH6: RC takes over in any mode
#define RC_CH_LIGHT     6   // CH7: light bar
#define RC_TIMEOUT_MS   200
#define STICK_DEADBAND  0.04f

// ----------------------------------------------------------------- timing --
#define CONTROL_HZ          100
#define PI_TIMEOUT_MS       300
#define WEB_TIMEOUT_MS      400
#define TELEMETRY_HZ        50   // = PROTO_TELEM_HZ
#define SUBSCRIBER_TIMEOUT_MS 3000
#define REV_MAX_WAIT_MS     3000     // reversing: longest wait for the wheels to stop
#define PRECHARGE_MS       1500     // precharge resistor charges the controllers' capacitors
#define PRECHARGE_OVERLAP_MS 300    // precharge stays on briefly after the contactor closes
#define CONTACTOR_SETTLE_MS 500     // controllers boot after the contactor closes
#define TILT_DELAY_MS       500
#define STATS_SAVE_S        120
#define PWM_FREQ_HZ         10000
#define PWM_BITS            10
#define BRAKE_PWM_HZ        1000   // controller brake pins: fade-in by PWM
#define BRAKE_PWM_BITS      10
