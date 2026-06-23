# Heterogeneous Multi-Board IoT Environmental Gateway (The HAL Flex)

An advanced, dual-architecture IoT gateway utilizing an **8-bit AVR microcontroller (ATmega2560)** as a bare-metal sensor edge node and a **32-bit Tensilica dual-core SoC (ESP32)** as an asynchronous web server gateway. The system concurrently distributes real-time environmental telemetry across local parallel hardware (LCD1602), a Personal Area Network (HM-10 BLE), and a Local Area Network (Wi-Fi/HTTP).

---

## 🛠️ System Architecture & Tech Stack

* **Edge Processing Node:** ATmega2560 (Compiled in bare-metal AVR C via avr-gcc)
* **Wireless Gateway Node:** ESP32 Dev Module (PlatformIO / C++)
* **Sensor Array:** MQ-6 (LPG/Propane), DHT22 (Temp/Humidity), BMP280 (Barometric Pressure via I2C)
* **Local UI / Signaling:** LCD1602 (Parallel 4-bit bus), Passive/Active Buzzer Alert Topology
* **Network Analysis Tools:** Wireshark Packet Analyzer, Mobile BLE Tracers
* **Protocols Managed:** I2C, UART/USART, BLE 4.0, TCP/IP, HTTP, WiFi (802.11)


---

## 🚀 Engineering Features & Protocol Implementation

### 1. Bare-Metal Memory-Mapped Drivers (AVR C)
Avoided the bloated abstraction layers of standard Arduino frameworks. All peripheral configurations are initialized directly at the silicon register level:
* **USART0/1/2:** Configured hardware baud registers (`UBRRnH/L`), control status registers (`UCSRnB/C`), and transmission wait-states (`UDREn`) for multi-channel data streaming.
* **I2C / TWI Engine:** Explicit control of Bit Rate Register (`TWBR`) and Status Register (`TWSR`) to communicate with the BMP280 register map.
* **Parallel 4-Bit Handshake:** Implemented precision microsecond bit-banging (`_delay_us`) to execute the hard-coded startup sequence for the LCD1602 display engine.

### 2. Multi-Protocol Telemetry Matrix
The system serializes data into a custom frame format (`T:XX|H:XX|G:XX|B:XX\r\n`) and distributes it across three distinct network domains simultaneously:
* **LAN:** Served as JSON endpoints via the ESP32 Wi-Fi interface.
* **PAN:** Advertised locally via the custom serial transceiver characteristic (`0xFFE1`) on the HM-10 Bluetooth Low Energy radio.
* **Physical Layer:** Output visually to a 16x2 character display with an active safety alert loop triggering a buzzer on pin `PB4` if gas density crosses a critical threshold.

---

## ⚡ Real-World Engineering Obstacles & Solutions

### 📊 Obstacle 1: High-Current Voltage Sags
* **The Problem:** The MQ-6 gas sensor contains an internal heating element that pulls a high continuous current (150mA). When powered directly from the ATmega2560 bus, it pulled down the rail voltage, causing unstable ADC readings and rendering the LCD screen completely illegible due to contrast shifts.
* **The Solution:** Implemented an external Elegoo breadboard power supply module to create isolated power rails. Separated the sensitive sensor logic/display buses from the high-current heating circuit while maintaining a unified common ground return path. Added a 10kΩ rotary potentiometer to terminal `V0` of the LCD to dynamically lock in high-contrast readability.

### ⚡ Obstacle 2: Logic Level Mismatches 5V -> 3.3V
* **The Problem:** The ATmega2560 operates on 5V logic levels, whereas the ESP32 is non-5V-tolerant and runs strictly on 3.3V. Sending raw serial telemetry data out of the Mega's `TX2` pin directly into the ESP32 `RX2` pin risked degrading or frying the ESP32's internal multiplexer gates.
* **The Solution:** Designed a hardware **voltage divider network** using a 1kΩ and 2kΩ resistor pair. This safely stepped down the signal amplitude by roughly 34% to a clean, stable 3.33V:
    V_out = 5V • ({2000} / {1000 + 2000} ) = 3.33V 
    The return path from the ESP32 `TX2` to the Mega `RX2` was kept direct, as the ESP32's 3.3V output satisfies the Mega's minimum digital High logic threshold.

### 🌐 Obstacle 3: Network Synchronization Dropouts & Loop Blocks
* **The Problem:** Initial prototype builds hosted a fully synchronous web server on the ESP32. Whenever a desktop browser requested the dashboard, the ESP32 had to freeze its loop, render an entire heavy HTML packet string, and output it. This caused the ESP32 to drop incoming serial bytes from the Mega, corrupting telemetry variables. 
* **The Solution:** Decoupled the architecture completely. Refactored the web server to host an extremely lightweight backend JSON data endpoint (`GET /json`). Programmed the client-side dashboard with an asynchronous JavaScript **AJAX polling interval**. The browser now fetches tiny JSON payloads every 5000ms, updating specific DOM text fields dynamically without page refreshes or serial queue bottlenecks.

---

## 🔍 Network Inspection & Diagnostics (Wireshark Logs)

Verification of the network topology was analyzed at the frame level using Wireshark captured over the active network interface card (`en0`):

1.  **Layer 2 Hardware Mapping (ARP):**
    Captured local broadcasts proving proper physical layer addressing. The Espressif wireless stack successfully pushes out Address Resolution Protocol frame requests (`Who has 192.168.1.9? Tell 192.168.1.4`) to map out terminal destinations.
2.  **Layer 4 & 7 Handshakes (TCP/HTTP):**
    Isolated and verified unencrypted HTTP traffic streams. Analysis of the raw hex dumps explicitly exposed incoming `GET / HTTP/1.1` request headers alongside temporary `[TCP Retransmission]` anomalies, validating network reliability over noisy wireless environments.
3.  **PAN Protocol Constraints (BLE Payload Splits):**
    Analyzed raw hex streams through mobile BLE diagnostics. Discovered a strict 20-byte Maximum Transmission Unit (**MTU**) limit native to the legacy BLE 4.0 chip layer. The logs confirmed the data string split precisely at the 20-byte threshold, requiring strict framing alignment on the receiving application end:
    * *Packet 1 (20-byte limit reached):* `T_DHT:27.6|H:51.5|G:`
    * *Packet 2 (Remaining Buffer):* `270|T_BMP:542352\r\n`

---

## 🔮 Future Enhancements & Roadmap

* **Phase 2:** Execute full sensor calibration mathematical modeling for the MQ-6 gas sensor using clean air baseline resistance tracking ($R_0$ curve evaluation).
* **Phase 3:** Integrate the Bosch compensation formulas into the ATmega2560 firmware to translate the raw uncompensated BMP280 registers (`542352`) into real-world atmospheric units (Pascals).
* **Phase 4:** Migrate the system from a local unencrypted HTTP web server to an external Cloud broker utilizing the lightweight **MQTT** protocol for long-distance remote telemetry tracking.