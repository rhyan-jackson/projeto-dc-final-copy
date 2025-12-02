const API_CONFIG = 'config.json';
const API_SYSTEM = '/api/system';
const SAVE_URL = '/save';

// Mapeamento: Chave JSON <-> ID HTML
const FIELD_MAP = {
    'wifi_ssid': 'wifi_ssid',
    'wifi_pass': 'wifi_pass',
    'nome_dispositivo': 'nome_dispositivo',
    'sensor_period_s': 'sensor_period_s'
};

window.onload = async () => {
    // 1. Carrega inputs
    await carregarConfig();

    // 2. Inicia loop de sensores (2 segundos)
    setInterval(atualizarSistema, 2000);
    atualizarSistema();
};

// --- POLLING DE DADOS (Mantido do original) ---
async function atualizarSistema() {
    try {
        const response = await fetch(API_SYSTEM);
        if (!response.ok) return;

        const data = await response.json();

        // Header Stats
        if (data.uptime !== undefined) {
            const uptime_minutes = (data.uptime / 60).toFixed(1);
            updateText('uptime-display', uptime_minutes);
            updateText('sys-uptime', uptime_minutes + ' min.');
        }

        if (data.used_heap && data.total_heap) {
            const usedKB = (data.used_heap / 1024).toFixed(1);
            const totalKB = (data.total_heap / 1024).toFixed(1);
            const totalPercentageKB = (usedKB / totalKB * 100).toFixed(1);

            updateText('memory-display', totalPercentageKB); // Apenas numero
            updateText('sys-ram-info', `${usedKB}/${totalKB} KB (${totalPercentageKB} %)`);
        }

        // Sensores
        if (data.temperatura !== undefined) updateText('temp-value', data.temperatura.toFixed(1) + '°');
        if (data.humidade !== undefined) updateText('humidity-value', data.humidade.toFixed(0) + '%');
        if (data.status_msg) updateText('status-message', data.status_msg);

    } catch (e) {
        console.log("Erro polling:", e);
    }
}

// --- GESTÃO DE CONFIGURAÇÃO (Nova lógica robusta) ---
async function carregarConfig() {
    try {
        const response = await fetch(API_CONFIG);
        // Se falhar (ex: 404), cria objeto vazio para não parar o script
        const config = response.ok ? await response.json() : {};

        for (const [jsonKey, htmlId] of Object.entries(FIELD_MAP)) {
            const el = document.getElementById(htmlId);
            if (el) {
                // Se undefined, mete string vazia
                el.value = config[jsonKey] !== undefined ? config[jsonKey] : '';
            }
        }
    } catch (error) {
        mostrarStatus("Erro ao ler configurações: " + error.message, "error");
    }
}

async function saveConfig() {
    alterarEstadoBotao(true);
    const statusDiv = document.getElementById('save-status');
    if (statusDiv) statusDiv.style.display = 'none';

    const payload = {};

    // Constrói o JSON baseado APENAS nos campos que conhecemos
    for (const [jsonKey, htmlId] of Object.entries(FIELD_MAP)) {
        const el = document.getElementById(htmlId);
        if (el) {
            let val = el.value;
            // Converte números explicitamente
            if (el.type === 'number') {
                val = parseInt(val);
                if (isNaN(val)) val = 0;
            }
            payload[jsonKey] = val;
        }
    }

    try {
        const response = await fetch(SAVE_URL, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(payload)
        });

        if (response.ok) {
            mostrarStatus("Guardado! A reiniciar sistema...", "success");
            // Não recarregamos a config aqui porque o ESP vai reiniciar
        } else {
            throw new Error("Erro do servidor.");
        }
    } catch (error) {
        mostrarStatus("Falha ao gravar: " + error.message, "error");
        alterarEstadoBotao(false); // Liberta botão se falhou
    }
}

// --- UTILITÁRIOS ---
function updateText(id, text) {
    const el = document.getElementById(id);
    if (el) el.innerText = text;
}

function alterarEstadoBotao(bloquear) {
    const btn = document.getElementById('btn-save');
    if (!btn) return;

    if (bloquear) {
        btn.disabled = true;
        btn.dataset.textoOriginal = btn.innerText;
        btn.innerText = "⏳ A gravar...";
    } else {
        btn.disabled = false;
        btn.innerText = btn.dataset.textoOriginal || "💾 Gravar e Reiniciar";
    }
}

function mostrarStatus(msg, type) {
    const statusDiv = document.getElementById('save-status');
    if (statusDiv) {
        statusDiv.innerText = msg;
        statusDiv.className = `status-message ${type}`;
        statusDiv.style.display = 'block';
    }
}

function resetConfig() {
    if (confirm("Descartar alterações não gravadas?")) {
        carregarConfig();
    }
}