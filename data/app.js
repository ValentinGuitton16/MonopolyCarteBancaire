let socket;
let players = [];
let transactions = [];
let profiles = [];
let pendingTxFrom = "";

function connectWebSocket() {
    socket = new WebSocket('ws://' + window.location.hostname + '/ws');
    
    socket.onopen = () => {
        document.getElementById('conn-status').classList.replace('disconnected', 'connected');
        // Synchronisation de l'heure
        socket.send(JSON.stringify({
            action: 'sync_time',
            timestamp: Math.floor(Date.now() / 1000)
        }));
    };

    socket.onclose = () => {
        document.getElementById('conn-status').classList.replace('connected', 'disconnected');
        setTimeout(connectWebSocket, 2000); // Reconnexion auto
    };

    socket.onmessage = (event) => {
        const data = JSON.parse(event.data);
        if (data.type === 'state') {
            updateState(data);
        } else if (data.type === 'toast') {
            showToast(data.message, data.level);
        } else if (data.type === 'confirm_enroll') {
            if (confirm(`Cette carte est déjà assignée au joueur "${data.old_pseudo}".\nVoulez-vous la remplacer par "${data.new_pseudo}" ?`)) {
                socket.send(JSON.stringify({
                    action: 'confirm_enroll_yes',
                    uid: data.uid,
                    pseudo: data.new_pseudo,
                    balance: data.balance,
                    pin: getPin()
                }));
            } else {
                socket.send(JSON.stringify({ action: 'cancel_tx_wait' }));
            }
        }
    };
}

function updateState(data) {
    if (data.profiles) {
        profiles = data.profiles;
    }
    
    if (data.players) {
        players = data.players;
        renderPlayers();
        updateSelects();
        renderLobby();
    }
    
    if (data.transactions) {
        transactions = data.transactions.sort((a, b) => b.id - a.id); // Plus récents en premier
        renderTransactions();
    }

    const overlay = document.getElementById('waiting-overlay');
    const waitMsg = document.getElementById('waiting-msg');
    
    if (data.sysState === 'WAITING_CARD_TX') {
        waitMsg.innerText = `Badgez la carte de la personne qui paie...`;
        overlay.classList.remove('hidden');
        closeTxModal();
    } else if (data.sysState === 'WAITING_CARD_ENROLL') {
        waitMsg.innerText = "Badgez la nouvelle carte sur le lecteur...";
        overlay.classList.remove('hidden');
    } else {
        overlay.classList.add('hidden');
    }
}

function renderPlayers() {
    const container = document.getElementById('players-list');
    container.innerHTML = '';
    
    // Afficher la banque en premier
    const bank = players.find(p => p.role === 'bank');
    if (bank) container.innerHTML += createPlayerCard(bank);
    
    players.filter(p => p.role !== 'bank').forEach(p => {
        container.innerHTML += createPlayerCard(p);
    });
}

function createPlayerCard(p) {
    return `
        <div class="player-card ${p.role}">
            <h3>${p.pseudo}</h3>
            <div class="balance">${p.balance.toLocaleString()} M</div>
        </div>
    `;
}

function updateSelects() {
    const toSelect = document.getElementById('tx-to');
    const options = players.map(p => `<option value="${p.uid}">${p.pseudo} (${p.balance} M)</option>`).join('');
    
    const prevTo = toSelect.value;
    toSelect.innerHTML = options;
    if (prevTo) toSelect.value = prevTo;
}

function renderTransactions() {
    const list = document.getElementById('tx-list');
    list.innerHTML = '';
    
    transactions.forEach(tx => {
        const fromP = players.find(p => p.uid === tx.from) || {pseudo: 'Inconnu'};
        const toP = players.find(p => p.uid === tx.to) || {pseudo: 'Inconnu'};
        const date = new Date(tx.timestamp * 1000).toLocaleString();
        
        list.innerHTML += `
            <li>
                <div class="tx-info">
                    <strong>${fromP.pseudo} &rarr; ${toP.pseudo}</strong>
                    <span class="tx-date">${date} ${tx.motif ? '- ' + tx.motif : ''}</span>
                </div>
                <div class="tx-amount">${tx.amount} M</div>
            </li>
        `;
    });
}

// Navigation
function showTab(tabId) {
    document.querySelectorAll('.tab-content').forEach(t => t.classList.remove('active'));
    document.querySelectorAll('nav button').forEach(b => b.classList.remove('active'));
    document.getElementById(tabId).classList.add('active');
    document.getElementById(`btn-${tabId}`).classList.add('active');
}

// Modales et actions
function openTxModal() {
    document.getElementById('tx-amount').value = '';
    document.getElementById('tx-motif').value = '';
    document.getElementById('tx-modal').classList.remove('hidden');
}

