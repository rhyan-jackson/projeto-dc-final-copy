# Projeto de Dispositivos Conectados

Engineer buddies:
* André Vasconcelos
* Rhyan Matos

## Note to the professor

> **Note:** Please also review the branch **`wifi-and-webpanel` and folder "transition"**.
> This transition folder has AI-generated code that will be used as base for our implementation and ideas.
> This branch has not yet been merged into **`main`**, but it includes a more complete and detailed implementation of SD card logging features.

## TODO
### 💡 LED Module Improvements

* [ ] Implement `reset_led_color()` function within the LED control module.
* [ ] Move the `init_led()` call/logic into the `sdservice` module, as it will be responsible for LED administration.
* [ ] Add the option to insert constants like YELLOW_RGB, GREEN_RGB... (maybe create a function called *_constant(rgb color, [frequency]))

### ⚙️ Module Initialization and Task Management

* [ ] Modify `dht20_init()` to initialize and start the `sensor_task` directly within the DHT20 module.
* [ ] Extract the configuration logic/task initialization into a dedicated external module.

### 📝 Documentation and Code Cleanup

* [ ] Organize and enhance comments across all implemented modules, ensuring clarity and consistency.
* [ ] Translate all module comments and documentation strings to English.

## 📅 Weekly progress

| Week | Rhyan Matos | Andre Vasconcelos |
| :---: | :---: | :---: |
| **Week #1** | 50% | 50% |
| **Week #2** | 50% | 50% |
| **Week #3** | 0% | 0% |
| **Week #4** | 0% | 0% |
| **Week #5** | 0% | 0% |
