# Projeto de Dispositivos Conectados

Engineer buddies:
* André Vasconcelos
* Rhyan Matos

# Weekly 3 Progress Report

**Week:** 3
**Contributions:**
* **118827:** 50 %
* **120495:** 50 %

---

## Progress Achieved

### 1. Wi-Fi Connectivity
In the previous week, connectivity was merely experimental. This week, the `wifi` component was structured to operate in **SoftAP** (Access Point) mode. The device now creates its own network (SSID and Password configurable via Kconfig), allowing direct client connection for initial configuration and monitoring.

### 2. Sensor Readings - DHT20 (Completed)
The dedicated *FreeRTOS Task* for interacting with the DHT20 sensor was finalized. A protected shared data structure (`global_data`) was implemented, ensuring that sensor readings do not block the main flow and that data is securely available for other services (such as the Web server).

### 3. Web Interface and Dashboard (Completed)
Full development of the `webservice` component. The ESP32-C6 now hosts an HTTPS server capable of:
* **Serving Static Files:** Direct reading of HTML, CSS, and JS from the SD card.
* **REST API:** Implementation of endpoints (`/api/system` and `/save`) for real-time data reading (JSON) and configuration saving.
* **Frontend:** Creation of a visual dashboard (thermometer, humidity gauge, and system charts) with automatic updates via AJAX.

### 4. File Architecture and Configuration (Refactoring)
The SD card service (`sdservice`) was rewritten to support **multitasking** (using Mutexes) and **streaming reading** (chunks), preventing RAM exhaustion when serving large files to the browser. Additionally, a robust JSON configuration system with a *fallback* mechanism (attempts to read user configuration; if it fails, loads default configuration) was implemented.

---

## Next Steps
* Validate and stabilize MQTT communication (QoS and reconnection tests).

## TODO
### 💡 LED Module Improvements

* [ ] Implement `reset_led_color()` function within the LED control module.
* [ ] Move the `init_led()` call/logic into the `sdservice` module, as it will be responsible for LED administration.
* [ ] Add the option to insert constants like YELLOW_RGB, GREEN_RGB... (maybe create a function called *_constant(rgb color, [frequency]))

### ⚙️ Module Initialization and Task Management

* [x] Modify `dht20_init()` to initialize and start the `sensor_task` directly within the DHT20 module.
* [x] Extract the configuration logic/task initialization into a dedicated external module.

### 📝 Documentation and Code Cleanup

* [ ] Organize and enhance comments across all implemented modules, ensuring clarity and consistency.
* [ ] Translate all module comments and documentation strings to English.

## 📅 Weekly progress

| Week | Rhyan Matos | Andre Vasconcelos |
| :---: | :---: | :---: |
| **Week #1** | 50% | 50% |
| **Week #2** | 50% | 50% |
| **Week #3** | 50% | 50% |
| **Week #4** | 0% | 0% |
| **Week #5** | 0% | 0% |
