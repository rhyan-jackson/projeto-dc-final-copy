const API_CONFIG = 'config.json';
const API_SYSTEM = '/api/system'; 
const SAVE_URL   = '/save';

window.onload = async () => {
    // 1. Carrega as configurações
    await carregarConfig();
    
    // 2. Inicia loop (2 segundos)
    setInterval(atualizarSistema, 2000); 
    atualizarSistema(); 
};

// --- POLLING DE DADOS ---
async function atualizarSistema() {
    try {
        const response = await fetch(API_SYSTEM);
        if (!response.ok) return;
        
        const data = await response.json();
        
        // --- Atualiza Header e Info Cards (IDs novos) ---
        // Uptime (aparece em 2 lugares no HTML novo)
        if(data.uptime !== undefined) {
            const uptime_minutes = (data.uptime / 60).toFixed(1)
            updateText('uptime-display', uptime_minutes);
            updateText('sys-uptime', uptime_minutes + ' min.');
        }

        // Memória (Header e Card)
        if(data.used_heap && data.total_heap) {
            const usedKB = (data.used_heap / 1024).toFixed(1);
            const totalKB = (data.total_heap / 1024).toFixed(1);
            const totalPercentageKB = (usedKB / totalKB * 100).toFixed(1);
            
            updateText('memory-display', totalPercentageKB + ' %'); // No header
            updateText('sys-ram-info', `${usedKB}/${totalKB} KB (${totalPercentageKB} %)`);
        }

        // --- SENSORES (IDs novos) ---
        // Temperatura
        if(data.temperatura !== undefined) {
            updateText('temp-value', data.temperatura.toFixed(1) + '°');
        }

        // Humidade
        if(data.humidade !== undefined) {
            updateText('humidity-value', data.humidade.toFixed(0) + '%');
        }
        
        // Status Bar
        if(data.status_msg) {
            updateText('status-message', data.status_msg);
        }
        
    } catch (e) {
        console.log("Erro polling:", e);
    }
}

// Função auxiliar segura (só atualiza se o elemento existir)
function updateText(id, text) {
    const el = document.getElementById(id);
    if(el) el.innerText = text;
}

// --- CONFIGURAÇÃO ---
async function carregarConfig() {
    try {
        const response = await fetch(API_CONFIG);
        if (!response.ok) throw new Error("Erro ao ler config");
        const config = await response.json();
        gerarFormulario(config);
    } catch (error) {
        const div = document.getElementById('config-form'); // ID novo
        if(div) div.innerHTML = `<p class="status-message error">Erro config: ${error.message}</p>`;
    }
}

function gerarFormulario(json) {
    const container = document.getElementById('config-form'); // ID novo
    if(!container) return;
    container.innerHTML = ''; 

    Object.keys(json).forEach(key => {
        const div = document.createElement('div');
        div.className = 'form-group'; // Classe do CSS novo
        
        // Formata label (ex: sensor_period_s -> Sensor Period S)
        const labelText = key.replace(/_/g, ' ').replace(/\b\w/g, l => l.toUpperCase());
        
        div.innerHTML = `
            <label class="form-label" for="${key}">${labelText}</label>
            <input class="form-input" type="text" id="${key}" name="${key}" value="${json[key]}">
        `;
        container.appendChild(div);
    });
}

// Atenção: O HTML novo chama "saveConfig()", então mudamos o nome da função aqui
async function saveConfig() {
    const btn = document.getElementById('btn-save');
    const statusDiv = document.getElementById('save-status'); // ID novo
    
    if(btn) {
        btn.disabled = true;
        btn.innerHTML = "💾 A gravar...";
    }
    
    if(statusDiv) {
        statusDiv.style.display = 'none';
        statusDiv.className = 'status-message';
    }

    const novoConfig = {};
    // O seletor muda para buscar inputs dentro do novo ID config-form
    const inputs = document.querySelectorAll('#config-form input');
    
    inputs.forEach(input => {
        const val = input.value;
        // Tenta converter para número se possível
        novoConfig[input.name] = (val !== '' && !isNaN(val)) ? Number(val) : val;
    });

    try {
        const response = await fetch(SAVE_URL, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(novoConfig)
        });

        if (response.ok) {
            mostrarStatus("Configuração salva com sucesso!", "success");
            setTimeout(carregarConfig, 1000); // Recarrega para confirmar
        } else {
            throw new Error("Servidor rejeitou.");
        }
    } catch (error) {
        mostrarStatus("Falha ao salvar: " + error.message, "error");
    } finally {
        if(btn) {
            btn.disabled = false;
            btn.innerHTML = "💾 Gravar Alterações";
        }
    }
}

function mostrarStatus(msg, type) {
    const statusDiv = document.getElementById('save-status');
    if(statusDiv) {
        statusDiv.innerText = msg;
        statusDiv.className = `status-message ${type}`;
        statusDiv.style.display = 'block';
    }
}

// Função Reset (está no HTML mas não tinha lógica)
function resetConfig() {
    if(confirm("Deseja recarregar as configurações atuais do cartão?")) {
        carregarConfig();
    }
}