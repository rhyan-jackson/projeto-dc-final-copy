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

Semana: 3

​Contribuições: 118827: 50% | 120495: 50%

​Progresso:

*​Conectividade Wi-Fi:* (concluída) Na semana anterior, a conectividade era apenas experimental. Nesta semana, o componente wifi foi estruturado para operar em modo SoftAP, permitindo a conexão direta de clientes para configuração e monitorização.

*​Leitura de Sensores - DHT20:* (concluída) Finalizámos a Task FreeRTOS dedicada ao sensor. Foi implementada uma estrutura de dados partilhada e protegida (global_data), garantindo leituras não bloqueantes e disponibilidade dos dados para outros serviços.

*​Interface Web e Dashboard:* (concluída) Desenvolvimento completo do webservice. O ESP32-C6 agora aloja um servidor HTTPS que serve ficheiros estáticos do cartão SD, disponibiliza uma API REST para dados em tempo real e apresenta um dashboard visual com atualizações automáticas.
​Arquitetura de Ficheiros e Configuração: (concluída) O serviço de cartão SD (sdservice) foi reescrito para suportar multitarefa e leitura em chunks, evitando a exaustão de RAM. Foi também implementado um sistema de configuração JSON robusto com mecanismo de fallback.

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
