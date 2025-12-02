# 🌐 Connected Devices Project – Progress Report

## 👥 Engineer Buddies
- **André Vasconcelos**
- **Rhyan Matos**

---

# 📅 Project Progress Report

This document details the evolution of the firmware development, organized by implementation weeks (newest → oldest), mapping the developed functionalities to the proposed functional requirements.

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
- **Features:** Conditional startup (only starts if online) and automatic data queuing.

### **🛡 System Resilience & Error Handling – Complete**
- **SD Card Protection:** Implemented logic to handle SD card removal during runtime without crashing.
- **Queue Management:** Added drop-counting logic to warn via UART if the logging queue becomes full (e.g., if SD write is too slow).
- **Memory Safety:** Optimized configuration parsing to use Heap instead of Stack for large JSON buffers.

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
- **Implementation:** Secure connection (MQTTS) validated using certificates (`servercert.pem`, `prvtkey.pem`). Integration with the sensor task is being finalized.

### **🖥 Web Interface & Dashboard – Extra Feature (Complete)**
- Fully functioning HTTPS webserver serving static files from the **SD card**, including:  
  - **HTML** - **CSS** - **JavaScript** - REST API available for configuration interaction.  
- Dashboard with animated thermometer and hygrometer, updated via polling.  
- Reading all web assets from the SD ensures modularity and allows updates without reflashing the firmware.

### **🛠 Configuration Reading & Enforcement – Complete**
- JSON configuration system with **User → Factory fallback**.  
- Editable via web endpoint.  
- Automatic switch to `default_config.json` if `config.json` is missing or invalid.

---

## 🟩 Week 2: Peripherals, Power & Hardware Interface (17 Nov – 21 Nov)

**Contributions:** Rhyan Matos: 50% | André Vasconcelos: 50%

### **💡 TFT Brightness Control – Complete**
- ADC read (OneShot) from potentiometer → PWM adjustment.
- Includes smoothing and 2% brightness floor to prevent flicker.

### **📊 TFT Data Visualization – Partial**
- Backlight hardware fully implemented.
- Graphics library integration still pending in `main`.

### **🌈 RGB LED Status Indicator – Complete**
- Non-blocking LED blinking tasks.  
- Integrated with `sdservice` for:
  - Yellow blink → write operations  
  - Red blink → critical failures  

---

## 🟨 Week 1: Drivers, Sensors & File System (08 Nov – 14 Nov)

**Contributions:** Rhyan Matos: 50% | André Vasconcelos: 50%

### **🌡 DHT20 Sensor Reading – Complete**
- I2C driver with CRC8 validation.  
- Thread-safe global structure for sharing readings.

### **💾 Event Logging (MicroSD) – Complete**
- `sdservice` using Queues + Mutexes.  
- Asynchronous logging via `sd_log_line_async`.  
- Ensures SD latency doesn't block system tasks.

### **📄 JSON Configuration Reading – Complete**
- Uses `cJSON` for parsing.
- Reads `config.json` on boot to define sampling period dynamically.

---

## 🟥 Week 0: Initial Setup (31 Oct – 07 Nov)

**Contributions:** Rhyan Matos: 50% | André Vasconcelos: 50%

### **📁 Project Structure – Complete**
- ESP-IDF environment setup  
- `CMakeLists.txt`, `sdkconfig`, component folder structure  

### **📝 Documentation – Ongoing**
- Initial README drafted  
- Datasheets added  

---

# 📌 Functional Requirements Summary

| Functional Requirement | Status | Notes |
|------------------------|:------:|-------|
| Temperature/Humidity Reading (Configurable) | ✅ | Fully implemented (DHT20 + dynamic JSON config). |
| TFT Screen Data Visualization | ⚠️ | Backlight OK; graphics pending. |
| RGB LED Status Indication | ✅ | LED logic integrated with SD and error states. |
| Event Logging (MicroSD) | ✅ | Asynchronous, audit-safe logging with removal handling. |
| TFT Brightness Control | ✅ | ADC → PWM fully functional. |
| JSON Configurations (User/Factory) | ✅ | Read, fallback, web editing, and auto-restart working. |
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
- Peripheral shutdown (ADC, I2C) when inactive.

This will be implemented once core features are stable.

---

# 🚧 Next Steps
- Integrate graphical library for TFT data rendering.  
- Begin implementing the **Power Saving Strategy**.  
- Perform long-duration stability tests.

# 📅 Weekly Contribution Chart

| Week | Rhyan Matos | André Vasconcelos |
|------|:-----------:|:----------------:|
| Week 0 | 50% | 50% |
| Week 1 | 50% | 50% |
| Week 2 | 50% | 50% |
| Week 3 | 50% | 50% |
| Week 4 | 50% | 50% |

---
