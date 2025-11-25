const API_CONFIG = 'config.json';
const API_SYSTEM = '/api/system'; 
const SAVE_URL   = '/save';

window.onload = async () => {
    // 1. Carrega as configurações iniciais
    await carregarConfig();
    
    // 2. Inicia o loop de atualização a cada 2 segundos
    setInterval(atualizarSistema, 2000); 
    atualizarSistema(); 
};

// --- FUNÇÃO DE POLLING (SISTEMA E SENSORES) ---
async function atualizarSistema() {
    try {
        const response = await fetch(API_SYSTEM);
        if (!response.ok) return;
        
        const data = await response.json();
        
        // --- Atualiza Sistema ---
        if(document.getElementById('sys_uptime')) {
            document.getElementById('sys_uptime').innerText = data.uptime;
        }
        if(data.used_heap && document.getElementById('sys_used_heap')) {
            document.getElementById('sys_used_heap').innerText = (data.used_heap / 1000).toFixed(1);
        }
        if(data.total_heap && document.getElementById('sys_total_heap')) {
            document.getElementById('sys_total_heap').innerText = (data.total_heap / 1000).toFixed(1);
        }

        // --- LÓGICA VISUAL: TERMÔMETRO ---
        if(data.temperatura !== undefined) {
            const temp = data.temperatura;
            
            // Texto da temperatura
            const textoEl = document.getElementById('sys_temp_text');
            if(textoEl) textoEl.innerText = temp.toFixed(1) + '°';

            // Cálculo da Altura (%)
            const minTemp = -30; 
            const maxTemp = 50;
            let percent = (temp - minTemp) / (maxTemp - minTemp) * 100;
            if (percent < 0) percent = 0;
            if (percent > 100) percent = 100;

            // --- Lógica de Cor e Brilho ---
            let corTemp = '#2f80ed'; // Azul (Frio/Padrão)
            
            if (temp >= 30) {
                corTemp = '#ff4d4d'; // Vermelho Neon (Quente)
            } else if (temp >= 15) {
                corTemp = '#ff9800'; // Laranja Neon (Morno)
            }

            // Aplica Cor e Efeito Neon (Box Shadow)
            const barra = document.getElementById('sys_temp_bar');
            const bulbo = document.querySelector('.thermometer-bulb');

            if(barra) {
                barra.style.height = percent + '%';
                barra.style.backgroundColor = corTemp;
                barra.style.boxShadow = `0 0 15px ${corTemp}`; // Brilho da barra
            }
            
            if(bulbo) {
                bulbo.style.backgroundColor = corTemp;
                bulbo.style.boxShadow = `0 0 20px ${corTemp}`; // Brilho do bulbo
            }

            // O texto também ganha a cor correspondente
            if(textoEl) {
                textoEl.style.color = corTemp;
                textoEl.style.textShadow = `0 0 10px ${corTemp}`;
            }
        }

        // --- LÓGICA VISUAL: HUMIDADE ---
        if(data.humidade !== undefined) {
            const hum = data.humidade;
            
            const textoHum = document.getElementById('sys_hum_text');
            if(textoHum) textoHum.innerText = hum.toFixed(0) + '%';

            // Definição da Cor (Amarelo se seco, Ciano se normal)
            let corHum = '#00d2ff'; // Ciano
            if(hum < 30) corHum = '#ffc107'; // Amarelo

            const gauge = document.getElementById('sys_hum_gauge');
            
            if(gauge) {
                // Fundo cinza escuro (#333) no resto do circulo
                gauge.style.background = `conic-gradient(${corHum} ${hum}%, #333 ${hum}%)`;
                gauge.style.boxShadow = `0 0 15px ${corHum}40`; // Brilho suave (40 de opacidade)
            }
            
            if(textoHum) {
                textoHum.style.color = corHum;
                textoHum.style.textShadow = `0 0 10px ${corHum}60`;
            }
        }
        
        // --- Mensagem de Status ---
        if(data.status_msg && document.getElementById('sys_msg')) {
            document.getElementById('sys_msg').innerText = data.status_msg;
        }
        
    } catch (e) {
        console.log("Erro polling:", e);
    }
}

// --- FUNÇÕES DE CONFIGURAÇÃO ---
async function carregarConfig() {
    try {
        const response = await fetch(API_CONFIG);
        if (!response.ok) throw new Error("Erro config.json");
        const config = await response.json();
        gerarFormulario(config);
    } catch (error) {
        const div = document.getElementById('dynamic-form');
        if(div) div.innerHTML = `<p class="error" style="color:#ff5252">Erro ao ler config: ${error.message}</p>`;
    }
}

function gerarFormulario(json) {
    const container = document.getElementById('dynamic-form');
    if(!container) return;
    container.innerHTML = ''; 

    Object.keys(json).forEach(key => {
        const div = document.createElement('div');
        div.className = 'form-group';
        const labelText = key.replace(/_/g, ' ').replace(/\b\w/g, l => l.toUpperCase());
        div.innerHTML = `
            <label for="${key}">${labelText}</label>
            <input type="text" id="${key}" name="${key}" value="${json[key]}">
        `;
        container.appendChild(div);
    });
}

async function salvarConfiguracoes() {
    const btn = document.getElementById('btn-save');
    const statusDiv = document.getElementById('status-save');
    
    btn.disabled = true;
    btn.innerText = "A gravar...";
    statusDiv.innerText = "";

    const novoConfig = {};
    const inputs = document.querySelectorAll('#dynamic-form input');
    inputs.forEach(input => {
        const val = input.value;
        novoConfig[input.name] = isNaN(val) || val === '' ? val : Number(val);
    });

    try {
        const response = await fetch(SAVE_URL, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(novoConfig)
        });

        if (response.ok) {
            statusDiv.innerText = "Configuração salva!";
            statusDiv.className = "success";
            setTimeout(carregarConfig, 1000);
        } else {
            throw new Error("Erro no servidor");
        }
    } catch (error) {
        statusDiv.innerText = "Falha: " + error.message;
        statusDiv.className = "error";
    } finally {
        btn.disabled = false;
        btn.innerText = "Gravar Alterações";
    }
}