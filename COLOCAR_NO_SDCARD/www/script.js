const API_CONFIG = 'config.json';
const API_SYSTEM = '/api/system'; // Nova Rota Viva
const SAVE_URL   = '/save';

window.onload = async () => {
    // 1. Carrega Configurações (Uma vez)
    carregarConfig();
    
    // 2. Inicia Loop de Monitorização (Repetitivo)
    setInterval(atualizarSistema, 2000); // A cada 2 segundos
    atualizarSistema(); // Chama uma vez logo de inicio
};

async function carregarConfig() {
    try {
        const response = await fetch(API_CONFIG);
        if (!response.ok) throw new Error("Erro config");
        const config = await response.json();
        gerarFormulario(config);
    } catch (error) {
        document.getElementById('dynamic-form').innerHTML = `<p class="error">${error.message}</p>`;
    }
}

// NOVA FUNÇÃO: Busca dados vivos do ESP
async function atualizarSistema() {
    try {
        const response = await fetch(API_SYSTEM);
        if (!response.ok) return; // Silencioso se falhar
        
        const data = await response.json();
        
        // Atualiza o HTML
        document.getElementById('sys_uptime').innerText = data.uptime;
        document.getElementById('sys_heap').innerText   = data.free_heap;
        document.getElementById('sys_model').innerText  = data.model + " (" + data.cores + " cores)";
        
    } catch (e) {
        console.log("Erro ao atualizar sistema:", e);
    }
}

function gerarFormulario(json) {
    const container = document.getElementById('dynamic-form');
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
    const status = document.getElementById('status');
    
    btn.disabled = true;
    btn.innerText = "A gravar...";
    status.className = "";
    status.innerText = "";

    const novoConfig = {};
    const inputs = document.querySelectorAll('#dynamic-form input');
    inputs.forEach(input => {
        novoConfig[input.name] = input.value;
    });

    try {
        const response = await fetch(SAVE_URL, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(novoConfig)
        });

        if (response.ok) {
            status.innerText = "Sucesso! Configurações atualizadas.";
            status.className = "success";
        } else {
            throw new Error("Falha ao gravar");
        }
    } catch (error) {
        status.innerText = "Erro: " + error.message;
        status.className = "error";
    } finally {
        btn.disabled = false;
        btn.innerText = "Gravar Alterações";
    }
}