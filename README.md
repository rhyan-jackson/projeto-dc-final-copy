# 🌐 Connected Devices Project – Progress Report

## 👥 Engineer Buddies
- **André Vasconcelos**
- **Rhyan Matos**

---

# 📅 Project Progress Report

This document details the evolution of the firmware development, organized by implementation weeks (newest → oldest), mapping the developed functionalities to the proposed functional requirements.

---

## 🟥 Week 5: Graphics, UI Polish, SPI Sharing & Security (03 Dec – 09 Dec)

**Contributions:** Rhyan Matos: 50% | André Vasconcelos: 50%

### 🚀 Progress

### **🔐 Security & Data Integrity – Complete**
- **Cryptographic Service:** Implemented the `cryptoservice` component using hardware-accelerated mbedTLS.
- **Credential Protection:** Wi-Fi passwords stored in `config.json` are now encrypted using **AES-256-CBC**. The system decrypts them on-the-fly during boot using a secure Initialization Vector (IV).
- **Log Auditability:** Each entry in `sensor.log` is now signed with an **HMAC-SHA256** signature. This ensures that any tampering with the historical data on the SD card can be detected.
- **Hardware Root of Trust:** Encryption keys are not hardcoded; they are securely loaded from the ESP32 **eFuse (BLOCK_KEY5)** at runtime.

### **📊 TFT Graphics & Data Visualization – Complete**
- **Custom Driver:** Implemented a dedicated `st7735_driver` and `graphics` library from scratch to draw pixels, lines, rectangles, and text on the ST7735S display.
- **Graphing Engine:** Created `graph.c` to plot real-time Temperature and Humidity history on the screen, including auto-wrapping and axis drawing.
- **View Manager:** Implemented a system to toggle between the **Data Graph** and a **Splash Image** using a physical button (GPIO 9).

### **🌈 Enhanced Visual Feedback – Complete**
- **Rainbow Mode:** Developed a smooth RGB "Rainbow" effect (`led_rainbow`) specifically to indicate when the device is in **SoftAP Mode** (Configuration Mode).
- **Task Management:** Implemented logic (`led_rainbow_start`/`stop`) to suspend the standard status LED task while the rainbow effect is active, preventing resource conflicts.

### **⚡ Hardware Resource Management (SPI Sharing) – Complete**
- **SPI Conflict Resolution:** Fixed critical initialization errors when both the **SD Card** and **TFT Display** attempt to control the same SPI bus (Host SPI2).
- **Logic:** The driver now detects `ESP_ERR_INVALID_STATE` to identify if the bus is already active and allows the second device to attach gracefully without crashing.

### **🖥 Dashboard & Connectivity Refinement – Complete**
- **Granular Status:** Updated the Web Dashboard (`index.html`/`script.js`) to distinctively display **Station Mode** status separately from **SoftAP** status, with real-time badges.
- **Data Integrity:** Refined JSON parsing memory management (`cJSON`) to prevent leaks during frequent configuration reloads.
- **Security:** Integrated `cryptoservice` dependencies into the main build flow for future credential handling.

---

## 🟧 Week 4: Resilience, Dynamic Config & MQTT Finalization (27 Nov – 02 Dec)

**Contributions:** Rhyan Matos: 50% | André Vasconcelos: 50%

### 🚀 Progress

### **✔ Dynamic Wi-Fi & Failover Strategy – Complete**
- **Implementation:** Refactored Wi-Fi logic to support **Station Mode** (connecting to a router) using credentials loaded from `config.json`.
- **Failover:** Implemented a robust fallback mechanism. If the device fails to connect to the configured network (Station), it automatically reverts to **SoftAP mode** to allow reconfiguration.

### **✔ MQTT Asynchronous Service – Complete**
- **Implementation:** Created a dedicated `mqtt_service` component.
- **Architecture:** Uses an internal **Queue** to decouple sensor reading from network publishing. This ensures that network latency or disconnections do not block the sensor tasks.

### **🛡 System Resilience & Error Handling – Complete**
- **SD Card Protection:** Implemented logic to handle SD card removal during runtime without crashing.
- **Queue Management:** Added drop-counting logic to warn via UART if the logging queue becomes full.

### **⚙️ Full Web Configuration – Complete**
- **Feature:** The Web Dashboard now includes a form to edit Wi-Fi credentials, Device Name, and Sensor Period.
- **Action:** Clicking "Save" writes to `config.json` on the SD card and triggers a system restart to apply changes.

---

## 🟦 Week 3: Connectivity, Webserver and MQTT (22 Nov – 26 Nov)

**Contributions:** Rhyan Matos: 50% | André Vasconcelos: 50%

