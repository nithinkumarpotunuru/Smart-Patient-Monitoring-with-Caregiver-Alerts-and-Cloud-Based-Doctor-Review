# 🩺 Smart Patient Monitoring with Caregiver Alerts and Cloud-Based Doctor Review

![MCU](https://img.shields.io/badge/MCU-LPC2148%20ARM7-blue) ![Language](https://img.shields.io/badge/Language-Embedded%20C-informational) ![IDE](https://img.shields.io/badge/IDE-Keil%20%C2%B5Vision-green) ![Cloud](https://img.shields.io/badge/Cloud-ThingSpeak-orange)

Bare-metal firmware that reads heart rate (HR) and SpO₂ from a MAX30102, shows them on an OLED, sounds a local alarm on persistent abnormal values, logs to ThingSpeak and accepts threshold changes locally or remotely.

> [!WARNING]
> Educational prototype only. It is **not a medical device**. The SpO₂ estimate is uncalibrated. Never use it for diagnosis or patient care.

![System diagram](docs/images/system_diagram.png)

*Concept illustration. The firmware does not implement the “scheduled alerts” mentioned in this image.*

## 📑 Contents

1. [✨ Features](#-features)
2. [🧩 Architecture](#-architecture)
3. [🔌 Hardware and wiring](#-hardware-and-wiring)
4. [🚀 Quick start](#-quick-start)
5. [🎛 Operating guide](#-operating-guide)
6. [🖥 OLED screens](#-oled-screens)
7. [☁ ThingSpeak setup](#-thingspeak-setup)
8. [🧪 Testing](#-testing)
9. [📸 Output results](#-output-results)
10. [🛠 Troubleshooting](#-troubleshooting)
11. [⚠ Limitations and known issues](#-limitations-and-known-issues)
12. [🔭 Future scope](#-future-scope)
13. [🤝 Contributing](#-contributing)
14. [👤 Author](#-author)

## ✨ Features

- HR and SpO₂ from red/IR samples at 50 samples/s, using a 5 s window updated every second
- Alarm after 3 consecutive abnormal results, cleared after 3 recovered results (with hysteresis)
- PIN-protected keypad menu, opened by an EINT0 interrupt
- Thresholds stored in SPI EEPROM as two CRC32-protected copies
- RTC with calendar date backup in EEPROM
- Non-blocking ESP-01 state machine, so Wi-Fi waits do not stall monitoring
- Upload every 20 s, remote threshold poll every 60 s
- UART1 debug log

## 🧩 Architecture

```mermaid
flowchart LR
    MAX[MAX30102] <-->|I2C0| MCU((LPC2148))
    OLED[SSD1306 OLED] <-->|I2C0| MCU
    KEY[4x4 keypad] -->|GPIO| MCU
    SW[Switch] -->|EINT0| MCU
    EE[AT25LC512] <-->|SPI0| MCU
    MCU --> OUT[LED and buzzer]
    MCU <-->|UART0| ESP[ESP-01]
    MCU -->|UART1 TX| DBG[Debug terminal]
    ESP <-->|Wi-Fi| TS[(ThingSpeak)]
    TS <--> USER[Caregiver / Doctor]
```

### Execution flow

```mermaid
flowchart TD
    A([Power on]) --> B[Init GPIO, timer, buzzer test]
    B --> C[Init EINT0, UART, I2C, SPI, RTC, keypad]
    C --> D[Load thresholds from EEPROM]
    D --> E[Init OLED, MAX30102, ESP-01]
    E --> F[Poll sensor every 25 ms]
    F --> G[Back up date if changed]
    G --> H[Evaluate alert and drive LED/buzzer]
    H --> I[Scan keypad and run menu]
    I --> J[Advance ESP-01 state machine]
    J --> K[Refresh OLED every 350 ms]
    K --> F
```

<details>
<summary><b>Alarm logic</b></summary>

```mermaid
stateDiagram-v2
    [*] --> Normal
    Normal --> Alarm: 3 consecutive abnormal results
    Alarm --> Normal: 3 consecutive recovered results
    Alarm --> Alarm: invalid data or inside hysteresis band
```

| Parameter | Default | Alarm when | Clears when |
|---|---|---|---|
| HR high | 100 BPM | HR > 100 | HR ≤ 97 |
| HR low | 50 BPM | HR < 50 | HR ≥ 53 |
| SpO₂ low | 94 % | SpO₂ < 94 | SpO₂ ≥ 96 |

An active alarm stays on if the finger is removed. The buzzer pulses 300 ms on, 300 ms off. The defaults are illustrative, not clinical advice.
</details>

<details>
<summary><b>Source layout</b></summary>

| Files (in `firmware/`) | Role |
|---|---|
| `main.c` | Initialisation and main loop |
| `app_config.h` | Pins, timing, Wi-Fi and API settings |
| `max30102.c`, `ppg.c` | Sensor driver and HR/SpO₂ estimator |
| `alert.c` | Alarm logic and outputs |
| `menu.c`, `keypad.c`, `interrupt.c` | User interface |
| `settings.c`, `rtc.c`, `rtc_backup.c` | Persistent thresholds and time |
| `esp01.c`, `uart.c` | ThingSpeak client and serial drivers |
| `i2c.c`, `spi1.c` (drives SPI0), `oled.c`, `board.c` | Peripheral drivers |
| `Startup.s` | Keil startup: 60 MHz CPU clock, 15 MHz PCLK |
</details>

## 🔌 Hardware and wiring

**Parts:** LPC2148 board (12 MHz and 32.768 kHz crystals), MAX30102, 128×64 SSD1306 I²C OLED, ESP-01 with AT firmware, AT25LC512, 4×4 keypad, push button, LED, active buzzer with driver, 3.3 V supply, USB-to-serial adapters.

| LPC2148 pin | Connects to |
|---|---|
| P0.0 (TXD0) | ESP-01 RX |
| P0.1 (RXD0) | ESP-01 TX |
| P0.2 (SCL0), P0.3 (SDA0) | OLED and MAX30102, with pull-ups to 3.3 V (about 4.7 kΩ if the modules have none) |
| P0.4 (SCK0) | EEPROM SCK (pin 6) |
| P0.5 (MISO0) | EEPROM SO (pin 2) |
| P0.6 (MOSI0) | EEPROM SI (pin 5) |
| P0.7 | EEPROM CS (pin 1) |
| P0.8 (TXD1) | USB-TTL RX (debug, 9600 baud) |
| P0.16 (EINT0) | Push button to GND, with pull-up |
| P0.18 | Alert LED |
| P0.30 | Buzzer driver |
| P1.16 to P1.19 | Keypad rows |
| P1.20 to P1.23 | Keypad columns (pulled up) |

- EEPROM: WP (pin 3), HOLD (pin 7) and VCC (pin 8) to 3.3 V, VSS (pin 4) to GND.
- ESP-01: 3.3 V only, with a supply able to deliver at least 300 mA. Pull CH_PD/EN high.
- I²C addresses: MAX30102 `0x57`, OLED `0x3C`.
- Connect all grounds together. Keeping time through power-off needs the RTC crystal and a VBAT cell.

## 🚀 Quick start

**Software:** Keil µVision with ARM7 support (MDK-ARM with ARM Compiler 5), Flash Magic, a serial terminal and a ThingSpeak account.

1. **Clone**
   ```bash
   git clone <your-repository-url>
   cd <repository-folder>
   ```
2. **Configure** `firmware/app_config.h`:
   ```c
   #define WIFI_SSID              "REPLACE_WITH_WIFI_SSID"   /* 2.4 GHz network */
   #define WIFI_PASSWORD          "REPLACE_WITH_WIFI_PASSWORD"
   #define PATIENT_WRITE_API_KEY  "..."
   #define CONTROL_READ_API_KEY   "..."
   #define CONTROL_WRITE_API_KEY  "..."
   #define CONTROL_CHANNEL_ID     "..."
   ```
   Do not commit your real values.
3. **Build:** open `firmware/majornithin.uvproj`. In *Options for Target → Output*, tick **Create HEX File**, then press **F7**.
4. **Flash:** **disconnect the ESP-01 from UART0**. In Flash Magic select LPC2148, your COM port and a 12 MHz oscillator, choose `majornithin.hex`, and start. Enter ISP mode (P0.14 low during reset) if your board does not do it automatically.
5. **Run:** reconnect the ESP-01 and reset. Expect a short beep and LED flash, then `PATIENT MONITOR` on the OLED. The debug port prints `PATIENT MONITOR V7 START`.
6. **Measure:** rest a fingertip on the sensor with light, steady pressure. Wait at least 5 s.

## 🎛 Operating guide

Press the **EINT0 switch**, enter the PIN (demo default `0000`), then press `#`.

| Menu | Keys |
|---|---|
| Configuration | `A` HR high · `B` HR low · `C` SpO₂ low · `D` date and time |
| Date | `A` day · `B` month · `C` year · `D` time |
| Time | `A` hour · `B` minute · `C` second |
| Value entry | digits · `D` delete · `#` save · `*` back |

| Setting | Accepted range |
|---|---|
| HR high | 60 to 220, at least HR low + 10 |
| HR low | 30 to 130, at most HR high − 10 |
| SpO₂ low | 70 to 99 |
| Year | 2024 to 2099 (4 digits) |
| Day, month, hour, minute, second | 2 digits |

The menu returns home after 15 s without input. Three wrong PINs lock it for 60 s.

## 🖥 OLED screens

These are **mock-ups** of the firmware text layout, not photographs.

![All screens](docs/images/oled_overview.png)

<details>
<summary><b>Step through the screens</b></summary>

| Home | Admin login | PIN entered |
|---|---|---|
| ![](docs/images/oled/01_power_on_home.png) | ![](docs/images/oled/02_interrupt_admin_login.png) | ![](docs/images/oled/03_pin_entered.png) |
| **Menu** | **HR high** | **HR low** |
| ![](docs/images/oled/04_configuration_menu.png) | ![](docs/images/oled/05_edit_high_hr.png) | ![](docs/images/oled/06_edit_low_hr.png) |
| **SpO₂ low** | **Date** | **Day** |
| ![](docs/images/oled/07_edit_spo2_low.png) | ![](docs/images/oled/08_edit_date_menu.png) | ![](docs/images/oled/09_edit_day.png) |
| **Month** | **Year** | **Time** |
| ![](docs/images/oled/10_edit_month.png) | ![](docs/images/oled/11_edit_year.png) | ![](docs/images/oled/12_edit_time_menu.png) |
| **Hour** | **Minute** | **Second** |
| ![](docs/images/oled/13_edit_hour.png) | ![](docs/images/oled/14_edit_minute.png) | ![](docs/images/oled/15_edit_second.png) |
| **Saved** | | |
| ![](docs/images/oled/16_saved_confirmation.png) | | |
</details>

## ☁ ThingSpeak setup

Create two **private** channels.

| Field | Patient channel | Control channel |
|---|---|---|
| 1 | Heart rate (BPM) | HR upper limit |
| 2 | SpO₂ (%) | HR lower limit |
| 3 | Alert active (0/1) | SpO₂ lower limit |
| 4 | HR code (0 normal, 1 low, 2 high) | Configuration version |
| 5 | SpO₂ code (0 normal, 1 low) | Request status (must be 1) |

**Remote change** (from a trusted computer):

```text
https://api.thingspeak.com/update?api_key=<CONTROL_WRITE_KEY>&field1=110&field2=55&field3=93&field4=5&field5=1
```

- `field4` must be **greater** than the version on the device. Start at 1 on a new EEPROM, and check the latest channel entry before choosing the next number.
- Send all five fields. The device applies them on its next successful poll.
- A local change increments the version and is written back to this channel.
- Patient data is uploaded only while a valid reading exists. ThingSpeak timestamps each entry; the firmware does not send its RTC time.
- An alert field does not notify anyone by itself. Add a ThingSpeak React rule or similar for that.

## 🧪 Testing

### Automated logic test (PC, no board needed)

Covers alarm logic and threshold validation only. From the repository root:

```bash
gcc -Wall -std=c99 -Ifirmware tests/test_logic.c tests/stubs/stub.c firmware/alert.c firmware/settings.c -o tests/test_logic
./tests/test_logic
```

Expected last line: `0 failure(s)`.

### Manual hardware test cases

Record your own results in the last column.

| ID | Steps | Expected result | Result |
|---|---|---|---|
| TC01 | Power on | Beep, LED flash, home screen | ☐ |
| TC02 | No finger for 10 s | `NO FINGER OR SIGNAL` | ☐ |
| TC03 | Steady finger for 10 s | HR and SpO₂ shown | ☐ |
| TC04 | Press EINT0 | `ADMIN LOGIN` | ☐ |
| TC05 | Enter `1111` then `#` | `WRONG ADMIN PIN` | ☐ |
| TC06 | Three wrong PINs | Lock with 60 s countdown | ☐ |
| TC07 | Enter `0000#` | Configuration menu | ☐ |
| TC08 | `A`, `59`, `#` | `HIGH RANGE 60-220` | ☐ |
| TC09 | `C`, `69`, `#` | `SPO2 RANGE 70-99` | ☐ |
| TC10 | Set HR high to 60 while your HR is above 60 | LED and pulsing buzzer after a few readings | ☐ |
| TC11 | Remove finger during TC10 | Alarm stays on | ☐ |
| TC12 | Restore HR high to 100, finger back, HR 97 or less | Alarm clears | ☐ |
| TC13 | Change a threshold, power cycle | New value retained | ☐ |
| TC14 | Stay idle in menu for 15 s | Home screen | ☐ |
| TC15 | Switch off the router | Readings and local alarm continue | ☐ |
| TC16 | Valid reading with Wi-Fi on | New patient-channel entry about every 20 s | ☐ |
| TC17 | Send a newer remote configuration | Applied after the next poll | ☐ |
| TC18 | Send an older version | Ignored | ☐ |

To check uploads without a finger, set `PATIENT_DEMO_MODE` to `1`. It sends fixed values (75 BPM, 98 %) to the cloud only; the OLED and alarm are unaffected. Set it back to `0` afterwards.

## 📸 Output results

### Complete hardware setup

![Complete hardware setup](docs/images/results/hardware_setup.png)

### Normal HR and SpO2 reading

![Normal HR and SpO2 reading](docs/images/results/oled_normal.png)

### Alert condition with LED and buzzer

![Alert condition with LED and buzzer](docs/images/results/oled_alert.png)

### ThingSpeak patient channel graphs

![ThingSpeak patient channel graphs](docs/images/results/thingspeak_patient.png)

### ThingSpeak control channel

![ThingSpeak control channel](docs/images/results/thingspeak_control.png)

### UART1 debug terminal

![UART1 debug terminal](docs/images/results/debug_log.png)

### Expected OLED output (mock-ups)

These show the firmware's screen layout. They are not captured from the board.

**Home screen**

![Home screen](docs/images/oled/01_power_on_home.png)

**Admin login**

![Admin login](docs/images/oled/02_interrupt_admin_login.png)

**Configuration menu**

![Configuration menu](docs/images/oled/04_configuration_menu.png)

**Saved confirmation**

![Saved confirmation](docs/images/oled/16_saved_confirmation.png)

## 🛠 Troubleshooting

| Symptom | Check |
|---|---|
| Blank OLED | Power, pull-ups, address `0x3C` |
| `MAX30102: NO ACK/ID` | Wiring, 3.3 V, address `0x57` |
| `READING UNSTABLE` | Keep still, adjust pressure, shield ambient light, tune `FINGER_IR_MIN` |
| `ESP NO AT RESPONSE` | TX/RX crossover, EN pin, supply current, ESP baud 9600 |
| `WIFI JOIN FAILED` | SSID, password, 2.4 GHz network |
| `EEPROM SAVE FAILED` | SPI wiring, WP and HOLD high |
| Flash Magic cannot connect | Disconnect ESP-01, check ISP mode and COM port |
| `RTC NOT VALID` | See known issue 1 |

## ⚠ Limitations and known issues

**Known firmware issues**
1. If the RTC holds no valid date and the EEPROM has no backup, the keypad cannot set it: the menu returns `RTC NOT VALID`.
2. The home screen shows the hard-coded date `15-12-2026` when the RTC is invalid.
3. The OLED font has no `(`, `)` or `+`, so those characters appear blank.

**Design limitations**
- SpO₂ uses a simple uncalibrated ratio formula. Motion, poor circulation and ambient light affect readings.
- Results outside 40 to 200 BPM or 70 to 100 % SpO₂ are treated as invalid and **do not start an alarm**.
- Cloud traffic is **plain HTTP** (`ESP_USE_TLS 0`), so keys and data are exposed on the network. Use demonstration data only.
- Wi-Fi password, API keys and PIN are compiled into the firmware.
- No offline buffering: readings taken while disconnected are not uploaded later.
- The EEPROM backs up the date, not elapsed time.

## 🔭 Future scope

- Calibrate SpO₂ against a reference oximeter and add motion-artifact filtering
- Alert on out-of-range readings and prolonged sensor loss
- TLS or MQTT over an ESP32
- Mobile push notifications
- Offline buffering with timestamps
- Changeable PIN and runtime Wi-Fi setup
- Watchdog timer, low-power modes and battery operation
- Multi-patient dashboard

## 🤝 Contributing

Fork the repository, create a feature branch, run the logic test, and open a pull request describing the hardware you tested on.

## 👤 Author

**Potnuru Nithin Kumar**, B.Tech ECE, Aditya Institute of Technology and Management, Tekkali
