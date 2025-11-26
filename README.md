# 🌐 Connected Devices Project – Progress Report

## 👥 Engineer Buddies
- **André Vasconcelos**  
- **Rhyan Matos**

---

# 📅 Project Progress Report

This document details the evolution of the firmware development, organized by implementation weeks (newest → oldest), mapping the developed functionalities to the proposed functional requirements.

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
  - **HTML**  
  - **CSS**  
  - **JavaScript**  
- REST API available for configuration interaction.  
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
| RGB LED Status Indication | ⚠️ | LED logic complete; final task integration pending. |
| Event Logging (MicroSD) | ✅ | Asynchronous, audit-safe logging. |
| TFT Brightness Control | ✅ | ADC → PWM fully functional. |
| JSON Configurations (User/Factory) | ✅ | Read, fallback, web editing all working. |
| Wi-Fi Connectivity | ✅ | SoftAP operational. |
| MQTT Publishing | 🔄 | SSL certificates OK; final integration in progress. |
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
- Finalize MQTT integration and ensure reconnection stability.  
- Integrate graphical library for TFT data rendering.  
- Begin implementing the **Power Saving Strategy**.  

---

# 📌 TODO

## 💡 LED Module Improvements
- [ ] Create `reset_led_color()`  
- [ ] Move LED initialization to `sdservice`  
- [ ] Add constants such as `YELLOW_RGB`, `GREEN_RGB`, etc.  

## ⚙️ Module Initialization & Task Management
- [x] Modify `dht20_init()` to start `sensor_task` directly  
- [x] Extract configuration logic into separate module  

## 📝 Documentation & Cleanup
- [ ] Improve comments across modules  
- [ ] Translate all comments and docs into English  

---

# 📅 Weekly Contribution Chart

| Week | Rhyan Matos | André Vasconcelos |
|------|:-----------:|:----------------:|
| Week 0 | 50% | 50% |
| Week 1 | 50% | 50% |
| Week 2 | 50% | 50% |
| Week 3 | 50% | 50% |
| Week 4 | 0% | 0% |

---
