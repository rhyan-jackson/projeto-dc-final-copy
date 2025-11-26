# Projeto de Dispositivos Conectados

**Engineer buddies:**
* André Vasconcelos
* Rhyan Matos

---

# 📅 Relatório de Progresso do Projeto

Este documento detalha a evolução do desenvolvimento do firmware, organizado por semanas de implementação (da mais recente para a inicial), mapeando as funcionalidades desenvolvidas contra os requisitos funcionais propostos.

---

## Semana 3: Conectividade, Webserver e MQTT (22 Nov - 26 Nov)

**Contribuições:** Rhyan Matos: 50% | André Vasconcelos: 50%

**Progresso:**

* **Conectividade Wi-Fi (SoftAP):** (Completa)
    * *Requisito:* Publicação/Conectividade Wi-Fi.
    * *Implementação:* O ESP32 foi estruturado para operar em modo **SoftAP**, permitindo a conexão direta de dispositivos para configuração e monitorização.

* **Publicação MQTT:** (Em Progresso)
    * *Requisito:* Publicação das leituras num broker MQTT remoto.
    * *Implementação:* A infraestrutura de segurança foi integrada. Já foi validado o funcionamento com certificados (`servercert.pem`, `prvtkey.pem`) para conexão segura (MQTTS). A integração final com a task de sensores para envio dos dados está em fase de conclusão.

* **Interface Web e Dashboard:** (Funcionalidade Extra - Completa)
    * *Implementação:* Desenvolvimento completo do `webservice`. O ESP32 aloja um servidor HTTPS que serve ficheiros estáticos do cartão SD e disponibiliza uma API REST.
    * *Visualização:* Inclui um dashboard visual (HTML/CSS/JS) com termómetro e higrómetro animados, atualizados automaticamente via polling, suprindo temporariamente a visualização de dados enquanto o grafismo do TFT é finalizado.

* **Leitura e Enforcing de Configurações:** (Completa)
    * *Requisito:* Leitura de configurações (Utilizador/Fabricante).
    * *Implementação:* Implementado sistema de configuração JSON robusto com mecanismo de **Fallback**. O sistema tenta ler a configuração do utilizador (`www/config.json`); em caso de falha ou ausência, carrega automaticamente a predefinição de fabricante (`default_config.json`). Inclui endpoint Web para edição e gravação dos parâmetros.

---

## Semana 2: Periféricos, Energia e Interface de Hardware (17 Nov - 21 Nov)

**Contribuições:** Rhyan Matos: 50% | André Vasconcelos: 50%

**Progresso:**

* **Controlo de brilho do ecrã TFT:** (Completa)
    * *Requisito:* Controlo de brilho do ecrã TFT através de potenciómetro.
    * *Implementação:* O componente `tft` foi criado para ler o valor do potenciómetro via ADC (OneShot) e ajustar o *Duty Cycle* do PWM do backlight. Foi incluída lógica de suavização e um limite mínimo de 2% para evitar cintilação.

* **Visualização de dados no ecrã TFT:** (Parcial)
    * *Requisito:* Visualização de dados no ecrã TFT.
    * *Estado:* O controlo de hardware (Backlight) está funcional. A biblioteca gráfica para escrita de caracteres/dados no LCD ainda está pendente de integração no `main`.

* **Indicação de estado através do LED RGB:** (Completa)
    * *Requisito:* Indicação de estado [normal:verde | erro:vermelho | transmissão:amarelo].
    * *Implementação:* O componente LED foi aprimorado para suportar tarefas de *blink* não bloqueantes. Foi integrado com o `sdservice` para piscar a amarelo durante operações de escrita no cartão e vermelho em falhas críticas.
  
---

## Semana 1: Drivers, Sensores e Sistema de Ficheiros (08 Nov - 14 Nov)

**Contribuições:** Rhyan Matos: 50% | André Vasconcelos: 50%

**Progresso:**

* **Leitura de Sensores - DHT20:** (Completa)
    * *Requisito:* Leitura da temperatura e humidade com período configurável.
    * *Implementação:* Desenvolvimento do driver I2C para o sensor, incluindo verificação de integridade CRC8. Foi criada uma estrutura de dados global thread-safe para partilha das leituras.

* **Registo do log de eventos (MicroSD):** (Completa)
    * *Requisito:* Registo auditável em ficheiro no cartão microSD.
    * *Implementação:* Desenvolvimento do `sdservice` e `sdcard`. Foi implementada uma arquitetura baseada em Filas (Queues) e Mutexes para permitir o logging assíncrono (`sd_log_line_async`), garantindo que a latência do cartão SD não bloqueie o sistema.

* **Leitura de Configurações JSON:** (Completa)
    * *Requisito:* Leitura de ficheiro(s) JSON.
    * *Implementação:* Integração da biblioteca `cJSON` para parsing. O sistema lê o ficheiro `config.json` no arranque para definir dinamicamente o período de amostragem.

---

## Semana 0: Configuração Inicial (31 Out - 07 Nov)

**Contribuições:** Rhyan Matos: 50% | André Vasconcelos: 50%

**Progresso:**

* **Estrutura do Projeto:** (Completa) Inicialização do repositório Git, configuração do ambiente de desenvolvimento ESP-IDF (`CMakeLists.txt`, `sdkconfig`) e definição da estrutura de componentes e pastas (`components`, `main`, `documents`).
* **Documentação:** (Em andamento) Criação do README inicial e inclusão de datasheets de referência.

---

## Resumo do Estado dos Requisitos

| Requisito Funcional | Estado | Notas |
| :--- | :---: | :--- |
| Leitura Temp/Humidade (Configurável) | ✅ Completo | DHT20 + Configuração JSON dinâmica. |
| Visualização no Ecrã TFT | ⚠️ Parcial | Backlight/Potenciómetro OK. Grafismo pendente. |
| Indicação LED RGB | ⚠️ Parcial | Falta Integrar com tarefas (escrita SD/erros). |
| Log de Eventos (MicroSD) | ✅ Completo | Logs assíncronos e auditáveis. |
| Controlo Brilho TFT | ✅ Completo | ADC -> PWM funcional. |
| Configurações JSON (User/Factory) | ✅ Completo | Leitura, Fallback e Escrita via Web. |
| Conectividade Wi-Fi | ✅ Completo | Modo SoftAP operacional. |
| Publicação MQTT | 🔄 Em Progresso | Suporte a certificados (SSL) funcional; integração em curso. |

---

## Next Steps
* Validate and stabilize MQTT communication (QoS and reconnection tests).
* Integrate graphical library for TFT data visualization.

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
| **Week 0** | 50% | 50% |
| **Week 1** | 50% | 50% |
| **Week 2** | 50% | 50% |
| **Week 3** | 50% | 50% |
| **Week 4** | 0% | 0% |