function closeTxModal() {
    document.getElementById('tx-modal').classList.add('hidden');
}

function submitTx(isBank) {
    const to = document.getElementById('tx-to').value;
    const amount = parseInt(document.getElementById('tx-amount').value);
    const motif = document.getElementById('tx-motif').value;
    
    if (!amount || amount <= 0) {
        showToast("Montant invalide", "error");
        return;
    }

    const from = isBank ? "00000000" : "WAIT_CARD";
    
    if (from === to) {
        showToast("La banque ne peut pas se payer elle-même", "error");
        return;
    }

    socket.send(JSON.stringify({
        action: 'prepare_tx',
        from: from,
        to: to,
        amount: amount,
        motif: motif
    }));
    
    closeTxModal();
}

function cancelWait() {
    socket.send(JSON.stringify({ action: 'cancel_tx_wait' }));
}

// Admin Actions
function getPin() {
    return document.getElementById('admin-pin').value;
}

function enrollPlayer() {
    const pseudo = document.getElementById('enroll-pseudo').value;
    const balance = parseInt(document.getElementById('enroll-balance').value);
    
    if (!pseudo || isNaN(balance)) {
        showToast("Remplissez tous les champs", "error");
        return;
    }
    
    if (balance < 0) {
        showToast("Le solde initial ne peut pas être négatif !", "error");
        return;
    }

    socket.send(JSON.stringify({
        action: 'prepare_enroll',
        pseudo: pseudo,
        balance: balance,
        pin: getPin()
    }));
}

function cancelLastTx() {
    if (confirm("Voulez-vous vraiment annuler la dernière transaction ?")) {
        socket.send(JSON.stringify({ action: 'admin_cancel_last_tx', pin: getPin() }));
    }
}

function resetGame() {
    if (confirm("ATTENTION : Cela va effacer toutes les transactions et réinitialiser les soldes. Continuer ?")) {
        socket.send(JSON.stringify({ action: 'admin_reset', pin: getPin() }));
    }
}

// Toasts
function showToast(message, level) {
    const container = document.getElementById('toast-container');
    const toast = document.createElement('div');
    toast.className = `toast ${level}`;
    toast.innerText = message;
    container.appendChild(toast);
    
    setTimeout(() => { toast.remove(); }, 3000);
}

// --- Gestion du Lobby (Accueil) ---
function renderLobby() {
    // 1. Liste des joueurs dans la partie
    const list = document.getElementById('lobby-players-list');
    list.innerHTML = '';
    players.forEach(p => {
        if (p.role === 'bank') return;
        list.innerHTML += `
            <li style="display:flex; justify-content:space-between; align-items:center;">
                <span>${p.pseudo} (${p.balance} M)</span>
                <button onclick="removePlayer('${p.uid}')" style="background:var(--error); padding:5px 10px; font-size:12px;">Retirer</button>
            </li>`;
    });
    if (players.length <= 1) {
        list.innerHTML = '<li>Aucun joueur dans la partie.</li>';
    }

    // 2. Liste des profils connus non présents dans la partie
    const select = document.getElementById('known-players-select');
    select.innerHTML = '';
    const activeUids = players.map(p => p.uid);
    const availableProfiles = profiles.filter(p => !activeUids.includes(p.uid));
    
    if (availableProfiles.length === 0) {
        select.innerHTML = '<option value="">Aucun ancien joueur disponible</option>';
        select.disabled = true;
    } else {
        select.disabled = false;
        availableProfiles.forEach(prof => {
            select.innerHTML += `<option value="${prof.uid}">${prof.pseudo}</option>`;
        });
    }
}

function addKnownPlayer() {
    const select = document.getElementById('known-players-select');
    const uid = select.value;
    const balance = parseInt(document.getElementById('known-balance').value);
    
    if (!uid || !balance || balance < 0) return;
    
    socket.send(JSON.stringify({
        action: 'add_known_player',
        pin: getPin(), // Le pin n'est pas forcément nécessaire sur l'accueil, mais par sécurité on l'envoie (sinon on le fix à 1234 côté esp)
        uid: uid,
        balance: balance
    }));
}

function removePlayer(uid) {
    if (confirm("Retirer ce joueur de la partie ?")) {
        socket.send(JSON.stringify({
            action: 'remove_player',
            pin: getPin(),
            uid: uid
        }));
    }
}

// Init
connectWebSocket();

// Automatisation : Case Départ = 200
document.getElementById('tx-motif').addEventListener('change', function(e) {
    if (e.target.value === 'Case Départ (+200)') {
        document.getElementById('tx-amount').value = 200;
    }
});
