const API_CONFIG = 'config.json';
const API_SYSTEM = '/api/system'; 
const SAVE_URL   = '/save';

window.onload = async () => {
    // 1. Carrega as configs atuais para preencher os inputs
    await carregarConfig();
    
    // 2. Inicia o loop de atualização dos sensores (a cada 2s)
    setInterval(atualizarSistema, 2000); 
    atualizarSistema(); 
};

// Busca o config.json atual e cria os inputs com os valores existentes
async function carregarConfig() {
    try {
        const response = await fetch(API_CONFIG);
        if (!response.ok) throw new Error("Não foi possível ler config.json");
        
        const config = await response.json();
        gerarFormulario(config);
        
    } catch (error) {
        document.getElementById('dynamic-form').innerHTML = 
            `<p class="error">Erro ao carregar configurações: ${error.message}</p>`;
    }
}

// Busca dados vivos (webservice.c -> system_info_get_handler)
async function atualizarSistema() {
    try {
        const response = await fetch(API_SYSTEM);
        if (!response.ok) return;
        
        const data = await response.json();
        
        // Atualiza Sistema
        document.getElementById('sys_uptime').innerText = data.uptime;
        document.getElementById('sys_heap').innerText   = data.uptime; // Nota: seu JSON C manda 'uptime' ou 'free_heap'? Confirmei no C, ele não estava mandando free_heap explicito no JSON, ajustei a logica abaixo:
        
        // CORREÇÃO: No seu webservice.c você usou esp_chip_info mas não adicionou free_heap ao JSON. 
        // Assumindo que você vai adicionar ou que quer ver o que tem:
        if(data.free_heap) document.getElementById('sys_heap').innerText = data.free_heap;
        
        // Atualiza Sensores (Novos campos)
        // No webservice.c as chaves são "temperatura" e "humidade"
        if(data.temperatura !== undefined) {
            document.getElementById('sys_temp').innerText = data.temperatura.toFixed(1);
        }
        if(data.humidade !== undefined) {
            document.getElementById('sys_hum').innerText = data.humidade.toFixed(1);
        }
        
        // Atualiza Mensagem de Status
        if(data.status_msg) {
            document.getElementById('sys_msg').innerText = data.status_msg;
        }
        
    } catch (e) {
        console.log("Erro polling:", e);
    }
}

// Gera o HTML dinamicamente baseado nas chaves do JSON
function gerarFormulario(json) {
    const container = document.getElementById('dynamic-form');
    container.innerHTML = ''; 

    Object.keys(json).forEach(key => {
        const div = document.createElement('div');
        div.className = 'form-group';
        
        // Formata a label (ex: sensor_period_s -> Sensor Period S)
        const labelText = key.replace(/_/g, ' ').replace(/\b\w/g, l => l.toUpperCase());

        div.innerHTML = `
            <label for="${key}">${labelText}</label>
            <input type="text" id="${key}" name="${key}" value="${json[key]}">
        `;
        container.appendChild(div);
    });
}

// Envia o POST para /save
async function salvarConfiguracoes() {
    const btn = document.getElementById('btn-save');
    const statusDiv = document.getElementById('status-save');
    
    btn.disabled = true;
    btn.innerText = "A gravar...";
    statusDiv.className = "";
    statusDiv.innerText = "";

    // 1. Coleta valores atuais dos inputs
    const novoConfig = {};
    const inputs = document.querySelectorAll('#dynamic-form input');
    inputs.forEach(input => {
        // Tenta converter para número se parecer número, senão guarda string
        const val = input.value;
        novoConfig[input.name] = isNaN(val) ? val : Number(val);
    });

    try {
        // 2. Envia para webservice.c (data_post_handler)
        const response = await fetch(SAVE_URL, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(novoConfig)
        });

        if (response.ok) {
            statusDiv.innerText = "Configuração salva em 'www/config.json'!";
            statusDiv.className = "success";
            
            // Recarrega o form para garantir que estamos vendo o que foi salvo
            setTimeout(carregarConfig, 1000);
        } else {
            throw new Error("Erro no servidor (500)");
        }
    } catch (error) {
        statusDiv.innerText = "Falha: " + error.message;
        statusDiv.className = "error";
    } finally {
        btn.disabled = false;
        btn.innerText = "Gravar Alterações";
    }
}