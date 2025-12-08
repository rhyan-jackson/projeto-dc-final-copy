const API_CONFIG = 'config.json';
const API_SYSTEM = '/api/system';
const SAVE_URL = '/save';

// Mapeamento: Chave JSON <-> ID HTML do Input
const FIELD_MAP = {
    'wifi_ssid': 'wifi_ssid',
    'wifi_pass': 'wifi_pass',
    'nome_dispositivo': 'nome_dispositivo',
    'sensor_period_s': 'sensor_period_s'
};

window.onload = async () => {
    await carregarConfig();
    // Atualiza a cada 2 segundos
    setInterval(atualizarSistema, 2000);
    atualizarSistema();
};

async function atualizarSistema() {
    try {
        const response = await fetch(API_SYSTEM);
        if (!response.ok) return;
        const data = await response.json();

        // 1. Header Stats
        if (data.uptime !== undefined) {
            updateText('uptime-display', formatUptime(data.uptime));
        }
        if (data.used_heap && data.total_heap) {
            const percent = ((data.used_heap / data.total_heap) * 100).toFixed(1);
            updateText('heap-display', percent + '%');
        }

        // 2. Wi-Fi (Station)
        const wifiIp = data.ip_sta || "0.0.0.0";
        updateText('wifi-ip', wifiIp);
        updateText('wifi-rssi', (data.wifi_rssi) ? data.wifi_rssi + ' dBm' : 'N/A');
        
        const wifiBadge = document.getElementById('wifi-badge');
        // LÓGICA ATUALIZADA: Usa o flag exato do sistema
        if (data.wifi_is_station) {
            wifiBadge.innerText = "Ligado";
            wifiBadge.className = "badge badge-success";
        } else {
            wifiBadge.innerText = "Desligado";
            wifiBadge.className = "badge badge-danger";
        }

        // 3. SoftAP
        updateText('ap-ip', data.ip_ap || "--");
        updateText('ap-clients', data.ap_clients !== undefined ? data.ap_clients : 0);

        const apBadge = document.getElementById('ap-badge');
        // LÓGICA ATUALIZADA: Usa o flag exato do sistema
        if (apBadge) {
            if (data.wifi_is_softap) {
                apBadge.innerText = "Ativo";
                apBadge.className = "badge badge-success";
            } else {
                apBadge.innerText = "Inativo";
                apBadge.className = "badge badge-secondary"; // Cinzento se inativo
            }
        }

        // 4. Sensor
        if (data.sensor_period) updateText('sensor-period-display', data.sensor_period + ' s');
        
        // 5. MQTT / Rede
        updateText('sys-msg', data.status_msg || "--");
        
        const mqttBadge = document.getElementById('mqtt-badge');
        if (data.mqtt_connected === true) {
             mqttBadge.innerText = "Online";
             mqttBadge.className = "badge badge-success";
        } else {
             mqttBadge.innerText = "Offline";
             mqttBadge.className = "badge badge-danger";
        }

        // Contadores MQTT
        if (data.mqtt_sent !== undefined) updateText('mqtt-sent', data.mqtt_sent);
        if (data.mqtt_errors !== undefined) updateText('mqtt-errors', data.mqtt_errors);
        if (data.mqtt_queue !== undefined) updateText('mqtt-queue', data.mqtt_queue);

        // 6. SD Card
        const sdBadge = document.getElementById('sd-badge');
        if (data.sd_mounted) {
            sdBadge.innerText = "Montado";
            sdBadge.className = "badge badge-success";
            // Backend envia MB, convertemos para GB para ficar bonito
            const freeGB = (data.sd_free_mb / 1024).toFixed(2);
            updateText('sd-free', freeGB + ' GB');
            updateText('sd-logs', data.sd_log_entries || 0);
        } else {
            sdBadge.innerText = "Ausente";
            sdBadge.className = "badge badge-danger";
            updateText('sd-free', '--');
            updateText('sd-logs', '--');
        }

        // 7. Sistema
        updateText('sys-fw', data.firmware_ver || 'v1.0');
        updateText('sys-uid', data.uid || '--');

        // 8. Monitor
        if (data.temperatura !== undefined) updateText('temp-value', data.temperatura.toFixed(1) + '°C');
        if (data.humidade !== undefined) updateText('hum-value', data.humidade.toFixed(0) + '%');
        
        const now = new Date();
        updateText('last-update', now.toLocaleTimeString());

    } catch (e) {
        console.log("Erro polling:", e);
    }
}

function formatUptime(seconds) {
    if (seconds < 60) return seconds + " s";
    if (seconds < 3600) return Math.floor(seconds / 60) + " min";
    const h = Math.floor(seconds / 3600);
    const m = Math.floor((seconds % 3600) / 60);
    return `${h}h ${m}m`;
}

async function carregarConfig() {
    try {
        const response = await fetch(API_CONFIG);
        const config = response.ok ? await response.json() : {};
        for (const [jsonKey, htmlId] of Object.entries(FIELD_MAP)) {
            const el = document.getElementById(htmlId);
            if (el) el.value = config[jsonKey] !== undefined ? config[jsonKey] : '';
        }
    } catch (error) {
        console.error("Erro config:", error);
    }
}

async function saveConfig() {
    const btn = document.getElementById('btn-save');
    btn.disabled = true;
    btn.innerText = "A gravar...";

    const payload = {};
    for (const [jsonKey, htmlId] of Object.entries(FIELD_MAP)) {
        const el = document.getElementById(htmlId);
        if (el) {
            let val = el.value;
            if (el.type === 'number') val = parseInt(val) || 0;
            payload[jsonKey] = val;
        }
    }

    try {
        const res = await fetch(SAVE_URL, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(payload)
        });
        
        const statusDiv = document.getElementById('save-status');
        if (res.ok) {
            statusDiv.innerText = "Gravado! A reiniciar...";
            statusDiv.className = "status-message success";
            statusDiv.style.display = "block";
            setTimeout(() => location.reload(), 5000);
        } else {
            throw new Error("Erro servidor");
        }
    } catch (e) {
        const statusDiv = document.getElementById('save-status');
        statusDiv.innerText = "Erro: " + e.message;
        statusDiv.className = "status-message error";
        statusDiv.style.display = "block";
        btn.disabled = false;
        btn.innerText = "💾 Gravar";
    }
}

function resetConfig() {
    if(confirm("Recarregar valores?")) carregarConfig();
}

function updateText(id, text) {
    const el = document.getElementById(id);
    if (el) el.innerText = text;
}