### 🚀 Progress

### **✔ Wi-Fi Connectivity (SoftAP) – Complete**
- **Requirement:** Wi-Fi connectivity and data publication.
- **Implementation:** The ESP32 operates in **SoftAP mode**, allowing direct device connection for configuration and monitoring.

### **🔄 MQTT Publishing – In Progress**
- **Requirement:** Publish sensor readings to a remote MQTT broker.
- **Implementation:** Secure connection (MQTTS) validated using certificates. Integration with the sensor task is being finalized.

### **🖥 Web Interface & Dashboard – Extra Feature (Complete)**
- Fully functioning HTTPS webserver serving static files from the **SD card** (HTML/CSS/JS).
- Dashboard with animated thermometer and hygrometer, updated via polling.
- Reading all web assets from the SD ensures modularity and allows updates without reflashing the firmware.

### **🛠 Configuration Reading & Enforcement – Complete**
- JSON configuration system with **User → Factory fallback**.
- Editable via web endpoint.

---

## 🟩 Week 2: Peripherals, Power & Hardware Interface (17 Nov – 21 Nov)

**Contributions:** Rhyan Matos: 50% | André Vasconcelos: 50%

### **💡 TFT Brightness Control – Complete**
- ADC read (OneShot) from potentiometer → PWM adjustment with smoothing.

### **📊 TFT Data Visualization – Partial**
- Backlight hardware fully implemented. Graphics library pending integration.

### **🌈 RGB LED Status Indicator – Complete**
- Non-blocking LED blinking tasks integrated with `sdservice` for write operations and error states.

---

## 🟨 Week 1: Drivers, Sensors & File System (08 Nov – 14 Nov)

**Contributions:** Rhyan Matos: 50% | André Vasconcelos: 50%

### **🌡 DHT20 Sensor Reading – Complete**
- I2C driver with CRC8 validation and thread-safe global structure.

### **💾 Event Logging (MicroSD) – Complete**
- `sdservice` using Queues + Mutexes for asynchronous logging.

### **📄 JSON Configuration Reading – Complete**
- Uses `cJSON` to read `config.json` on boot for dynamic sampling period.

---

## 🟥 Week 0: Initial Setup (31 Oct – 07 Nov)

**Contributions:** Rhyan Matos: 50% | André Vasconcelos: 50%

### **📁 Project Structure – Complete**
- ESP-IDF environment setup, `CMakeLists.txt`, component folder structure, and initial documentation.

---

# 📌 Functional Requirements Summary

| Functional Requirement | Status | Notes |
|------------------------|:------:|-------|
| Temperature/Humidity Reading (Configurable) | ✅ | Fully implemented (DHT20 + dynamic JSON config). |
| **TFT Screen Data Visualization** | ✅ | **Drivers, Graphics Lib, and Real-time Graphing implemented.** |
| RGB LED Status Indication | ✅ | LED logic integrated with SD, error states, and **Rainbow Mode**. |
| Event Logging (MicroSD) | ✅ | Asynchronous logging with **HMAC-SHA256 signatures**. |
| TFT Brightness Control | ✅ | ADC → PWM fully functional. |
| JSON Configurations (User/Factory) | ✅ | Read/Write via Web, **AES-256 Encrypted Credentials**. |
| Wi-Fi Connectivity | ✅ | Dynamic Station Mode with AP Fallback. |
| MQTT Publishing | ✅ | Secure SSL connection with Async Queue service. |
| Power Consumption Strategy | ⚠️ | Planned (see below). |
| **Serve Web Files (HTML/CSS/JS) from SD Card** | ✅ | Fully supported by the webserver. |

---

# 🔋 Power Consumption Reduction Strategy *(Planned)*

To meet the functional requirement for energy efficiency, the system will implement:

- ESP32 **Light-Sleep mode** between sampling intervals.
- **Modem-sleep** to reduce Wi-Fi radio power usage.
- Dynamic frequency scaling.
- Backlight timeout / dimming based on activity.

This will be implemented once core features are stable.

---

# 🚧 Next Steps
- Implement **Deep Sleep / Light Sleep** strategies.
- Perform long-duration stability tests (48h+).
- Finalize documentation and code cleanup.

# 📅 Weekly Contribution Chart

| Week | Rhyan Matos | André Vasconcelos |
|------|:-----------:|:----------------:|
| Week 0 | 50% | 50% |
| Week 1 | 50% | 50% |
| Week 2 | 50% | 50% |
| Week 3 | 50% | 50% |
| Week 4 | 50% | 50% |
| **Week 5** | **50%** | **50%** |

---
