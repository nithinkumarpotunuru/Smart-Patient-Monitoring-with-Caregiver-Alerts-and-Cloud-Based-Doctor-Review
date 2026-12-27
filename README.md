# 🩺 Smart Patient Monitoring with Caregiver Alerts and Cloud-Based Doctor Review

![MCU](https://img.shields.io/badge/MCU-LPC2148%20ARM7-blue) ![Language](https://img.shields.io/badge/Language-Embedded%20C-informational) ![IDE](https://img.shields.io/badge/IDE-Keil%20%C2%B5Vision-green) ![Cloud](https://img.shields.io/badge/Cloud-ThingSpeak-orange)

Bare-metal firmware that reads heart rate (HR) and SpO₂ from a MAX30102, shows them on an OLED, sounds a local alarm on persistent abnormal values, logs to ThingSpeak and accepts threshold changes locally or remotely.


## 📑 Contents

1. [Block Diagram](#-block-diagram)
2. [✨ Features](#-features)
3. [🧩 Architecture](#-architecture)
4. [🔄 Execution flows](#-execution-flows)
5. [📂 Project structure](#-project-structure)
6. [🔌 Hardware and wiring](#-hardware-and-wiring)
7. [🚀 Quick start](#-quick-start)
8. [🎛 Operating guide](#-operating-guide)
9. [☁ ThingSpeak setup](#-thingspeak-setup)
10. [🧪 Testing](#-testing)
11. [📸 Output results](#-output-results)
12. [🛠 Troubleshooting](#-troubleshooting)
13. [⚠ Limitations and known issues](#-limitations-and-known-issues)
14. [🔭 Future scope](#-future-scope)
15. [👤 Author](#-author)



### Block diagram
________________________________________________________________________________________________________________________________________________
<img src="https://github.com/nithinkumarpotunuru/Smart-Patient-Monitoring-with-Caregiver-Alerts-and-Cloud-Based-Doctor-Review/blob/main/project-images/Block_Diagram.png" alt="System diagram" width="600" height="400">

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

### Alarm logic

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


## 🔄 Execution flows

### 1. Boot sequence

Runs once after reset, before the main loop.

```mermaid
flowchart TD
    A([Reset]) --> B["Startup.s sets 60 MHz CPU clock"]
    B --> C["init_board sets 15 MHz PCLK, Timer0 and pins"]
    C --> D["Buzzer and LED test, 350 ms"]
    D --> E["Enable EINT0, UART, I2C and SPI"]
    E --> F["RTC and keypad init"]
    F --> G["Load thresholds from EEPROM"]
    G --> H["Reset alert, PPG and menu state"]
    H --> I["Init OLED, MAX30102 and ESP-01"]
    I --> J([Enter main loop])
```

### 2. Main loop

One cooperative loop with no operating system.

```mermaid
flowchart TD
    A([Loop start]) --> B{"25 ms passed?"}
    B -- Yes --> C["Read sensor FIFO"]
    B -- No --> D
    C --> D{"Sensor failed and 3 s passed?"}
    D -- Yes --> E["Reinitialise sensor"]
    D -- No --> F
    E --> F["RTC date backup task"]
    F --> G["Get latest measurement"]
    G --> H["Update alert, LED and buzzer"]
    H --> I["Scan keypad and run menu"]
    I --> J["Run ESP-01 task"]
    J --> K{"350 ms passed?"}
    K -- Yes --> L["Redraw OLED"]
    K -- No --> A
    L --> A
```

### 3. Sensor signal processing

Evaluated once per second over the last 250 samples (5 s).

```mermaid
flowchart TD
    A["Red and IR samples at 50 per second"] --> B{"250 samples stored?"}
    B -- No --> A
    B -- Yes --> C{"Mean IR at least 40000?"}
    C -- No --> X["No finger"]
    C -- Yes --> D{"Signal strong and varying enough?"}
    D -- No --> Y["Reading invalid"]
    D -- Yes --> E["SpO2 = 110 - 25 x ratio"]
    E --> F{"SpO2 in 70 to 100?"}
    F -- No --> Y
    F -- Yes --> G["Smooth IR and find peaks"]
    G --> H{"At least 3 usable peaks?"}
    H -- No --> Y
    H -- Yes --> I["HR from average peak interval"]
    I --> J{"HR in 40 to 200?"}
    J -- No --> Y
    J -- Yes --> K["Valid measurement"]
```

### 4. Alert decision

HR and SpO₂ are counted separately.

```mermaid
flowchart TD
    A["New measurement"] --> B{"Valid and new?"}
    B -- No --> Z["Keep previous alarm state"]
    B -- Yes --> C{"Outside limits?"}
    C -- Yes --> D["Count abnormal results"]
    D --> E{"3 in a row of the same type?"}
    E -- Yes --> F["Set alarm code"]
    E -- No --> Z
    C -- No --> G{"Alarm on and inside recovery margin?"}
    G -- No --> Z
    G -- Yes --> H["Count recovered results"]
    H --> I{"3 in a row?"}
    I -- Yes --> J["Clear alarm code"]
    I -- No --> Z
```

The margin is 3 BPM for HR and 2 % for SpO₂. The LED stays on and the buzzer pulses while either code is set.

### 5. Interrupts

The ISRs only record events. The main loop does the work.

```mermaid
sequenceDiagram
    participant SW as Switch
    participant ISR as Interrupt handlers
    participant App as Main loop
    participant ESP as ESP-01
    SW->>ISR: Falling edge on EINT0
    ISR->>ISR: Debounce 150 ms and set flag
    App->>ISR: Take and clear flag
    App->>App: Open admin login
    ESP->>ISR: UART0 byte received
    ISR->>ISR: Store in 1024 byte ring buffer
    App->>ISR: Read buffered bytes
```

### 6. Keypad menu

Any menu screen returns home after 15 s without a key.

```mermaid
stateDiagram-v2
    [*] --> Home
    Home --> Login: EINT0 pressed
    Login --> Menu: correct PIN
    Login --> Login: wrong PIN, lock after 3
    Login --> Home: back key or idle
    Menu --> Threshold: A, B or C
    Menu --> Date: D
    Menu --> Home: back key or idle
    Threshold --> Home: valid value saved
    Threshold --> Menu: back key
    Date --> DateField: A, B or C
    Date --> Time: D
    DateField --> Date: saved or back
    Time --> TimeField: A, B or C
    TimeField --> Time: saved or back
    Time --> Date: back key
    Date --> Menu: back key
```

### 7. Threshold save

Two EEPROM slots are used in turn, so a failed write keeps the previous record.

```mermaid
flowchart TD
    A["New value from keypad or cloud"] --> B{"Within range and newer version?"}
    B -- No --> R["Reject"]
    B -- Yes --> C["Pack record with CRC32"]
    C --> D["Write to the other slot"]
    D --> E{"Read back and verify?"}
    E -- No --> F["Keep old thresholds"]
    E -- Yes --> G["Activate new thresholds"]
    G --> H{"Changed from keypad?"}
    H -- Yes --> I["Queue write to control channel"]
    H -- No --> J([Done])
    I --> J
```

### 8. RTC startup

The EEPROM restores the date only.

```mermaid
flowchart TD
    A["Power RTC and select 32 kHz clock"] --> B["Read newest EEPROM date"]
    B --> C{"Backup found?"}
    C -- Yes --> D{"RTC invalid or older than backup?"}
    D -- Yes --> E["Restore date from EEPROM"]
    D -- No --> F["Keep RTC date"]
    C -- No --> G{"RTC date valid?"}
    E --> H([RTC valid])
    F --> H
    G -- Yes --> I["Save date to EEPROM"]
    I --> H
    G -- No --> J([RTC invalid, see known issue 1])
```

### 9. ESP-01 connection

A state machine sends one AT command and checks for the reply on later loops.

```mermaid
stateDiagram-v2
    [*] --> Retry
    Retry --> CheckAT: wait over
    CheckAT --> EchoOff: OK
    EchoOff --> SetMode: OK
    SetMode --> JoinWiFi: OK
    JoinWiFi --> SingleLink: OK
    SingleLink --> Ready: OK
    Ready --> Connect: job due
    Connect --> WaitPrompt: connected
    WaitPrompt --> Sending: prompt received
    Sending --> WaitReply: SEND OK
    WaitReply --> Ready: connection closed
```

On an error, timeout, lost link or receive overflow the driver goes back to `Retry` and waits 8 s.

### 10. Cloud job priority

Checked only when the ESP-01 is ready.

```mermaid
flowchart TD
    A([Ready]) --> B{"Local change pending and 60 s since last try?"}
    B -- Yes --> C["Write thresholds to control channel"]
    B -- No --> D{"20 s since last upload slot?"}
    D -- Yes --> E{"Fresh valid reading?"}
    E -- Yes --> F["Upload patient data"]
    E -- No --> G["Skip this upload"]
    D -- No --> H{"60 s since last poll?"}
    H -- Yes --> I["Read control channel"]
    H -- No --> A
```

### 11. Remote threshold update

From the doctor or caregiver to the device.

```mermaid
sequenceDiagram
    participant U as Authorized user
    participant T as ThingSpeak
    participant M as LPC2148
    participant E as EEPROM
    U->>T: Write fields 1 to 5
    M->>T: Read latest entry
    T-->>M: JSON reply
    M->>M: Check status, ranges and version
    alt Accepted
        M->>E: Save and verify
    else Rejected
        M->>M: Keep current limits
    end
```

## 📂 Project structure

```text
.
├── README.md
├── .gitignore
├── project-src_codes/
│   ├── Startup.s
│   ├── main.c
│   ├── app_config.h
│   ├── types.h
│   ├── lpc2148_regs.h
│   ├── board.c / board.h
│   ├── i2c.c / i2c.h
│   ├── spi1.c / spi.h
│   ├── uart.c / uart.h
│   ├── max30102.c / max30102.h
│   ├── ppg.c / ppg.h
│   ├── alert.c / alert.h
│   ├── oled.c / oled.h
│   ├── menu.c / menu.h / ui.h
│   ├── keypad.c / keypad.h / keypad_defines.h
│   ├── interrupt.c / interrupt.h
│   ├── settings.c / settings.h
│   ├── rtc.c / rtc.h
│   ├── rtc_backup.c / rtc_backup.h
│   ├── esp01.c / esp01.h / wifi.h
│   └── majornithin.uvproj
├── project-images/
│   ├── 00_ALL_OLED_SCREENS_OVERVIEW.png
│   ├── 01_01_power_on_home.png
│   ├── 02_02_interrupt_admin_login.png
│   ├── 03_03_pin_entered.png
│   ├── 04_04_configuration_menu.png
│   ├── 05_05_edit_high_hr.png
│   ├── 06_06_edit_low_hr.png
│   ├── 07_07_edit_spo2_low.png
│   ├── 08_08_edit_date_menu.png
│   ├── 09_09_edit_day.png
│   ├── 10_10_edit_month.png
│   ├── 11_11_edit_year.png
│   ├── 12_12_edit_time_menu.png
│   ├── 13_13_edit_hour.png
│   ├── 14_14_edit_minute.png
│   ├── 15_15_edit_second.png
│   ├── 16_16_saved_confirmation.png
│   └── system_diagram.png
└── tests/
    ├── test_logic.c
    └── stubs/stub.c
```

### Files in `project-src_codes`

**Startup & application**

| File | Purpose |
|---|---|
| [`Startup.s`](project-src_codes/Startup.s) | Keil startup code, vectors, PLL to 60 MHz |
| [`main.c`](project-src_codes/main.c) | Initialisation and cooperative main loop |
| [`app_config.h`](project-src_codes/app_config.h) | Pins, timing, Wi-Fi and API settings |
| [`types.h`](project-src_codes/types.h) | Shared data types |
| [`lpc2148_regs.h`](project-src_codes/lpc2148_regs.h) | Register definitions |

**Board and drivers**

| File | Purpose |
|---|---|
| [`board.c`](project-src_codes/board.c), [`board.h`](project-src_codes/board.h) | Pin setup, 1 ms timer, LED, buzzer |
| [`i2c.c`](project-src_codes/i2c.c), [`i2c.h`](project-src_codes/i2c.h) | I2C0 master |
| [`spi1.c`](project-src_codes/spi1.c), [`spi.h`](project-src_codes/spi.h) | SPI0 master for the EEPROM |
| [`uart.c`](project-src_codes/uart.c), [`uart.h`](project-src_codes/uart.h) | UART0 (ESP-01) and UART1 (debug) |

**Sensing and alerts**

| File | Purpose |
|---|---|
| [`max30102.c`](project-src_codes/max30102.c), [`max30102.h`](project-src_codes/max30102.h) | Sensor setup and FIFO reading |
| [`ppg.c`](project-src_codes/ppg.c), [`ppg.h`](project-src_codes/ppg.h) | HR and SpO₂ estimation |
| [`alert.c`](project-src_codes/alert.c), [`alert.h`](project-src_codes/alert.h) | Alarm confirmation, recovery, outputs |

**User interface**

| File | Purpose |
|---|---|
| [`oled.c`](project-src_codes/oled.c), [`oled.h`](project-src_codes/oled.h) | SSD1306 driver and font |
| [`menu.c`](project-src_codes/menu.c), [`menu.h`](project-src_codes/menu.h), [`ui.h`](project-src_codes/ui.h) | Home screen, PIN login, menus |
| [`keypad.c`](project-src_codes/keypad.c), [`keypad.h`](project-src_codes/keypad.h), [`keypad_defines.h`](project-src_codes/keypad_defines.h) | Keypad scan and debounce |
| [`interrupt.c`](project-src_codes/interrupt.c), [`interrupt.h`](project-src_codes/interrupt.h) | EINT0 switch interrupt |

**Storage and time**

| File | Purpose |
|---|---|
| [`settings.c`](project-src_codes/settings.c), [`settings.h`](project-src_codes/settings.h) | Thresholds in EEPROM with CRC32 |
| [`rtc.c`](project-src_codes/rtc.c), [`rtc.h`](project-src_codes/rtc.h) | On-chip real-time clock |
| [`rtc_backup.c`](project-src_codes/rtc_backup.c), [`rtc_backup.h`](project-src_codes/rtc_backup.h) | Date backup in EEPROM |

**Cloud and project**

| File | Purpose |
|---|---|
| [`esp01.c`](project-src_codes/esp01.c), [`esp01.h`](project-src_codes/esp01.h), [`wifi.h`](project-src_codes/wifi.h) | ESP-01 and ThingSpeak state machine |
| [`majornithin.uvproj`](project-src_codes/majornithin.uvproj) | Keil project file |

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
2. **Configure** `project-src_codes/app_config.h`:
   ```c
   #define WIFI_SSID              "REPLACE_WITH_WIFI_SSID"   /* 2.4 GHz network */
   #define WIFI_PASSWORD          "REPLACE_WITH_WIFI_PASSWORD"
   #define PATIENT_WRITE_API_KEY  "..."
   #define CONTROL_READ_API_KEY   "..."
   #define CONTROL_WRITE_API_KEY  "..."
   #define CONTROL_CHANNEL_ID     "..."
   ```
   Do not commit your real values.
3. **Build:** open `project-src_codes/majornithin.uvproj`. In *Options for Target → Output*, tick **Create HEX File**, then press **F7**.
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
gcc -Wall -std=c99 -Ifirmware tests/test_logic.c tests/stubs/stub.c project-src_codes/alert.c project-src_codes/settings.c -o tests/test_logic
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

These screens are **mock-ups** of the firmware's OLED text layout, not photographs from the board.

<table>
<tr>
<td align="center" width="33%"><img src="project-images/00_ALL_OLED_SCREENS_OVERVIEW.png" alt="All screens overview" width="100%"><br><sub><b>All screens overview</b></sub></td>
<td align="center" width="33%"><img src="project-images/01_01_power_on_home.png" alt="Home screen" width="100%"><br><sub><b>Home screen</b></sub></td>
<td align="center" width="33%"><img src="project-images/02_02_interrupt_admin_login.png" alt="Admin login" width="100%"><br><sub><b>Admin login</b></sub></td>
</tr>
<tr>
<td align="center" width="33%"><img src="project-images/03_03_pin_entered.png" alt="PIN entered" width="100%"><br><sub><b>PIN entered</b></sub></td>
<td align="center" width="33%"><img src="project-images/04_04_configuration_menu.png" alt="Configuration menu" width="100%"><br><sub><b>Configuration menu</b></sub></td>
<td align="center" width="33%"><img src="project-images/05_05_edit_high_hr.png" alt="Edit HR high" width="100%"><br><sub><b>Edit HR high</b></sub></td>
</tr>
<tr>
<td align="center" width="33%"><img src="project-images/06_06_edit_low_hr.png" alt="Edit HR low" width="100%"><br><sub><b>Edit HR low</b></sub></td>
<td align="center" width="33%"><img src="project-images/07_07_edit_spo2_low.png" alt="Edit SpO₂ low" width="100%"><br><sub><b>Edit SpO₂ low</b></sub></td>
<td align="center" width="33%"><img src="project-images/08_08_edit_date_menu.png" alt="Date menu" width="100%"><br><sub><b>Date menu</b></sub></td>
</tr>
<tr>
<td align="center" width="33%"><img src="project-images/09_09_edit_day.png" alt="Edit day" width="100%"><br><sub><b>Edit day</b></sub></td>
<td align="center" width="33%"><img src="project-images/10_10_edit_month.png" alt="Edit month" width="100%"><br><sub><b>Edit month</b></sub></td>
<td align="center" width="33%"><img src="project-images/11_11_edit_year.png" alt="Edit year" width="100%"><br><sub><b>Edit year</b></sub></td>
</tr>
<tr>
<td align="center" width="33%"><img src="project-images/12_12_edit_time_menu.png" alt="Time menu" width="100%"><br><sub><b>Time menu</b></sub></td>
<td align="center" width="33%"><img src="project-images/13_13_edit_hour.png" alt="Edit hour" width="100%"><br><sub><b>Edit hour</b></sub></td>
<td align="center" width="33%"><img src="project-images/14_14_edit_minute.png" alt="Edit minute" width="100%"><br><sub><b>Edit minute</b></sub></td>
</tr>
<tr>
<td align="center" width="33%"><img src="project-images/15_15_edit_second.png" alt="Edit second" width="100%"><br><sub><b>Edit second</b></sub></td>
<td align="center" width="33%"><img src="project-images/16_16_saved_confirmation.png" alt="Saved confirmation" width="100%"><br><sub><b>Saved confirmation</b></sub></td>
</tr>
</table>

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

## 👤 Author

**Potnuru Nithin Kumar**
