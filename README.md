# SolarWatch: ESP32 Solar/Battery Energy Monitor with Load Protection

**Tier: A (hardware)** · ESP32 · INA219 (I2C) · Relay · LCD · Wi-Fi web dashboard

SolarWatch watches a 12 V battery system (like a small solar setup) and:
- measures **voltage, current, power, energy (Wh), battery %** and **cost in rupees**
- **protects the battery:** cuts the load when the battery is low and reconnects only when it has recovered (hysteresis)
- **protects the wiring:** trips on overcurrent (3 readings in a row, so a motor's start-up spike doesn't trip it); a person must press RESET
- shows live values on a **16x2 LCD** and on a **phone web page** (the ESP32 creates its own Wi-Fi hotspot)

```
 Solar panel ─► Charge controller ─► 12V battery ─┬─► [INA219 shunt] ─► [Relay] ─► LOAD (LED strip / DC fan)
                                                  │        │ I2C
                                                  │      ESP32 ──► LCD, buzzer, Wi-Fi web page
                                                  └─► buck converter 12V→5V ─► ESP32 VIN
```

## Parts (approx. cost in India)

| Part | Qty | Approx. ₹ |
|---|---|---|
| ESP32 DevKit V1 | 1 | 350 |
| INA219 current/voltage module (0.1 Ω shunt, up to 26 V / 3.2 A) | 1 | 150 |
| 5 V single-channel relay module | 1 | 60 |
| 16x2 LCD with I2C backpack (address 0x27) | 1 | 200 |
| Active buzzer, push button | 1 each | 30 |
| LM2596 buck converter (12 V → 5 V) | 1 | 80 |
| 12 V battery (or 12 V adapter for testing) + 12 V LED strip / DC fan as load | 1 | from 0 (use what you have) |
| Inline fuse 3 A + holder | 1 | 40 |

## Wiring

| From | To |
|---|---|
| INA219 VCC / GND | ESP32 3V3 / GND |
| INA219 SDA / SCL | ESP32 GPIO 21 / GPIO 22 |
| LCD SDA / SCL | same GPIO 21 / 22 (I2C bus is shared) |
| LCD VCC | 5 V from buck converter |
| Battery + | fuse → INA219 **VIN+** |
| INA219 **VIN−** | relay COM; relay NO → load + |
| Load − and battery − | common GND (also ESP32 GND) |
| Relay IN | GPIO 26 |
| Buzzer + | GPIO 27 |
| Reset button | GPIO 14 ↔ GND (internal pull-up used) |

> **Note:** the LCD backpack pulls SDA/SCL up to 5 V, and ESP32 pins are 3.3 V. Most hobby builds work, but the clean fix is a ₹30 I2C level shifter (or removing the backpack's pull-up resistors).
>
> **Safety:** stay on 12 V DC. Always use a fuse near the battery's + terminal. Never connect this to 230 V mains.

## Build and run

1. Arduino IDE: board **ESP32 Dev Module**, install library **LiquidCrystal I2C**.
2. Open `firmware/solarwatch/solarwatch.ino`, upload.
3. On your phone, join Wi-Fi **SolarWatch** (password `solar1234`), open **http://192.168.4.1**.

**Unit tests (PC, no hardware):**
```
cd tests
g++ -std=c++17 -I../firmware/solarwatch test_energy_logic.cpp -o test && ./test
# 28 checks passed, 0 failed
```
Command-line compile check: `arduino-cli compile --fqbn esp32:esp32:esp32 firmware/solarwatch`.

## Demo ideas (for a video or interview)
1. Turn on the load and show watts and Wh climbing.
2. **Low battery:** use a variable bench supply instead of the battery and turn it down below 11.5 V: the relay clicks off. Turn it up to 12.0 V: it stays off. Turn it to 12.3 V: it comes back on. That's hysteresis.
3. **Overcurrent:** set `max_amps = 0.3` and switch on a bigger load: it trips with 3 beeps; press RESET.

## Files
| File | Purpose |
|---|---|
| `firmware/solarwatch/solarwatch.ino` | Hardware side: INA219 reading, relay, LCD, Wi-Fi web page |
| `firmware/solarwatch/energy_logic.h` | The "brain": energy meter, battery %, protection state machine (no Arduino code) |
| `tests/test_energy_logic.cpp` | 7 tests / 28 checks for the brain, run on a PC |

## Honest limits
- Battery % from voltage is only accurate when the battery is **resting**; under load the voltage dips. Real systems use "coulomb counting" (adding up current over time) as well.
- INA219 handles up to 26 V and about 3.2 A with the standard shunt.
