# chibi for PIC16F877 + MRF24J40MA

A port of the chibi wireless stack to the PIC16F877 with a Microchip
MRF24J40MA 2.4 GHz IEEE 802.15.4 radio module. It uses the same frame format
as chibiArduino, so PIC and Arduino nodes on the same channel and PAN ID can
talk to each other.

This page is mainly about wiring. Pin numbers are for the 40-pin DIP package.

## Wiring

### Radio connections

| MRF24J40MA pin | Signal | PIC16F877 pin | DIP pin | Can it move? |
|---|---|---|---|---|
| 1, 11, 12 | GND | VSS | 12, 31 | — |
| 10 | VIN (3.3 V) | — | — | see [Power](#power) |
| 6 | SCK | RC3/SCK | 18 | No (MSSP hardware) |
| 5 | SDI (data into radio) | RC5/SDO | 24 | No (MSSP hardware) |
| 7 | SDO (data out of radio) | RC4/SDI | 23 | No (MSSP hardware) |
| 8 | CS (active low) | RC2 | 17 | Yes: `CHB_CS_*` |
| 2 | RESET (active low) | RC1 | 16 | Yes: `CHB_RST_*` |
| 4 | INT | RB0/INT | 33 | Yes: `CHB_INT_*` |
| 3 | WAKE | tie to GND | — | not used |
| 9 | NC | — | — | — |

Check the module pin numbers against your MRF24J40MA datasheet before
soldering.

SPI data lines cross over: the PIC's **SDO** goes to the radio's **SDI**, and
the radio's **SDO** goes to the PIC's **SDI**.

CS, RESET and INT can move to any free digital pin by editing
[`chibi_cfg.h`](chibi_cfg.h). Keep INT on RB0 if you want the radio to wake the
PIC from SLEEP. The library polls the INT pin itself and does not need an
interrupt.

### Voltage levels: required on a 5 V PIC

The PIC16F877 runs at 4.0–5.5 V. The MRF24J40MA runs at 2.4–3.6 V, and **its
inputs are not 5 V tolerant**.

| Direction | Signals | What you need |
|---|---|---|
| PIC → radio (5 V → 3.3 V) | SCK, RC5→SDI, CS, RESET | Level shifter, e.g. a 74LVC125 powered at 3.3 V (its inputs accept 5 V), or resistor dividers (1.8 kΩ / 3.3 kΩ) |
| Radio → PIC (3.3 V → 5 V) | SDO→RC4, INT→RB0 | Level shifter, e.g. a 74HCT125 powered at 5 V (its TTL inputs read 3.3 V as high) |

The radio → PIC direction is not optional. In SPI mode RC4/SDI has a Schmitt
trigger input that needs at least 0.8 × VDD (4.0 V at 5 V) to read a high, so
3.3 V straight from the radio is not reliable. RB0 has the same Schmitt
trigger threshold when used as the external interrupt.

To avoid level shifters altogether, run everything at 3.3 V with a
PIC16**LF**877: see [3.3 V build](#33-v-build).

### Power

- **Radio:** 3.3 V from a regulator that can supply at least 50 mA (100 mA
  if the PIC runs from it too, see [3.3 V build](#33-v-build)). Put a
  0.1 µF capacitor next to the module's VIN pin, and 10 µF on the regulator
  output.
- **PIC:** 5 V (or 3.3 V for a PIC16LF877) on both VDD pins (11 and 32), both
  VSS pins (12 and 31) to ground, with a 0.1 µF capacitor at each VDD/VSS pair.
- **Grounds:** the PIC, the radio and the level shifters must share ground.

### Clock and reset

| Item | Connection |
|---|---|
| Crystal | OSC1 (pin 13) and OSC2 (pin 14), each with 15–22 pF to ground (follow the crystal's datasheet) |
| MCLR (pin 1) | 10 kΩ pull-up to VDD |

The crystal frequency selects the oscillator mode, and the examples set it
for you from the build:

| Crystal | Oscillator mode | Build command |
|---|---|---|
| 4 MHz | XT | `make XTAL=4000000` |
| above 4 MHz, up to 20 MHz | HS | `make XTAL=20000000` (the default) |

If you write your own `main.c`, set `#pragma config FOSC` to match.

### Programming header (ICSP)

| Programmer | PIC16F877 pin | DIP pin |
|---|---|---|
| VPP | MCLR | 1 |
| VDD / VSS | VDD / VSS | 11 / 12 |
| PGC | RB6 | 39 |
| PGD | RB7 | 40 |

The examples set `LVP = OFF`, so RB3 stays a normal I/O pin. Don't connect
the radio to RB6 or RB7 if you program the chip in-circuit.

### Pins used by the examples

| Pin | DIP pin | Used by | Purpose |
|---|---|---|---|
| RC6/TX | 25 | `examples/hello` | Serial output, 9600 baud (5 V levels; use a USB-serial adapter) |
| RC7/RX | 26 | `examples/hello` | Serial input (configured, not used) |
| RD0 | 19 | `examples/hello` | LED, toggles on each received frame |
| RA0/AN0 | 2 | `examples/client` | Analog input, sent as value 0 |
| RA1/AN1 | 3 | `examples/client` | Analog input, sent as value 1 |
| RA3/AN3 | 5 | `examples/client` | Set as analog by the ADC configuration, so not usable as digital I/O there |

Everything else is free for your application.

## 3.3 V build

Running the PIC and the radio both from one 3.3 V supply removes the level
shifters: every radio pin connects straight to the PIC. At 3.3 V the radio's
3.3 V output clears the PIC's 0.8 × VDD input threshold (2.64 V).

| Requirement | Why |
|---|---|
| **PIC16LF877** (not PIC16F877) | The PIC16F877 is rated 4.0–5.5 V. The LF part is rated down to 2.0 V. |
| **4 MHz crystal** | The PIC16LF877 is rated for at most 4 MHz. |
| **Brown-out reset off** | Its trip point is about 4.0 V, so at 3.3 V the chip would stay in reset and appear dead. |
| **3.3 V while programming** | Power the board from its own 3.3 V supply, or set the programmer to 3.3 V. A programmer supplying 5 V would put 5 V on the radio, which is rated to 3.6 V. |
| **3.3 V serial adapter** | For the serial output of `examples/hello`. |

Build with:

```bash
make VDD=3V3 XTAL=4000000
```

`VDD=3V3` turns brown-out reset off in the examples (`#pragma config BOREN`).
It also stops the build with an error if the crystal is above 4 MHz. In your
own `main.c`, set `BOREN = OFF` the same way.

Other things to expect at 3.3 V:

- **Analog inputs:** full scale becomes 3.3 V, so readings of 0–1023 mean 0–3.3 V.
- **Power:** one 3.3 V regulator for both chips. Allow at least 100 mA: the
  radio draws about 25 mA while sending.
- **Speed:** SPI runs at 1 MHz, and a full 64-byte frame takes roughly
  8–10 ms to send, including time on air.

## Building

Needs MPLAB XC8 (tested with v3.00). Run these in this folder:

```bash
make
```

That builds `examples/hello` into `build/hello.hex`. To build the
request/response client instead:

```bash
make APP=examples/client
```

For a 3.3 V board, add `VDD=3V3 XTAL=4000000` (see [3.3 V build](#33-v-build)).
Changing `XTAL` or `VDD` rebuilds automatically. If XC8 is installed
somewhere else, pass `XC8=/path/to/xc8-cc`. Write the
`.hex` file to the chip with MPLAB IPE and a programmer that supports the
PIC16F877.

## Configuration

All settings are in [`chibi_cfg.h`](chibi_cfg.h):

| Setting | Default | Meaning |
|---|---|---|
| `_XTAL_FREQ` | 20 MHz | Crystal frequency; also settable with `make XTAL=...` |
| `CHB_VDD_3V3` | 0 | 1 for a 3.3 V PIC16LF877 build; set with `make VDD=3V3` |
| `CHB_CS_*`, `CHB_RST_*`, `CHB_INT_*` | RC2, RC1, RB0 | Radio control pins |
| `CHB_PAN_ID` | `0x1234` | Network ID; must match on every node |
| `CHB_DEFAULT_CHANNEL` | 11 | Channel 11–26 |
| `CHB_MRF_TX_PWR` | `0x00` | Transmit power, 0 dBm (maximum) |
| `CHB_MAX_PAYLOAD` | 64 | Largest payload per frame; also the minimum size of the buffer passed to `chibiGetData()` |
| `CHB_EEPROM_IEEE_ADDR`, `CHB_EEPROM_SHORT_ADDR` | `0x00`, `0x09` | Where the addresses are kept in data EEPROM |

## Differences from chibiArduino

- **No interrupt routine:** the library polls the radio's INT pin, so call
  `chibiDataRcvd()` often from your main loop.
- **No receive buffer:** a received frame stays in the radio until
  `chibiGetData()` reads it. If a second frame arrives first, the first is
  lost.
- **Payload limit:** 64 bytes per frame by default. Set `CHB_MAX_PAYLOAD` to
  64 on Arduino nodes too, or the PIC cuts off longer frames.
- **Not ported:** hardware AES, the command line, promiscuous mode.
